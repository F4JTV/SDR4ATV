// SPDX-License-Identifier: GPL-3.0-or-later
#include "TsPlayer.h"
#include "../core/ThreadUtil.h"
#include "../media/FfmpegUtil.h"
#include "../media/TsFileInfo.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace sdr4atv {

namespace {

constexpr size_t kMaxQueued = 60000;  // packets, 11 MB
constexpr size_t kPictureSize = 2400; // an analogue picture, counted as packets: 25 of them, 40 MB

double steadyNow()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

AVCodecID codecId(const TsStreamInfo& s)
{
    switch (s.type) {
    case 0x01: return AV_CODEC_ID_MPEG1VIDEO;
    case 0x02: return AV_CODEC_ID_MPEG2VIDEO;
    case 0x10: return AV_CODEC_ID_MPEG4;
    case 0x1B: return AV_CODEC_ID_H264;
    case 0x24: return AV_CODEC_ID_HEVC;
    case 0x03: case 0x04: return AV_CODEC_ID_MP2;
    case 0x0F: return AV_CODEC_ID_AAC;
    case 0x11: return AV_CODEC_ID_AAC_LATM;
    case 0x81: return AV_CODEC_ID_AC3;
    case 0x87: return AV_CODEC_ID_EAC3;
    case 0x06:
        if (s.codec == "AC-3") return AV_CODEC_ID_AC3;
        if (s.codec == "E-AC-3") return AV_CODEC_ID_EAC3;
        return AV_CODEC_ID_NONE; // Opus in TS needs its own framing
    default: return AV_CODEC_ID_NONE;
    }
}

int64_t timeStamp(const uint8_t* p)
{
    return int64_t(p[0] & 0x0E) << 29 | int64_t(p[1]) << 22 | int64_t(p[2] & 0xFE) << 14 | int64_t(p[3]) << 7 |
           int64_t(p[4]) >> 1;
}

} // namespace

struct TsPlayer::Decoder {
    int pid = -1;
    bool video = false;
    std::string name;
    AVCodecContext* ctx = nullptr;
    AVCodecParserContext* parser = nullptr;
    AVPacket* pkt = nullptr;
    AVFrame* frame = nullptr;
    SwsContext* sws = nullptr;
    SwrContext* swr = nullptr;
    int swrRate = 0, swrChannels = 0, swrFormat = -1;
    std::vector<uint8_t> pes;
    bool started = false;
    int counter = -1;
    double nextPts = -1.0; // sound without a time stamp continues the previous one
    double level = 0.0, levelSince = 0.0; // sound reserve, smoothed
    double framePeriod = 0.0;
    bool measured = false; // sound: how much comes in one block is known
    double previousPts = -1.0;
    bool lost = false; // sound: packets were lost since the last frame

    // Forgets the beginning of a frame whose end is lost
    void restart()
    {
        av_parser_close(parser);
        parser = av_parser_init(ctx->codec_id);
    }

    ~Decoder()
    {
        avcodec_free_context(&ctx);
        av_parser_close(parser);
        av_packet_free(&pkt);
        av_frame_free(&frame);
        sws_freeContext(sws);
        swr_free(&swr);
    }

    static std::unique_ptr<Decoder> open(const TsStreamInfo& s, bool video)
    {
        const AVCodecID id = codecId(s);
        const AVCodec* codec = id == AV_CODEC_ID_NONE ? nullptr : avcodec_find_decoder(id);
        if (!codec)
            return nullptr;
        auto d = std::make_unique<Decoder>();
        d->pid = s.pid;
        d->video = video;
        d->name = s.codec;
        d->ctx = avcodec_alloc_context3(codec);
        d->parser = av_parser_init(id); // takes an AVCodecID since FFmpeg 9, an int before
        d->pkt = av_packet_alloc();
        d->frame = av_frame_alloc();
        if (!d->ctx || !d->parser || !d->pkt || !d->frame)
            return nullptr;
        d->ctx->pkt_timebase = AVRational{ 1, 90000 };
        if (video) {
            d->ctx->thread_count = int(std::clamp(std::thread::hardware_concurrency(), 1u, 4u));
            d->ctx->flags |= AV_CODEC_FLAG_OUTPUT_CORRUPT; // better a damaged picture than none
        }
        return avcodec_open2(d->ctx, codec, nullptr) < 0 ? nullptr : std::move(d);
    }
};

