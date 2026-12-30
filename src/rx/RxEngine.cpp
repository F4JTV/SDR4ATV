// SPDX-License-Identifier: GPL-3.0-or-later
#include "RxEngine.h"
#include "../core/ThreadUtil.h"
#include "../hackrf/HackRfSource.h"
#include "../lime/LimeSource.h"
#include "../pluto/PlutoSource.h"
#include "../airspy/HydraSource.h"
#include "../bladerf/BladeRfSource.h"
#include "../fobos/FobosSource.h"
#include "../rtlsdr/RtlSdrSource.h"
#include "../sdrplay/SdrplaySource.h"


#include <gnuradio/fft/fft.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace sdr4atv {

namespace {

constexpr int kFft = 4096;
constexpr int kBins = 1024;
constexpr double kSpectrumPeriod = 0.08; // s

double steadyNow()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

RxEngine::RxEngine() = default;

RxEngine::~RxEngine() { stop(); }

// -------------------------------------------------------------------- tuning

const RxRadioCaps& RxEngine::caps(RxRadio radio, bool network)
{
    static const RxRadioCaps file{ {}, 0.0, 1e12, 1.0, false };
    switch (radio) {
    case RxRadio::HackRf:
        return HackRfSource::caps();
    case RxRadio::Pluto:
        return PlutoSource::caps(network);
    case RxRadio::Lime:
        return LimeSource::caps();
    case RxRadio::RtlSdr:
        return RtlSdrSource::caps();
    case RxRadio::Airspy:
        return AirspySource::caps();
    case RxRadio::HydraSdr:
        return HydraSource::caps();
    case RxRadio::Sdrplay:
        return SdrplaySource::caps();
    case RxRadio::Fobos:
        return FobosSource::caps();
    case RxRadio::BladeRf:
        return BladeRfSource::caps();
    case RxRadio::IqFile:
        break;
    }
    return file;
}

namespace {

// AM-ATV: how far above the middle of the samples the vision carrier is, Hz.
// Everything from the lower sideband to the sound, or else as much of the
// picture as there is room for, with some of the lower sideband.
double visionOffset(double rate, double usable)
{
    const double half = std::min(0.46, usable / 2.0 + 0.03) * rate, middle = (kAmAtvLow + kAmAtvHigh) / 2.0;
    if (half >= middle - kAmAtvLow - 0.05e6)
        return -middle;
    return -(0.46 * rate - std::clamp(0.92 * rate - 5.2e6, 0.4e6, 0.75e6));
}

} // namespace

RxEngine::AnalogueReach RxEngine::analogueReach(const RxRadioCaps& caps, const DemodConfig& demod, double rate)
{
    if (!demod.am)
        return { rate > 13.8e6, rate > 9.9e6 };
    const double top = 0.46 * rate - visionOffset(rate, caps.usable);
    return { top >= 5.6e6, top >= 4.9e6 };
}

RxEngine::Plan RxEngine::plan(const RxRadioCaps& caps, double signalHz, const DemodConfig& demod, double spanHz)
{
    const double occupiedHz = demod.occupiedHz();
    const bool analogue = demod.mode == RxMode::Analogue;
    Plan p{ spanHz, signalHz };
    if (caps.rates.empty())
        return p;
    if (spanHz <= 0.0 && analogue) {
        // the smallest one with everything in it, else as much as there is
        const double wanted = demod.am ? 7e6 : kFmAtvWidth;
        p.rate = caps.rates.back();
        for (double r : caps.rates)
            if (r >= wanted * 0.999) {
                p.rate = r;
                break;
            }
    } else if (spanHz > 0.0) {
        p.rate = *std::min_element(caps.rates.begin(), caps.rates.end(), [&](double a, double b) {
            return std::fabs(a - spanHz) < std::fabs(b - spanHz);
        });
    } else {
        // room for the signal, for its offset from the centre and for looking
        // around; without a symbol rate, for the usual amateur signals
        const double wanted = occupiedHz > 0.0 ? std::max(2e6, occupiedHz * 2.6) : 4e6;
        p.rate = caps.rates.back();
        for (double r : caps.rates)
            if (r >= wanted * 0.999) {
                p.rate = r;
                break;
            }
    }
    if (analogue) {
        if (demod.am)
            p.centreHz = signalHz - visionOffset(p.rate, caps.usable) * (demod.mirrored ? -1.0 : 1.0);
        return p;
    }
    if (caps.dcSpike) {
        // beside the centre, where these radios have a peak of their own
        const double half = (occupiedHz > 0.0 ? occupiedHz : p.rate * 0.3) / 2.0;
        const double most = p.rate * caps.usable / 2.0 - half, least = half + p.rate * 0.01;
        if (most >= least)
            p.centreHz = signalHz - std::min(most, std::max(least, p.rate * 0.12));
    }
    return p;
}

double RxEngine::frequencyInName(const std::string& path)
{
    for (size_t at = path.rfind("Hz"); at != std::string::npos && at > 0; at = path.rfind("Hz", at - 1)) {
        size_t from = at;
        while (from > 0 && std::isdigit(static_cast<unsigned char>(path[from - 1])))
            from--;
        if (at - from >= 7)
            return std::strtod(path.substr(from, at - from).c_str(), nullptr);
        if (at == 1)
            break;
    }
    return 0.0;
}

double RxEngine::tuned(double hz) const
{
    return hz / (1.0 + m_config.ppm * 1e-6);
}

// ------------------------------------------------------------------- control

bool RxEngine::start(const RxConfig& config, std::string& error)
{
    stop();
    m_config = config;
    switch (config.radio) {
    case RxRadio::HackRf:
        m_source = std::make_unique<HackRfSource>(config.serial);
        break;
    case RxRadio::Pluto:
        m_source = std::make_unique<PlutoSource>(config.pluto);
        break;
    case RxRadio::Lime:
        m_source = std::make_unique<LimeSource>(config.serial, config.limeAntenna);
        break;
    case RxRadio::RtlSdr:
        m_source = std::make_unique<RtlSdrSource>(config.serial);
        break;
    case RxRadio::Airspy:
        m_source = std::make_unique<AirspySource>(config.serial);
        break;
    case RxRadio::HydraSdr:
        m_source = std::make_unique<HydraSource>(config.serial, config.input);
        break;
    case RxRadio::Sdrplay:
        m_source = std::make_unique<SdrplaySource>(config.serial, config.input, config.notches);
        break;
    case RxRadio::Fobos:
        m_source = std::make_unique<FobosSource>(config.serial);
        break;
    case RxRadio::BladeRf:
        m_source = std::make_unique<BladeRfSource>(config.serial);
        break;
    case RxRadio::IqFile:
        m_source = std::make_unique<IqFileSource>(config.filePath, config.fileLoop);
        break;
    }
    if (config.frequencyHz <= 0.0) {
        error = "The receive frequency is not valid";
        return false;
    }
    makeDemod(config.demod.mode);
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_signalHz = config.frequencyHz;
        m_retune = m_newDemod = m_newGain = false;
        m_error.clear();
        m_state = "Opening the radio";
        m_demodStats = {};
        m_spectrum.clear();
        m_newSpectrum = false;
    }
    m_level = -120.0;
    m_clip = 0.0;
    m_acc.assign(kFft, 0.0f);
    m_accCount = 0;
    m_player.start(config.audioDevice);
    forgetSignal();
    m_stop = false;
    m_running = true;
    m_thread = std::thread(&RxEngine::run, this);
    return true;
}

