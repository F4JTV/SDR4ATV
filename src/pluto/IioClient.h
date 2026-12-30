// SPDX-License-Identifier: GPL-3.0-or-later
//
// Client of the IIO server (iiod, from Analog Devices' libiio) that runs in a
// Pluto: device description, attributes and sample buffers. Only what SDR4ATV
// needs, so that libiio is not a dependency.
#pragma once

#include "IioLink.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace sdr4atv {

struct IioChannel {
    std::string id;     // "voltage0"
    std::string name;   // "TX_LO"
    bool output = false;
    int scanIndex = -1; // position in the samples of a buffer, -1: not in buffers
    std::vector<std::string> attributes;
    bool has(const std::string& attribute) const;
};

struct IioDevice {
    std::string id;   // "iio:device0"
    std::string name; // "ad9361-phy"
    std::vector<IioChannel> channels;
    std::vector<std::string> attributes, debugAttributes;
    const IioChannel* channel(const std::string& id, bool output) const;
    bool has(const std::string& attribute) const;
    bool hasDebug(const std::string& attribute) const;
};

struct IioContext {
    std::map<std::string, std::string> attributes; // "hw_model", "fw_version"...
    std::vector<IioDevice> devices;
    const IioDevice* device(const std::string& name) const;
    std::string attribute(const std::string& name) const;
    static IioContext parse(const std::string& xml);
};

// One connection. The calls are serialised, so that several threads may use it.
class IioClient
{
public:
    explicit IioClient(std::unique_ptr<IioLink> link) : m_link(std::move(link)) {}

    bool readContext(IioContext& context, std::string& error);

    // channel null: device attribute
    bool read(const IioDevice& d, const IioChannel* c, const std::string& attribute, std::string& value,
              std::string& error);
    bool write(const IioDevice& d, const IioChannel* c, const std::string& attribute, const std::string& value,
               std::string& error);
    // The value exactly as it is, without the final zero of a text
    bool writeRaw(const IioDevice& d, const IioChannel* c, const std::string& attribute,
                  const std::string& value, std::string& error);
    bool readRegister(const IioDevice& d, uint32_t address, uint32_t& value, std::string& error);
    bool writeRegister(const IioDevice& d, uint32_t address, uint32_t value, std::string& error);

    bool setTimeout(int ms, std::string& error);
    // Buffers queued in the device (before openBuffer)
    bool setBufferCount(const IioDevice& d, int count, std::string& error);
    // Buffer with these channels, of 'samples' samples per writeBuffer() or readBuffer()
    bool openBuffer(const IioDevice& d, const std::vector<const IioChannel*>& channels, size_t samples,
                    std::string& error);
    bool writeBuffer(const IioDevice& d, const void* data, size_t bytes, std::string& error);
    // Receives exactly 'bytes' bytes
    bool readBuffer(const IioDevice& d, void* data, size_t bytes, std::string& error);
    bool closeBuffer(const IioDevice& d, std::string& error);

    void abort() { m_link->abort(); }

private:
    bool command(const std::string& text, long& result, std::string& error); // m_mutex held
    bool answer(long& result, std::string& error);
    bool simple(const std::string& text, const std::string& what, std::string& error);
    static std::string target(const IioDevice& d, const IioChannel* c);

    std::unique_ptr<IioLink> m_link;
    std::mutex m_mutex;
};

// Text of a negative result of the server (Linux error number)
std::string iioErrorText(long code);

} // namespace sdr4atv
