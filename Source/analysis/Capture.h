// Swell Comp — Analyze capture: the audio thread copies the useful part of the incoming signal
// (and the external key, if one is used) into buffers sized beforehand on the message thread.
// Lock-free: a single atomic state hands the buffers from one thread to the other.
#pragma once

#include <atomic>
#include <cmath>
#include <vector>
#include <algorithm>

namespace swell::comp
{
class Capture
{
public:
    enum State { Idle = 0, Capturing, Captured };

    static constexpr double targetSeconds = 10.0;   // useful signal wanted (8–12 s accepted)
    static constexpr double minSeconds = 8.0;
    static constexpr double maxSeconds = 12.0;

    // Message thread, while not capturing.
    void allocate (double sampleRate)
    {
        if (state.load() == Capturing) return;
        sr = sampleRate > 0 ? sampleRate : 48000.0;
        capacity = (int) std::ceil (sr * maxSeconds) + 8192;
        for (auto& b : main) b.assign ((size_t) capacity, 0.0f);
        for (auto& b : key) b.assign ((size_t) capacity, 0.0f);
    }

    // Message thread: start a fresh capture.
    void start (bool withKey)
    {
        if (capacity <= 0) return;
        written = 0; elapsed = 0; quietRun = 0; hasKey = withKey; channels = 1;
        state.store (Capturing, std::memory_order_release);
    }
    void cancel() { state.store (Idle, std::memory_order_release); }
    void consumed() { state.store (Idle, std::memory_order_release); }

    // Audio thread: called with the input before processing.
    void push (const float* const* in, int nCh, const float* const* sc, int nSc, int n) noexcept
    {
        if (state.load (std::memory_order_acquire) != Capturing || n <= 0) return;
        elapsed.store (elapsed.load (std::memory_order_relaxed) + n, std::memory_order_relaxed);
        float peak = 0, pow = 0;
        for (int c = 0; c < nCh; ++c)
            for (int i = 0; i < n; ++i) { const float v = in[c][i]; peak = std::max (peak, std::abs (v)); pow += v * v; }
        pow /= (float) std::max (1, n * nCh);
        const bool useful = peak > 0.00316f /* -50 dBFS */ && pow > 1.0e-6f /* -60 dBFS RMS */;
        int w = written.load (std::memory_order_relaxed);
        if (useful)
        {
            quietRun = 0;
            const int count = std::min (n, capacity - w);
            channels = std::max (channels, std::min (nCh, 2));
            for (int c = 0; c < 2; ++c)
            {
                const float* src = in[std::min (c, nCh - 1)];
                std::copy (src, src + count, main[(size_t) c].begin() + w);
                if (hasKey && sc != nullptr && nSc > 0)
                {
                    const float* k = sc[std::min (c, nSc - 1)];
                    std::copy (k, k + count, key[(size_t) c].begin() + w);
                }
            }
            w += count;
            written.store (w, std::memory_order_relaxed);
        }
        else quietRun += n;

        const bool full = w >= (int) (sr * targetSeconds) || w >= capacity - 1;
        const bool phraseEnded = w >= (int) (sr * minSeconds) && quietRun > (int) (sr * 2.0);
        if (full || phraseEnded) state.store (Captured, std::memory_order_release);
    }

    State getState() const noexcept { return (State) state.load (std::memory_order_acquire); }
    double usefulSeconds() const noexcept { return written.load (std::memory_order_relaxed) / sr; }
    double elapsedSeconds() const noexcept { return (double) elapsed.load (std::memory_order_relaxed) / sr; }
    double progress() const noexcept { return std::min (1.0, usefulSeconds() / targetSeconds); }

    // Valid once Captured (message / worker thread).
    int getNumSamples() const noexcept { return written.load(); }
    int getNumChannels() const noexcept { return channels; }
    bool keyCaptured() const noexcept { return hasKey; }
    const std::vector<float>& mainChannel (int c) const { return main[(size_t) c]; }
    const std::vector<float>& keyChannel (int c) const { return key[(size_t) c]; }
    double getSampleRate() const noexcept { return sr; }

private:
    std::atomic<int> state { Idle };
    std::atomic<int> written { 0 };
    std::atomic<long long> elapsed { 0 };
    int quietRun = 0, capacity = 0, channels = 1;
    bool hasKey = false;
    double sr = 48000.0;
    std::vector<float> main[2], key[2];
};
} // namespace swell::comp