void RxEngine::makeDemod(RxMode mode)
{
    m_demod.reset(); // the threads of the previous one first
    m_demod = Demodulator::create(mode);
    m_demod->setPackets([this](const uint8_t* p, size_t n) { packets(p, n); });
    if (mode == RxMode::Analogue) {
        AnalogueOutput o;
        o.clock = [this](double time) { m_player.clock(time); };
        o.picture = [this](AnaloguePicture&& p) {
            {
                std::lock_guard<std::mutex> lk(m_encoderMutex);
                if (m_encoder)
                    m_encoder->picture(p);
            }
            m_player.picture(std::move(p));
        };
        o.sound = [this](const float* mono, size_t n, double time, double carrierHz) {
            {
                std::lock_guard<std::mutex> lk(m_encoderMutex);
                if (m_encoder)
                    m_encoder->sound(mono, n, time);
            }
            m_player.sound(mono, n, time, carrierHz);
        };
        o.teletext = [this](const std::array<uint8_t, 42>& p, double time) { m_player.teletextLine(p, time); };
        m_demod->setAnalogueOutput(std::move(o));
    }
    m_demod->setBlocking(m_source->isFile());
    {
        std::lock_guard<std::mutex> lk(m_tsMutex);
        m_analogue = mode == RxMode::Analogue;
    }
    forgetSignal();
    updateEncoder();
}

