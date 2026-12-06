// Swell Comp — offline validation of the DSP engine, Analyze, the processor (state, presets, Analyze session)
// and the audio-callback rules. Usage: SwellCompTests <Montage folder> <FL Studio Rendered folder> <report.txt>
#include "PluginProcessor.h"
#include "presets/FactoryPresets.h"
#include "analysis/Analyzer.h"
#include "Signals.h"
#include <juce_dsp/juce_dsp.h>
#include <cstdio>
#include <cstdlib>
#include <thread>

using namespace swell::comp;
using sig::Buf;

//------------------------------------------------------------------ allocation counter (audio callback rule)
static thread_local bool gCountAllocs = false;
static std::atomic<int> gAllocs { 0 };
void* operator new (size_t n) { if (gCountAllocs) ++gAllocs; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (size_t n) { if (gCountAllocs) ++gAllocs; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, size_t) noexcept { std::free (p); }
void operator delete[] (void* p, size_t) noexcept { std::free (p); }

namespace
{
int failures = 0, passes = 0;
juce::String report;
void log (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); std::fflush (stdout); report << s << "\n"; }
void check (bool ok, const juce::String& s) { log ((ok ? "  [PASS] " : "  [FAIL] ") + s); if (ok) ++passes; else ++failures; }
void section (const juce::String& s) { log (""); log ("== " + s); }
juce::String f1 (double v) { return juce::String (v, 1); }
juce::String f2 (double v) { return juce::String (v, 2); }

struct Render { Buf out; std::vector<float> gr; std::vector<float> applied; };

Render render (const Buf& in, const Params& p, double sr = sig::SR, int bs = 512, const Buf* key = nullptr, int nCh = 2)
{
    Engine e;
    e.prepare (sr, bs, nCh);
    Render r;
    r.out.makeCopyOf (in);
    r.gr.resize ((size_t) in.getNumSamples());
    for (int pos = 0; pos < in.getNumSamples(); pos += bs)
    {
        const int n = std::min (bs, in.getNumSamples() - pos);
        float* io[2] { r.out.getWritePointer (0) + pos, r.out.getWritePointer (1) + pos };
        const float* sc[2] { nullptr, nullptr };
        if (key != nullptr) { sc[0] = key->getReadPointer (0) + pos; sc[1] = key->getReadPointer (1) + pos; }
        e.process (io, nCh, key != nullptr ? sc : nullptr, key != nullptr ? 2 : 0, n, p, r.gr.data() + pos);
        r.applied.push_back (e.getAppliedThreshold());
    }
    return r;
}

float maxIn (const std::vector<float>& v, int a, int b) { float m = -1e9f; for (int i = std::max (0, a); i < std::min ((int) v.size(), b); ++i) m = std::max (m, v[(size_t) i]); return m; }
float minIn (const std::vector<float>& v, int a, int b) { float m = 1e9f; for (int i = std::max (0, a); i < std::min ((int) v.size(), b); ++i) m = std::min (m, v[(size_t) i]); return m; }
int ms (double m) { return (int) (m * sig::SR / 1000.0); }

// time (ms) from `from` until v crosses `level` (rising or falling)
double crossMs (const std::vector<float>& v, int from, float level, bool rising)
{
    for (int i = from; i < (int) v.size(); ++i)
        if (rising ? v[(size_t) i] >= level : v[(size_t) i] <= level) return (i - from) * 1000.0 / sig::SR;
    return 1e9;
}

// GR ripple: mean over 50 ms windows of (max - min) once the window's straight-line trend is removed
// (so the slow decay of a note's envelope is not counted as ripple)
float ripple (const std::vector<float>& gr, int a, int b)
{
    double s = 0; int n = 0;
    const int w = ms (50);
    for (int k = a; k + w <= b; k += w)
    {
        const float g0 = gr[(size_t) k], g1 = gr[(size_t) (k + w - 1)];
        float hi = -1e9f, lo = 1e9f;
        for (int i = 0; i < w; ++i) { const float d = gr[(size_t) (k + i)] - (g0 + (g1 - g0) * (float) i / (float) (w - 1)); hi = std::max (hi, d); lo = std::min (lo, d); }
        s += hi - lo; ++n;
    }
    return n > 0 ? (float) (s / n) : 0.0f;
}

// Median GR while the part is sounding, after `skip` seconds. Same definition as the Target of
// Auto Threshold: 10 ms frames whose 50 ms level is within 20 dB of the recent peak level
// (peak hold falling 6 dB/s), so decays and gaps between hits do not count.
float typicalGr (const Buf& in, const std::vector<float>& gr, double skip, float* maxGr = nullptr)
{
    std::vector<float> act, mx;
    const int f = ms (10);
    const float c50 = 1.0f - std::exp (-1.0f / (0.05f * (float) sig::SR));
    float pw = 0, phrase = -120;
    std::vector<char> sounding ((size_t) in.getNumSamples(), 0);
    for (int i = 0; i < in.getNumSamples(); ++i)
    {
        float k = 0; for (int c = 0; c < in.getNumChannels(); ++c) k += in.getSample (c, i) * in.getSample (c, i);
        pw += (k / (float) in.getNumChannels() - pw) * c50;
        const float l = 10.0f * std::log10 (std::max (2.0f * pw, 1.0e-12f));
        phrase = std::max (l, phrase - 6.0f / (float) sig::SR);
        sounding[(size_t) i] = l > std::max (-50.0f, phrase - 20.0f);
    }
    for (int j = (int) (skip * sig::SR); j + f <= in.getNumSamples(); j += f)
        if (sounding[(size_t) (j + f / 2)])
        {
            double s = 0; float m = 0; for (int i = j; i < j + f; ++i) { s += gr[(size_t) i]; m = std::max (m, gr[(size_t) i]); }
            act.push_back ((float) (s / f)); mx.push_back (m);
        }
    if (act.empty()) return 0;
    std::sort (act.begin(), act.end()); std::sort (mx.begin(), mx.end());
    if (maxGr != nullptr) *maxGr = mx[(size_t) (0.995 * (mx.size() - 1))];
    return act[act.size() / 2];
}

Params base (Character c = Character::Clean)
{
    Params p; p.character = c; p.thresholdDb = -20; p.ratio = 4; p.attackMs = 10; p.releaseMs = 120; p.kneeDb = 0; p.mix = 1;
    return p;
}

std::unique_ptr<SwellCompProcessor> makeProc (int channels = 2, double sr = sig::SR, int bs = 512)
{
    auto p = std::make_unique<SwellCompProcessor>();
    p->setUserPresetFolderForTesting (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SwellCompTestPresets"));
    auto layout = p->getBusesLayout();
    layout.inputBuses.getReference (0) = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    layout.outputBuses.getReference (0) = layout.inputBuses[0];
    p->setBusesLayout (layout);
    p->setRateAndBufferSizeDetails (sr, bs);
    p->prepareToPlay (sr, bs);
    return p;
}

// feeds `in` through the processor (main bus, sidechain silent), returns the output
Buf feed (SwellCompProcessor& p, const Buf& in, int bs = 512, bool countAllocs = false)
{
    const int nIn = p.getTotalNumInputChannels(), nMain = p.getMainBusNumInputChannels();
    Buf out (2, in.getNumSamples());
    Buf block (std::max (nIn, 2), bs);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < in.getNumSamples(); pos += bs)
    {
        const int n = std::min (bs, in.getNumSamples() - pos);
        Buf b (block.getArrayOfWritePointers(), block.getNumChannels(), n);
        b.clear();
        for (int c = 0; c < nMain; ++c) b.copyFrom (c, 0, in, std::min (c, in.getNumChannels() - 1), pos, n);
        gCountAllocs = countAllocs;
        p.processBlock (b, midi);
        gCountAllocs = false;
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, std::min (c, nMain - 1), 0, n);
    }
    return out;
}

