// SPDX-License-Identifier: GPL-3.0-or-later
#include "TeletextPages.h"

#include <cstdio>

namespace sdr4atv {

namespace {
std::string freqText(double hz)
{
    // not "%.2f": its decimal separator depends on the locale
    const long long k = static_cast<long long>(hz / 1e4 + 0.5);
    char b[40];
    std::snprintf(b, sizeof(b), "%lld.%02lld MHz", k / 100, k % 100);
    return b;
}
} // namespace

TeletextInfo analogTeletextInfo(const AnalogConfig& cfg, const std::string& version)
{
    const bool secam = cfg.system == AnalogSystem::SecamL;
    const bool fm = cfg.system == AnalogSystem::PalFm;
    const std::string system = fm ? "FM-ATV PAL" : secam ? (cfg.inverted ? "SECAM L'" : "SECAM L") : "PAL B/G";
    const double vision = cfg.visionFrequencyHz;
    const double dir = cfg.inverted ? -1.0 : 1.0;
    const bool nicam = cfg.nicam && !fm;

    TeletextInfo t;
    t.serviceName = cfg.serviceName;
    t.version = version;
    t.mode = system + (nicam ? ", NICAM stereo" : ", mono");
    if (vision > 0)
        t.frequency = (cfg.channelName.empty() ? std::string() : cfg.channelName + "  ") +
                      (fm ? "carrier " : "vision ") + freqText(vision);
    auto add = [&](const char* k, const std::string& v) { t.technical.emplace_back(k, v); };
    add("System", system + (cfg.colour ? "" : " (mono)"));
    if (!cfg.channelName.empty())
        add("Channel", cfg.channelName);
    if (fm) {
        if (vision > 0)
            add("Carrier", freqText(vision));
        add("Video", "FM " + std::to_string(int(cfg.fmDeviationHz / 1e6 + 0.5)) + " MHz/V CCIR 405");
        add("Sound", "subcarrier " + freqText(cfg.fmSubcarrierHz) + " FM");
    } else if (vision > 0) {
        add("Vision", freqText(vision));
        add("Sound", freqText(vision + dir * analogSoundCarrier(cfg.system)) + (secam ? " AM" : " FM"));
        if (nicam)
            add("NICAM", freqText(vision + dir * analogNicamCarrier(cfg.system)));
    } else {
        add("Sound", secam ? "AM 6.5 MHz" : "FM 5.5 MHz");
    }
    add("Stereo", nicam ? "NICAM 728" : "none (mono)");
    add("Picture", cfg.widescreen ? "16:9 anamorphic" : "4:3");
    add("WSS", cfg.wss ? (cfg.widescreen ? "16:9 full format" : "4:3 full format") : "off");
    add("Teletext", "level 1, VBI 7-22, 320-335");
    add("Signal", "hacktv generator");
    return t;
}

} // namespace sdr4atv
