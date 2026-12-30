// SPDX-License-Identifier: GPL-3.0-or-later
//
// Makes a transport stream (H.264 or MPEG-2, MP2) of a received analogue
// transmission, for the recording and for the network. On a thread of its own;
// pictures are left out when the computer cannot follow.
#pragma once

#include "../demod/Demodulator.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace sdr4atv {

class AnalogueEncoder
{
public:
    using Packets = std::function<void(const uint8_t* packets, size_t count)>; // on the thread of the encoder

    explicit AnalogueEncoder(Packets out);
    ~AnalogueEncoder(); // what is waiting still goes out

    // Never block
    void picture(const AnaloguePicture& p);
    void sound(const float* mono, size_t n, double time);
    // A file begins: the next picture does not need those before it
    void restart() { m_key = true; }

private:
    struct Item {
        AnaloguePicture picture;
        std::vector<float> sound;
        double time = 0.0;
    };
    struct Stream;
    void run();

    Packets m_out;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<Item> m_items;
    size_t m_pictures = 0; // among them
    bool m_stop = false;
    std::atomic<bool> m_key{ false };
    std::thread m_thread;
};

} // namespace sdr4atv
