// SPDX-License-Identifier: GPL-3.0-or-later
//
// Finds the OFDM channels in a stretch of spectrum. Their spectrum is a box:
// flat, with edges steeper than those of any other television signal, so that
// the edges give the width and the centre.
#pragma once

#include <complex>
#include <cstddef>
#include <memory>
#include <vector>

namespace sdr4atv {

class ChannelFinder
{
public:
    struct Channel {
        double centreHz = 0.0; // from the centre of the samples
        double widthHz = 0.0;  // nominal width of the channel
        double snrDb = 0.0;
    };

    ChannelFinder();
    ~ChannelFinder();
    // widths: the nominal widths to look for
    void configure(double sampleRate, std::vector<double> widths);
    void reset();
    // True when channels() is new, every 0.1 s or so
    bool feed(const std::complex<float>* x, size_t n);
    const std::vector<Channel>& channels() const { return m_channels; } // strongest first

private:
    void transform();
    void search();

    struct Fft;
    std::unique_ptr<Fft> m_fft;
    double m_rate = 0.0;
    std::vector<double> m_widths;
    int m_size = 0, m_wanted = 0, m_done = 0;
    size_t m_skip = 0, m_stride = 0;
    std::vector<std::complex<float>> m_part;
    std::vector<double> m_power, m_sum;
    std::vector<Channel> m_channels;
};

} // namespace sdr4atv