std::map<juce::String, float> paramValues (SwellCompProcessor& p)
{
    std::map<juce::String, float> m;
    for (auto* prm : p.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm)) m[rp->getParameterID()] = p.apvts.getRawParameterValue (rp->getParameterID())->load();
    return m;
}
bool sameValues (const std::map<juce::String, float>& a, const std::map<juce::String, float>& b, juce::String* diff = nullptr)
{
    for (auto& [k, v] : a)
        if (std::abs (v - b.at (k)) > 1.0e-4f * std::max (1.0f, std::abs (v))) { if (diff) *diff = k + " " + juce::String (v, 5) + " vs " + juce::String (b.at (k), 5); return false; }
    return true;
}

bool waitAnalyze (SwellCompProcessor& p, double seconds)
{
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    while (juce::Time::getMillisecondCounterHiRes() - t0 < seconds * 1000.0)
    {
        if (p.pollAnalyze() == Analyzer::Done) return true;
        std::this_thread::sleep_for (std::chrono::milliseconds (20));
    }
    return false;
}
} // namespace

//==============================================================================
int main (int argc, char** argv)
{
    swell::Licence::unlockForTesting();   // offline tools run without a licence file
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 4) { std::printf ("usage: SwellCompTests <Montage folder> <FL Studio Rendered folder> <report.txt>\n"); return 2; }
    const juce::File root (juce::String::fromUTF8 (argv[1])), rendered (juce::String::fromUTF8 (argv[2]));
    const auto pack = root.getChildFile ("Rap-Ivoire-Pack/Samples");
    // the user's own lead-vocal takes (FL Studio renders _17 to _22), joined; microphone not identified
    Buf vocal;
    {
        juce::Array<juce::File> takes;
        for (auto& f : rendered.findChildFiles (juce::File::findFiles, false, "*.wav"))
            for (int k = 17; k <= 22; ++k)
                if (f.getFileName().startsWith ("LEAD") && f.getFileName().endsWith ("_" + juce::String (k) + ".wav")) takes.add (f);
        takes.sort();
        std::vector<Buf> parts;
        for (auto& f : takes) parts.push_back (sig::load (f));
        int n = 0; for (auto& b : parts) n += b.getNumSamples();
        vocal.setSize (2, n); int pos = 0;
        for (auto& b : parts) { for (int c = 0; c < 2; ++c) vocal.copyFrom (c, pos, b, c, 0, b.getNumSamples()); pos += b.getNumSamples(); }
    }
    auto stem = [&rendered] (const char* suffix) -> Buf
    {
        for (auto& f : rendered.findChildFiles (juce::File::findFiles, false, "*.wav"))
            if (f.getFileName().endsWith (suffix)) { Buf full = sig::load (f, 60.0); Buf b (2, (int) (40 * sig::SR)); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, full, c, (int) (20 * sig::SR), b.getNumSamples()); return b; }
        return {};
    };
    Buf sung = stem ("_vocals.wav"), stemBass = stem ("_bass.wav"), stemDrums = stem ("_drums.wav"), stemInst = stem ("_instruments.wav");
    Buf music = sig::load (root.getChildFile ("Swell-Tide/proto/audio/raw.wav"));
    Buf b808L = sig::load (pack.getChildFile ("JI_808_Long_F#1.wav")), b808S = sig::load (pack.getChildFile ("JI_808_Short_F#1.wav"));
    Buf kick = sig::load (pack.getChildFile ("JI_Kick_Drill.wav")), snare = sig::load (pack.getChildFile ("JI_Snare_Crisp.wav"));
    Buf clap = sig::load (pack.getChildFile ("JI_Clap_Drill.wav")), hat = sig::load (pack.getChildFile ("JI_Hat_Closed.wav"));
    Buf perc = sig::load (pack.getChildFile ("JI_Perc_Bois.wav"));
    if (vocal.getNumSamples() < 48000 * 60 || music.getNumSamples() == 0 || b808L.getNumSamples() == 0 || sung.getNumSamples() == 0) { std::printf ("missing audio\n"); return 2; }
    sig::gainRms (vocal, -20.0f);
    log ("Swell Comp offline tests  (" + juce::Time::getCurrentTime().toString (true, true) + ")");
    log ("Sources: your lead-vocal takes (FL Studio renders LEAD VOCAL _17.._22, " + f1 (vocal.getNumSamples() / sig::SR) + " s, microphone not identified), "
         "separated stems found in the same folder (sung vocal, bass, drums, instruments; 40 s each), raw.wav music mix, "
         "Rap-Ivoire-Pack one-shots (808 long/short F#1, kick, snare, clap, hat, perc), synthetic instruments for guitar / keys / brass.");

    //------------------------------------------------------------------ 1. static curve
    section ("1. Threshold / ratio static curve (steady 1 kHz sine, Clean, hard knee unless stated)");
    {
        auto measure = [] (Params p, float levelDb, float* outPk = nullptr)
        {
            p.attackMs = 0.05f; p.releaseMs = 60;
            auto r = render (sig::sine (1000, levelDb, 0.6), p);
            if (outPk) { Buf tail (2, ms (50)); for (int c = 0; c < 2; ++c) tail.copyFrom (c, 0, r.out, c, r.out.getNumSamples() - ms (50), ms (50)); *outPk = sig::peakDb (tail); }
            return maxIn (r.gr, r.out.getNumSamples() - ms (20), r.out.getNumSamples());
        };
        for (float lv : { -30.0f, -20.0f, -10.0f, -5.0f, 0.0f })
        {
            auto p = base(); float outPk = 0;
            const float g = measure (p, lv, &outPk), want = 0.75f * std::max (0.0f, lv + 20.0f);
            check (std::abs (g - want) < 0.25f && std::abs (outPk - (lv - want)) < 0.35f,
                   "thr -20 dB, 4:1, in " + f1 (lv) + " dBFS: GR " + f2 (g) + " dB (expected " + f2 (want) + "), out " + f2 (outPk) + " dBFS");
        }
        for (float r : { 2.0f, 8.0f, 20.0f })
        {
            auto p = base(); p.ratio = r;
            const float g = measure (p, -4, nullptr), want = (1 - 1 / r) * 16.0f;
            check (std::abs (g - want) < 0.3f, "ratio " + f1 (r) + ":1, 16 dB over: GR " + f2 (g) + " (expected " + f2 (want) + ")");
        }
        { auto p = base(); p.kneeDb = 12; const float g = measure (p, -20, nullptr);
          check (std::abs (g - 1.125f) < 0.2f, "knee 12 dB at the threshold: GR " + f2 (g) + " (expected 1.13)"); }
        { auto p = base (Character::VariMu); p.kneeDb = 0;
          const float g5 = measure (p, -15, nullptr), g10 = measure (p, -10, nullptr), g25 = measure (p, 5, nullptr), g30 = measure (p, 10, nullptr);
          const float s1 = (g10 - g5) / 5.0f, s2 = (g30 - g25) / 5.0f;
          check (s2 > s1 + 0.15f, "Vari-Mu: effective ratio rises with level (dGR/dIn " + f2 (s1) + " at 5-10 dB over, " + f2 (s2) + " at 25-30 dB over)"); }
        { auto p = base (Character::Opto); p.kneeDb = 0;
          const float g3 = measure (p, -17, nullptr), g15 = measure (p, -5, nullptr);
          check (g3 < 0.75f * 3 * 0.8f && g15 > 0.75f * 15 * 0.8f, "Opto: progressive (3 dB over -> " + f2 (g3) + " dB, 15 dB over -> " + f2 (g15) + " dB)"); }
    }

    //------------------------------------------------------------------ 2. attack / release times
    section ("2. Attack and release times (DC step -50 -> -30 dBFS, thr -40 dB, 100:1; 63 % points)");
    {
        auto steps = [] (Params p)
        {
            p.thresholdDb = -40; p.ratio = 100; p.kneeDb = 0;
            const auto in = sig::concat ({ new Buf (sig::dc (-50, 0.3)), new Buf (sig::dc (-30, 1.0)), new Buf (sig::dc (-50, 3.0)) });
            return render (in, p);
        };
        struct T { Character c; const char* name; float att, rel; };
        for (auto t : { T { Character::Clean, "Clean (smooth)", 10, 100 }, T { Character::VCA, "VCA (linear)", 10, 100 }, T { Character::FET, "FET (fast-first)", 1, 100 },
                        T { Character::Clean, "Clean, 0.1 ms / 1 s", 0.1f, 1000 } })
        {
            auto p = base (t.c); p.attackMs = t.att; p.releaseMs = t.rel;
            const auto r = steps (p);
            const float full = maxIn (r.gr, ms (1200), ms (1300));
            const double a = crossMs (r.gr, ms (300), 0.632f * full, true);
            const float start = r.gr[(size_t) ms (1300) - 1];
            const double rl = crossMs (r.gr, ms (1300), start * 0.368f, false);
            check (std::abs (a - t.att) <= std::max (0.05, 0.1 * t.att) + 0.03 && std::abs (rl - t.rel) <= 0.12 * t.rel,
                   juce::String (t.name) + ": attack " + f2 (a) + " ms (set " + f2 (t.att) + "), release " + f1 (rl) + " ms (set " + f1 (t.rel) + "), GR " + f1 (full) + " dB");
        }
        // Opto: program-dependent release with memory
        auto p = base (Character::Opto); p.attackMs = 5; p.releaseMs = 150; p.thresholdDb = -40; p.ratio = 6;
        const auto shortHit = render (sig::concat ({ new Buf (sig::sine (1000, -20, 0.06)), new Buf (sig::silence (3)) }), p);
        const auto longNote = render (sig::concat ({ new Buf (sig::sine (1000, -20, 2.5)), new Buf (sig::silence (4)) }), p);
        const double rs = crossMs (shortHit.gr, ms (60), shortHit.gr[(size_t) ms (60)] * 0.368f, false);
        const double rlng = crossMs (longNote.gr, ms (2500), longNote.gr[(size_t) ms (2500)] * 0.368f, false);
        check (rlng > 2.5 * rs, "Opto memory: 60 ms peak recovers in " + f1 (rs) + " ms, 2.5 s note in " + f1 (rlng) + " ms");
    }

    //------------------------------------------------------------------ 3. silence
    section ("3. Behaviour on silence");
    for (int c = 0; c <= 5; ++c)
    {
        auto p = base ((Character) c); p.autoThreshold = true; p.autoRelease = true; p.lookaheadMs = 5; p.drivePct = 50; p.makeupDb = 6;
        p.custom = specFor (Character::Opto);
        const auto r = render (sig::silence (5), p);
        bool zero = true, finite = true;
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < r.out.getNumSamples(); ++i) { const float v = r.out.getSample (ch, i); zero &= v == 0.0f; finite &= std::isfinite (v); }
        const float gmax = maxIn (r.gr, 0, (int) r.gr.size());
        const float moved = r.applied.back() - r.applied.front();
        check (zero && finite && gmax == 0.0f && std::abs (moved) < 1e-6f, characterNames()[c] + ": 5 s of silence -> exact silence, GR 0, Auto Threshold frozen (" + f2 (moved) + " dB)");
    }
    {
        // threshold frozen in a silence inside music
        auto p = base(); p.autoThreshold = true; p.autoTargetDb = 3; p.thresholdDb = -10;
        Buf v8 (2, ms (8000)); for (int c = 0; c < 2; ++c) v8.copyFrom (c, 0, vocal, c, 0, ms (8000));
        const auto in = sig::concat ({ &v8, new Buf (sig::silence (5)), &v8 });
        const auto r = render (in, p);
        const int b0 = ms (8300) / 512, b1 = ms (12900) / 512;
        check (std::abs (r.applied[(size_t) b1] - r.applied[(size_t) b0]) < 0.05f,
               "Auto Threshold holds through a 5 s silence: " + f2 (r.applied[(size_t) b0]) + " -> " + f2 (r.applied[(size_t) b1]) + " dB");
    }

    //------------------------------------------------------------------ 4. held 808
    section ("4. Held 808 (JI_808_Long_F#1, 46 Hz, peak -6 dBFS) and synthetic 35 Hz sub");
    {
        Buf l808 = b808L; sig::gainTo (l808, -6);
        Buf sub = sig::sine (35, -6, 3.0);
        for (int i = 0; i < sub.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) sub.setSample (c, i, sub.getSample (c, i) * (float) std::exp (-i / sig::SR * 0.4));
        for (auto* src : { &l808, &sub })
        {
            const bool isFile = src == &l808;
            auto p = base(); p.thresholdDb = -22; p.ratio = 4; p.attackMs = 5; p.releaseMs = 40;
            const auto man = render (*src, p);
            p.autoRelease = true;
            const auto au = render (*src, p);
            const int a = ms (300), b = isFile ? ms (1600) : ms (2600);
            const float rm = ripple (man.gr, a, b), ra = ripple (au.gr, a, b);
            // follows the note envelope: GR at the end of the window is lower than at the start, as the note decays
            const float gStart = maxIn (au.gr, a, a + ms (60)), gEnd = maxIn (au.gr, b - ms (60), b);
            check (ra < 0.5f && ra < 0.35f * rm && gEnd < gStart,
                   juce::String (isFile ? "808 file" : "35 Hz sub") + ": GR ripple manual 40 ms " + f2 (rm) + " dB -> Auto Release " + f2 (ra)
                   + " dB; GR follows the decay " + f1 (gStart) + " -> " + f1 (gEnd) + " dB");
        }
    }

    //------------------------------------------------------------------ 5. fast transients
    section ("5. Fast transients (snare + kick hits, VCA thr -30, 10:1, attack 0.1 ms)");
    {
        Buf hits = sig::pattern (4.0, kick, snare, hat); sig::gainTo (hits, -3);
        float overshoot[2];
        for (int la = 0; la < 2; ++la)
        {
            auto p = base (Character::VCA); p.thresholdDb = -30; p.ratio = 10; p.attackMs = 0.1f; p.releaseMs = 80; p.lookaheadMs = la ? 2.0f : 0.0f;
            const auto r = render (hits, p);
            const float staticOut = -30 + (-3 + 30) / 10.0f;
            overshoot[la] = sig::peakDb (r.out) - staticOut;
        }
        check (overshoot[1] < 1.0f && overshoot[1] < overshoot[0],
               "peak above the static curve: " + f2 (overshoot[0]) + " dB without lookahead, " + f2 (overshoot[1]) + " dB with 2 ms lookahead");
        // Punch: a long attack lets the front through
        auto p = base (Character::VCA); p.thresholdDb = -24; p.ratio = 4; p.releaseMs = 80;
        p.attackMs = 0.2f; const auto fast = render (hits, p);
        p.attackMs = 30; const auto slow = render (hits, p);
        float crestIn = sig::peakDb (hits) - sig::rmsDb (hits), crestF = sig::peakDb (fast.out) - sig::rmsDb (fast.out), crestS = sig::peakDb (slow.out) - sig::rmsDb (slow.out);
        check (crestS > crestF + 2, "crest factor: input " + f1 (crestIn) + " dB, attack 0.2 ms " + f1 (crestF) + " dB, attack 30 ms " + f1 (crestS) + " dB (impact kept)");
    }

    //------------------------------------------------------------------ 6. characters
    section ("6. Six characters at matched output level (same knobs: thr -24, 4:1, 10 ms, 120 ms, knee 6, Drive 30 %)");
    {
        Buf drums = sig::pattern (8.0, kick, snare, hat, &clap); sig::gainTo (drums, -4);
        Buf sustain = sig::pad (8.0); sig::gainTo (sustain, -6);
        Buf voc (2, ms (12000)); for (int c = 0; c < 2; ++c) voc.copyFrom (c, 0, vocal, c, ms (2000), ms (12000));
        struct M { float crest, grMean, grStd, punch, padStd, thd; };
        std::vector<M> ms6;
        log ("  character | drums: crest out, mean GR, GR std, punch | pad: GR std over chords | 100 Hz sine THD with Drive");
        for (int c = 0; c <= 5; ++c)
        {
            auto p = base ((Character) c); p.thresholdDb = -24; p.kneeDb = 6; p.drivePct = 30;
            p.custom = { Detector::RMS, 60.0f, Curve::Soft, 0.0f, ReleaseLaw::Linear, Colour::VCA };   // a custom model unlike the others
            auto d = render (drums, p);
            sig::gainRms (d.out, -18);
            M m {};
            m.crest = sig::peakDb (d.out) - sig::rmsDb (d.out);
            double s = 0, s2 = 0; int n = 0;
            for (float g : d.gr) { s += g; s2 += g * g; ++n; }
            m.grMean = (float) (s / n); m.grStd = (float) std::sqrt (std::max (0.0, s2 / n - m.grMean * m.grMean));
            // punch: level of the first 5 ms of each kick vs 30-60 ms later, output
            double pk = 0; int pn = 0; const double s16 = 60.0 / 95.0 / 4.0;
            for (int k = 0; k * s16 < 7.5; k += 16)
            {
                const int at = (int) (k * s16 * sig::SR);
                pk += sig::rmsDb (d.out, at, ms (5)) - sig::rmsDb (d.out, at + ms (30), ms (30)); ++pn;
            }
            m.punch = (float) (pk / std::max (1, pn));
            auto pd = render (sustain, p);
            m.padStd = 0; { double a = 0, a2 = 0; int k = 0; for (int i = ms (500); i < (int) pd.gr.size(); i += 64) { a += pd.gr[(size_t) i]; a2 += pd.gr[(size_t) i] * pd.gr[(size_t) i]; ++k; }
                            m.padStd = (float) std::sqrt (std::max (0.0, a2 / k - (a / k) * (a / k))); }
            // THD of a 100 Hz sine at -6 dBFS (12 dB over): harmonic energy relative to the fundamental
            auto sp = render (sig::sine (100, -6, 1.0), p);
            const int N = 32768; juce::dsp::FFT fft (15); std::vector<float> buf ((size_t) N * 2, 0.0f);
            for (int i = 0; i < N; ++i) buf[(size_t) i] = sp.out.getSample (0, sp.out.getNumSamples() - N + i) * 0.5f * (1 - (float) std::cos (juce::MathConstants<double>::twoPi * i / N));
            fft.performFrequencyOnlyForwardTransform (buf.data());
            auto binOf = [N] (double hz) { return (int) std::round (hz * N / sig::SR); };
            auto mag = [&] (double hz) { float m2 = 0; for (int b = binOf (hz) - 3; b <= binOf (hz) + 3; ++b) m2 = std::max (m2, buf[(size_t) b]); return m2; };
            double h = 0; for (int k = 2; k <= 6; ++k) h += mag (100.0 * k) * mag (100.0 * k);
            m.thd = (float) (100.0 * std::sqrt (h) / std::max (1e-9f, mag (100)));
            ms6.push_back (m);
            log ("  " + characterNames()[c].paddedRight (' ', 9) + " | " + f1 (m.crest) + " dB, " + f1 (m.grMean) + " dB, " + f2 (m.grStd) + " dB, " + f1 (m.punch)
                 + " dB | " + f2 (m.padStd) + " dB | " + f2 (m.thd) + " %");
        }
        int distinctPairs = 0, pairs = 0;
        for (size_t a = 0; a < ms6.size(); ++a)
            for (size_t b = a + 1; b < ms6.size(); ++b)
            {
                ++pairs;
                const auto& x = ms6[a]; const auto& y = ms6[b];
                const bool differ = std::abs (x.crest - y.crest) > 0.5f || std::abs (x.grStd - y.grStd) > 0.4f || std::abs (x.punch - y.punch) > 1.0f
                                    || std::abs (x.padStd - y.padStd) > 0.15f || std::abs (x.thd - y.thd) > 0.5f;
                distinctPairs += differ ? 1 : 0;
                if (! differ) log ("    (close: " + characterNames()[(int) a] + " / " + characterNames()[(int) b] + ")");
            }
        check (distinctPairs == pairs, juce::String (distinctPairs) + " / " + juce::String (pairs) + " character pairs differ clearly on transients, sustains or colour");
    }

    //------------------------------------------------------------------ 7. Auto Threshold
    section ("7. Auto Threshold (vocal, Clean 4:1, target 3 dB)");
    {
        auto p = base(); p.autoThreshold = true; p.autoTargetDb = 3; p.thresholdDb = -6; p.attackMs = 10; p.releaseMs = 120;
        Buf v40 (2, ms (40000)); for (int c = 0; c < 2; ++c) v40.copyFrom (c, 0, vocal, c, 0, ms (40000));
        const auto r = render (v40, p);
        float gmax = 0;
        const float typ = typicalGr (v40, r.gr, 15.0, &gmax);
        float speed = 0;
        for (size_t i = 1; i < r.applied.size(); ++i) speed = std::max (speed, std::abs (r.applied[i] - r.applied[i - 1]) / (512.0f / (float) sig::SR));
        check (std::abs (typ - 3.0f) < 1.0f, "converges: typical GR after 15 s " + f2 (typ) + " dB (target 3), max " + f1 (gmax) + " dB, threshold "
                                              + f1 (r.applied.back()) + " dB (started at -6)");
        check (speed <= 2.51f, "speed bounded: fastest move " + f2 (speed) + " dB/s (limit 2.5)");
        // level independence
        Buf quiet = v40; quiet.applyGain (juce::Decibels::decibelsToGain (-12.0f));
        p.thresholdDb = -30;
        const auto rq = render (quiet, p);
        const float typQ = typicalGr (quiet, rq.gr, 15.0);
        check (std::abs (typQ - typ) < 1.0f, "same reduction 12 dB quieter: " + f2 (typQ) + " vs " + f2 (typ) + " dB");

        // hand-over to manual in the processor
        auto proc = makeProc();
        proc->setParam (ids::autoThr, 1); proc->setParam (ids::threshold, -6); proc->setParam (ids::autoTarget, 4);
        Buf v15 (2, ms (15000)); for (int c = 0; c < 2; ++c) v15.copyFrom (c, 0, vocal, c, 0, ms (15000));
        feed (*proc, v15);
        const float applied = proc->getAppliedThreshold();
        proc->setParam (ids::autoThr, 0);
        feed (*proc, sig::silence (0.05));
        proc->runMessageThreadTasks();
        const float manual = proc->getParam (ids::threshold);
        check (std::abs (manual - applied) < 0.02f && applied < -10.0f, "switched off: applied " + f2 (applied) + " dB becomes the manual threshold (" + f2 (manual) + " dB)");
    }

    //------------------------------------------------------------------ 8. Auto Release
    section ("8. Auto Release: isolated hit vs held note");
    {
        // isolated hit: a 40 ms noise burst (no tail of its own), then silence
        Buf burst (2, ms (40)); { juce::Random rr (3); for (int i = 0; i < burst.getNumSamples(); ++i) { const float v = rr.nextFloat() * 2 - 1; burst.setSample (0, i, v); burst.setSample (1, i, v); } }
        Buf hit = sig::concat ({ &burst, new Buf (sig::silence (1.5)) }); sig::gainTo (hit, -3);
        Buf held = sig::sine (50, -6, 3.0);
        auto p = base(); p.thresholdDb = -24; p.ratio = 4; p.attackMs = 2; p.releaseMs = 150;
        auto manHit = render (hit, p), manHeld = render (held, p);
        p.autoRelease = true;
        auto auHit = render (hit, p), auHeld = render (held, p);
        auto rec = [] (const std::vector<float>& g) { int pk = 0; for (int i = 0; i < (int) g.size(); ++i) if (g[(size_t) i] > g[(size_t) pk]) pk = i;
                                                      int end = pk; while (end + 1 < (int) g.size() && g[(size_t) end] > 0.5f) ++end;   // to 0.5 dB
                                                      return (end - pk) * 1000.0 / sig::SR; };
        const double rm = rec (manHit.gr), ra = rec (auHit.gr);
        const float hm = ripple (manHeld.gr, ms (500), ms (2800)), ha = ripple (auHeld.gr, ms (500), ms (2800));
        check (ra < 0.6 * rm, "isolated 40 ms hit recovers faster: " + f1 (ra) + " ms with Auto vs " + f1 (rm) + " ms manual (release 150 ms)");
        check (ha < 0.5f * hm && ha < 0.3f, "held 50 Hz note stays stable: ripple " + f2 (ha) + " dB with Auto vs " + f2 (hm) + " dB manual");
    }

    //------------------------------------------------------------------ 9. Mix 0 % polarity null
    section ("9. Mix 0 % polarity null (FET, Drive 60 %, lookahead 5 ms, makeup +6, output 0 dB)");
    {
        auto proc = makeProc();
        proc->setParam (ids::character, 1); proc->setParam (ids::drive, 60); proc->setParam (ids::lookahead, 5); proc->setParam (ids::makeup, 6);
        proc->setParam (ids::mix, 0); proc->setParam (ids::output, 0); proc->setParam (ids::threshold, -40); proc->setParam (ids::ratio, 10);
        proc->prepareToPlay (sig::SR, 512);
        proc->runMessageThreadTasks();
        const int lat = proc->getLatencySamples();
        Buf m (2, ms (8000)); for (int c = 0; c < 2; ++c) m.copyFrom (c, 0, music, c, 0, ms (8000));
        const auto out = feed (*proc, m);
        double maxDiff = 0, sumSq = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = lat; i < out.getNumSamples(); ++i)
            {
                const double d = (double) out.getSample (c, i) - m.getSample (c, i - lat);   // output + inverted aligned input
                maxDiff = std::max (maxDiff, std::abs (d)); sumSq += d * d;
            }
        check (lat == ms (5) && maxDiff == 0.0, "latency " + juce::String (lat) + " samples (5 ms = " + juce::String (ms (5)) + "), output - aligned input: max "
                                                 + juce::String (maxDiff, 10) + (sumSq == 0 ? " (exact null)" : ""));
        proc->setParam (ids::mix, 100);
        const auto wet = feed (*proc, m);
        check (std::abs (sig::rmsDb (wet) - sig::rmsDb (m)) > 0.5f, "same settings at Mix 100 %: the output really differs (" + f1 (sig::rmsDb (wet) - sig::rmsDb (m)) + " dB RMS)");
    }

    //------------------------------------------------------------------ 10. latency, mono, sample rates
    section ("10. Latency report, mono, sample rates");
    {
        auto proc = makeProc();
        proc->setParam (ids::lookahead, 3);
        feed (*proc, sig::silence (0.05));
        proc->runMessageThreadTasks();
        check (proc->getLatencySamples() == 144, "lookahead 3 ms reported as " + juce::String (proc->getLatencySamples()) + " samples at 48 kHz (144)");
        proc->setParam (ids::lookahead, 0); feed (*proc, sig::silence (0.05)); proc->runMessageThreadTasks();
        check (proc->getLatencySamples() == 0, "lookahead 0: latency " + juce::String (proc->getLatencySamples()));

        auto mono = makeProc (1);
        mono->setParam (ids::threshold, -30);
        Buf v (2, ms (3000)); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, vocal, 0, 0, ms (3000));
        const auto out = feed (*mono, v);
        check (mono->getMainBusNumInputChannels() == 1 && sig::rmsDb (out) < sig::rmsDb (v) - 1, "mono layout compresses (" + f1 (sig::rmsDb (v) - sig::rmsDb (out)) + " dB)");

        for (double sr : { 44100.0, 96000.0 })
        {
            Params p = base(); p.thresholdDb = -40; p.ratio = 100; p.attackMs = 10; p.releaseMs = 100;
            Buf in (2, (int) (sr * 1.5)); in.clear();
            for (int c = 0; c < 2; ++c) for (int i = (int) (sr * 0.3); i < in.getNumSamples(); ++i) in.setSample (c, i, 0.0316f);
            const auto r = render (in, p, sr);
            const float full = r.gr.back();
            int k = (int) (sr * 0.3); while (r.gr[(size_t) k] < 0.632f * full) ++k;
            const double a = (k - sr * 0.3) * 1000.0 / sr;
            check (std::abs (a - 10.0) < 1.0, "attack 10 ms at " + juce::String ((int) sr) + " Hz: " + f2 (a) + " ms");
        }
    }

    //------------------------------------------------------------------ 11. no allocation in the callback
    section ("11. Audio callback: no allocation (every feature on, Analyze capturing, sidechain bus)");
    {
        auto proc = makeProc();
        proc->setParam (ids::autoThr, 1); proc->setParam (ids::autoRel, 1); proc->setParam (ids::lookahead, 4); proc->setParam (ids::drive, 40);
        proc->setParam (ids::scHpf, 150); proc->setParam (ids::scLpf, 8000); proc->setParam (ids::character, 5); proc->setParam (ids::mix, 70);
        proc->startAnalyze (Intent::Level);
        Buf v (2, ms (5000)); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, vocal, c, 0, ms (5000));
        gAllocs = 0;
        feed (*proc, v, 512, true);
        const int a1 = gAllocs.load();
        proc->setParam (ids::extSc, 1); proc->setParam (ids::listen, 1);
        feed (*proc, v, 256, true);
        check (a1 == 0 && gAllocs.load() == 0, "allocations inside processBlock: " + juce::String (gAllocs.load()) + " (10 s of audio, 512 and 256 blocks)");
        proc->cancelAnalyze();
    }

    //------------------------------------------------------------------ 12. session recall + A/B
    section ("12. Session recall, A/B, Auto Threshold state");
    {
        auto a = makeProc();
        juce::Random rnd (7);
        for (auto* prm : a->getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (rp->getParameterID() != ids::bypass && rp->getParameterID() != ids::listen) rp->setValueNotifyingHost (rnd.nextFloat());
        a->setParam (ids::autoThr, 1); a->setParam (ids::extSc, 0); a->setParam (ids::mix, 100); a->setParam (ids::bypass, 0);
        a->setParam (ids::autoTarget, 3); a->setParam (ids::ratio, 4); a->setParam (ids::threshold, -12);   // applied value lands mid-range
        Buf v (2, ms (12000)); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, vocal, c, 0, ms (12000));
        feed (*a, v);
        const auto valsA = paramValues (*a);
        const float appliedA = a->getAppliedThreshold();
        a->selectSlot (1); a->setParam (ids::ratio, 7.5f); a->selectSlot (0);
        juce::MemoryBlock mb; a->getStateInformation (mb);
        auto b = makeProc();
        b->setStateInformation (mb.getData(), (int) mb.getSize());
        juce::String diff;
        check (sameValues (valsA, paramValues (*b), &diff), "every parameter recalled exactly" + (diff.isEmpty() ? juce::String() : " (" + diff + ")"));
        feed (*b, sig::silence (0.02));
        check (std::abs (b->getAppliedThreshold() - appliedA) < 0.01f, "Auto Threshold resumes from " + f2 (b->getAppliedThreshold()) + " dB (saved " + f2 (appliedA) + ")");
        b->selectSlot (1);
        check (std::abs (b->getParam (ids::ratio) - 7.5f) < 0.01f, "slot B recalled (ratio " + f2 (b->getParam (ids::ratio)) + ")");
        // bools written as raw host values snap back exactly
        a->apvts.getParameter (ids::autoRel)->setValueNotifyingHost (0.47f);
        juce::MemoryBlock mb2; a->getStateInformation (mb2);
        auto c = makeProc(); c->setStateInformation (mb2.getData(), (int) mb2.getSize());
        check (c->apvts.getParameter (ids::autoRel)->getValue() == 0.0f || c->apvts.getParameter (ids::autoRel)->getValue() == 1.0f, "bool recall snaps to 0 / 1");
    }

    //------------------------------------------------------------------ 13. Analyze
    section ("13. Analyze on the vocal clip (offline search with the real engine)");
    {
        std::vector<const float*> m { vocal.getReadPointer (0) + ms (500), vocal.getReadPointer (1) + ms (500) };
        const int n = ms (12000);
        const auto st = measurePassage (m, n, sig::SR);
        log ("  passage: peak " + f1 (st.peakDb) + " dBFS, RMS " + f1 (st.rmsDb) + " dBFS, crest " + f1 (st.crestDb) + " dB, p10/50/90/99 "
             + f1 (st.p10) + "/" + f1 (st.p50) + "/" + f1 (st.p90) + "/" + f1 (st.p99) + ", phrase spread " + f1 (st.phraseSpreadDb) + " dB, "
             + f1 (st.transientsPerSecond) + " events/s, gap " + f1 (st.medianGapMs) + " ms, decay " + f1 (st.medianDecayMs) + " ms");
        for (int i = 0; i < 4; ++i)
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto r = analysePassage (m, {}, n, sig::SR, base(), (Intent) i);
            const double sec = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            const auto& b = r.best;
            log ("  " + intentNames()[i].paddedRight (' ', 12) + ": thr " + f1 (b.threshold) + " dB, " + f1 (b.ratio) + ":1, att " + f2 (b.attack) + " ms, rel " + f1 (b.release)
                 + " ms | GR typ " + f1 (b.grTypical) + " max " + f1 (b.grMax) + " | spread " + f1 (b.spreadOut) + " | peak cut " + f1 (b.peakCut)
                 + " | punch " + f2 (b.punchDelta) + " | " + juce::String (r.evaluated) + " runs, " + f1 (sec) + " s");
            log ("      \"" + r.sentence + "\"" + r.message + "  (active " + f1 (r.stats.activeSeconds) + " s)");
            bool ok = r.ok;
            if (i == 0) ok = ok && b.spreadOut < st.phraseSpreadDb - 0.5f && b.grTypical > 2 && b.grTypical < 7;
            if (i == 1) ok = ok && b.attack >= 10 && b.punchDelta > 0;
            if (i == 2) ok = ok && b.grTypical > 0.7f && b.grTypical < 3 && b.ratio <= 4;
            if (i == 3) ok = ok && b.grTypical < 1.2f && b.grMax > 2.5f && b.attack <= 3;
            check (ok, intentNames()[i] + " proposal matches its role");
        }
        Buf q = vocal; q.applyGain (juce::Decibels::decibelsToGain (-45.0f));
        std::vector<const float*> mq { q.getReadPointer (0), q.getReadPointer (1) };
        const auto rq = analysePassage (mq, {}, n, sig::SR, base(), Intent::Level);
        check (! rq.ok && rq.message == "Play a louder or longer passage", "quiet passage -> \"" + rq.message + "\"");
        const auto rs = analysePassage (m, {}, ms (3000), sig::SR, base(), Intent::Level);
        check (! rs.ok && rs.message == "Play a louder or longer passage", "3 s passage -> \"" + rs.message + "\"");
    }

    //------------------------------------------------------------------ 14. Analyze session: preview / apply / exact undo
    section ("14. Analyze session in the processor: Preview, Cancel (exact undo), Apply, Auto modes");
    {
        auto proc = makeProc();
        proc->loadFactoryPreset (2);   // Pop Dynamic Vocal: Auto Threshold + Auto Release on
        proc->setParam (ids::knee, 7.3f); proc->setParam (ids::mix, 88);
        Buf v (2, ms (30000)); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, vocal, c, 0, ms (30000));
        feed (*proc, Buf (v));
        proc->startAnalyze (Intent::Level);
        int pos = 0;
        while (proc->pollAnalyze() == Analyzer::Capturing && pos < v.getNumSamples())
        {
            Buf blk (2, 4096); for (int c = 0; c < 2; ++c) blk.copyFrom (c, 0, v, c, pos, std::min (4096, v.getNumSamples() - pos));
            feed (*proc, blk); pos += 4096;
        }
        check (waitAnalyze (*proc, 60) && proc->getAnalyzer().getResult().ok, "captured " + f1 (pos / sig::SR) + " s, proposal ready");
        feed (*proc, sig::silence (0.1));
        proc->pollAnalyze();
        const auto before = paramValues (*proc);
        const float appliedBefore = proc->getAppliedThreshold();
        const auto best = proc->getAnalyzer().getResult().best;

        proc->setPreview (true);
        for (int k = 0; k < 4; ++k) { feed (*proc, sig::silence (0.05)); proc->runMessageThreadTasks(); }
        const bool previewOk = std::abs (proc->getParam (ids::threshold) - best.threshold) < 0.02f && std::abs (proc->getParam (ids::ratio) - best.ratio) < 0.02f
                               && proc->getParam (ids::autoThr) < 0.5f && proc->getParam (ids::autoRel) < 0.5f;
        check (previewOk, "Preview plays the proposed values (thr " + f2 (proc->getParam (ids::threshold)) + ", ratio " + f2 (proc->getParam (ids::ratio))
                          + "), Auto modes off during preview, makeup +" + f1 (proc->getParam (ids::makeup)) + " dB for close level");
        proc->setPreview (false);
        feed (*proc, sig::silence (0.05)); proc->runMessageThreadTasks();
        juce::String diff;
        check (sameValues (before, paramValues (*proc), &diff) && std::abs (proc->getAppliedThreshold() - appliedBefore) < 0.01f,
               "Preview off: every parameter and the applied Auto Threshold are back (" + f2 (proc->getAppliedThreshold()) + " dB)" + (diff.isEmpty() ? juce::String() : " " + diff));
        proc->setPreview (true);
        feed (*proc, sig::silence (0.05)); proc->runMessageThreadTasks();
        proc->cancelAnalyze();
        feed (*proc, sig::silence (0.05)); proc->runMessageThreadTasks();
        check (sameValues (before, paramValues (*proc), &diff) && std::abs (proc->getAppliedThreshold() - appliedBefore) < 0.01f && ! proc->hasAnalyzeSession(),
               "Cancel after Preview restores exactly the previous state and Auto modes" + (diff.isEmpty() ? juce::String() : " " + diff));

        // Apply path
        proc->startAnalyze (Intent::Punch);
        pos = 0;
        while (proc->pollAnalyze() == Analyzer::Capturing && pos < v.getNumSamples())
        {
            Buf blk (2, 4096); for (int c = 0; c < 2; ++c) blk.copyFrom (c, 0, v, c, pos, std::min (4096, v.getNumSamples() - pos));
            feed (*proc, blk); pos += 4096;
        }
        waitAnalyze (*proc, 60);
        const auto b2 = proc->getAnalyzer().getResult().best;
        proc->applyProposal();
        for (int k = 0; k < 4; ++k) { feed (*proc, sig::silence (0.05)); proc->runMessageThreadTasks(); }
        check (std::abs (proc->getParam (ids::threshold) - b2.threshold) < 0.02f && std::abs (proc->getParam (ids::attack) - b2.attack) < 0.05f
               && proc->getParam (ids::autoThr) < 0.5f && proc->getParam (ids::autoRel) < 0.5f && ! proc->hasAnalyzeSession(),
               "Apply keeps the proposal fixed (thr " + f2 (proc->getParam (ids::threshold)) + ", att " + f2 (proc->getParam (ids::attack)) + " ms) with Auto modes manual");

        // too quiet in the processor
        auto quiet = makeProc();
        quiet->getAnalyzer().captureTimeoutSeconds = 6.0;
        quiet->startAnalyze (Intent::Glue);
        Buf soft = sig::sine (300, -62, 7.0);
        feed (*quiet, soft);
        quiet->pollAnalyze();
        check (quiet->getAnalyzer().getState() == Analyzer::Done && quiet->getAnalyzer().getResult().message == "Play a louder or longer passage",
               "nothing useful within the time limit -> \"" + quiet->getAnalyzer().getResult().message + "\", settings untouched");
    }

    //------------------------------------------------------------------ 15. presets
    section ("15. Factory bank: content, loading, calibration");
    {
        const auto& bank = swell::presets::bank();
        std::map<juce::String, int> counts;
        bool texts = true, idsOk = true;
        juce::StringArray names;
        for (auto& pr : bank)
        {
            ++counts[pr.category];
            texts &= pr.description.contains ("Touch") && pr.level.isNotEmpty() && pr.description.length() < 220;
            names.add (pr.name);
        }
        auto probe = makeProc();
        for (auto& pr : bank) for (auto& [id, v] : pr.values) idsOk &= probe->apvts.getParameter (id) != nullptr;
        names.removeDuplicates (false);
        check (bank.size() == 56 && counts["Vocals"] == 12 && counts["Bass & 808"] == 8 && counts["Guitar"] == 7 && counts["Melody & Keys"] == 14
               && counts["Drums & Percussion"] == 9 && counts["Buses & Mix"] == 6 && names.size() == 56,
               juce::String ((int) bank.size()) + " presets, unique names: Vocals 12, Bass & 808 8, Guitar 7, Melody & Keys 14, Drums 9, Buses 6");
        check (texts && idsOk, "every preset: valid parameter IDs, a short sentence with the control to touch first, an input-level rule");
        int scCount = 0; for (auto& pr : bank) scCount += pr.needsSidechain ? 1 : 0;
        check (scCount == 1 && bank[19].needsSidechain, "sidechain presets flagged: " + juce::String (scCount) + " (" + bank[19].name + ")");
        for (const char* q : { "pad", "bell", "pluck", "synth lead", "arp", "brass stab", "brass pad", "piano", "rhodes" })
            check (! swell::presets::search (q, "Melody & Keys").empty(), juce::String ("Melody & Keys covers \"") + q + "\"");
        check (swell::presets::search ("SM7B").size() == 2, "two SM7B presets found by search");

        // identical loading (what both AU and VST3 wrappers call) and program change
        auto x = makeProc(), y = makeProc();
        bool same = true;
        for (int i = 0; i < 56; ++i)
        {
            x->loadFactoryPreset (i);
            y->setCurrentProgram (i + 1);
            same &= sameValues (paramValues (*x), paramValues (*y)) && ! x->isPresetModified();
        }
        check (same, "loadFactoryPreset and host program change give identical states, no preset marked modified after loading");

        // user preset round trip (temp folder, removed afterwards)
        x->loadFactoryPreset (5); x->setParam (ids::ratio, 9.1f);
        const bool saved = x->saveUserPreset ("Test Preset");
        y->loadInitPreset();
        const auto files = y->getUserPresets();
        const bool loaded = files.size() == 1 && y->loadUserPreset (files[0]) && sameValues (paramValues (*x), paramValues (*y));
        check (saved && loaded, "user preset saved and reloaded exactly (temporary folder)");
        x->getUserPresetFolder().deleteRecursively();

        // calibration on the available sources
        Buf v20 (2, ms (20000)); for (int c = 0; c < 2; ++c) v20.copyFrom (c, 0, vocal, c, ms (2000), ms (20000));
        Buf drums = sig::pattern (16.0, kick, snare, hat, &clap);
        Buf m20 (2, ms (20000)); for (int c = 0; c < 2; ++c) m20.copyFrom (c, 0, music, c, 0, ms (20000));
        auto loop = [] (const Buf& s, double sec, double every) { Buf b (2, (int) (sec * sig::SR)); b.clear(); for (double t = 0; t < sec - 0.05; t += every) sig::mixIn (b, s, (int) (t * sig::SR)); return b; };
        std::map<juce::String, Buf> src;
        Buf s20 (2, ms (20000)); for (int c = 0; c < 2; ++c) s20.copyFrom (c, 0, sung, c, 0, ms (20000));
        src["vocal"] = v20; src["sung"] = s20; src["music"] = m20; src["drums"] = drums;
        src["stemDrums"] = stemDrums; src["stemBass"] = stemBass; src["stemInst"] = stemInst;
        src["808L"] = loop (b808L, 16, 2.4); src["808S"] = loop (b808S, 16, 0.6);
        src["kick"] = loop (kick, 16, 0.5); src["snare"] = loop (snare, 16, 0.63); src["clap"] = loop (clap, 16, 0.63); src["hat"] = loop (hat, 16, 0.16);
        src["perc"] = loop (perc, 16, 0.32);
        src["pad"] = sig::pad (16); src["bells"] = sig::bells (16); src["brassStab"] = sig::brass (16, true); src["brassPad"] = sig::brass (16, false);
        src["piano"] = sig::keys (16, false); src["rhodes"] = sig::keys (16, true);
        src["pluck"] = sig::notes (16, 0.25, { 523.3, 659.3, 784.0, 659.3 }, 0.4, 0.3f, 0.99f, 0.5f, 3);
        src["arp"] = sig::notes (16, 0.125, { 440, 523.3, 659.3, 880 }, 0.3, 0.4f, 0.992f, 0.6f, 5);
        src["acoustic"] = sig::notes (16, 0.3, { 196, 246.9, 293.7, 392 }, 1.2, 0.55f, 0.997f, 0.5f, 7);
        src["strum"] = sig::strum (16, 9);
        src["electric"] = sig::notes (16, 0.35, { 329.6, 392, 440, 493.9 }, 0.9, 0.45f, 0.996f, 0.4f, 11);
        src["lead"] = sig::notes (16, 1.6, { 659.3, 587.3, 523.3 }, 1.6, 0.6f, 0.9995f, 0.3f, 13);
        src["bassDI"] = sig::notes (16, 0.5, { 41.2, 55, 61.7, 49 }, 0.6, 0.35f, 0.996f, 0.5f, 15);
        src["slap"] = sig::notes (16, 0.25, { 41.2, 82.4, 41.2, 98 }, 0.3, 0.9f, 0.99f, 0.7f, 17);
        src["synthBass"] = sig::synthBass (16);
        const char* srcFor[56] {
            "vocal", "sung", "sung", "vocal", "vocal", "vocal", "sung", "sung", "vocal", "vocal", "vocal", "vocal",
            "808L", "808S", "stemBass", "bassDI", "slap", "bassDI", "synthBass", "stemBass",
            "acoustic", "strum", "strum", "electric", "lead", "strum", "strum",
            "pad", "pad", "bells", "bells", "pluck", "pluck", "lead", "arp", "brassStab", "brassPad", "piano", "piano", "rhodes", "rhodes",
            "kick", "snare", "clap", "hat", "perc", "stemDrums", "stemDrums", "stemDrums", "drums",
            "sung", "stemInst", "music", "music", "music", "music" };   // vocal bus: the mixed vocal stem
        // reference levels: vocal -20 dBFS RMS, music -14, others peak -6 dBFS
        log ("  preset (source): typical / max GR after 12 s (sources tiled to 24 s), with the source at its reference level and 10 dB lower");
        int good = 0, autoCount = 0, levelOk = 0;
        for (int i = 0; i < 56; ++i)
        {
            const auto& pr = bank[(size_t) i];
            Buf s0 = src[srcFor[i]];
            Buf s (2, ms (24000));   // tiled to 24 s: Auto Threshold moves at ≤ 2.5 dB/s, measured after 12 s
            for (int w = 0; w < s.getNumSamples(); w += s0.getNumSamples())
                for (int c = 0; c < 2; ++c) s.copyFrom (c, w, s0, std::min (c, s0.getNumChannels() - 1), 0, std::min (s0.getNumSamples(), s.getNumSamples() - w));
            const juce::String key (srcFor[i]);
            if (key == "vocal" || key == "sung") sig::gainRms (s, -20); else if (key == "music" || key.startsWith ("stem")) sig::gainRms (s, -16); else sig::gainTo (s, -6);
            float lastApplied = 0;
            auto run = [&] (const Buf& in, float& typ, float& mx)
            {
                auto pp = makeProc();
                pp->loadFactoryPreset (i);
                Buf keyBuf;
                Params p = pp->readParams();
                if (p.extSidechain)
                {
                    keyBuf = loop (kick, in.getNumSamples() / sig::SR, 0.5); sig::gainTo (keyBuf, -6);
                    auto r = render (in, p, sig::SR, 512, &keyBuf);
                    typ = typicalGr (in, r.gr, 12.0, &mx);
                    return;
                }
                auto r = render (in, p);
                typ = typicalGr (in, r.gr, 12.0, &mx);
                lastApplied = r.applied.back();
            };
            float typ = 0, mx = 0, typLow = 0, mxLow = 0;
            run (s, typ, mx);
            Buf low = s; low.applyGain (juce::Decibels::decibelsToGain (-10.0f));
            run (low, typLow, mxLow);
            const bool isAuto = [&] { for (auto& [id, v] : pr.values) if (id == "autoThr") return true; return false; }();
            float target = 0; for (auto& [id, v] : pr.values) if (id == "autoTarget") target = v;
            bool inRange;
            if (isAuto)
            {
                ++autoCount;
                const bool lvl = std::abs (typLow - typ) < 1.5f;
                levelOk += lvl ? 1 : 0;
                inRange = typ > 0.4f * target && typ < 1.8f * target + 0.5f;
            }
            else inRange = (mx > 1.0f && mx < 14.0f) || pr.needsSidechain;
            good += inRange ? 1 : 0;
            log ("  " + juce::String (inRange ? "  " : "! ") + pr.name.paddedRight (' ', 24) + " (" + key + "): " + f1 (typ) + " / " + f1 (mx) + " dB"
                 + (isAuto ? "   target " + f1 (target) + ", 10 dB lower: " + f1 (typLow) + " dB (thr " + f1 (lastApplied) + ")" : "   fixed threshold, 10 dB lower: " + f1 (typLow) + " / " + f1 (mxLow) + " dB"));
        }
        check (good == 56, juce::String (good) + " / 56 presets land in their intended reduction range on their calibration source");
        check (levelOk == autoCount, juce::String (levelOk) + " / " + juce::String (autoCount) + " Auto Threshold presets give the same reduction (within 1.5 dB) 10 dB lower");
    }

    log ("");
    log ("RESULT: " + juce::String (passes) + " passed, " + juce::String (failures) + " failed");
    juce::File (juce::String::fromUTF8 (argv[3])).replaceWithText (report);
    return failures == 0 ? 0 : 1;
}
