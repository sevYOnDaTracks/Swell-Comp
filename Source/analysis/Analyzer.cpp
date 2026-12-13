#include "Analyzer.h"
#include <algorithm>
#include <numeric>

namespace swell::comp
{
namespace
{
constexpr double kFrameMs = 10.0;

float toDb (double pow) { return (float) (10.0 * std::log10 (std::max (pow, 1.0e-14))); }

float percentile (std::vector<float> v, float q)
{
    if (v.empty()) return -120.0f;
    const size_t k = (size_t) juce::jlimit (0.0f, (float) (v.size() - 1), q * (float) (v.size() - 1));
    std::nth_element (v.begin(), v.begin() + (long) k, v.end());
    return v[k];
}

float stdDev (const std::vector<float>& v)
{
    if (v.size() < 2) return 0.0f;
    const double m = std::accumulate (v.begin(), v.end(), 0.0) / (double) v.size();
    double s = 0; for (float x : v) s += (x - m) * (x - m);
    return (float) std::sqrt (s / (double) (v.size() - 1));
}

// Frame analysis of the input, shared by every candidate.
struct Frames
{
    int len = 480, count = 0;
    std::vector<float> rmsDb, peakDb;     // per 10 ms frame (power mean over channels)
    std::vector<double> pow;               // linear power per frame
    std::vector<char> active;
    std::vector<int> onsets;               // frame index of each event
    std::vector<int> phraseStart;          // 400 ms windows (40 frames) that are active
    float activeRmsDb = -120;
};

Frames makeFrames (const std::vector<const float*>& ch, int n, double sr)
{
    Frames f;
    f.len = std::max (1, (int) std::lround (sr * kFrameMs / 1000.0));
    f.count = n / f.len;
    f.rmsDb.resize ((size_t) f.count); f.peakDb.resize ((size_t) f.count); f.pow.resize ((size_t) f.count); f.active.resize ((size_t) f.count);
    for (int j = 0; j < f.count; ++j)
    {
        double p = 0; float pk = 0;
        for (auto* c : ch)
            for (int i = j * f.len; i < (j + 1) * f.len; ++i) { p += (double) c[i] * c[i]; pk = std::max (pk, std::abs (c[i])); }
        p /= (double) (f.len * (int) ch.size());
        f.pow[(size_t) j] = p;
        f.rmsDb[(size_t) j] = toDb (p);
        f.peakDb[(size_t) j] = 20.0f * std::log10 (std::max (pk, 1.0e-7f));
    }
    const float top = percentile (f.peakDb, 0.95f);
    double activePow = 0; int activeCount = 0;
    for (int j = 0; j < f.count; ++j)
    {
        f.active[(size_t) j] = f.rmsDb[(size_t) j] > std::max (-60.0f, top - 40.0f);
        if (f.active[(size_t) j]) { activePow += f.pow[(size_t) j]; ++activeCount; }
    }
    f.activeRmsDb = toDb (activeCount > 0 ? activePow / activeCount : 0.0);

    // events: a jump of 8 dB above the quietest of the previous 50 ms, at least 60 ms apart
    int last = -100;
    for (int j = 5; j < f.count; ++j)
    {
        float lo = 1000.0f;
        for (int k = j - 5; k < j; ++k) lo = std::min (lo, f.rmsDb[(size_t) k]);
        if (f.active[(size_t) j] && f.rmsDb[(size_t) j] - lo > 8.0f && j - last >= 6)
        {
            f.onsets.push_back (j);
            last = j;
        }
    }
    for (int j = 0; j + 40 <= f.count; j += 20)
    {
        int a = 0; for (int k = j; k < j + 40; ++k) a += f.active[(size_t) k];
        if (a >= 30) f.phraseStart.push_back (j);
    }
    return f;
}

float phraseSpread (const Frames& f, const std::vector<float>& frameGr)
{
    std::vector<float> lv;
    for (int s : f.phraseStart)
    {
        double p = 0; int c = 0;
        for (int k = s; k < s + 40; ++k)
            if (f.active[(size_t) k])
            {
                const float g = frameGr.empty() ? 0.0f : frameGr[(size_t) k];
                p += f.pow[(size_t) k] * std::pow (10.0, -g / 10.0); ++c;
            }
        if (c > 0) lv.push_back (toDb (p / c));
    }
    return stdDev (lv);
}

struct Evaluator
{
    const std::vector<const float*>* main;
    const std::vector<const float*>* key;
    int n; double sr; Params base; const Frames* frames;
    float inPeakSpan = 0, inPunchRef = 0;

    Engine engine;
    std::vector<float> work[2], grBuf;