// Only while there is something to do with its transport stream
void RxEngine::updateEncoder()
{
    std::unique_ptr<AnalogueEncoder> old; // ends without the mutexes: it still delivers
    std::lock_guard<std::mutex> ts(m_tsMutex);
    std::lock_guard<std::mutex> lk(m_encoderMutex);
    const bool wanted = m_analogue && (m_ts.isOpen() || m_udp.isOpen());
    if (wanted && !m_encoder)
        m_encoder = std::make_unique<AnalogueEncoder>([this](const uint8_t* p, size_t n) {
            std::lock_guard<std::mutex> lk(m_tsMutex);
            output(p, n);
        });
    else if (!wanted)
        old = std::move(m_encoder);
}

void RxEngine::stop()
{
    m_stop = true;
    if (m_thread.joinable())
        m_thread.join();
    m_running = false;
    m_demod.reset(); // its threads deliver packets: before the player
    m_source.reset();
    m_ring.reset();
    m_player.stop();
    stopRecording();
    stopIqRecording();
    stopUdp();
    {
        std::lock_guard<std::mutex> lk(m_tsMutex);
        m_analogue = false;
    }
    forgetSignal();
}

void RxEngine::setSignal(double hz)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    if (hz == m_signalHz)
        return;
    m_signalHz = hz;
    m_retune = true;
}

void RxEngine::setGain(double db, double db2)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_config.gainDb = db;
    m_config.gain2Db = db2;
    m_newGain = true;
}

void RxEngine::setAmp(bool on)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_config.amp = on;
    m_newGain = true;
}

void RxEngine::setAgc(bool on)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_config.agc = on;
    m_newGain = true;
}

void RxEngine::setDemod(const DemodConfig& c)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_config.demod = c;
    m_newDemod = true;
}

void RxEngine::setState(const std::string& s)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_state = s;
}

// -------------------------------------------------------------- receive thread