TsPlayer::TsPlayer() = default;

TsPlayer::~TsPlayer() { stop(); }

void TsPlayer::start(const std::string& audioDevice)
{
    stop();
    m_stop = false;
    std::string error;
    m_audio.open(audioDevice, error);
    {
        std::lock_guard<std::mutex> lk(m_pictureMutex);
        m_stats = {};
        m_cleanPicture = false;
        m_stats.audioError = error;
        m_pictures.clear();
        m_firstShown = m_anchored = m_timed = false;
    }
    m_thread = std::thread(&TsPlayer::run, this);
}

void TsPlayer::stop()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_stop = true;
        m_queue.clear();
        m_queued = 0;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
    m_video.reset();
    m_sound.reset();
    m_program = {};
    m_audio.close();
    std::lock_guard<std::mutex> lk(m_pictureMutex);
    m_textBlocks.clear();
    m_teletext.clear();
}

void TsPlayer::push(Item&& item, size_t size)
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_stop || !m_program.known)
            return;
        while (m_queued + size > kMaxQueued && !m_queue.empty()) {
            m_queued -= m_queue.front().second;
            m_queue.pop_front();
        }
        m_queue.emplace_back(std::move(item), size);
        m_queued += size;
    }
    m_wake.notify_one();
}

void TsPlayer::push(const uint8_t* packets, size_t count)
{
    Item i;
    i.packets.assign(packets, packets + count * 188);
    push(std::move(i), count);
}

void TsPlayer::clock(double time)
{
    Item i;
    i.kind = Item::Kind::Clock;
    i.time = time;
    push(std::move(i), 1);
}

void TsPlayer::picture(AnaloguePicture&& p)
{
    Item i;
    i.kind = Item::Kind::Picture;
    i.time = p.time;
    i.picture = std::move(p);
    push(std::move(i), kPictureSize);
}

// In pieces of 20 ms
void TsPlayer::sound(const float* mono, size_t n, double time, double carrierHz)
{
    const double next = m_soundPartTime + double(m_soundPart.size()) / AudioOutput::kRate;
    if (m_soundPart.empty() || std::fabs(time - next) > 0.002) {
        m_soundPart.clear();
        m_soundPartTime = time;
    }
    m_soundPart.insert(m_soundPart.end(), mono, mono + n);
    if (m_soundPart.size() < AudioOutput::kRate / 50)
        return;
    Item i;
    i.kind = Item::Kind::Sound;
    i.time = m_soundPartTime;
    i.sound.swap(m_soundPart);
    i.carrierHz = carrierHz;
    push(std::move(i), 2);
}

void TsPlayer::teletextLine(const TeletextDecoder::Packet& p, double time)
{
    Item i;
    i.kind = Item::Kind::Teletext;
    i.time = time;
    i.line = p;
    push(std::move(i), 1);
}

void TsPlayer::select(const TsProgram& program)
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_program = program;
        m_newSelection = true;
    }
    m_wake.notify_one();
}

void TsPlayer::clear()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_program = {};
        m_queue.clear();
        m_queued = 0;
        m_clear = true;
    }
    m_wake.notify_one();
}

void TsPlayer::applySelection()
{
    const TsStreamInfo* v = nullptr;
    const TsStreamInfo* a = nullptr;
    for (const auto& s : m_program.streams) {
        if (!v && s.kind == TsStreamInfo::Kind::Video && avcodec_find_decoder(codecId(s)))
            v = &s;
        if (!a && s.kind == TsStreamInfo::Kind::Audio && avcodec_find_decoder(codecId(s)))
            a = &s;
    }
    m_video = v ? Decoder::open(*v, true) : nullptr;
    m_sound = a ? Decoder::open(*a, false) : nullptr;
    if (m_program.analogue) { // no codec: only what its sound needs
        m_sound = std::make_unique<Decoder>();
        m_sound->frame = av_frame_alloc();
    }
    m_audio.flush();
    m_clock = {};
    m_pcrPid = m_program.pcrPid;
    const TsStreamInfo* t = m_program.first(TsStreamInfo::Kind::Teletext);
    m_textPid = t ? t->pid : -1;
    m_textCounter = -1;
    m_textPes.clear();
    std::lock_guard<std::mutex> lk(m_pictureMutex);
    m_teletext.clear();
    m_textBlocks.clear();
    m_pictures.clear();
    m_firstShown = m_anchored = m_timed = false;
    m_stats.video = v ? v->codec : std::string();
    m_stats.audio = a ? a->codec : std::string();
    m_stats.width = m_stats.height = 0;
    m_stats.fps = 0.0;
}

