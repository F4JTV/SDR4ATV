// SPDX-License-Identifier: GPL-3.0-or-later
#include "IioClient.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>

namespace sdr4atv {

// -------------------------------------------------------- device description

namespace {

bool contains(const std::vector<std::string>& v, const std::string& s)
{
    return std::find(v.begin(), v.end(), s) != v.end();
}

std::string unescape(const std::string& s)
{
    static const std::pair<const char*, char> kEntities[] = {
        { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' }
    };
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        bool done = false;
        if (s[i] == '&')
            for (const auto& e : kEntities) {
                const std::string name = e.first;
                if (s.compare(i, name.size(), name) == 0) {
                    out += e.second;
                    i += name.size() - 1;
                    done = true;
                    break;
                }
            }
        if (!done)
            out += s[i];
    }
    return out;
}

struct Tag {
    std::string name;
    std::map<std::string, std::string> attributes;
    bool closing = false; // </name>
    std::string get(const char* n) const
    {
        const auto it = attributes.find(n);
        return it == attributes.end() ? std::string() : it->second;
    }
};

// The description is a flat list of elements with attributes and no text:
// reads the next tag, skipping the declarations (<?xml, <!DOCTYPE...).
bool nextTag(const std::string& x, size_t& pos, Tag& tag)
{
    for (;;) {
        const size_t begin = x.find('<', pos);
        if (begin == std::string::npos)
            return false;
        size_t end = begin + 1;
        char quote = 0;
        while (end < x.size() && (quote || x[end] != '>')) {
            if (quote) {
                if (x[end] == quote)
                    quote = 0;
            } else if (x[end] == '"' || x[end] == '\'') {
                quote = x[end];
            }
            end++;
        }
        if (end >= x.size())
            return false;
        pos = end + 1;
        size_t i = begin + 1;
        if (x[i] == '!' || x[i] == '?')
            continue;
        tag = Tag();
        if (x[i] == '/') {
            tag.closing = true;
            i++;
        }
        const char* const kSpace = " \t\r\n/>";
        size_t e = x.find_first_of(kSpace, i);
        tag.name = x.substr(i, e - i);
        i = e;
        while (i < end) {
            i = x.find_first_not_of(" \t\r\n/", i);
            if (i == std::string::npos || i >= end)
                break;
            const size_t eq = x.find('=', i);
            if (eq == std::string::npos || eq + 1 >= end)
                break;
            const char q = x[eq + 1];
            const size_t stop = x.find(q, eq + 2);
            if ((q != '"' && q != '\'') || stop == std::string::npos || stop > end)
                break;
            tag.attributes[x.substr(i, eq - i)] = unescape(x.substr(eq + 2, stop - eq - 2));
            i = stop + 1;
        }
        return true;
    }
}

} // namespace

bool IioChannel::has(const std::string& a) const { return contains(attributes, a); }
bool IioDevice::has(const std::string& a) const { return contains(attributes, a); }
bool IioDevice::hasDebug(const std::string& a) const { return contains(debugAttributes, a); }

const IioChannel* IioDevice::channel(const std::string& cid, bool output) const
{
    for (const auto& c : channels)
        if (c.output == output && c.id == cid)
            return &c;
    return nullptr;
}

const IioDevice* IioContext::device(const std::string& name) const
{
    for (const auto& d : devices)
        if (d.name == name)
            return &d;
    return nullptr;
}

std::string IioContext::attribute(const std::string& name) const
{
    const auto it = attributes.find(name);
    return it == attributes.end() ? std::string() : it->second;
}

IioContext IioContext::parse(const std::string& xml)
{
    IioContext ctx;
    IioDevice* device = nullptr;
    IioChannel* channel = nullptr;
    size_t pos = 0;
    Tag t;
    while (nextTag(xml, pos, t)) {
        if (t.closing) {
            if (t.name == "channel")
                channel = nullptr;
            else if (t.name == "device")
                device = nullptr;
        } else if (t.name == "context-attribute") {
            ctx.attributes[t.get("name")] = t.get("value");
        } else if (t.name == "device") {
            ctx.devices.emplace_back();
            device = &ctx.devices.back();
            device->id = t.get("id");
            device->name = t.get("name");
            channel = nullptr;
        } else if (t.name == "channel" && device) {
            device->channels.emplace_back();
            channel = &device->channels.back();
            channel->id = t.get("id");
            channel->name = t.get("name");
            channel->output = t.get("type") == "output";
        } else if (t.name == "scan-element" && channel) {
            channel->scanIndex = std::atoi(t.get("index").c_str());
        } else if (t.name == "attribute" && device) {
            (channel ? channel->attributes : device->attributes).push_back(t.get("name"));
        } else if (t.name == "debug-attribute" && device) {
            device->debugAttributes.push_back(t.get("name"));
        }
    }
    return ctx;
}

// ------------------------------------------------------------------ protocol

std::string iioErrorText(long code)
{
    switch (-code) {
    case 1:
    case 13:
        return "access refused";
    case 2:
        return "not available on this device";
    case 5:
        return "device error";
    case 12:
        return "not enough memory in the device";
    case 16:
        return "in use by another program";
    case 19:
        return "device not found";
    case 22:
    case 34:
        return "value not accepted";
    case 110:
        return "timeout";
    default:
        return "error " + std::to_string(-code);
    }
}

bool IioClient::answer(long& result, std::string& error)
{
    std::string line;
    if (!m_link->readLine(line, error))
        return false;
    char* end = nullptr;
    result = std::strtol(line.c_str(), &end, 10);
    if (end == line.c_str()) {
        error = "Unexpected answer from the device";
        return false;
    }
    return true;
}

bool IioClient::command(const std::string& text, long& result, std::string& error)
{
    const std::string line = text + "\r\n";
    return m_link->write(line.data(), line.size(), error) && answer(result, error);
}

bool IioClient::simple(const std::string& text, const std::string& what, std::string& error)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    long r = 0;
    if (!command(text, r, error))
        return false;
    if (r < 0) {
        error = what + ": " + iioErrorText(r);
        return false;
    }
    return true;
}

