// SPDX-License-Identifier: GPL-3.0-or-later
#include "BladeRfDevice.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sdr4atv {

namespace {

std::mutex g_mutex;
std::vector<std::weak_ptr<BladeRfDevice>> g_open;

constexpr double kUsable = 0.8; // as in the caps of BladeRfSource

int channel(bool tx) { return tx ? BladeRfTx1 : BladeRfRx1; }

} // namespace

std::vector<BladeRfInfo> BladeRfDevice::list()
{
    std::vector<BladeRfInfo> out;
    if (const BladeRfApi* api = BladeRfApi::get()) {
        BladeRfDevInfo* d = nullptr;
        const int n = api->get_device_list(&d);
        for (int i = 0; i < n; i++)
            out.push_back({ d[i].serial, d[i].product[0] ? d[i].product : "bladeRF" });
        if (n > 0)
            api->free_device_list(d);
    }
    return out;
}

std::shared_ptr<BladeRfDevice> BladeRfDevice::acquire(const std::string& serial, std::string& error)
{
    std::lock_guard<std::mutex> lk(g_mutex);
    const BladeRfApi* api = BladeRfApi::get(&error);
    if (!api)
        return nullptr;
    g_open.erase(std::remove_if(g_open.begin(), g_open.end(), [](const auto& w) { return w.expired(); }),
                 g_open.end());
    for (const auto& w : g_open)
        if (auto d = w.lock(); d && (serial.empty() || d->m_serial == serial))
            return d;

    std::shared_ptr<BladeRfDevice> d(new BladeRfDevice);
    d->m_api = api;
    BladeRfDevInfo wanted{};
    api->init_devinfo(&wanted); // any
    if (!serial.empty())
        std::snprintf(wanted.serial, sizeof(wanted.serial), "%s", serial.c_str());
    if (const int e = api->open_with_devinfo(&d->m_dev, &wanted)) {
        d->m_dev = nullptr;
        if (e == BladeRfErrPermission)
            error = "Cannot open the bladeRF: it is in use by another program, or the USB permissions are missing (see the README)";
        else if (e != BladeRfErrNoDevice)
            error = std::string("Cannot open the bladeRF: ") + api->strerror(e);
        else if (!serial.empty() && !list().empty())
            error = "The selected bladeRF is not connected, or another program uses it";
        else
            error = "No bladeRF found: check the USB connection, and close the other programs that use it";
        return nullptr;
    }
    if (api->is_fpga_configured(d->m_dev) != 1) {
        error = "The bladeRF has no FPGA image: install the one of its model, from nuand.com";
        return nullptr;
    }
    BladeRfDevInfo info{};
    d->m_serial = api->get_devinfo(d->m_dev, &info) == 0 ? info.serial : serial;
    const char* board = api->get_board_name(d->m_dev);
    d->m_oneRate = !board || std::strcmp(board, "bladerf1") != 0;
    g_open.push_back(d);
    return d;
}

BladeRfDevice::~BladeRfDevice()
{
    if (m_dev)
        m_api->close(m_dev);
}

bool BladeRfDevice::setSampleRate(bool tx, double rate, std::string& error)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    std::atomic<double>& now = m_rate[m_oneRate ? 0 : int(tx)];
    if (now > 0.0 && (std::fabs(rate - now) < 1.0 || (m_oneRate && !tx && transmitting)))
        return true;
    // The receiver of the same radio stops while its rate changes
    const bool both = tx && m_oneRate;
    pauseWanted = both;
    std::unique_lock<std::mutex> pause(receiving, std::defer_lock);
    if (both)
        pause.lock();
    pauseWanted = false;
    const bool restart = both && m_receiverOn;
    if (restart)
        m_api->enable_module(m_dev, BladeRfRx1, false);
    unsigned actual = 0;
    const bool ok = m_api->set_sample_rate(m_dev, channel(tx), unsigned(std::lround(rate)), &actual) == 0 && actual > 0;
    if (ok)
        now = actual;
    else
        error = "The bladeRF does not take this sample rate";
    if (restart) {
        if (ok)
            m_api->set_bandwidth(m_dev, BladeRfRx1, unsigned(now * kUsable), nullptr);
        configure(false);
        m_api->enable_module(m_dev, BladeRfRx1, true);
        receiverStarts++;
    }
    return ok;
}

void BladeRfDevice::setBandwidth(bool tx, double hz)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_api->set_bandwidth(m_dev, channel(tx), unsigned(std::lround(hz)), nullptr);
}

bool BladeRfDevice::setFrequency(bool tx, double hz)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const BladeRfRange* r = nullptr;
    if (hz < 0.0)
        return false;
    if (m_api->get_frequency_range(m_dev, channel(tx), &r) == 0 && r &&
        (hz < double(r->min) * r->scale || hz > double(r->max) * r->scale))
        return false;
    return m_api->set_frequency(m_dev, channel(tx), uint64_t(std::llround(hz))) == 0;
}

void BladeRfDevice::setGain(bool tx, double db)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const BladeRfRange* r = nullptr;
    double least = 0.0, most = 60.0;
    if (m_api->get_gain_range(m_dev, channel(tx), &r) == 0 && r) {
        least = std::ceil(double(r->min) * r->scale);
        most = std::max(least, std::floor(double(r->max) * r->scale + 1e-3));
    }
    m_api->set_gain(m_dev, channel(tx), int(std::lround(std::clamp(db, least, most))));
}

unsigned BladeRfDevice::blockSamples(bool tx) const
{
    return std::clamp(unsigned(sampleRate(tx) * 0.005 / 1024.0), 8u, 64u) * 1024;
}

// With metadata in both directions: the FPGA has one setting for both
int BladeRfDevice::configure(bool tx)
{
    return m_api->sync_config(m_dev, tx ? BladeRfLayoutTx1 : BladeRfLayoutRx1, m_api->formatMeta, 32, blockSamples(tx), 16,
                              1000);
}

bool BladeRfDevice::startReceiver(std::string& error)
{
    std::lock_guard<std::mutex> lk(receiving);
    int e = configure(false);
    if (e == 0)
        e = m_api->enable_module(m_dev, BladeRfRx1, true);
    if (e != 0) {
        error = std::string("The bladeRF does not start: ") + m_api->strerror(e);
        return false;
    }
    m_receiverOn = true;
    receiverStarts++;
    return true;
}

void BladeRfDevice::stopReceiver()
{
    std::lock_guard<std::mutex> lk(receiving);
    if (m_receiverOn)
        m_api->enable_module(m_dev, BladeRfRx1, false);
    m_receiverOn = false;
}

} // namespace sdr4atv