void RxEngine::run()
{
    setThreadName("rx-engine");
    raiseThreadPriority();
    const auto fail = [&](const std::string& text) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_error = text;
        m_state = "Stopped";
    };
    const bool file = m_config.radio == RxRadio::IqFile;
    const RxRadioCaps& radio = caps(m_config.radio, m_config.pluto.network);
    RxRadioConfig rc;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        const Plan p = plan(radio, m_signalHz, m_config.demod, m_config.spanHz);
        const double named = file ? frequencyInName(nameOfFile(m_config.filePath)) : 0.0;
        m_centreHz = file ? (named > 0.0 ? named : m_signalHz) : p.centreHz;
        rc.frequencyHz = tuned(m_centreHz);
        rc.sampleRate = file ? m_config.fileRate : p.rate;
        rc.gainDb = m_config.gainDb;
        rc.gain2Db = m_config.gain2Db;
        rc.amp = m_config.amp;
        rc.agc = m_config.agc;
        rc.biasTee = m_config.biasTee;
    }
    std::string error;
    if (!m_source->open(rc, m_stop, error)) {
        if (!m_stop)
            fail(error.empty() ? "The radio cannot be opened" : error);
        m_running = false;
        return;
    }
    double rate = m_source->sampleRate();
    m_ring = std::make_unique<SampleRing>(std::max(rate, 4e6), rate > 12e6 ? 0.8 : 1.5);
    DemodConfig demod;
    double offset = 0.0;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        demod = m_config.demod;
        offset = m_signalHz - m_centreHz;
    }
    m_demod->configure(rate, demod);
    m_demod->select(offset);
    SampleRing* ring = m_ring.get();
    const bool started = m_source->startRx(
        [this, ring, file](const std::complex<float>* x, size_t n) {
            // a recording waits for the receiver
            while (file && !m_stop && ring->capacity() - ring->available() < n)
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            ring->write(x, n);
        },
        error);
    if (!started) {
        fail(error);
        m_source->close();
        m_running = false;
        return;
    }
    m_open = true;
    setState("Searching");

    // Left out while the automatic gain settles, at the start and after a jump in
    // frequency: a level that moves misleads the receiver, which then takes
    // seconds to lock instead of a fraction of one
    double settling = file ? 0.0 : 0.1;

    std::vector<std::complex<float>> buf(65536);
    while (!m_stop) {
        // ---- wishes of the user
        bool retune = false, newDemod = false, newGain = false;
        double signal = 0.0, centre = 0.0;
        RxConfig wish;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            std::swap(retune, m_retune);
            std::swap(newDemod, m_newDemod);
            std::swap(newGain, m_newGain);
            signal = m_signalHz;
            centre = m_centreHz;
            if (newDemod || newGain)
                wish = m_config;
        }
        if (newGain) {
            m_source->setAmp(wish.amp);
            m_source->setAgc(wish.agc);
            m_source->setGain(wish.gainDb, wish.gain2Db);
        }
        const double now = m_source->sampleRate();
        const bool newRate = now > 0.0 && std::fabs(now - rate) > 1.0; // this radio started to transmit
        if (newRate) {
            rate = now;
            ring->clear();
            m_acc.assign(kFft, 0.0f);
            m_accCount = 0;
        }
        if (newRate || newDemod) {
            if (newDemod) {
                const auto kind = [](RxMode m) { return m == RxMode::Terrestrial || m == RxMode::Analogue ? int(m) : 0; };
                if (kind(demod.mode) != kind(wish.demod.mode))
                    makeDemod(wish.demod.mode);
                demod = wish.demod;
            }
            m_demod->configure(rate, demod);
        }
        const bool analogue = demod.mode == RxMode::Analogue;
        if (retune || newRate || (newDemod && analogue)) {
            const double occupied = demod.occupiedHz(), planned = plan(radio, signal, demod, rate).centreHz;
            const double half = (occupied > 0.0 ? occupied : rate * 0.1) / 2.0, at = std::fabs(signal - centre);
            const bool inside = analogue ? std::fabs(planned - centre) < 1e3
                                         : at + half < rate * radio.usable / 2.0 && !(radio.dcSpike && at < half && retune);
            if (!inside && !file) {
                centre = planned;
                if (!m_source->setFrequency(tuned(centre))) {
                    fail("The radio cannot be tuned to this frequency");
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                ring->clear();
                settling = 0.1;
                std::lock_guard<std::mutex> lk(m_mutex);
                m_centreHz = centre;
            }
        }
        if (retune || newRate || newDemod) {
            m_demod->reset();
            m_demod->select(signal - centre);
            forgetSignal();
            std::lock_guard<std::mutex> lk(m_mutex);
            m_demodStats = {};
        }

        // ---- samples
        const size_t block = std::clamp<size_t>(size_t(rate * 0.01), 2048, buf.size());
        if (!ring->waitData(block, std::chrono::milliseconds(50))) {
            if (!m_source->streaming()) {
                const std::string why = m_source->notice();
                fail(!why.empty() ? why : "The radio stopped (disconnected or device error)");
                break;
            }
            continue;
        }
        if (!file)
            ring->dropBacklog();
        const size_t n = ring->read(buf.data(), block);
        if (n == 0)
            continue;
        if (settling > 0.0) {
            settling -= double(n) / rate;
            continue;
        }
        m_demod->feed(buf.data(), n);
        analyse(buf.data(), n, rate);
        DemodStats s;
        const bool fresh = m_demod->stats(s);
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_iq.isOpen() && !m_iq.write(buf.data(), n))
            m_iq.close();
        if (fresh) {
            if (s.points.empty())
                s.points = std::move(m_demodStats.points);
            m_demodStats = std::move(s);
            m_state = m_demodStats.stream ? "Receiving" : m_demodStats.carrier ? "Signal found" : "Searching";
        }
    }
    m_open = false;
    m_source->stopRx();
    {
        std::lock_guard<std::mutex> lk(m_mutex); // stats() may be reading it
        m_source->close();
    }
    m_running = false;
}

