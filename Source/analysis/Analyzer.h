// Swell Comp — offline Analyze: statistics of a captured passage, then a search over
// Threshold / Ratio / Attack / Release run with the real Engine on worker threads, ranked by intent.
// Never runs on the audio thread.
#pragma once

#include "../dsp/CompEngine.h"
#include "Capture.h"
#include <thread>
#include <functional>

namespace swell::comp
{
enum class Intent { Level = 0, Punch, Glue, PeakControl };
inline const juce::StringArray& intentNames() { static const juce::StringArray s { "Level", "Punch", "Glue", "Peak Control" }; return s; }
// Displayed intent names (English, French or Spanish), same order as intentNames().
inline const juce::StringArray& intentLabels()
{
    static const juce::StringArray s = swell::tr ({ { "Level", "Niveau", "Nivel" }, { "Punch", "Punch", "Pegada" },
                                                    { "Glue", "Cohésion", "Cohesión" }, { "Peak Control", "Crêtes", "Picos" } });
    return s;
}

struct PassageStats
{
    double seconds = 0, activeSeconds = 0;
    float peakDb = -120, rmsDb = -120, crestDb = 0;
    float p10 = -120, p50 = -120, p90 = -120, p99 = -120;   // 10 ms frame peak levels over active frames
    float phraseSpreadDb = 0;                               // std-dev of 400 ms windows (active)
    float transientsPerSecond = 0;
    float medianGapMs = 0;                                  // median time between events
    float medianDecayMs = 0;                                // median time for an event to fall 10 dB
};

struct Candidate
{
    float threshold = -18, ratio = 4, attack = 10, release = 120;
    // measured on the capture with the real engine
    float grTypical = 0, grMax = 0, spreadOut = 0, peakCut = 0, punchDelta = 0, ripple = 0, grJitter = 0, makeup = 0;
    float score = -1.0e9f;
};

struct AnalysisResult
{
    bool ok = false;
    juce::String message;            // shown instead of a proposal when !ok
    Intent intent = Intent::Level;
    PassageStats stats;
    Candidate best;
    juce::String sentence;           // one short sentence on the expected result
    int evaluated = 0;
};

// Pure functions (also used by the tests).
PassageStats measurePassage (const std::vector<const float*>& channels, int numSamples, double sr);
AnalysisResult analysePassage (const std::vector<const float*>& main, const std::vector<const float*>& key,
                               int numSamples, double sr, const Params& base, Intent,
                               std::atomic<float>* progress = nullptr, std::atomic<bool>* cancel = nullptr);

// Message-thread controller: copy the capture, run the search on a background thread, publish the result.
class Analyzer
{
public:
    enum State { Idle = 0, Capturing, Analysing, Done };
    ~Analyzer() { stopWorker(); }

    void begin (Capture&, Intent, bool withKey);
    void cancel (Capture&);
    // Call regularly from the message thread (UI timer). Returns the current state.
    State update (Capture&, const Params& base);
    State getState() const noexcept { return state; }
    float getProgress (const Capture&) const;         // 0..1 for capture, then search
    const AnalysisResult& getResult() const noexcept { return result; }
    Intent getIntent() const noexcept { return intent; }
    void dismiss() { stopWorker(); state = Idle; }

    double captureTimeoutSeconds = 30.0;   // without enough useful signal: "Play a louder or longer passage"

private:
    void stopWorker();
    State state = Idle;
    Intent intent = Intent::Level;
    std::vector<float> copyMain[2], copyKey[2];
    int copyChannels = 1, copySamples = 0;
    bool copyHasKey = false;
    double copySr = 48000.0;
    std::thread worker;
    std::atomic<bool> workerDone { false }, cancelFlag { false };
    std::atomic<float> searchProgress { 0 };
    AnalysisResult pending, result;
};
} // namespace swell::comp