    void prepare()
    {
        const int nCh = (int) main->size();
        engine.prepare (sr, 512, nCh);
        for (int c = 0; c < nCh; ++c) work[c].resize ((size_t) n);
        grBuf.resize ((size_t) n);
    }

    void run (Candidate& cand)
    {
        const int nCh = (int) main->size();
        for (int c = 0; c < nCh; ++c) std::copy ((*main)[(size_t) c], (*main)[(size_t) c] + n, work[c].begin());
        Params p = base;
        p.thresholdDb = cand.threshold; p.ratio = cand.ratio; p.attackMs = cand.attack; p.releaseMs = cand.release;
        p.autoThreshold = false; p.autoRelease = false; p.mix = 1.0f; p.makeupDb = 0; p.outputDb = 0;
        p.bypass = false; p.listen = false;
        engine.reset();
        const int la = Engine::latencyFor (p.lookaheadMs, sr);
        for (int pos = 0; pos < n; pos += 512)
        {
            const int m = std::min (512, n - pos);
            float* io[2] { work[0].data() + pos, nCh > 1 ? work[1].data() + pos : nullptr };
            const float* sc[2] { nullptr, nullptr };
            int nSc = 0;
            if (! key->empty())
            {
                nSc = (int) key->size();
                for (int c = 0; c < nSc; ++c) sc[c] = (*key)[(size_t) c] + pos;
            }
            engine.process (io, nCh, sc, nSc, m, p, grBuf.data() + pos);
        }

        // GR per input frame (the output is late by the look-ahead: shift it back)
        const auto& f = *frames;
        std::vector<float> frameGr ((size_t) f.count, 0.0f), activeGr, frameMaxGr;
        double inPow = 0, outPow = 0;
        double ripple = 0; int rippleN = 0;
        float hp = 0, prev = 0;
        const float hpC = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 30.0 / sr);
        for (int j = 0; j < f.count; ++j)
        {
            double s = 0; float mx = 0;
            for (int i = j * f.len; i < (j + 1) * f.len; ++i)
            {
                const int k = std::min (n - 1, i + la);
                const float g = grBuf[(size_t) k];
                s += g; mx = std::max (mx, g);
                hp = hpC * (hp + g - prev); prev = g;   // GR movement faster than 30 Hz = ripple / distortion
                if (f.active[(size_t) j]) { ripple += (double) hp * hp; ++rippleN; }
            }
            frameGr[(size_t) j] = (float) (s / f.len);
            if (f.active[(size_t) j])
            {
                activeGr.push_back (frameGr[(size_t) j]);
                frameMaxGr.push_back (mx);
                inPow += f.pow[(size_t) j];
                outPow += f.pow[(size_t) j] * std::pow (10.0, -frameGr[(size_t) j] / 10.0);
            }
        }
        cand.grTypical = percentile (activeGr, 0.5f);
        cand.grMax = percentile (frameMaxGr, 0.995f);
        cand.grJitter = stdDev (activeGr);
        cand.ripple = rippleN > 0 ? (float) std::sqrt (ripple / rippleN) : 0.0f;
        cand.makeup = juce::jlimit (0.0f, 24.0f, toDb (inPow) - toDb (outPow));
        cand.spreadOut = phraseSpread (f, frameGr);

        // isolated peaks: frame peak p99.5 relative to the median frame RMS, before vs after
        std::vector<float> outPk, outRms;
        for (int j = 0; j < f.count; ++j)
            if (f.active[(size_t) j]) { outPk.push_back (f.peakDb[(size_t) j] - frameGr[(size_t) j]); outRms.push_back (f.rmsDb[(size_t) j] - frameGr[(size_t) j]); }
        cand.peakCut = inPeakSpan - (percentile (outPk, 0.995f) - percentile (outRms, 0.5f));