void RxEngine::analyse(const std::complex<float>* x, size_t n, double)
{
    // level
    double power = 0.0;
    size_t full = 0;
    for (size_t i = 0; i < n; i++) {
        const float re = std::fabs(x[i].real()), im = std::fabs(x[i].imag());
        power += double(re) * re + double(im) * im;
        full += (re > 0.985f) | (im > 0.985f);
    }
    const double db = 10.0 * std::log10(power / double(n) + 1e-12);
    m_level = 0.9 * m_level + 0.1 * db;
    m_clip = 0.9 * m_clip + 0.1 * double(full) / double(n);

    // spectrum: a few transforms per picture are enough
    const double now = steadyNow();
    if (m_accCount < 12 && n >= 1) {
        static thread_local std::unique_ptr<FftPlan> fft;
        static thread_local std::vector<float> window;
        static thread_local std::vector<std::complex<float>> part;
        if (!fft) {
            fft = std::make_unique<FftPlan>(kFft, false);
            window.resize(kFft);
            for (int i = 0; i < kFft; i++)
                window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / (kFft - 1)));
        }
        size_t at = 0;
        while (at < n && m_accCount < 12) {
            const size_t take = std::min(n - at, size_t(kFft) - part.size());
            part.insert(part.end(), x + at, x + at + take);
            at += take;
            if (part.size() < size_t(kFft))
                break;
            auto* in = fft->inbuf();
            for (int i = 0; i < kFft; i++)
                in[i] = part[size_t(i)] * window[size_t(i)];
            fft->execute();
            const auto* out = fft->outbuf();
            for (int i = 0; i < kFft; i++)
                m_acc[size_t(i)] += std::norm(out[size_t((i + kFft / 2) % kFft)]);
            m_accCount++;
            part.clear();
        }
    }
    if (m_accCount > 0 && now - m_lastSpectrum >= kSpectrumPeriod) {
        m_lastSpectrum = now;
        constexpr int per = kFft / kBins;
        std::vector<float> bins(kBins);
        const float k = 1.0f / (float(m_accCount) * float(kFft) * float(kFft) * 0.25f);
        for (int b = 0; b < kBins; b++) {
            float a = 0.0f;
            for (int i = 0; i < per; i++)
                a += m_acc[size_t(b * per + i)];
            bins[size_t(b)] = 10.0f * std::log10(a * k / per + 1e-14f);
        }
        std::fill(m_acc.begin(), m_acc.end(), 0.0f);
        m_accCount = 0;
        std::lock_guard<std::mutex> lk(m_mutex);
        m_spectrum = std::move(bins);
        m_newSpectrum = true;
    }
}

// ------------------------------------------------------------ transport stream

void RxEngine::packets(const uint8_t* p, size_t n)
{
    std::lock_guard<std::mutex> lk(m_tsMutex);
    for (size_t i = 0; i < n; i++)
        m_inspector.packet(p + i * 188);
    if (m_inspector.changes() != m_seenChanges) {
        m_seenChanges = m_inspector.changes();
        chooseProgram();
    }
    output(p, n);
    m_player.push(p, n);
}

void RxEngine::output(const uint8_t* p, size_t n)
{
    if (m_ts.isOpen()) {
        if (m_ts.write(p, n * 188))
            m_tsBytes += n * 188;
        else
            m_ts.close(); // disk full
    }
    m_udp.send(p, n);
}

void RxEngine::chooseProgram()
{
    const TsProgram* best = nullptr;
    for (const auto& p : m_inspector.programs()) {
        if (!p.known)
            continue;
        if (p.id == m_wantedProgram) {
            best = &p;
            break;
        }
        if (!best || (!best->first(TsStreamInfo::Kind::Video) && p.first(TsStreamInfo::Kind::Video)))
            best = &p;
    }
    if (!best)
        return;
    const auto same = [](const TsProgram& a, const TsProgram& b) {
        return a.known && a.id == b.id && a.streams.size() == b.streams.size() &&
               std::equal(a.streams.begin(), a.streams.end(), b.streams.begin(),
                          [](const TsStreamInfo& x, const TsStreamInfo& y) { return x.pid == y.pid && x.type == y.type; });
    };
    const bool changed = !same(m_shown, *best);
    m_shown = *best;
    if (changed)
        m_player.select(m_shown);
}

