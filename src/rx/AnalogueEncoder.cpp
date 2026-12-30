// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnalogueEncoder.h"
#include "../core/ThreadUtil.h"
#include "../media/FfmpegUtil.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sdr4atv {

namespace {

constexpr int kSoundRate = AnalogueOutput::kSoundRate;
constexpr int64_t kClock = 90000;
constexpr double kStart = 1.0; // time stamp of the first picture, s
constexpr size_t kMostPictures = 12, kMostItems = 1000;

} // namespace

struct AnalogueEncoder::Stream {
    Packets out;
    AVFormatContext* mux = nullptr;
    AVIOContext* io = nullptr;
    AVCodecContext *video = nullptr, *audio = nullptr;
    AVFrame *image = nullptr, *samples = nullptr;
    AVPacket* packet = nullptr;
    SwsContext* sws = nullptr;
    AVStream *vs = nullptr, *as = nullptr;
    std::vector<uint8_t> rest; // less than one packet
    bool ready = false;
    double origin = 0.0; // time of the reception at kStart
    int64_t lastPicture = -1;
    std::vector<int16_t> waiting; // sound
    int64_t soundAt = 0;          // samples, of the first one waiting
    bool soundKnown = false;

    explicit Stream(Packets o) : out(std::move(o)) {}

    ~Stream()
    {
        if (ready) {
            encode(video, nullptr, vs);
            encode(audio, nullptr, as);
            av_write_trailer(mux);
            avio_flush(io);
        }
        avcodec_free_context(&video);
        avcodec_free_context(&audio);
        av_frame_free(&image);
        av_frame_free(&samples);
        av_packet_free(&packet);
        sws_freeContext(sws);
        if (io) {
            av_freep(&io->buffer);
            avio_context_free(&io);
        }
        avformat_free_context(mux);
    }

#if LIBAVFORMAT_VERSION_MAJOR >= 61
    static int write(void* self, const uint8_t* data, int n)
#else
    static int write(void* self, uint8_t* data, int n)
#endif
    {
        auto& s = *static_cast<Stream*>(self);
        s.rest.insert(s.rest.end(), data, data + n);
        const size_t whole = s.rest.size() / 188;
        if (whole > 0) {
            s.out(s.rest.data(), whole);
            s.rest.erase(s.rest.begin(), s.rest.begin() + std::ptrdiff_t(whole * 188));
        }
        return n;
    }

    // The size of the first picture stays for the whole stream
    bool open(int width, int height)
    {
        const AVCodec* vc = avcodec_find_encoder_by_name("libx264");
        const bool h264 = vc != nullptr;
        if (!vc)
            vc = avcodec_find_encoder(AV_CODEC_ID_MPEG2VIDEO);
        const AVCodec* ac = avcodec_find_encoder_by_name("mp2");
        if (!vc || !ac)
            return false;
        video = avcodec_alloc_context3(vc);
        audio = avcodec_alloc_context3(ac);
        image = av_frame_alloc();
        samples = av_frame_alloc();
        packet = av_packet_alloc();
        if (!video || !audio || !image || !samples || !packet)
            return false;

        video->width = width & ~1;
        video->height = height & ~1;
        video->pix_fmt = AV_PIX_FMT_YUV420P;
        video->framerate = AVRational{ 25, 1 };
        // MPEG-2 takes no other time base; H.264 the exact time of each picture
        video->time_base = h264 ? AVRational{ 1, int(kClock) } : AVRational{ 1, 25 };
        video->sample_aspect_ratio = AVRational{ 1, 1 };
        video->color_range = AVCOL_RANGE_MPEG;
        video->colorspace = AVCOL_SPC_BT470BG;
        video->gop_size = h264 ? 25 : 12;
        video->max_b_frames = 0;
        video->thread_count = 0;
        AVDictionary* options = nullptr;
        if (h264) {
#if defined(__ANDROID__)
            av_dict_set(&options, "preset", "ultrafast", 0);
#else
            av_dict_set(&options, "preset", "veryfast", 0);
#endif
            av_dict_set(&options, "tune", "zerolatency", 0);
            av_dict_set(&options, "crf", "21", 0);
            av_dict_set(&options, "forced-idr", "1", 0);
            video->rc_max_rate = 8000000; // noise in the picture costs a lot
            video->rc_buffer_size = 8000000;
        } else {
            video->bit_rate = video->rc_max_rate = 6000000;
            video->rc_buffer_size = 1835008;
        }
        const int v = avcodec_open2(video, vc, &options);
        av_dict_free(&options);
        if (v < 0)
            return false;

        audio->sample_rate = kSoundRate;
        audio->sample_fmt = AV_SAMPLE_FMT_S16;
        av_channel_layout_default(&audio->ch_layout, 1);
        audio->bit_rate = 128000;
        audio->time_base = AVRational{ 1, kSoundRate };
        if (avcodec_open2(audio, ac, nullptr) < 0)
            return false;

        image->format = video->pix_fmt;
        image->width = video->width;
        image->height = video->height;
        samples->format = audio->sample_fmt;
        samples->sample_rate = kSoundRate;
        samples->nb_samples = audio->frame_size;
        av_channel_layout_copy(&samples->ch_layout, &audio->ch_layout);
        if (av_frame_get_buffer(image, 0) < 0 || av_frame_get_buffer(samples, 0) < 0)
            return false;

        avformat_alloc_output_context2(&mux, nullptr, "mpegts", nullptr);
        constexpr int size = 188 * 32;
        auto* buffer = static_cast<uint8_t*>(av_malloc(size));
        io = buffer ? avio_alloc_context(buffer, size, 1, this, nullptr, &Stream::write, nullptr) : nullptr;
        if (!mux || !io)
            return false;
        mux->pb = io;
        mux->flags |= AVFMT_FLAG_CUSTOM_IO;
        vs = avformat_new_stream(mux, nullptr);
        as = avformat_new_stream(mux, nullptr);
        if (!vs || !as)
            return false;
        avcodec_parameters_from_context(vs->codecpar, video);
        avcodec_parameters_from_context(as->codecpar, audio);
        vs->time_base = video->time_base;
        as->time_base = audio->time_base;
        av_dict_set(&mux->metadata, "service_name", "ATV", 0);
        av_dict_set(&mux->metadata, "service_provider", "SDR4ATV", 0);
        AVDictionary* flags = nullptr;
        av_dict_set(&flags, "mpegts_flags", "+pat_pmt_at_frames", 0);
        ready = avformat_write_header(mux, &flags) >= 0;
        av_dict_free(&flags);
        return ready;
    }

