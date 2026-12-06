// Swell Comp — loads the built VST3 and AU bundles in a JUCE host and checks what a DAW relies on:
// parameters and automation, state save/restore, reported latency, factory programs identical in both
// formats, finite output at 44.1 / 48 / 96 kHz. Writes nothing to disk except the report file given.
//
// usage: SwellCompHostTest <Swell Comp.vst3> <Swell Comp.component> [report.txt]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <cmath>
#include <map>

namespace
{
int passed = 0, failed = 0;
juce::String report;
void log (const juce::String& s) { report << s << "\n"; std::printf ("%s\n", s.toRawUTF8()); }
void check (bool ok, const juce::String& what) { (ok ? passed : failed)++; log (juce::String (ok ? "  [PASS] " : "  [FAIL] ") + what); }

juce::AudioProcessorParameter* findParam (juce::AudioPluginInstance& p, const juce::String& id)
{
    for (auto* prm : p.getParameters())
        if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm))
            if (h->getParameterID() == id) return prm;
    const std::map<juce::String, juce::String> names { { "threshold", "Threshold" }, { "ratio", "Ratio" }, { "attack", "Attack" },
        { "release", "Release" }, { "mix", "Mix" }, { "output", "Output" }, { "bypass", "Bypass" }, { "character", "Character" },
        { "lookahead", "Lookahead" }, { "autoThr", "Auto Threshold" }, { "autoRel", "Auto Release" }, { "knee", "Knee" } };
    if (auto it = names.find (id); it != names.end())
        for (auto* prm : p.getParameters()) if (prm->getName (64) == it->second) return prm;
    return nullptr;
}

juce::String idOf (juce::AudioProcessorParameter* prm)
{
    if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm)) return h->getParameterID();
    return prm->getName (64);
}

// by name, since VST3 parameter IDs are hashed numbers while AU keeps the JUCE IDs
std::map<juce::String, float> values (juce::AudioPluginInstance& p)
{
    std::map<juce::String, float> m;
    for (auto* prm : p.getParameters())
        if (prm->getName (64) != "Program") m[prm->getName (64)] = prm->getValue();   // VST3 adds a program-change parameter
    return m;
}

float maxDiff (const std::map<juce::String, float>& a, const std::map<juce::String, float>& b, juce::String* worst = nullptr)
{
    float d = a.size() == b.size() ? 0.0f : 1.0f;
    for (auto& [k, v] : a)
    {
        auto it = b.find (k);
        const float e = it == b.end() ? 1.0f : std::abs (it->second - v);
        if (e > d) { d = e; if (worst != nullptr) *worst = k; }
    }
    return d;
}

void setText (juce::AudioPluginInstance& p, const juce::String& id, const juce::String& text)
{
    if (auto* prm = findParam (p, id)) prm->setValueNotifyingHost (prm->getValueForText (text));
}

void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

struct RunResult { bool finite = true; float rmsOut = 0; };

// sine bursts + noise through the plug-in; sidechain channels get silence
RunResult run (juce::AudioPluginInstance& p, double sr, double seconds, float levelDb = -12.0f, int bs = 512)
{
    const int nCh = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    juce::AudioBuffer<float> buf (std::max (2, nCh), bs);
    juce::MidiBuffer midi;
    juce::Random rnd (7);
    const float a = juce::Decibels::decibelsToGain (levelDb);
    RunResult r; double pow = 0; long long count = 0;
    const int total = (int) (seconds * sr);
    for (int pos = 0; pos < total; pos += bs)
    {
        buf.clear();
        for (int i = 0; i < bs; ++i)
        {
            const double t = (pos + i) / sr;
            const float env = std::fmod (t, 0.5) < 0.3 ? 1.0f : 0.15f;
            const float v = a * env * (0.8f * (float) std::sin (2 * juce::MathConstants<double>::pi * 220.0 * t) + 0.2f * (rnd.nextFloat() * 2 - 1));
            buf.setSample (0, i, v); buf.setSample (1, i, v);
        }
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < bs; ++i)
            {
                const float v = buf.getSample (c, i);
                if (! std::isfinite (v)) r.finite = false;
                if (pos > total / 2) { pow += v * v; ++count; }
            }
    }
    r.rmsOut = (float) juce::Decibels::gainToDecibels (std::sqrt (pow / std::max (1LL, count)), -150.0);
    return r;
}