void RxEngine::forgetSignal()
{
    std::lock_guard<std::mutex> lk(m_tsMutex);
    m_inspector.reset();
    m_seenChanges = m_inspector.changes();
    m_shown = {};
    m_player.clear();
    if (m_analogue) {
        m_shown.id = 1;
        m_shown.known = m_shown.analogue = true; // the player learns what to expect
        m_player.select(m_shown);
    }
}

void RxEngine::selectProgram(int id)
{
    std::lock_guard<std::mutex> lk(m_tsMutex);
    m_wantedProgram = id;
    if (!m_analogue)
        chooseProgram();
}

bool RxEngine::startRecording(const std::string& path, std::string& error)
{
    {
        std::lock_guard<std::mutex> lk(m_tsMutex);
        m_ts.close();
        m_tsBytes = 0;
        if (!m_ts.open(path, "wb")) {
            error = "Cannot write " + path;
            return false;
        }
        m_tsPath = path;
        std::lock_guard<std::mutex> encoder(m_encoderMutex);
        if (m_encoder)
            m_encoder->restart();
    }
    updateEncoder();
    return true;
}

void RxEngine::stopRecording()
{
    {
        std::unique_ptr<AnalogueEncoder> last; // what it still has goes to the file
        std::lock_guard<std::mutex> ts(m_tsMutex);
        std::lock_guard<std::mutex> lk(m_encoderMutex);
        if (!m_udp.isOpen())
            last = std::move(m_encoder);
    }
    {
        std::lock_guard<std::mutex> lk(m_tsMutex);
        m_ts.close();
    }
    updateEncoder();
}

bool RxEngine::startIqRecording(const std::string& path, std::string& error)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const double rate = m_open ? m_source->sampleRate() : 0.0;
    if (rate <= 0.0) {
        error = "Start the reception first";
        return false;
    }
    m_iqPath = path;
    return m_iq.open(path, rate, error);
}

void RxEngine::stopIqRecording()
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_iq.close();
}

bool RxEngine::startUdp(const std::string& hostPort, std::string& error)
{
    {
        std::lock_guard<std::mutex> lk(m_tsMutex);
        if (!m_udp.open(hostPort, error))
            return false;
    }
    updateEncoder();
    return true;
}

void RxEngine::stopUdp()
{
    {
        std::lock_guard<std::mutex> lk(m_tsMutex);
        m_udp.close();
    }
    updateEncoder();
}

// ------------------------------------------------------------------- figures

bool RxEngine::spectrum(std::vector<float>& bins)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    if (!m_newSpectrum)
        return false;
    m_newSpectrum = false;
    bins = m_spectrum;
    return true;
}

RxStats RxEngine::stats()
{
    RxStats s;
    s.running = m_running;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        s.state = m_state;
        s.error = m_error;
        s.centreHz = m_centreHz;
        s.signalHz = m_signalHz;
        s.demod = m_demodStats;
        if (m_iq.isOpen()) {
            s.iqPath = m_iqPath;
            s.iqBytes = m_iq.bytes();
        }
        if (m_open) {
            s.sampleRate = m_source->sampleRate();
            s.notice = m_source->notice();
            s.dropped = m_ring->dropped() + m_source->overruns() + s.demod.lost;
        }
    }
    s.levelDb = m_level;
    s.clip = m_clip;
    {
        std::lock_guard<std::mutex> lk(m_tsMutex);
        s.ts = m_inspector.counters();
        s.programs = m_inspector.programs();
        if (m_analogue) {
            TsProgram p = m_shown;
            p.name = m_player.teletext().station();
            TsStreamInfo text;
            text.kind = TsStreamInfo::Kind::Teletext;
            const int initial = m_player.teletext().initialPage();
            text.teletextPage = (initial >> 8) * 100 + (initial >> 4 & 15) * 10 + (initial & 15);
            if (!m_player.teletext().pages().empty())
                p.streams.push_back(text);
            s.programs = { p };
        }
        s.programId = m_shown.id;
        if (m_ts.isOpen()) {
            s.recordingPath = m_tsPath;
            s.recordedBytes = m_tsBytes;
        }
        s.udp = m_udp.isOpen();
    }
    s.player = m_player.stats();
    return s;
}

} // namespace sdr4atv