        // punch: (first 20 ms - body 40..100 ms) after each event, output minus input
        double d = 0; int dn = 0;
        for (int o : f.onsets)
        {
            if (o + 10 >= f.count) break;
            const float gT = 0.5f * (frameGr[(size_t) o] + frameGr[(size_t) o + 1]);
            float gB = 0; for (int k = o + 4; k < o + 10; ++k) gB += frameGr[(size_t) k]; gB /= 6.0f;
            d += (double) (gB - gT); ++dn;   // more reduction on the body than on the attack = punch kept
        }
        cand.punchDelta = dn > 0 ? (float) (d / dn) : 0.0f;
    }
};

// 0 inside [lo, hi], quadratic penalty outside (in units of `w`).
float band (float x, float lo, float hi, float w)
{
    if (x < lo) return -((lo - x) / w) * ((lo - x) / w);
    if (x > hi) return -((x - hi) / w) * ((x - hi) / w);
    return 0.0f;
}

float scoreFor (Intent intent, const Candidate& c, float spreadIn)
{
    const float evenness = spreadIn - c.spreadOut;
    const float rippleEx = std::max (0.0f, c.ripple - 0.15f) * 8.0f;
    switch (intent)
    {
        case Intent::Level:
            return 1.4f * evenness + band (c.grTypical, 3.0f, 6.0f, 1.2f) + band (c.grMax, 0.0f, 12.0f, 2.5f)
                   - rippleEx - 0.4f * std::max (0.0f, -c.punchDelta - 2.0f) - 0.4f * c.grJitter * 0.2f;
        case Intent::Punch:
            return 1.6f * c.punchDelta + band (c.grTypical, 2.0f, 5.0f, 1.2f) + band (c.grMax, 0.0f, 10.0f, 2.5f)
                   - rippleEx + 0.2f * evenness;
        case Intent::Glue:
            return 1.5f * band (c.grTypical, 1.0f, 2.5f, 0.6f) + band (c.grMax, 0.0f, 5.0f, 1.2f) - 1.2f * c.grJitter
                   - rippleEx + 0.3f * evenness - 0.4f * std::max (0.0f, -c.punchDelta - 1.0f) - std::max (0.0f, c.ratio - 4.0f) * 0.3f;
        case Intent::PeakControl:
        default:
            return 1.3f * c.peakCut + 2.0f * band (c.grTypical, 0.0f, 0.8f, 0.4f) + band (c.grMax, 3.0f, 10.0f, 2.0f) - rippleEx;
    }
}

juce::String fmt1 (float v) { return juce::String (v, 1); }

juce::String sentenceFor (Intent intent, const Candidate& c, const PassageStats& s)
{
    switch (intent)
    {
        case Intent::Level:
            return swell::tr ("Evens out the phrases: level spread drops from {a} to {b} dB with about {c} dB of steady reduction.",
                              "Égalise les phrases : l'écart de niveau passe de {a} à {b} dB, avec environ {c} dB de réduction stable.",
                              "Iguala las frases: la diferencia de nivel baja de {a} a {b} dB, con unos {c} dB de reducción estable.")
                .replace ("{a}", fmt1 (s.phraseSpreadDb)).replace ("{b}", fmt1 (c.spreadOut)).replace ("{c}", fmt1 (c.grTypical));
        case Intent::Punch:
            return swell::tr ("Lets the front of each hit through, then holds the body by about {c} dB.",
                              "Laisse passer l'attaque de chaque coup, puis tient le corps d'environ {c} dB.",
                              "Deja pasar el inicio de cada golpe y luego sujeta el cuerpo unos {c} dB.")
                .replace ("{c}", fmt1 (c.grTypical));
        case Intent::Glue:
            return swell::tr ("A light, steady {c} dB hold that ties the passage together without pumping.",
                              "Un maintien léger et stable de {c} dB qui soude le passage sans pompage.",
                              "Un control ligero y estable de {c} dB que une el pasaje sin bombeo.")
                .replace ("{c}", fmt1 (c.grTypical));
        case Intent::PeakControl:
        default:
            return swell::tr ("Leaves most of the passage untouched and catches isolated peaks by up to {m} dB.",
                              "Laisse l'essentiel du passage intact et rattrape les crêtes isolées jusqu'à {m} dB.",
                              "Deja casi todo el pasaje intacto y atrapa los picos aislados hasta {m} dB.")
                .replace ("{m}", fmt1 (c.grMax));
    }
}

std::vector<float> range (float lo, float hi, float step)
{
    std::vector<float> v;
    for (float x = lo; x <= hi + 0.01f; x += step) v.push_back (std::round (x * 10.0f) / 10.0f);
    return v;
}
} // namespace

