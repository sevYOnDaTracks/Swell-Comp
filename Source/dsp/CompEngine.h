// Swell Comp — compression engine (audio thread side).
// One engine runs the six characters: each character is a ModelSpec (detector, static curve,
// release law, colour) fed into the same feed-forward core, so the plugin, the offline Analyze
// search and the tests all run exactly the same DSP.
// No allocation, lock or file access in process(): everything is sized in prepare().
#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <juce_core/juce_core.h>
#include "../SwellLang.h"

namespace swell::comp
{
inline constexpr int kMaxChannels = 2;
inline constexpr float kMaxLookaheadMs = 10.0f;

enum class Character { Clean = 0, FET, Opto, VCA, VariMu, Custom };
enum class Detector { Peak = 0, RMS };
enum class Curve { Hard = 0, Soft, Progressive, Rising };
enum class ReleaseLaw { Smooth = 0, Linear, FastFirst, Program };
enum class Colour { Clean = 0, FET, Opto, VCA, VariMu };

inline const juce::StringArray& characterNames()  { static const juce::StringArray s { "Clean", "FET", "Opto", "VCA", "Vari-Mu", "Custom" }; return s; }
inline const juce::StringArray& detectorNames()   { static const juce::StringArray s { "Peak", "RMS" }; return s; }
inline const juce::StringArray& curveNames()      { static const juce::StringArray s { "Hard", "Soft", "Progressive", "Rising" }; return s; }
inline const juce::StringArray& releaseLawNames() { static const juce::StringArray s { "Smooth", "Linear", "Fast-first", "Program" }; return s; }
inline const juce::StringArray& colourNames()     { static const juce::StringArray s { "Clean", "FET", "Opto", "VCA", "Vari-Mu" }; return s; }

// Displayed labels (English, French or Spanish). The *Names() above are the stable English keys used by the
// code and the tests; the choice parameters and the segmented buttons show these labels. Same order, same count.
// Character and colour names are model names: they stay as they are in every language.
inline const juce::StringArray& detectorLabels()
{
    static const juce::StringArray s = swell::tr ({ { "Peak", "Crête", "Pico" }, { "RMS", "RMS", "RMS" } });
    return s;
}
inline const juce::StringArray& curveLabels()
{
    static const juce::StringArray s = swell::tr ({ { "Hard", "Dure", "Dura" }, { "Soft", "Douce", "Suave" },
                                                    { "Progressive", "Progressive", "Progresiva" }, { "Rising", "Montante", "Creciente" } });
    return s;
}
inline const juce::StringArray& releaseLawLabels()
{
    static const juce::StringArray s = swell::tr ({ { "Smooth", "Douce", "Suave" }, { "Linear", "Linéaire", "Lineal" },
                                                    { "Fast-first", "Rapide-lente", "Rápida-lenta" }, { "Program", "Programme", "Programa" } });
    return s;
}

// The behaviour of one character. Custom builds its spec from the Custom parameters.
struct ModelSpec
{
    Detector detector = Detector::Peak;
    float rmsMs = 10.0f;          // RMS window (time constant), RMS detector only
    Curve curve = Curve::Hard;
    float minKneeDb = 0.0f;       // the knee never goes below this for the character
    ReleaseLaw release = ReleaseLaw::Smooth;
    Colour colour = Colour::Clean;
};

ModelSpec specFor (Character);    // the five fixed models (Custom returns Clean's spec)

struct Params
{
    float thresholdDb = -18.0f, ratio = 4.0f, attackMs = 10.0f, releaseMs = 120.0f;
    float kneeDb = 6.0f, makeupDb = 0.0f, drivePct = 0.0f, mix = 1.0f, outputDb = 0.0f;
    Character character = Character::Clean;
    ModelSpec custom;
    bool autoThreshold = false; float autoTargetDb = 3.0f;
    bool autoRelease = false;
    float scHpfHz = 20.0f, scLpfHz = 20000.0f;   // 20 Hz / 20 kHz = filter off
    bool extSidechain = false, listen = false;
    float lookaheadMs = 0.0f, stereoLink = 1.0f;
    bool bypass = false;
};

// One column of the scrolling history (≈128 per second).
struct HistoryFrame { float inDb, keyDb, outDb, grDb; };

// Single-producer / single-consumer frame queue (audio thread -> UI timer).
class HistoryFifo
{
public:
    static constexpr int capacity = 4096;
    void push (const HistoryFrame& f) noexcept
    {
        const int w = write.load (std::memory_order_relaxed);
        const int next = (w + 1) % capacity;
        if (next == read.load (std::memory_order_acquire)) return;   // UI not reading: drop
        frames[(size_t) w] = f;
        write.store (next, std::memory_order_release);
    }
    bool pop (HistoryFrame& f) noexcept
    {
        const int r = read.load (std::memory_order_relaxed);
        if (r == write.load (std::memory_order_acquire)) return false;
        f = frames[(size_t) r];
        read.store ((r + 1) % capacity, std::memory_order_release);
        return true;
    }
    void clear() noexcept { read.store (write.load()); }
private:
    std::array<HistoryFrame, capacity> frames {};
    std::atomic<int> write { 0 }, read { 0 };
};

// Static gain computer: gain reduction (dB, >= 0) for a detector level `over` dB above threshold.
float staticReduction (float overDb, float ratio, float kneeDb, Curve curve) noexcept;

class Engine
{
public:
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    // io: main channels (in place). sc: external key channels (may be null). grOut: optional per-sample
    // gain reduction in dB (max over channels), used by Analyze and the tests.
    void process (float* const* io, int numChannels, const float* const* sc, int numScChannels,
                  int numSamples, const Params&, float* grOut = nullptr) noexcept;