void TsPlayer::run()
{
    setThreadName("rx-player");
    lowerThreadPriority(5); // the receivers come first
    while (true) {
        Item item;
        {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_wake.wait(lk, [this] { return m_stop || m_newSelection || m_clear || !m_queue.empty(); });
            if (m_stop)
                break;
            if (m_newSelection || m_clear) {
                m_newSelection = m_clear = false;
                applySelection();
                continue;
            }
            item = std::move(m_queue.front().first);
            m_queued -= m_queue.front().second;
            m_queue.pop_front();
        }
        for (size_t i = 0; i + 188 <= item.packets.size(); i += 188)
            packet(&item.packets[i]);
        if (item.kind != Item::Kind::Packets)
            analogue(item);
    }
}

void TsPlayer::analogue(Item& item)
{
    if (!m_sound || !m_sound->frame) // not selected any more
        return;
    if (item.kind == Item::Kind::Clock) {
        programClock(item.time);
    } else if (item.kind == Item::Kind::Picture) {
        checkClock(item.time);
        PreviewPicture p;
        p.time = item.time;
        const QImage view(reinterpret_cast<const uchar*>(item.picture.pixels.data()), item.picture.width,
                          item.picture.height, item.picture.width * 4, QImage::Format_RGB32);
        p.image = view.copy();
        std::lock_guard<std::mutex> lk(m_pictureMutex);
        if (m_pictures.size() >= 50) // nobody takes them
            m_pictures.erase(m_pictures.begin(), m_pictures.begin() + 25);
        m_pictures.push_back(std::move(p));
        m_stats.pictures++;
        m_stats.width = item.picture.width;
        m_stats.height = item.picture.height;
        m_stats.fps = 25.0;
        m_stats.video = item.picture.width > 800 ? "PAL 16:9" : "PAL 4:3";
    } else if (item.kind == Item::Kind::Sound) {
        char name[32];
        std::snprintf(name, sizeof(name), "FM %.1f MHz", item.carrierHz / 1e6);
        if (m_sound->name != name) {
            m_sound->name = name;
            m_sound->swrRate = 0; // writes the text again
        }
        AVFrame* f = m_sound->frame;
        f->format = AV_SAMPLE_FMT_FLT;
        f->sample_rate = AudioOutput::kRate;
        f->nb_samples = int(item.sound.size());
        av_channel_layout_default(&f->ch_layout, 1);
        f->data[0] = reinterpret_cast<uint8_t*>(item.sound.data());
        f->extended_data = f->data;
        f->best_effort_timestamp = std::llround(item.time * 90000.0);
        audioFrame(*m_sound);
        av_frame_unref(f);
    } else {
        std::lock_guard<std::mutex> lk(m_pictureMutex);
        if (m_textBlocks.empty() || m_textBlocks.back().time != item.time)
            m_textBlocks.push_back({ item.time, {} });
        m_textBlocks.back().packets.push_back(item.line);
    }
}

// Transmitters send each piece of picture and sound in advance, more or less:
// from nearly nothing to two seconds, and not the same for both. The clock that
// they put in the stream (PCR) tells when a piece is due at the latest. Playing
// at a constant distance behind it leaves nothing to chance.
void TsPlayer::programClock(double pcr)
{
    Clock& c = m_clock;
    if (c.unusable)
        return;
    const double now = steadyNow(), advance = pcr - now;
    if (!c.known || std::fabs(advance - c.high[0]) > 2.0) { // first one, or another programme
        c.known = true;
        c.high[0] = c.high[1] = c.low[0] = c.low[1] = advance;
        c.since = now;
    } else if (now - c.since > 5.0) {
        c.high[1] = c.high[0];
        c.low[1] = c.low[0];
        c.high[0] = c.low[0] = advance;
        c.since = now;
    } else {
        c.high[0] = std::max(c.high[0], advance);
        c.low[0] = std::min(c.low[0], advance);
    }
    c.now = pcr;
    const double delay = wantedDelay();
    m_audio.arrival(pcr, delay);
    std::lock_guard<std::mutex> lk(m_pictureMutex);
    m_timed = true;
    m_due = c.highest() - delay;
}

