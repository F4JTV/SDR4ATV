// SPDX-License-Identifier: GPL-3.0-or-later
#include "IqFileSource.h"
#include "../core/ThreadUtil.h"
#include "SampleConvert.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace sdr4atv {

namespace {

bool endsWith(const std::string& text, const char* end)
{
    const size_t n = std::strlen(end);
    if (text.size() < n)
        return false;
    for (size_t i = 0; i < n; i++)
        if (std::tolower(static_cast<unsigned char>(text[text.size() - n + i])) != end[i])
            return false;
    return true;
}

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
void put32(uint8_t* p, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        p[i] = uint8_t(v >> (8 * i));
}

} // namespace

bool IqFileSource::open(const RxRadioConfig& c, const std::atomic<bool>&, std::string& error)
{
    close();
    if (m_path.empty() || !m_file.open(m_path, "rb")) {
        error = m_path.empty() ? "Choose an IQ recording first" : "Cannot open " + m_path;
        return false;
    }
    m_rate = c.sampleRate;
    const std::string name = nameOfFile(m_path);
    m_wav = endsWith(name, ".wav");
    if (m_wav)
        return readWavHeader(error);
    m_format = endsWith(name, ".cu8") || endsWith(name, ".u8")                              ? Format::U8
               : endsWith(name, ".cs16") || endsWith(name, ".s16")                          ? Format::S16
               : endsWith(name, ".cf32") || endsWith(name, ".fc32") || endsWith(name, ".cfile") ? Format::F32
                                                                                                : Format::S8;
    if (m_rate < 1000.0) {
        error = "Enter the sample rate of the IQ recording";
        return false;
    }
    return true;
}

bool IqFileSource::readWavHeader(std::string& error)
{
    uint8_t head[12], chunk[8];
    error = "This WAV file is not an IQ recording";
    if (!m_file.readAll(head, 12) || std::memcmp(head + 8, "WAVE", 4) != 0)
        return false;
    m_dataStart = 12;
    bool format = false;
    while (m_file.readAll(chunk, 8)) {
        const uint32_t size = le32(chunk + 4);
        m_dataStart += 8;
        if (std::memcmp(chunk, "data", 4) == 0) {
            if (format)
                error.clear();
            return format;
        }
        std::vector<uint8_t> body(std::min<uint32_t>(size + (size & 1), 1 << 20));
        if (size > (1u << 20) || !m_file.readAll(body.data(), body.size()))
            return false;
        m_dataStart += body.size();
        if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
            const int kind = le16(&body[0]), channels = le16(&body[2]), bits = le16(&body[14]);
            if (channels != 2)
                return false;
            const bool real = kind == 3 || (kind == 0xFFFE && size >= 26 && le16(&body[24]) == 3);
            if (bits == 16)
                m_format = Format::S16;
            else if (bits == 8)
                m_format = Format::U8;
            else if (bits == 32 && real)
                m_format = Format::F32;
            else
                return false;
            m_rate = le32(&body[4]);
            format = m_rate > 1000.0;
        }
    }
    return false;
}

bool IqFileSource::rewind()
{
    if (!m_file.rewind())
        return false;
    std::vector<uint8_t> skip(m_wav ? m_dataStart : 0);
    return skip.empty() || m_file.readAll(skip.data(), skip.size());
}

void IqFileSource::close()
{
    stopRx();
    m_file.close();
}

bool IqFileSource::startRx(Samples handler, std::string& error)
{
    if (!m_file) {
        error = "No IQ recording";
        return false;
    }
    m_handler = std::move(handler);
    m_stop = false;
    m_streaming = true;
    m_thread = std::thread(&IqFileSource::run, this);
    return true;
}

void IqFileSource::stopRx()
{
    m_stop = true;
    if (m_thread.joinable())
        m_thread.join();
    m_streaming = false;
}

