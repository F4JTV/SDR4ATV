// SPDX-License-Identifier: GPL-3.0-or-later
//
// The functions of libbladeRF 2 (https://github.com/Nuand/bladeRF, LGPL-2.1)
// that SDR4ATV uses. It contains code of Analog Devices that may only be used
// with their components, a condition that the licence of SDR4ATV does not allow:
// it is looked up at run time, where the installer of Nuand, or the Linux
// distribution, puts it, and only the bladeRF needs it. The declarations follow
// libbladeRF.h; the layout is the same since version 2.1.
#pragma once

#include <cstdint>
#include <string>

namespace sdr4atv {

#if defined(_WIN32)
#define SDR4ATV_BLADERF __cdecl
#else
#define SDR4ATV_BLADERF
#endif

struct bladerf; // opaque

struct BladeRfVersion {
    uint16_t major, minor, patch;
    const char* describe;
};
struct BladeRfDevInfo {
    int backend;
    char serial[33];
    uint8_t usbBus, usbAddr;
    unsigned instance;
    char manufacturer[33];
    char product[33];
};
struct BladeRfRange {
    int64_t min, max, step;
    float scale;
};
struct BladeRfMetadata {
    uint64_t timestamp;
    uint32_t flags, status;
    unsigned actualCount;
    uint8_t reserved[32];
};

enum : int { BladeRfRx1 = 0, BladeRfTx1 = 1 };              // BLADERF_CHANNEL_RX(0), _TX(0)
enum : int { BladeRfLayoutRx1 = 0, BladeRfLayoutTx1 = 1 };  // BLADERF_RX_X1, _TX_X1
enum : int { BladeRfGainAutomatic = 0, BladeRfGainManual = 1 };
enum : int { BladeRfErrTimeout = -6, BladeRfErrNoDevice = -7, BladeRfErrPermission = -17 };
enum : int { BladeRfSpeedHigh = 1 };                        // BLADERF_DEVICE_SPEED_HIGH: USB 2
// BLADERF_META_FLAG_*
constexpr uint32_t kBladeRfTxBurstStart = 1u << 0, kBladeRfTxBurstEnd = 1u << 1, kBladeRfTxNow = 1u << 2;
constexpr uint32_t kBladeRfRxNow = 1u << 31;

// The functions return 0 when they succeed, or a negative error
struct BladeRfApi {
    int formatMeta; // BLADERF_FORMAT_SC16_Q11_META: another number since 2.6
    void(SDR4ATV_BLADERF* version)(BladeRfVersion*);
    void(SDR4ATV_BLADERF* log_set_verbosity)(int);
    int(SDR4ATV_BLADERF* get_device_list)(BladeRfDevInfo**);
    void(SDR4ATV_BLADERF* free_device_list)(BladeRfDevInfo*);
    void(SDR4ATV_BLADERF* init_devinfo)(BladeRfDevInfo*);
    int(SDR4ATV_BLADERF* open_with_devinfo)(bladerf**, BladeRfDevInfo*);
    void(SDR4ATV_BLADERF* close)(bladerf*);
    int(SDR4ATV_BLADERF* get_devinfo)(bladerf*, BladeRfDevInfo*);
    const char*(SDR4ATV_BLADERF* get_board_name)(bladerf*);
    int(SDR4ATV_BLADERF* device_speed)(bladerf*);
    int(SDR4ATV_BLADERF* is_fpga_configured)(bladerf*);
    int(SDR4ATV_BLADERF* get_frequency_range)(bladerf*, int channel, const BladeRfRange**);
    int(SDR4ATV_BLADERF* set_frequency)(bladerf*, int channel, uint64_t hz);
    int(SDR4ATV_BLADERF* set_sample_rate)(bladerf*, int channel, unsigned rate, unsigned* actual);
    int(SDR4ATV_BLADERF* set_bandwidth)(bladerf*, int channel, unsigned hz, unsigned* actual);
    int(SDR4ATV_BLADERF* get_gain_range)(bladerf*, int channel, const BladeRfRange**);
    int(SDR4ATV_BLADERF* set_gain_mode)(bladerf*, int channel, int mode);
    int(SDR4ATV_BLADERF* set_gain)(bladerf*, int channel, int db);
    int(SDR4ATV_BLADERF* set_bias_tee)(bladerf*, int channel, bool on);
    int(SDR4ATV_BLADERF* sync_config)(bladerf*, int layout, int format, unsigned buffers, unsigned bufferSize,
                                    unsigned transfers, unsigned timeoutMs);
    int(SDR4ATV_BLADERF* sync_rx)(bladerf*, void* samples, unsigned count, BladeRfMetadata*, unsigned timeoutMs);
    int(SDR4ATV_BLADERF* sync_tx)(bladerf*, const void* samples, unsigned count, BladeRfMetadata*, unsigned timeoutMs);
    int(SDR4ATV_BLADERF* enable_module)(bladerf*, int channel, bool on);
    const char*(SDR4ATV_BLADERF* strerror)(int);

    // nullptr when the library is not installed (error says what to do)
    static const BladeRfApi* get(std::string* error = nullptr);
};

} // namespace sdr4atv