double TsPlayer::wantedDelay() const
{
    const double burst = m_clock.highest() - m_clock.lowest();
    return std::clamp(burst + std::max(0.25, m_clock.late + 0.15), 0.3, 1.6);
}

// time: of a picture or a sound that has just been decoded
void TsPlayer::checkClock(double time)
{
    if (!m_clock.known)
        return;
    const double late = timeBetween(time, m_clock.now);
    if (late > -6.0 && late < 1.0) {
        m_clock.late = std::max(m_clock.late, late);
        m_clock.strange = 0;
        return;
    }
    if (++m_clock.strange < 50) // what was before a cut is still coming
        return;
    // This clock has nothing to do with the time stamps: do without
    m_clock = {};
    m_clock.unusable = true;
    m_audio.forgetArrival();
    std::lock_guard<std::mutex> lk(m_pictureMutex);
    m_timed = false;
}

void TsPlayer::packet(const uint8_t* p)
{
    if (p[0] != 0x47 || (p[1] & 0x80))
        return;
    const int pid = (p[1] & 0x1F) << 8 | p[2];
    int64_t pcr = 0;
    if (pid == m_pcrPid && readPcr(p, pcr))
        programClock(double(pcr) / 27e6);
    if (!(p[3] & 0x10))
        return;
    if (pid == m_textPid) {
        teletextPacket(p);
        return;
    }
    Decoder* d = m_video && m_video->pid == pid ? m_video.get() : m_sound && m_sound->pid == pid ? m_sound.get() : nullptr;
    if (!d || (p[3] & 0xC0)) // not wanted, or scrambled
        return;
    size_t at = 4;
    if (p[3] & 0x20)
        at += size_t(p[4]) + 1;
    if (at >= 188)
        return;
    const int cc = p[3] & 15;
    if (d->counter >= 0 && cc == d->counter)
        return; // repeated packet
    const bool lost = d->counter >= 0 && cc != ((d->counter + 1) & 15);
    d->counter = cc;
    if (p[1] & 0x40) {
        flushPes(*d);
        d->started = true;
    } else if (lost && !d->video) {
        // sound: what follows the loss crackles, skip it; play what came before
        flushPes(*d);
        d->restart();
    }
    if (lost && !d->video)
        d->lost = true;
    if (d->started && d->pes.size() < 4u << 20)
        d->pes.insert(d->pes.end(), p + at, p + 188);
    // the length is known for the sound: no need to wait for the next block
    if (d->pes.size() >= 6) {
        const size_t length = size_t(d->pes[4]) << 8 | d->pes[5];
        if (length > 0 && d->pes.size() >= length + 6) {
            d->pes.resize(length + 6);
            flushPes(*d);
        }
    }
}

void TsPlayer::flushPes(Decoder& d)
{
    std::vector<uint8_t> pes;
    pes.swap(d.pes);
    d.pes.reserve(pes.capacity());
    d.started = false;
    if (pes.size() < 9 || pes[0] != 0 || pes[1] != 0 || pes[2] != 1)
        return;
    const size_t head = 9 + size_t(pes[8]);
    if (head >= pes.size())
        return;
    int64_t pts = AV_NOPTS_VALUE, dts = AV_NOPTS_VALUE;
    if ((pes[7] & 0x80) && pes[8] >= 5)
        pts = dts = timeStamp(&pes[9]);
    if ((pes[7] & 0xC0) == 0xC0 && pes[8] >= 10)
        dts = timeStamp(&pes[14]);
    const size_t n = pes.size() - head;
    pes.resize(pes.size() + AV_INPUT_BUFFER_PADDING_SIZE, 0);
    if (d.video || pts == AV_NOPTS_VALUE || d.measured || m_clock.known) {
        decode(d, &pes[head], n, pts, dts);
        return;
    }
    // The first block of sound. Transmitters put up to half a second in one
    // block: the reserve has to last until the next one.
    m_audio.hold();
    decode(d, &pes[head], n, pts, dts);
    const double length = d.nextPts - double(pts) / 90000.0;
    d.measured = length > 0.0 && length < 1.5;
    m_audio.wantReserve(d.measured ? length + 0.25 : 0.0);
}