bool IioClient::readContext(IioContext& context, std::string& error)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    long size = 0;
    if (!command("PRINT", size, error))
        return false;
    if (size <= 0 || size > 4 * 1024 * 1024) {
        error = "The device does not describe itself";
        return false;
    }
    std::string xml(size_t(size) + 1, '\0'); // and an end of line
    if (!m_link->read(&xml[0], xml.size(), error))
        return false;
    context = IioContext::parse(xml);
    return true;
}

std::string IioClient::target(const IioDevice& d, const IioChannel* c)
{
    return c ? d.id + (c->output ? " OUTPUT " : " INPUT ") + c->id : d.id;
}

bool IioClient::read(const IioDevice& d, const IioChannel* c, const std::string& attribute, std::string& value,
                     std::string& error)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    long size = 0;
    if (!command("READ " + target(d, c) + " " + attribute, size, error))
        return false;
    if (size < 0) {
        error = attribute + ": " + iioErrorText(size);
        return false;
    }
    value.assign(size_t(size) + 1, '\0');
    if (!m_link->read(&value[0], value.size(), error))
        return false;
    // the text may end with a line feed and a zero
    value.erase(value.find_last_not_of(std::string("\n\r\0 ", 4)) + 1);
    return true;
}

bool IioClient::write(const IioDevice& d, const IioChannel* c, const std::string& attribute,
                      const std::string& value, std::string& error)
{
    return writeRaw(d, c, attribute, value + '\0', error); // like libiio
}

bool IioClient::writeRaw(const IioDevice& d, const IioChannel* c, const std::string& attribute,
                         const std::string& value, std::string& error)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const std::string line = "WRITE " + target(d, c) + " " + attribute + " " + std::to_string(value.size()) + "\r\n";
    long r = 0;
    if (!m_link->write(line.data(), line.size(), error) || !m_link->write(value.data(), value.size(), error) ||
        !answer(r, error))
        return false;
    if (r < 0) {
        error = attribute + ": " + iioErrorText(r);
        return false;
    }
    return true;
}