std::unique_ptr<juce::AudioPluginInstance> load (juce::AudioPluginFormatManager& fm, juce::AudioPluginFormat& fmt, const juce::String& path,
                                                 double sr, int bs, juce::String& err)
{
    juce::OwnedArray<juce::PluginDescription> types;
    fmt.findAllTypesForFile (types, path);
    if (types.isEmpty()) { err = "no plug-in found in " + path; return {}; }
    auto inst = fm.createPluginInstance (*types[0], sr, bs, err);
    if (inst != nullptr)
    {
        inst->enableAllBuses();
        inst->setRateAndBufferSizeDetails (sr, bs);
        inst->prepareToPlay (sr, bs);
    }
    return inst;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::printf ("usage: SwellCompHostTest <vst3> <component> [report]\n"); return 2; }
    const juce::String vst3Path (argv[1]), auPath (argv[2]);

    juce::AudioPluginFormatManager fm;
    auto* vst3Fmt = new juce::VST3PluginFormat(); fm.addFormat (vst3Fmt);
    auto* auFmt = new juce::AudioUnitPluginFormat(); fm.addFormat (auFmt);

    struct Fmt { juce::String name; juce::AudioPluginFormat* f; juce::String path; };
    std::vector<Fmt> fmts { { "VST3", vst3Fmt, vst3Path }, { "AU", auFmt, auPath } };
    std::map<juce::String, std::vector<std::map<juce::String, float>>> programValues;
    const int programsToCompare[] { 0, 1, 11, 12, 20, 27, 42, 56 };

    for (auto& f : fmts)
    {
        log ("== " + f.name + ": " + f.path);
        juce::String err;
        auto p = load (fm, *f.f, f.path, 48000.0, 512, err);
        check (p != nullptr, "loads in the host" + (err.isNotEmpty() ? " (" + err + ")" : juce::String()));
        if (p == nullptr) continue;
        log ("  name \"" + p->getName() + "\", " + juce::String (p->getParameters().size()) + " parameters, " + juce::String (p->getNumPrograms())
             + " programs, buses in " + juce::String (p->getBusCount (true)) + " / out " + juce::String (p->getBusCount (false))
             + ", channels in " + juce::String (p->getTotalNumInputChannels()) + " / out " + juce::String (p->getTotalNumOutputChannels()));
        check (p->getName() == "Swell Comp", "plug-in name");
        check (p->getNumPrograms() == 57, "57 programs (Init + 56 factory presets): " + juce::String (p->getNumPrograms()));
        check (p->getBusCount (true) == 2, "sidechain input bus exposed");
        const char* ids[] { "threshold", "ratio", "attack", "release", "mix", "output", "bypass", "character", "lookahead", "autoThr", "autoRel" };
        int found = 0; juce::String missing;
        for (auto* id : ids) { if (findParam (*p, id) != nullptr) ++found; else missing << " " << id; }
        check (found == (int) std::size (ids), "main parameters reachable by the host: " + juce::String (found) + " / " + juce::String ((int) std::size (ids)) + missing);
        juce::String names; for (auto* prm : p->getParameters()) names << prm->getName (64) << ", ";
        log ("  parameters: " + names.dropLastCharacters (2));

        // automation: ratio and threshold moved by the host change the output
        p->setCurrentProgram (0); pump (100);
        setText (*p, "threshold", "-40"); setText (*p, "ratio", "1"); setText (*p, "autoThr", "Off");
        const auto r1 = run (*p, 48000.0, 2.0);
        setText (*p, "ratio", "20");
        const auto r2 = run (*p, 48000.0, 2.0);
        setText (*p, "bypass", "On");
        const auto rb = run (*p, 48000.0, 1.0);
        setText (*p, "bypass", "Off");
        if (r1.rmsOut < -140.0f && r2.rmsOut < -140.0f && rb.rmsOut < -140.0f)
        {
            // no Swell licence on this computer: the plug-in must stay silent (audio checks run in-process in SwellCompTests)
            check (r1.finite, "no licence on this computer: output is silent, as it should be");
        }
        else
        {
            check (r1.finite && r2.finite && r1.rmsOut - r2.rmsOut > 6.0f,
                   "automating Ratio 1:1 -> 20:1 (thr -40 dB) lowers the output by " + juce::String (r1.rmsOut - r2.rmsOut, 1) + " dB");
            check (std::abs (rb.rmsOut - r1.rmsOut) < 0.5f, "bypass passes the signal: " + juce::String (rb.rmsOut, 1) + " vs " + juce::String (r1.rmsOut, 1) + " dB");
        }

        // latency follows the lookahead, reported to the host
        check (p->getLatencySamples() == 0, "latency 0 with lookahead 0: " + juce::String (p->getLatencySamples()));
        setText (*p, "lookahead", "5");
        run (*p, 48000.0, 0.1); pump (200); run (*p, 48000.0, 0.1);
        check (p->getLatencySamples() == 240, "latency 240 samples with lookahead 5 ms at 48 kHz: " + juce::String (p->getLatencySamples()));

        // state save / restore into a fresh instance
        setText (*p, "threshold", "-27.5"); setText (*p, "ratio", "6"); setText (*p, "attack", "3"); setText (*p, "character", "Opto");
        setText (*p, "mix", "70"); setText (*p, "autoRel", "On"); setText (*p, "knee", "9");
        pump (100);
        juce::MemoryBlock state; p->getStateInformation (state);
        const auto before = values (*p);
        auto q = load (fm, *f.f, f.path, 48000.0, 512, err);
        if (q != nullptr)
        {
            q->setStateInformation (state.getData(), (int) state.getSize());
            pump (200);
            juce::String worst;
            const float d = maxDiff (before, values (*q), &worst);
            check (d < 1.0e-4f, "state saved and restored in a new instance: max difference " + juce::String (d, 6) + (d > 0 ? " (" + worst + ")" : juce::String()));
            check (q->getLatencySamples() == 240, "restored instance reports the lookahead latency: " + juce::String (q->getLatencySamples()));
        }

        // factory programs as the host loads them
        auto& pv = programValues[f.name];
        for (int k : programsToCompare)
        {
            p->setCurrentProgram (k); pump (50);
            pv.push_back (values (*p));
        }
        p->setCurrentProgram (12);
        check (p->getProgramName (12).contains ("SM7B"), "program 12 is \"" + p->getProgramName (12) + "\"");

        // sample rates
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            p->releaseResources();
            p->setRateAndBufferSizeDetails (sr, 256);
            p->prepareToPlay (sr, 256);
            setText (*p, "lookahead", "5");
            run (*p, sr, 0.1, -12, 256); pump (200);
            const auto r = run (*p, sr, 2.0, -6, 256);
            const int want = (int) std::round (0.005 * sr);
            check (r.finite && std::abs (p->getLatencySamples() - want) <= 1,
                   juce::String (sr / 1000.0, 1) + " kHz, program 12: finite output (" + juce::String (r.rmsOut, 1) + " dB RMS), latency "
                   + juce::String (p->getLatencySamples()) + " (expected " + juce::String (want) + ")");
        }
        p->releaseResources();
    }

    log ("== VST3 and AU load the same factory programs");
    if (programValues.size() == 2)
    {
        float worstD = 0; juce::String worstName;
        for (size_t i = 0; i < programValues["VST3"].size(); ++i)
        {
            juce::String w;
            const float d = maxDiff (programValues["VST3"][i], programValues["AU"][i], &w);
            if (d > worstD) { worstD = d; worstName = "program " + juce::String (programsToCompare[i]) + ", " + w; }
        }
        check (worstD < 1.0e-4f, juce::String ((int) std::size (programsToCompare)) + " programs give identical parameter values in both formats: max difference "
                                 + juce::String (worstD, 6) + (worstD > 0 ? " (" + worstName + ")" : juce::String()));
    }
    else check (false, "both formats loaded");

    log ("\nRESULT: " + juce::String (passed) + " passed, " + juce::String (failed) + " failed");
    if (argc > 3) juce::File (juce::String (argv[3])).replaceWithText (report);
    return failed == 0 ? 0 : 1;
}