void TsPlayer::decode(Decoder& d, const uint8_t* data, size_t n, int64_t pts, int64_t dts)
{
    const auto send = [&] {
        const int r = avcodec_send_packet(d.ctx, d.pkt);
        if (r < 0 && r != AVERROR(EAGAIN) && d.video) {
            std::lock_guard<std::mutex> lk(m_pictureMutex);
            m_stats.videoErrors += m_cleanPicture;
        }
        while (avcodec_receive_frame(d.ctx, d.frame) >= 0) {
            if (d.video)
                videoFrame(d);
            else
                audioFrame(d);
            av_frame_unref(d.frame);
        }
    };
    while (n > 0) {
        uint8_t* out = nullptr;
        int size = 0;
        const int used = av_parser_parse2(d.parser, d.ctx, &out, &size, data, int(n), pts, dts, 0);
        if (used < 0)
            return;
        data += used;
        n -= size_t(used);
        pts = dts = AV_NOPTS_VALUE;
        if (size > 0) {
            d.pkt->data = out;
            d.pkt->size = size;
            d.pkt->pts = d.parser->pts;
            d.pkt->dts = d.parser->dts;
            send();
        } else if (used == 0) {
            return;
        }
    }
    d.pkt->data = nullptr;
    d.pkt->size = 0;
}

void TsPlayer::videoFrame(Decoder& d)
{
    AVFrame* f = d.frame;
    const int64_t raw = f->best_effort_timestamp;
    double t = 0.0;
    if (raw == AV_NOPTS_VALUE) {
        t = d.previousPts + (d.framePeriod > 0.0 ? d.framePeriod : 0.04);
    } else {
        t = double(raw) / 90000.0;
        if (d.previousPts >= 0.0 && t > d.previousPts && t - d.previousPts < 0.3)
            d.framePeriod = d.framePeriod > 0.0 ? 0.9 * d.framePeriod + 0.1 * (t - d.previousPts) : t - d.previousPts;
    }
    d.previousPts = t;
    if (f->width < 8 || f->height < 8)
        return;
    checkClock(t);
    // Square pixels for the display, no larger than the picture itself
    double sar = f->sample_aspect_ratio.num > 0 ? av_q2d(f->sample_aspect_ratio) : 1.0;
    if (sar < 0.2 || sar > 5.0)
        sar = 1.0;
    int w = std::min(1920, int(std::lround(f->width * sar)) & ~1);
    int h = int(std::lround(double(w) / (f->width * sar) * f->height)) & ~1;
    w = std::max(16, w);
    h = std::max(16, h);
    d.sws = sws_getCachedContext(d.sws, f->width, f->height, AVPixelFormat(f->format), w, h, AV_PIX_FMT_BGRA,
                                 SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!d.sws)
        return;
    const bool hd = f->colorspace == AVCOL_SPC_BT709 || (f->colorspace == AVCOL_SPC_UNSPECIFIED && f->height > 576);
    sws_setColorspaceDetails(d.sws, sws_getCoefficients(hd ? SWS_CS_ITU709 : SWS_CS_ITU601),
                             f->color_range == AVCOL_RANGE_JPEG, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16,
                             1 << 16);
    PreviewPicture p;
    p.image = QImage(w, h, QImage::Format_RGB32);
    uint8_t* dst[4] = { p.image.bits(), nullptr, nullptr, nullptr };
    int stride[4] = { int(p.image.bytesPerLine()), 0, 0, 0 };
    sws_scale(d.sws, f->data, f->linesize, 0, f->height, dst, stride);
    p.time = t;

    const bool damaged = (f->flags & AV_FRAME_FLAG_CORRUPT) || f->decode_error_flags;
    std::lock_guard<std::mutex> lk(m_pictureMutex);
    if (m_pictures.size() >= 100) // nobody takes them
        m_pictures.erase(m_pictures.begin(), m_pictures.begin() + 50);
    m_pictures.push_back(std::move(p));
    m_stats.pictures++;
    // Until the first complete picture, damage is only the late start
    m_cleanPicture = m_cleanPicture || !damaged;
    m_stats.videoErrors += damaged && m_cleanPicture;
    m_stats.width = f->width;
    m_stats.height = f->height;
    m_stats.fps = d.framePeriod > 0.0 ? 1.0 / d.framePeriod : 0.0;
    char text[96];
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(58, 7, 100)
    const bool interlaced = f->flags & AV_FRAME_FLAG_INTERLACED;
#else
    const bool interlaced = f->interlaced_frame;
#endif
    std::snprintf(text, sizeof(text), "%s %dx%d%s%.3g", d.name.c_str(), f->width, f->height, interlaced ? "i" : "p",
                  std::round(m_stats.fps * 10.0) / 10.0);
    m_stats.video = text;
}

