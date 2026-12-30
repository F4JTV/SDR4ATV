// SPDX-License-Identifier: GPL-3.0-or-later
//
// Samples on their way from a radio (one thread writes) to the receiver (one
// thread reads). Neither waits for the other: when the receiver is too slow,
// samples are lost, and counted.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <complex>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <vector>

namespace sdr4atv {

class SampleRing
{
public:
    // seconds of samples at this rate, at least a million samples
    SampleRing(double rate, double seconds)
    {
        size_t n = size_t(1) << 20;
        while (double(n) < rate * seconds && n < (size_t(1) << 25))
            n <<= 1;
        m_data.resize(n);
    }

    size_t capacity() const { return m_data.size(); }
    size_t available() const { return m_written.load(std::memory_order_acquire) - m_read.load(std::memory_order_acquire); }
    uint64_t dropped() const { return m_dropped.load(std::memory_order_relaxed); }

    // Radio
    void write(const std::complex<float>* x, size_t n)
    {
        const size_t w = m_written.load(std::memory_order_relaxed);
        const size_t room = capacity() - (w - m_read.load(std::memory_order_acquire));
        const size_t take = std::min(n, room), at = w & (capacity() - 1), first = std::min(take, capacity() - at);
        std::copy(x, x + first, m_data.begin() + std::ptrdiff_t(at));
        std::copy(x + first, x + take, m_data.begin());
        {
            std::lock_guard<std::mutex> lk(m_mutex); // so that waitData() misses nothing
            m_written.store(w + take, std::memory_order_release);
        }
        m_arrived.notify_one();
        if (take < n)
            m_dropped.fetch_add(n - take, std::memory_order_relaxed);
    }

    // Receiver
    size_t read(std::complex<float>* x, size_t n)
    {
        const size_t r = m_read.load(std::memory_order_relaxed);
        const size_t take = std::min(n, available()), at = r & (capacity() - 1), first = std::min(take, capacity() - at);
        std::copy(m_data.begin() + std::ptrdiff_t(at), m_data.begin() + std::ptrdiff_t(at + first), x);
        std::copy(m_data.begin(), m_data.begin() + std::ptrdiff_t(take - first), x + first);
        m_read.store(r + take, std::memory_order_release);
        return take;
    }
    bool waitData(size_t n, std::chrono::milliseconds patience)
    {
        std::unique_lock<std::mutex> lk(m_mutex);
        return m_arrived.wait_for(lk, patience, [&] { return available() >= n; });
    }
    void clear() { skip(available()); }
    // Far behind: one clean gap is better than many small ones
    void dropBacklog()
    {
        const size_t n = available();
        if (n > capacity() / 2) {
            const size_t late = n - capacity() / 16;
            skip(late);
            m_dropped.fetch_add(late, std::memory_order_relaxed);
        }
    }

private:
    void skip(size_t n) { m_read.store(m_read.load(std::memory_order_relaxed) + n, std::memory_order_release); }

    std::vector<std::complex<float>> m_data;
    std::atomic<size_t> m_written{ 0 }, m_read{ 0 };
    std::atomic<uint64_t> m_dropped{ 0 };
    std::mutex m_mutex;
    std::condition_variable m_arrived;
};

} // namespace sdr4atv