void IqFileSource::run()
{
    setThreadName("rx-file");
    const size_t bytes = m_format == Format::F32 ? 8 : m_format == Format::S16 ? 4 : 2;
    const size_t block = std::max<size_t>(1024, size_t(m_rate * 0.02));
    std::vector<uint8_t> raw(block * bytes);
    std::vector<std::complex<float>> samples(block);
    using clock = std::chrono::steady_clock;
    auto start = clock::now();
    double played = 0.0;
    bool any = false;
    while (!m_stop) {
        const size_t n = m_file.read(raw.data(), raw.size()) / bytes;
        if (n == 0) {
            if (m_loop && any && rewind())
                continue;
            std::lock_guard<std::mutex> lk(m_mutex);
            m_notice = any ? "End of the IQ recording" : "This IQ recording is empty";
            break;
        }
        any = true;
        switch (m_format) {
        case Format::S8:
            convertS8(reinterpret_cast<const int8_t*>(raw.data()), samples.data(), n);
            break;
        case Format::U8:
            convertU8(raw.data(), samples.data(), n);
            break;
        case Format::S16:
            convertS16(reinterpret_cast<const int16_t*>(raw.data()), samples.data(), n, 32768.0f);
            break;
        case Format::F32:
            std::memcpy(samples.data(), raw.data(), n * 8);
            break;
        }
        m_handler(samples.data(), n);
        played += double(n) / m_rate;
        const auto due = start + std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(played));
        const auto now = clock::now();
        if (now > due + std::chrono::seconds(1)) { // slower than real time: no rush afterwards
            start = now;
            played = 0.0;
        } else {
            std::this_thread::sleep_until(due);
        }
    }
    m_streaming = false;
}

std::string IqFileSource::notice() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_notice;
}

// ----------------------------------------------------------------- recording

bool IqWavWriter::open(const std::string& path, double rate, std::string& error)
{
    close();
    if (!m_file.open(path, "wb")) {
        error = "Cannot write " + path;
        return false;
    }
    m_rate = rate;
    m_bytes = 0;
    // The sizes are written as "unknown until the end" and stay so if SDR4ATV
    // stops abruptly: the programs that read IQ files accept it.
    uint8_t h[44] = {};
    std::memcpy(h, "RIFF", 4);
    put32(h + 4, 0xFFFFFFFFu);
    std::memcpy(h + 8, "WAVEfmt ", 8);
    put32(h + 16, 16);
    h[20] = 1; // PCM
    h[22] = 2; // I and Q
    put32(h + 24, uint32_t(std::lround(rate)));
    put32(h + 28, uint32_t(std::lround(rate)) * 4);
    h[32] = 4;
    h[34] = 16;
    std::memcpy(h + 36, "data", 4);
    put32(h + 40, 0xFFFFFFFFu - 44);
    if (m_file.write(h, sizeof(h)))
        return true;
    error = "Cannot write " + path;
    m_file.close();
    return false;
}

bool IqWavWriter::write(const std::complex<float>* x, size_t n)
{
    if (!m_file.isOpen() || m_bytes + n * 4 > 0xFFFFFF00u - 44)
        return false;
    m_buffer.resize(2 * n);
    const float* f = reinterpret_cast<const float*>(x);
    for (size_t i = 0; i < 2 * n; i++)
        m_buffer[i] = int16_t(std::lround(std::clamp(f[i], -1.0f, 1.0f) * 32767.0f));
    if (!m_file.write(m_buffer.data(), n * 4))
        return false;
    m_bytes += n * 4;
    return true;
}

void IqWavWriter::close()
{
    if (!m_file.isOpen())
        return;
    const uint32_t data = uint32_t(m_bytes.load());
    if (m_file.rewind()) {
        uint8_t h[44] = {};
        std::memcpy(h, "RIFF", 4);
        put32(h + 4, data + 36);
        std::memcpy(h + 8, "WAVEfmt ", 8);
        put32(h + 16, 16);
        h[20] = 1;
        h[22] = 2;
        put32(h + 24, uint32_t(std::lround(m_rate)));
        put32(h + 28, uint32_t(std::lround(m_rate)) * 4);
        h[32] = 4;
        h[34] = 16;
        std::memcpy(h + 36, "data", 4);
        put32(h + 40, data);
        m_file.write(h, sizeof(h));
    }
    m_file.close();
}

} // namespace sdr4atv