void TsPlayer::audioFrame(Decoder& d)
{
    AVFrame* f = d.frame;
    const int channels = f->ch_layout.nb_channels;
    if (f->sample_rate <= 0 || channels <= 0)
        return;
    if (!d.swr || d.swrRate != f->sample_rate || d.swrChannels != channels || d.swrFormat != f->format) {
        swr_free(&d.swr);
        AVChannelLayout stereo;
        av_channel_layout_default(&stereo, 2);
        if (swr_alloc_set_opts2(&d.swr, &stereo, AV_SAMPLE_FMT_FLT, AudioOutput::kRate, &f->ch_layout,
                                AVSampleFormat(f->format), f->sample_rate, 0, nullptr) < 0 ||
            swr_init(d.swr) < 0) {
            swr_free(&d.swr);
            return;
        }
        d.swrRate = f->sample_rate;
        d.swrChannels = channels;
        d.swrFormat = f->format;
        char text[96];
        const char* heard = channels == 1 ? "mono" : channels == 2 ? "stereo" : "multichannel";
        if (d.ctx)
            std::snprintf(text, sizeof(text), "%s %g kHz %s", d.name.c_str(), f->sample_rate / 1000.0, heard);
        else // analogue
            std::snprintf(text, sizeof(text), "%s %s", d.name.c_str(), heard);
        std::lock_guard<std::mutex> lk(m_pictureMutex);
        m_stats.audio = text;
    }
    double t = f->best_effort_timestamp != AV_NOPTS_VALUE ? double(f->best_effort_timestamp) / 90000.0 : d.nextPts;
    if (d.nextPts >= 0.0 && std::fabs(t - d.nextPts) < 0.05)
        t = d.nextPts + std::clamp(t - d.nextPts, -0.002, 0.002); // rounding, or a small jump: without a jerk
    if (t < 0.0)
        return;
    checkClock(t);
    // The clock of the transmitter and the one of the sound card differ a
    // little: the delay behind the programme (or the reserve, if its clock is
    // not known) is kept level by playing up to 0.5 % faster or slower
    double played = 0.0;
    const bool playing = m_audio.clock(played), timed = m_clock.known;
    const double now = steadyNow(), reserve = !timed ? m_audio.buffered() : playing ? timeBetween(played, m_clock.now) : 0.0;
    d.level = d.level > 0.0 ? 0.98 * d.level + 0.02 * reserve : reserve;
    double speed = 0.0;
    if (playing) {
        if (d.levelSince == 0.0)
            d.levelSince = now;
        const double wanted = m_audio.target() + (timed ? 0.0 : 0.15);
        if (now - d.levelSince > 5.0)
            speed = std::clamp((d.level - wanted) * 0.01, -0.005, 0.005);
    } else {
        d.levelSince = 0.0;
    }
    const int out = int(av_rescale_rnd(f->nb_samples, AudioOutput::kRate, f->sample_rate, AV_ROUND_UP)) + 256;
    swr_set_compensation(d.swr, int(std::lround(-speed * AudioOutput::kRate)), AudioOutput::kRate);
    std::vector<float> pcm(size_t(out) * 2);
    uint8_t* planes[1] = { reinterpret_cast<uint8_t*>(pcm.data()) };
    const int got = swr_convert(d.swr, planes, out, const_cast<const uint8_t**>(f->extended_data), f->nb_samples);
    if (got <= 0)
        return;
    m_audio.write(pcm.data(), size_t(got), t, d.lost);
    d.lost = false;
    d.nextPts = t + double(f->nb_samples) / f->sample_rate;
}