bool IioClient::readRegister(const IioDevice& d, uint32_t address, uint32_t& value, std::string& error)
{
    char text[32];
    std::snprintf(text, sizeof(text), "0x%" PRIx32, address);
    std::string v;
    // two exchanges, like libiio: address, then value
    if (!write(d, nullptr, "DEBUG direct_reg_access", text, error) ||
        !read(d, nullptr, "DEBUG direct_reg_access", v, error))
        return false;
    value = uint32_t(std::strtoul(v.c_str(), nullptr, 0));
    return true;
}

bool IioClient::writeRegister(const IioDevice& d, uint32_t address, uint32_t value, std::string& error)
{
    char text[48];
    std::snprintf(text, sizeof(text), "0x%" PRIx32 " 0x%" PRIx32, address, value);
    return write(d, nullptr, "DEBUG direct_reg_access", text, error);
}

bool IioClient::setTimeout(int ms, std::string& error)
{
    return simple("TIMEOUT " + std::to_string(ms), "Timeout", error);
}

bool IioClient::setBufferCount(const IioDevice& d, int count, std::string& error)
{
    return simple("SET " + d.id + " BUFFERS_COUNT " + std::to_string(count), "Buffers", error);
}

bool IioClient::openBuffer(const IioDevice& d, const std::vector<const IioChannel*>& channels, size_t samples,
                           std::string& error)
{
    // one bit per channel, in the order of the description
    std::vector<uint32_t> mask((d.channels.size() + 31) / 32, 0);
    for (size_t i = 0; i < d.channels.size(); i++)
        if (std::find(channels.begin(), channels.end(), &d.channels[i]) != channels.end())
            mask[i / 32] |= uint32_t(1) << (i % 32);
    std::string text = "OPEN " + d.id + " " + std::to_string(samples) + " ";
    for (size_t i = mask.size(); i > 0; i--) {
        char word[16];
        std::snprintf(word, sizeof(word), "%08" PRIx32, mask[i - 1]);
        text += word;
    }
    return simple(text, "Sample buffer", error);
}

bool IioClient::writeBuffer(const IioDevice& d, const void* data, size_t bytes, std::string& error)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    long r = 0;
    if (!command("WRITEBUF " + d.id + " " + std::to_string(bytes), r, error))
        return false;
    if (r >= 0) {
        if (!m_link->write(data, bytes, error) || !answer(r, error))
            return false;
    }
    if (r < 0) {
        error = "Sample buffer: " + iioErrorText(r);
        return false;
    }
    return true;
}

bool IioClient::readBuffer(const IioDevice& d, void* data, size_t bytes, std::string& error)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const std::string line = "READBUF " + d.id + " " + std::to_string(bytes) + "\r\n";
    if (!m_link->write(line.data(), line.size(), error))
        return false;
    uint8_t* out = static_cast<uint8_t*>(data);
    bool first = true;
    while (bytes > 0) { // in one or several pieces, each after its size
        long n = 0;
        if (!answer(n, error))
            return false;
        if (n < 0) {
            error = "Sample buffer: " + iioErrorText(n);
            return false;
        }
        if (n == 0)
            continue;
        if (first) { // the channels of the buffer, once per command
            std::string mask;
            if (!m_link->readLine(mask, error))
                return false;
            first = false;
        }
        if (size_t(n) > bytes) {
            error = "Unexpected answer from the device";
            return false;
        }
        if (!m_link->read(out, size_t(n), error))
            return false;
        out += n;
        bytes -= size_t(n);
    }
    return true;
}

bool IioClient::closeBuffer(const IioDevice& d, std::string& error)
{
    return simple("CLOSE " + d.id, "Sample buffer", error);
}

} // namespace sdr4atv
