// SPDX-License-Identifier: GPL-3.0-or-later
#include "SdrplaySource.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

namespace sdr4atv {

namespace {

// How a sample rate is made. The analogue filter has only a few widths: between
// 1.5 and 5 MHz the converter runs twice as fast, and the API halves the rate
// behind a digital filter. At 2 Msps it takes a low intermediate frequency and
// brings it to the centre: no peak there, and all the bits of the converter.
struct Mode {
    double rate, converter;
    int decimation, bandwidthKHz, ifKHz;
};
const Mode kModes[] = {
    { 2e6, 6e6, 1, 1536, 1620 }, { 3e6, 6e6, 2, 5000, 0 }, { 4e6, 8e6, 2, 5000, 0 },
    { 6e6, 6e6, 1, 5000, 0 },    { 8e6, 8e6, 1, 7000, 0 }, { 10e6, 10e6, 1, 8000, 0 },
};

const char* modelName(int model)
{
    switch (model) {
    case Rsp1: return "RSP1";
    case Rsp1A: return "RSP1A";
    case Rsp1B: return "RSP1B";
    case Rsp2: return "RSP2";
    case RspDuo: return "RSPduo";
    case RspDx: return "RSPdx";
    case RspDxR2: return "RSPdx-R2";
    default: return "RSP";
    }
}

// Number of states of the preamplifier (gain tables of the API specification)
int lnaStates(int model, double hz)
{
    const double f = hz / 1e6;
    switch (model) {
    case Rsp1:
        return 4;
    case Rsp2:
        return f < 420 ? 9 : 6;
    case RspDx:
    case RspDxR2:
        return f < 60 ? 19 : f < 250 ? 27 : f < 420 ? 28 : f < 1000 ? 21 : 19;
    default: // RSP1A, RSP1B, RSPduo
        return f < 60 ? 7 : f < 1000 ? 10 : 9;
    }
}

std::vector<RspDevice> devices(const SdrplayApi& api)
{
    RspDevice d[kRspMaxDevices] = {};
    unsigned n = 0;
    if (api.GetDevices(d, &n, kRspMaxDevices) != 0)
        n = 0;
    std::vector<RspDevice> out;
    for (unsigned i = 0; i < std::min(n, kRspMaxDevices); i++)
        if (d[i].valid || api.version < 3.135f)
            out.push_back(d[i]);
    return out;
}

} // namespace

const RxRadioCaps& SdrplaySource::caps()
{
    static const RxRadioCaps c = [] {
        RxRadioCaps r{ {}, 1e6, 2000e6, 0.76, true };
        for (const Mode& m : kModes)
            r.rates.push_back(m.rate);
        return r;
    }();
    return c;
}

std::vector<SdrplayInfo> SdrplaySource::list()
{
    std::vector<SdrplayInfo> out;
    if (const SdrplayApi* api = SdrplayApi::get()) {
        api->LockDeviceApi();
        for (const RspDevice& d : devices(*api))
            out.push_back({ d.serial, modelName(d.model) });
        api->UnlockDeviceApi();
    }
    return out;
}

bool SdrplaySource::open(const RxRadioConfig& c, const std::atomic<bool>&, std::string& error)
{
    close();
    const SdrplayApi* api = SdrplayApi::get(&error);
    if (!api)
        return false;
    // Nobody else on this computer may choose a receiver meanwhile
    api->LockDeviceApi();
    const auto found = devices(*api);
    const auto d = std::find_if(found.begin(), found.end(),
                                [this](const RspDevice& x) { return m_serial.empty() || m_serial == x.serial; });
    const bool duo = d != found.end() && d->model == RspDuo;
    const int tuner = duo && m_input == 1 ? RspTunerB : RspTunerA;
    if (d == found.end())
        error = found.empty() ? "No SDRplay found: check the USB connection, and close the other programs that use it"
                              : "The selected SDRplay is not connected, or another program uses it";
    else if (duo && (!(d->duoMode & RspDuoSingleTuner) || !(d->tuner & tuner)))
        error = "Another program uses this RSPduo";
    else {
        m_device = *d;
        if (duo) {
            m_device.tuner = tuner;
            m_device.duoMode = RspDuoSingleTuner;
        }
        const int e = api->SelectDevice(&m_device);
        if (e == 0)
            m_api = api;
        else
            error = std::string("Cannot open the SDRplay: ") + api->GetErrorString(e);
    }
    api->UnlockDeviceApi();
    if (!m_api)
        return false;

    RspParams* p = nullptr;
    if (m_api->GetDeviceParams(m_device.handle, &p) == 0 && p)
        m_channel = duo && tuner == RspTunerB ? p->channelB : p->channelA;
    if (!m_channel || !p->device) {
        error = "The SDRplay does not answer";
        close();
        return false;
    }
    const Mode* mode = std::find_if(std::begin(kModes), std::end(kModes) - 1,
                                    [&](const Mode& m) { return m.rate >= c.sampleRate * 0.999; });
    m_rate = mode->rate;
    p->device->fs.hz = mode->converter;
    m_channel->tuner.bandwidthKHz = mode->bandwidthKHz;
    m_channel->tuner.ifKHz = mode->ifKHz;
    m_channel->control.decimation = { static_cast<unsigned char>(mode->decimation > 1),
                                      static_cast<unsigned char>(mode->decimation), 1 };
    m_channel->control.dcOffset = { 1, 1 };
    m_channel->tuner.rf.hz = c.frequencyHz;

    // The filters are against broadcasters below 240 MHz
    const unsigned char notch = m_notches && c.frequencyHz > 250e6;
    const unsigned char bias = c.biasTee;
    switch (m_device.model) {
    case Rsp1A:
    case Rsp1B:
        p->device->rsp1a = { notch, notch };
        m_channel->rsp1a.biasTee = bias;
        break;
    case Rsp2:
        m_channel->rsp2.antenna = m_input == 1 ? 6 : 5;
        m_channel->rsp2.amPort = 0;
        m_channel->rsp2.rfNotch = notch;
        m_channel->rsp2.biasTee = bias && m_input == 1; // only B has it
        break;
    case RspDuo:
        m_channel->duo.amPort = 0;
        m_channel->duo.rfNotch = m_channel->duo.dabNotch = notch;
        m_channel->duo.biasTee = bias && m_input == 1; // only tuner 2 has it
        break;
    case RspDx:
    case RspDxR2:
        p->device->dx.hdr = 0;
        p->device->dx.antenna = std::clamp(m_input, 0, 2);
        p->device->dx.rfNotch = p->device->dx.dabNotch = notch;
        p->device->dx.biasTee = bias && m_input == 1; // only B has it
        break;
    default:
        break;
    }
    setGain(c.gainDb, c.gain2Db);
    setAgc(c.agc);
    return true;
}

void SdrplaySource::close()
{
    stopRx();
    if (m_api) {
        m_api->LockDeviceApi();
        m_api->ReleaseDevice(&m_device);
        m_api->UnlockDeviceApi();
    }
    m_api = nullptr;
    m_channel = nullptr;
}

bool SdrplaySource::startRx(Samples handler, std::string& error)
{
    if (!m_api) {
        error = "The SDRplay does not answer";
        return false;
    }
    m_handler = std::move(handler);
    m_lost = 0;
    m_lastCount = m_step = 0;
    m_removed = m_overload = false;
    RspCallbacks callbacks{ &SdrplaySource::onSamples, &SdrplaySource::onSamples, &SdrplaySource::onEvent };
    if (const int e = m_api->Init(m_device.handle, &callbacks, this)) {
        error = std::string("The SDRplay does not start: ") + m_api->GetErrorString(e);
        return false;
    }
    m_running = true;
    return true;
}

void SdrplaySource::stopRx()
{
    if (!m_running.exchange(false))
        return;
    // refused for a moment after a change of frequency or gain
    for (int i = 0; i < 20 && m_api->Uninit(m_device.handle) != 0 && !m_removed; i++)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

void SdrplaySource::onSamples(short* i, short* q, RspStreamInfo* info, unsigned count, unsigned, void* context)
{
    auto* self = static_cast<SdrplaySource*>(context);
    if (!count)
        return;
    // The numbers of the samples advance by one or more per sample delivered,
    // depending on the rate: learnt from the first two blocks
    if (self->m_lastCount) {
        const unsigned advance = info->firstSample - self->m_first;
        if (!self->m_step) {
            if (advance % self->m_lastCount == 0 && advance / self->m_lastCount <= 64)
                self->m_step = advance / self->m_lastCount;
        } else if (advance < 1u << 30 && advance / self->m_step > self->m_lastCount) {
            self->m_lost += advance / self->m_step - self->m_lastCount;
        }
    }
    self->m_first = info->firstSample;
    self->m_lastCount = count;

    self->m_block.resize(count);
    for (unsigned k = 0; k < count; k++)
        self->m_block[k] = { i[k] / 32768.0f, q[k] / 32768.0f };
    self->m_handler(self->m_block.data(), count);
}

void SdrplaySource::onEvent(int event, int, RspEventParams* params, void* context)
{
    auto* self = static_cast<SdrplaySource*>(context);
    if (event == RspOverload) {
        self->m_overload = params->overload == 0;
        // or it says nothing more
        self->m_api->Update(self->m_device.handle, self->m_device.tuner, RspUpdateOverloadAck, 0);
    } else if (event == RspRemoved || event == RspFailure) {
        self->m_removed = true;
    }
}

std::string SdrplaySource::notice() const
{
    return m_overload ? "The input of the SDRplay is overloaded: lower the gain of the preamplifier" : "";
}

bool SdrplaySource::update(unsigned reasons)
{
    if (!m_running)
        return true; // taken into account by Init()
    // refused while the previous change is under way
    for (int i = 0; i < 20; i++) {
        if (m_api->Update(m_device.handle, m_device.tuner, reasons, 0) == 0)
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

// The 10 steps of SDR4ATV over the states of this model at this frequency
void SdrplaySource::gainToParams()
{
    const int last = lnaStates(m_device.model, m_channel->tuner.rf.hz) - 1;
    m_channel->tuner.gain.lnaState = static_cast<unsigned char>(std::lround((9.0 - m_lnaStep) / 9.0 * last));
}

bool SdrplaySource::setFrequency(double hz)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    if (!m_channel || hz < caps().minHz || hz > caps().maxHz)
        return false;
    m_channel->tuner.rf.hz = hz;
    const int before = m_channel->tuner.gain.lnaState;
    gainToParams();
    return update(RspUpdateFrequency | (m_channel->tuner.gain.lnaState != before ? RspUpdateGain : 0u));
}

void SdrplaySource::setGain(double ifDb, double lnaStep)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    if (!m_channel)
        return;
    m_lnaStep = std::clamp(lnaStep, 0.0, 9.0);
    gainToParams();
    if (!m_channel->control.agc.mode || !m_running)
        m_channel->tuner.gain.reductionDb = 59 - int(std::clamp(std::lround(ifDb), 0L, 39L));
    update(RspUpdateGain);
}

void SdrplaySource::setAgc(bool on)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    if (!m_channel)
        return;
    const int mode = on ? 3 : 0; // slow: 5 Hz
    if (m_running && m_channel->control.agc.mode == mode)
        return;
    m_channel->control.agc.mode = mode;
    m_channel->control.agc.setPointDbfs = -30;
    update(RspUpdateAgc);
}

} // namespace sdr4atv