void TsPlayer::teletextPacket(const uint8_t* p)
{
    const size_t at = 4 + (p[3] & 0x20 ? size_t(p[4]) + 1 : 0);
    const int cc = p[3] & 15;
    if (at >= 188 || (p[3] & 0xC0) || cc == m_textCounter)
        return;
    const bool lost = m_textCounter >= 0 && cc != ((m_textCounter + 1) & 15);
    m_textCounter = cc;
    if (p[1] & 0x40) {
        teletextBlock();
        m_textPes.assign(p + at, p + 188);
    } else if (lost) {
        m_textPes.clear(); // up to the next block
    } else if (!m_textPes.empty() && m_textPes.size() < 65536) {
        m_textPes.insert(m_textPes.end(), p + at, p + 188);
    }
    if (m_textPes.size() >= 6 && m_textPes.size() >= size_t(m_textPes[4] << 8 | m_textPes[5]) + 6)
        teletextBlock();
}

void TsPlayer::teletextBlock()
{
    std::vector<uint8_t> pes;
    pes.swap(m_textPes);
    if (pes.size() < 9 || pes[0] != 0 || pes[1] != 0 || pes[2] != 1 || pes[3] != 0xBD)
        return;
    const size_t length = std::min(pes.size(), size_t(pes[4] << 8 | pes[5]) + 6), head = 9 + size_t(pes[8]);
    if (head >= length)
        return;
    TextBlock b;
    b.time = (pes[7] & 0x80) && pes[8] >= 5 ? double(timeStamp(&pes[9])) / 90000.0 : -1.0;
    dvbTeletextPackets(&pes[head], length - head, b.packets);
    if (b.packets.empty())
        return;
    std::lock_guard<std::mutex> lk(m_pictureMutex);
    m_textBlocks.push_back(std::move(b));
}

// Subtitles have to come with their picture. m_pictureMutex is held.
void TsPlayer::showTeletext(double clock, bool known)
{
    while (!m_textBlocks.empty()) {
        const TextBlock& b = m_textBlocks.front();
        if (known && b.time > clock && b.time < clock + 8.0 && m_textBlocks.size() < 1000)
            break;
        for (const auto& p : b.packets)
            m_teletext.packet(p);
        m_textBlocks.pop_front();
    }
}

bool TsPlayer::takePicture(PreviewPicture& out)
{
    double clock = 0.0;
    const bool sound = m_audio.clock(clock);
    std::lock_guard<std::mutex> lk(m_pictureMutex);
    showTeletext(sound ? clock : steadyNow() + m_anchor, sound || m_anchored);
    if (m_pictures.empty())
        return false;
    if (!m_firstShown) { // at once, even if the sound is not ready yet
        m_firstShown = true;
        out = m_pictures.front();
        return true;
    }
    const double newest = m_pictures.back().time;
    if (sound && std::fabs(newest - clock) < 8.0) {
        m_anchored = false;
    } else if (!m_stats.audio.empty() && m_stats.audio.find("Hz") != std::string::npos && !sound &&
               (m_timed ? steadyNow() + m_due < m_pictures.front().time + 0.6 : m_pictures.size() < 60)) {
        return false; // the sound is about to start
    } else if (m_timed) {
        // no sound: as far behind the programme as the sound would be
        if (!m_anchored || std::fabs(m_due - m_anchor) > 0.5) {
            m_anchored = true;
            m_anchor = m_due;
        }
        m_anchor += std::clamp(m_due - m_anchor, -1e-4, 1e-4);
        clock = steadyNow() + m_anchor;
    } else {
        // no sound: steady clock, 0.4 s behind the newest picture
        const double now = steadyNow();
        if (!m_anchored || std::fabs(newest - (now + m_anchor)) > 1.5) {
            m_anchored = true;
            m_anchor = newest - now - 0.4;
        }
        clock = now + m_anchor;
    }
    bool any = false;
    while (!m_pictures.empty() && (m_pictures.front().time <= clock || m_pictures.front().time > clock + 8.0)) {
        out = std::move(m_pictures.front());
        m_pictures.pop_front();
        any = true;
    }
    return any;
}

PlayerStats TsPlayer::stats() const
{
    PlayerStats s;
    {
        std::lock_guard<std::mutex> lk(m_pictureMutex);
        s = m_stats;
    }
    s.soundGaps = m_audio.gaps();
    s.delay = m_audio.buffered();
    s.level = m_audio.level();
    return s;
}

} // namespace sdr4atv