//==============================================================================
PassageStats measurePassage (const std::vector<const float*>& ch, int n, double sr)
{
    PassageStats s;
    s.seconds = n / sr;
    if (n < 4800 || ch.empty()) return s;
    const auto f = makeFrames (ch, n, sr);
    std::vector<float> activePeaks;
    double pw = 0; int na = 0; float pk = -120.0f;
    for (int j = 0; j < f.count; ++j)
    {
        pk = std::max (pk, f.peakDb[(size_t) j]);
        if (f.active[(size_t) j]) { activePeaks.push_back (f.peakDb[(size_t) j]); pw += f.pow[(size_t) j]; ++na; }
    }
    s.activeSeconds = na * kFrameMs / 1000.0;
    s.peakDb = pk;
    s.rmsDb = toDb (na > 0 ? pw / na : 0.0);
    s.crestDb = s.peakDb - s.rmsDb;
    s.p10 = percentile (activePeaks, 0.10f); s.p50 = percentile (activePeaks, 0.50f);
    s.p90 = percentile (activePeaks, 0.90f); s.p99 = percentile (activePeaks, 0.99f);
    s.phraseSpreadDb = phraseSpread (f, {});
    s.transientsPerSecond = s.activeSeconds > 0 ? (float) (f.onsets.size() / s.activeSeconds) : 0.0f;

    std::vector<float> gaps, decays;
    for (size_t k = 1; k < f.onsets.size(); ++k) gaps.push_back ((float) ((f.onsets[k] - f.onsets[k - 1]) * kFrameMs));
    for (int o : f.onsets)
    {
        float top = f.rmsDb[(size_t) o]; int j = o;
        while (j + 1 < f.count && j < o + 3) { ++j; top = std::max (top, f.rmsDb[(size_t) j]); }
        int k = j;
        while (k + 1 < f.count && f.rmsDb[(size_t) k] > top - 10.0f && k < j + 200) ++k;
        decays.push_back ((float) ((k - j) * kFrameMs));
    }
    s.medianGapMs = gaps.empty() ? 0.0f : percentile (gaps, 0.5f);
    s.medianDecayMs = decays.empty() ? 0.0f : percentile (decays, 0.5f);
    return s;
}

AnalysisResult analysePassage (const std::vector<const float*>& main, const std::vector<const float*>& key,
                               int n, double sr, const Params& base, Intent intent,
                               std::atomic<float>* progress, std::atomic<bool>* cancel)
{
    AnalysisResult r;
    r.intent = intent;
    r.stats = measurePassage (main, n, sr);
    if (r.stats.activeSeconds < 4.0 || r.stats.rmsDb < -48.0f || r.stats.peakDb < -30.0f)
    {
        r.message = swell::tr ("Play a louder or longer passage", "Joue un passage plus fort ou plus long", "Toca un pasaje más fuerte o más largo");
        return r;
    }
    const auto frames = makeFrames (main, n, sr);
    const auto& s = r.stats;

    // candidate grid, relative to the measured levels of this passage
    std::vector<float> thr, ratio, att, rel;
    switch (intent)
    {
        case Intent::Level:       thr = range (s.p50 - 8, s.p90 + 1, 1.5f); ratio = { 2, 3, 4, 6 };       att = { 3, 10, 25 };     rel = { 80, 150, 300, 600 }; break;
        case Intent::Punch:       thr = range (s.p50 - 6, s.p90, 1.5f);     ratio = { 3, 4, 6, 8 };       att = { 10, 20, 35, 60 }; rel = { 40, 80, 150, 250 }; break;
        case Intent::Glue:        thr = range (s.p50 - 10, s.p90 - 2, 1.5f); ratio = { 1.5f, 2, 3, 4 };   att = { 10, 30, 50 };    rel = { 100, 200, 400, 800 }; break;
        case Intent::PeakControl: thr = range (s.p90 - 3, s.p99 + 1, 1.0f); ratio = { 4, 6, 10, 20 };     att = { 0.3f, 1, 3 };    rel = { 30, 60, 120, 250 }; break;
    }
    const float midAtt = att[att.size() / 2], midRel = rel[rel.size() / 2];

    const int workers = juce::jlimit (1, 6, (int) std::thread::hardware_concurrency() - 1);
    std::vector<std::unique_ptr<Evaluator>> evals;
    float inPeakSpan;
    {
        std::vector<float> pk, rm;
        for (int j = 0; j < frames.count; ++j)
            if (frames.active[(size_t) j]) { pk.push_back (frames.peakDb[(size_t) j]); rm.push_back (frames.rmsDb[(size_t) j]); }
        inPeakSpan = percentile (pk, 0.995f) - percentile (rm, 0.5f);
    }
    for (int w = 0; w < workers; ++w)
    {
        auto e = std::make_unique<Evaluator>();
        e->main = &main; e->key = &key; e->n = n; e->sr = sr; e->base = base; e->frames = &frames; e->inPeakSpan = inPeakSpan;
        e->prepare();
        evals.push_back (std::move (e));
    }

    const size_t plannedTotal = thr.size() * ratio.size() + 4 * att.size() * rel.size() + 6;
    std::atomic<int> done { 0 };
    auto runAll = [&] (std::vector<Candidate>& cands)
    {
        std::atomic<size_t> next { 0 };
        std::vector<std::thread> pool;
        for (int w = 0; w < workers; ++w)
            pool.emplace_back ([&, w]
            {
                for (size_t i = next++; i < cands.size(); i = next++)
                {
                    if (cancel != nullptr && cancel->load()) return;
                    evals[(size_t) w]->run (cands[i]);
                    cands[i].score = scoreFor (intent, cands[i], s.phraseSpreadDb);
                    const int d = ++done;
                    if (progress != nullptr) progress->store (std::min (1.0f, (float) d / (float) plannedTotal));
                }
            });
        for (auto& t : pool) t.join();
        std::sort (cands.begin(), cands.end(), [] (const Candidate& a, const Candidate& b) { return a.score > b.score; });
    };

    // 1. threshold x ratio at middle times
    std::vector<Candidate> stage1;
    for (float t : thr) for (float q : ratio) { Candidate c; c.threshold = t; c.ratio = q; c.attack = midAtt; c.release = midRel; stage1.push_back (c); }
    runAll (stage1);
    if (cancel != nullptr && cancel->load()) { r.message = swell::tr ("Cancelled", "Annulé", "Cancelado"); return r; }

    // 2. attack x release for the four best
    std::vector<Candidate> stage2;
    for (size_t k = 0; k < std::min<size_t> (4, stage1.size()); ++k)
        for (float a : att) for (float l : rel)
        { Candidate c = stage1[k]; c.attack = a; c.release = l; c.score = -1.0e9f; stage2.push_back (c); }
    runAll (stage2);
    if (cancel != nullptr && cancel->load()) { r.message = swell::tr ("Cancelled", "Annulé", "Cancelado"); return r; }

    // 3. fine threshold around the winner
    std::vector<Candidate> stage3 { stage2.front() };
    for (float d : { -1.0f, -0.5f, 0.5f, 1.0f })
    { Candidate c = stage2.front(); c.threshold += d; c.score = -1.0e9f; stage3.push_back (c); }
    runAll (stage3);

    r.best = stage3.front();
    r.evaluated = done.load();
    r.ok = true;
    r.sentence = sentenceFor (intent, r.best, s);
    if (progress != nullptr) progress->store (1.0f);
    return r;
}

