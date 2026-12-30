// SPDX-License-Identifier: GPL-3.0-or-later
//
// Plays an IQ recording as if it came from a radio, in real time. The format
// follows the name of the file: .cs8 .iq (HackRF, SDR4ATV), .cu8 (rtl_sdr),
// .cs16, .cf32, or .wav (SDR++, SDR#, SDR4ATV), whose header gives the rate.
#pragma once

#include "../core/FileIo.h"
#include "RadioSource.h"

#include <mutex>
#include <thread>

namespace sdr4atv {

class IqFileSource final : public RadioSource
{
public:
    IqFileSource(std::string path, bool loop) : m_path(std::move(path)), m_loop(loop) {}
    ~IqFileSource() override { close(); }

    bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startRx(Samples handler, std::string& error) override;
    void stopRx() override;
    void close() override;
    double sampleRate() const override { return m_rate; }
    bool setFrequency(double) override { return true; }
    void setGain(double, double) override {}
    bool streaming() const override { return m_streaming; }
    uint64_t overruns() const override { return 0; }
    std::string notice() const override;
    bool isFile() const override { return true; }

private:
    enum class Format { S8, U8, S16, F32 };
    bool readWavHeader(std::string& error);
    bool rewind();
    void run();

    std::string m_path;
    bool m_loop;
    File m_file;
    Format m_format = Format::S8;
    bool m_wav = false;
    size_t m_dataStart = 0;
    double m_rate = 0.0;
    Samples m_handler;
    std::thread m_thread;
    std::atomic<bool> m_stop{ false }, m_streaming{ false };
    mutable std::mutex m_mutex;
    std::string m_notice;
};

// Records received samples as a 16-bit stereo WAV file (SDR++, SDR#...).
class IqWavWriter
{
public:
    ~IqWavWriter() { close(); }
    bool open(const std::string& path, double rate, std::string& error);
    // False once the file is full (4 GB) or cannot be written
    bool write(const std::complex<float>* x, size_t n);
    void close();
    bool isOpen() const { return m_file.isOpen(); }
    uint64_t bytes() const { return m_bytes; }

private:
    File m_file;
    std::vector<int16_t> m_buffer;
    double m_rate = 0.0;
    std::atomic<uint64_t> m_bytes{ 0 };
};

} // namespace sdr4atv