    void encode(AVCodecContext* c, const AVFrame* f, AVStream* to)
    {
        if (avcodec_send_frame(c, f) < 0)
            return;
        while (avcodec_receive_packet(c, packet) >= 0) {
            packet->stream_index = to->index;
            av_packet_rescale_ts(packet, c->time_base, to->time_base);
            av_interleaved_write_frame(mux, packet);
        }
    }

    void addPicture(const AnaloguePicture& p, bool key)
    {
        sws = sws_getCachedContext(sws, p.width, p.height, AV_PIX_FMT_BGRA, image->width, image->height,
                                   AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr, nullptr);
        const int64_t at = std::llround((p.time - origin + kStart) / av_q2d(video->time_base));
        if (!sws || at <= lastPicture || av_frame_make_writable(image) < 0)
            return;
        const uint8_t* from[4] = { reinterpret_cast<const uint8_t*>(p.pixels.data()), nullptr, nullptr, nullptr };
        const int stride[4] = { p.width * 4, 0, 0, 0 };
        sws_scale(sws, from, stride, 0, p.height, image->data, image->linesize);
        image->pts = lastPicture = at;
        image->pict_type = key ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE;
        encode(video, image, vs);
    }

    void addSound(const std::vector<float>& x, double time)
    {
        const int64_t at = std::llround((time - origin + kStart) * kSoundRate);
        // Continues what came before, but for a gap in the reception
        if (!soundKnown || std::llabs(at - soundAt - int64_t(waiting.size())) > kSoundRate / 50) {
            if (at < soundAt)
                return;
            waiting.clear();
            soundAt = at;
            soundKnown = true;
        }
        for (float v : x)
            waiting.push_back(int16_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f)));
        const size_t frame = size_t(audio->frame_size);
        size_t done = 0;
        for (; done + frame <= waiting.size(); done += frame) {
            if (av_frame_make_writable(samples) < 0)
                break;
            std::memcpy(samples->data[0], &waiting[done], frame * sizeof(int16_t));
            samples->pts = soundAt;
            soundAt += int64_t(frame);
            encode(audio, samples, as);
        }
        waiting.erase(waiting.begin(), waiting.begin() + std::ptrdiff_t(done));
    }
};

AnalogueEncoder::AnalogueEncoder(Packets out) : m_out(std::move(out)), m_thread(&AnalogueEncoder::run, this) {}

AnalogueEncoder::~AnalogueEncoder()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_stop = true;
    }
    m_wake.notify_one();
    m_thread.join();
}

void AnalogueEncoder::picture(const AnaloguePicture& p)
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_pictures >= kMostPictures)
            return;
        m_pictures++;
        m_items.push_back({ p, {}, p.time });
    }
    m_wake.notify_one();
}

void AnalogueEncoder::sound(const float* mono, size_t n, double time)
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_items.size() >= kMostItems)
            return;
        m_items.push_back({ {}, std::vector<float>(mono, mono + n), time });
    }
    m_wake.notify_one();
}

void AnalogueEncoder::run()
{
    setThreadName("rx-encoder");
    lowerThreadPriority(8); // the reception comes first
    std::unique_ptr<Stream> stream;
    double last = 0.0;
    while (true) {
        Item item;
        {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_wake.wait(lk, [this] { return m_stop || !m_items.empty(); });
            if (m_items.empty())
                break;
            item = std::move(m_items.front());
            m_items.pop_front();
            m_pictures -= !item.picture.pixels.empty();
        }
        const bool picture = !item.picture.pixels.empty();
        // Another transmission, whose time starts again: another stream
        if (stream && (item.time < last - 1.0 || item.time > last + 30.0))
            stream.reset();
        if (!stream) {
            if (!picture)
                continue; // starts with a picture
            stream = std::make_unique<Stream>(m_out);
            stream->origin = item.time;
            if (!stream->open(item.picture.width, item.picture.height))
                stream->ready = false;
        }
        last = item.time;
        if (!stream->ready)
            continue;
        if (picture)
            stream->addPicture(item.picture, m_key.exchange(false));
        else
            stream->addSound(item.sound, item.time);
    }
}

} // namespace sdr4atv