    int getLatencySamples() const noexcept { return latency; }
    static int latencyFor (float lookaheadMs, double sr) noexcept
    { return (int) std::lround (juce::jlimit (0.0f, kMaxLookaheadMs, lookaheadMs) * sr / 1000.0); }

    // Auto Threshold: the threshold really applied (dB), for the UI and the hand-over to manual.
    float getAppliedThreshold() const noexcept { return appliedThreshold.load (std::memory_order_relaxed); }
    // Any thread: the next block resumes Auto Threshold from this value (session recall, exact undo).
    // Set the parameters first, then call this: it is only kept if Auto Threshold is on in that block.
    void requestAppliedThreshold (float db) noexcept { requestedThr.store (db); requestPending.store (true); }
    // Set when Auto Threshold was switched off: the engine keeps the last applied threshold until the
    // message thread has copied it into the Threshold parameter and calls completeHandover().
    bool isHandoverPending() const noexcept { return handover.load(); }
    void completeHandover() noexcept { handover.store (false); }

    // Meters (latest block), read by the UI.
    float getGainReductionDb() const noexcept { return meterGr.load (std::memory_order_relaxed); }
    float getInputDb() const noexcept { return meterIn.load (std::memory_order_relaxed); }
    float getOutputDb() const noexcept { return meterOut.load (std::memory_order_relaxed); }
    bool isSidechainActive() const noexcept { return scActive.load (std::memory_order_relaxed); }

    HistoryFifo* history = nullptr;   // optional, owned by the processor

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        std::array<float, kMaxChannels> z1 {}, z2 {};
        bool active = false;
        void setHighPass (double f, double sr);
        void setLowPass (double f, double sr);
        float run (int c, float x) noexcept
        {
            const float y = b0 * x + z1[(size_t) c];
            z1[(size_t) c] = b1 * x - a1 * y + z2[(size_t) c];
            z2[(size_t) c] = b2 * x - a2 * y;
            return y;
        }
        void clear() { z1.fill (0); z2.fill (0); }
    };
    struct Smooth
    {
        float value = 0, coef = 0;
        void reset (float v) { value = v; }
        float next (float target) noexcept
        {
            value += (target - value) * coef;
            if (std::abs (target - value) < 1.0e-6f) value = target;   // lands exactly (Mix 0 % must null)
            return value;
        }
    };

    float timeCoef (float ms) const noexcept;           // one-pole coefficient, 63 % in `ms`
    float colour (float y, Colour, float drive, float gr) const noexcept;

    double sr = 48000.0;
    int maxBlock = 512, channels = 2, latency = 0;
    float hpfHz = -1, lpfHz = -1;
    Biquad hpf, lpf;

    // look-ahead delay (main and key)
    std::vector<float> delayMain[kMaxChannels], delayKey[kMaxChannels];
    int delaySize = 1, delayWrite = 0;

    // detector + gain state, per channel
    std::array<float, kMaxChannels> rmsState {}, gr {}, memory {}, holdValue {}, holdNext {}, holdLeft {};
    std::array<float, kMaxChannels> lastKey {}, sinceCrossing {}, period {};
    std::array<float, kMaxChannels> dcX {}, dcY {};

    Smooth thrS, ratioS, kneeS, makeupS, outS, mixS, bypassS;
    bool first = true;

    // auto threshold
    float autoThr = -18.0f, grAverage = 0, shortLevel = -120.0f, phraseLevel = -120.0f, sinceActive = 10.0f;
    bool useRequested = false, wasAuto = false;
    std::atomic<float> requestedThr { -18.0f };
    std::atomic<bool> requestPending { false };
    std::atomic<float> appliedThreshold { -18.0f };
    std::atomic<bool> handover { false };

    // history frame accumulation
    int frameLen = 375, frameCount = 0;
    float fIn = 0, fKey = 0, fOut = 0, fGr = 0;

    std::atomic<float> meterGr { 0 }, meterIn { -120 }, meterOut { -120 };
    std::atomic<bool> scActive { false };
};
} // namespace swell::comp