//==============================================================================
void Analyzer::stopWorker()
{
    cancelFlag = true;
    if (worker.joinable()) worker.join();
    cancelFlag = false;
}

void Analyzer::begin (Capture& cap, Intent i, bool withKey)
{
    stopWorker();
    intent = i;
    result = {};
    searchProgress = 0;
    cap.start (withKey);
    state = Capturing;
}

void Analyzer::cancel (Capture& cap)
{
    cap.cancel();
    stopWorker();
    state = Idle;
}

float Analyzer::getProgress (const Capture& cap) const
{
    if (state == Capturing) return (float) cap.progress();
    if (state == Analysing) return searchProgress.load();
    return state == Done ? 1.0f : 0.0f;
}

Analyzer::State Analyzer::update (Capture& cap, const Params& base)
{
    if (state == Capturing)
    {
        if (cap.getState() == Capture::Captured)
        {
            copySamples = cap.getNumSamples();
            copyChannels = cap.getNumChannels();
            copyHasKey = cap.keyCaptured() && base.extSidechain;
            copySr = cap.getSampleRate();
            for (int c = 0; c < 2; ++c)
            {
                copyMain[c].assign (cap.mainChannel (c).begin(), cap.mainChannel (c).begin() + copySamples);
                if (copyHasKey) copyKey[c].assign (cap.keyChannel (c).begin(), cap.keyChannel (c).begin() + copySamples);
            }
            cap.consumed();
            state = Analysing;
            workerDone = false;
            searchProgress = 0;
            const Params p = base;
            const Intent in = intent;
            worker = std::thread ([this, p, in]
            {
                std::vector<const float*> m, k;
                for (int c = 0; c < copyChannels; ++c) m.push_back (copyMain[c].data());
                if (copyHasKey) for (int c = 0; c < 2; ++c) k.push_back (copyKey[c].data());
                pending = analysePassage (m, k, copySamples, copySr, p, in, &searchProgress, &cancelFlag);
                workerDone = true;
            });
        }
        else if (cap.elapsedSeconds() > captureTimeoutSeconds)
        {
            cap.cancel();
            result = {};
            result.intent = intent;
            result.message = swell::tr ("Play a louder or longer passage", "Joue un passage plus fort ou plus long", "Toca un pasaje más fuerte o más largo");
            state = Done;
        }
    }
    else if (state == Analysing && workerDone.load())
    {
        if (worker.joinable()) worker.join();
        result = pending;
        state = Done;
    }
    return state;
}
} // namespace swell::comp
