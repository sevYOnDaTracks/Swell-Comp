#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "presets/FactoryPresets.h"

using namespace swell::comp;

namespace
{
using Range = juce::NormalisableRange<float>;

float parseNumber (const juce::String& t)
{
    const auto s = t.trim().toLowerCase();
    float v = s.retainCharacters ("0123456789.-+").getFloatValue();
    if (s.containsChar ('k')) v *= 1000.0f;
    if (s.endsWith (" s") || (s.endsWithChar ('s') && ! s.endsWith ("ms"))) v *= 1000.0f;
    return v;
}

juce::String dbText (float v, int)
{
    if (std::abs (v) < 0.05f) return "0.0 dB";
    return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB";
}

juce::String msText (float v, int)
{
    if (v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " s";
    if (v >= 100.0f) return juce::String (juce::roundToInt (v)) + " ms";
    if (v >= 10.0f) return juce::String (v, 1) + " ms";
    if (v >= 1.0f) return juce::String (v, 2) + " ms";
    return juce::String (v, 2) + " ms";
}

juce::String hzText (float v, int)
{
    if (v >= 1000.0f) return juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz";
    return juce::String (juce::roundToInt (v)) + " Hz";
}

Range logRange (float lo, float hi, float snap)
{
    return Range (lo, hi,
                  [] (float a, float b, float t) { return a * std::pow (b / a, t); },
                  [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
                  [snap] (float a, float b, float v) { return juce::jlimit (a, b, std::round (v / snap) * snap); });
}

std::unique_ptr<juce::AudioParameterFloat> makeFloat (const char* id, const juce::String& name, Range r, float def,
                                                      std::function<juce::String (float, int)> toText, const char* label = "")
{
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, r, def,
        juce::AudioParameterFloatAttributes().withLabel (label)
            .withStringFromValueFunction (std::move (toText))
            .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); }));
}

std::unique_ptr<juce::AudioParameterChoice> makeChoice (const char* id, const juce::String& name, const juce::StringArray& items, int def)
{
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def);
}

std::unique_ptr<juce::AudioParameterBool> makeBool (const char* id, const juce::String& name, bool def)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def);
}

const char* const kCachedIds[] {
    ids::threshold, ids::ratio, ids::attack, ids::release, ids::mix, ids::output, ids::bypass, ids::character,
    ids::knee, ids::makeup, ids::drive, ids::scHpf, ids::scLpf, ids::listen, ids::extSc, ids::lookahead, ids::link,
    ids::autoThr, ids::autoTarget, ids::autoRel, ids::cDetector, ids::cRms, ids::cCurve, ids::cRelease, ids::cColour };
} // namespace

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SwellCompProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    Range ratio (1.0f, 20.0f, 0.01f);
    ratio.setSkewForCentre (4.0f);

    l.add (makeFloat (ids::threshold, swell::tr ("Threshold", "Seuil", "Umbral"), Range (-60.0f, 0.0f, 0.01f), -18.0f, dbText, "dB"));
    l.add (makeFloat (ids::ratio, "Ratio", ratio, 4.0f, [] (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + ":1"; }));
    l.add (makeFloat (ids::attack, swell::tr ("Attack", "Attaque", "Ataque"), logRange (0.02f, 300.0f, 0.01f), 10.0f, msText, "ms"));
    l.add (makeFloat (ids::release, "Release", logRange (5.0f, 3000.0f, 0.1f), 120.0f, msText, "ms"));
    l.add (makeFloat (ids::mix, "Mix", Range (0.0f, 100.0f, 0.1f), 100.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }, "%"));
    l.add (makeFloat (ids::output, swell::tr ("Output", "Sortie", "Salida"), Range (-24.0f, 24.0f, 0.1f), 0.0f, dbText, "dB"));
    l.add (makeBool (ids::bypass, "Bypass", false));
    l.add (makeChoice (ids::character, swell::tr ("Character", "Caractère", "Carácter"), characterNames(), 0));
    l.add (makeFloat (ids::knee, swell::tr ("Knee", "Coude", "Codo"), Range (0.0f, 24.0f, 0.1f), 6.0f, [] (float v, int) { return juce::String (v, 1) + " dB"; }, "dB"));
    l.add (makeFloat (ids::makeup, swell::tr ("Makeup", "Compensation", "Compensación"), Range (-12.0f, 24.0f, 0.1f), 0.0f, dbText, "dB"));
    l.add (makeFloat (ids::drive, "Drive", Range (0.0f, 100.0f, 0.1f), 0.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }, "%"));
    l.add (makeFloat (ids::scHpf, swell::tr ("SC High-Pass", "SC passe-haut", "SC pasa altos"), logRange (20.0f, 1000.0f, 1.0f), 20.0f,
                      [] (float v, int) { return v <= 20.5f ? juce::String ("Off") : hzText (v, 0); }, "Hz"));
    l.add (makeFloat (ids::scLpf, swell::tr ("SC Low-Pass", "SC passe-bas", "SC pasa bajos"), logRange (1000.0f, 20000.0f, 10.0f), 20000.0f,
                      [] (float v, int) { return v >= 19900.0f ? juce::String ("Off") : hzText (v, 0); }, "Hz"));
    l.add (makeBool (ids::listen, swell::tr ("Detector Listen", "Écoute détecteur", "Escucha detector"), false));
    l.add (makeBool (ids::extSc, swell::tr ("External Sidechain", "Sidechain externe", "Sidechain externo"), false));
    l.add (makeFloat (ids::lookahead, swell::tr ("Lookahead", "Anticipation", "Anticipación"), Range (0.0f, kMaxLookaheadMs, 0.1f), 0.0f, [] (float v, int) { return juce::String (v, 1) + " ms"; }, "ms"));
    l.add (makeFloat (ids::link, swell::tr ("Stereo Link", "Lien stéréo", "Enlace estéreo"), Range (0.0f, 100.0f, 1.0f), 100.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }, "%"));
    l.add (makeBool (ids::autoThr, swell::tr ("Auto Threshold", "Seuil auto", "Umbral auto"), false));
    l.add (makeFloat (ids::autoTarget, swell::tr ("Target Reduction", "Réduction cible", "Reducción objetivo"), Range (0.5f, 12.0f, 0.1f), 3.0f, [] (float v, int) { return juce::String (v, 1) + " dB"; }, "dB"));
    l.add (makeBool (ids::autoRel, swell::tr ("Auto Release", "Release auto", "Release auto"), false));
    l.add (makeChoice (ids::cDetector, swell::tr ("Custom Detector", "Custom : détecteur", "Custom: detector"), detectorLabels(), 0));
    l.add (makeFloat (ids::cRms, swell::tr ("Custom RMS Window", "Custom : fenêtre RMS", "Custom: ventana RMS"), logRange (1.0f, 300.0f, 0.1f), 10.0f, msText, "ms"));
    l.add (makeChoice (ids::cCurve, swell::tr ("Custom Curve", "Custom : courbe", "Custom: curva"), curveLabels(), 1));
    l.add (makeChoice (ids::cRelease, swell::tr ("Custom Release Law", "Custom : loi de release", "Custom: ley de release"), releaseLawLabels(), 0));
    l.add (makeChoice (ids::cColour, swell::tr ("Custom Character", "Custom : caractère", "Custom: carácter"), colourNames(), 0));
    return l;
}

//==============================================================================
SwellCompProcessor::SwellCompProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < 25; ++i)
    {
        cached.v[i] = apvts.getRawParameterValue (kCachedIds[i]);
        jassert (cached.v[i] != nullptr);
    }
    engine.history = &history;
    slots[0] = captureParams();
    slots[1] = captureParams();
    presetReference = captureParams();
    startTimerHz (30);
}

SwellCompProcessor::~SwellCompProcessor()
{
    stopTimer();
    analyzer.dismiss();
}

bool SwellCompProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.inputBuses[1];
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void SwellCompProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, juce::jmax (32, samplesPerBlock), juce::jmax (1, getMainBusNumInputChannels()));
    capture.allocate (sampleRate);
    const int lat = Engine::latencyFor (cached.v[cLook]->load(), sampleRate);
    setLatencySamples (lat);
    pendingLatency = -1;
}

Params SwellCompProcessor::readParams() const noexcept
{
    auto v = [this] (int i) { return cached.v[i]->load(); };
    Params p;
    p.thresholdDb = v (cThr); p.ratio = v (cRatio); p.attackMs = v (cAtt); p.releaseMs = v (cRel);
    p.mix = v (cMix) * 0.01f; p.outputDb = v (cOut); p.bypass = v (cByp) > 0.5f;
    p.character = (Character) juce::jlimit (0, 5, (int) v (cChar));
    p.kneeDb = v (cKnee); p.makeupDb = v (cMakeup); p.drivePct = v (cDrive);
    p.scHpfHz = v (cHpf); p.scLpfHz = v (cLpf); p.listen = v (cListen) > 0.5f; p.extSidechain = v (cExt) > 0.5f;
    p.lookaheadMs = v (cLook); p.stereoLink = v (cLink) * 0.01f;
    p.autoThreshold = v (cAutoThr) > 0.5f; p.autoTargetDb = v (cTarget); p.autoRelease = v (cAutoRel) > 0.5f;
    p.custom.detector = (Detector) juce::jlimit (0, 1, (int) v (cDet));
    p.custom.rmsMs = v (cRmsMs);
    p.custom.curve = (Curve) juce::jlimit (0, 3, (int) v (cCurveI));
    p.custom.minKneeDb = p.custom.curve == Curve::Progressive ? 8.0f : (p.custom.curve == Curve::Rising ? 6.0f : 0.0f);
    p.custom.release = (ReleaseLaw) juce::jlimit (0, 3, (int) v (cRelLaw));
    p.custom.colour = (Colour) juce::jlimit (0, 4, (int) v (cColourI));
    return p;
}

void SwellCompProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;
    if (! licence->isUnlocked()) { buffer.clear(); return; }   // no valid licence: silence
    auto mainBus = getBusBuffer (buffer, true, 0);
    const int nCh = juce::jmin (mainBus.getNumChannels(), kMaxChannels);

    std::array<const float*, kMaxChannels> sc {};
    int nSc = 0;
    if (getBusCount (true) > 1 && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled())
    {
        auto scBus = getBusBuffer (buffer, true, 1);
        nSc = juce::jmin (scBus.getNumChannels(), kMaxChannels);
        for (int c = 0; c < nSc; ++c) sc[(size_t) c] = scBus.getReadPointer (c);
    }
    scConnected.store (nSc > 0, std::memory_order_relaxed);

    const auto p = readParams();
    capture.push (mainBus.getArrayOfReadPointers(), nCh, nSc > 0 ? sc.data() : nullptr, nSc, n);
    engine.process (mainBus.getArrayOfWritePointers(), nCh, nSc > 0 ? sc.data() : nullptr, nSc, n, p);

    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, n);

    const int lat = engine.getLatencySamples();
    if (lat != getLatencySamples()) pendingLatency.store (lat, std::memory_order_relaxed);
}

void SwellCompProcessor::timerCallback()
{
    // lookahead changed (by the audio thread, automation or a restored session, even before any audio runs)
    int lat = pendingLatency.exchange (-1);
    if (getSampleRate() > 0) lat = Engine::latencyFor (cached.v[cLook]->load(), getSampleRate());
    if (lat >= 0 && lat != getLatencySamples()) setLatencySamples (lat);

    // Auto Threshold switched off: the applied value becomes the manual threshold
    if (cached.v[cAutoThr]->load() > 0.5f) handoverValueValid = false;
    if (engine.isHandoverPending() && cached.v[cAutoThr]->load() < 0.5f)
    {
        const float v = handoverValueValid ? handoverValue : engine.getAppliedThreshold();
        setParam (ids::threshold, v);
        engine.completeHandover();
        handoverValueValid = false;
    }
}

juce::AudioProcessorParameter* SwellCompProcessor::getBypassParameter() const { return apvts.getParameter (ids::bypass); }

void SwellCompProcessor::setParam (const juce::String& id, float plain)
{
    if (auto* rp = apvts.getParameter (id))
    {
        const float norm = rp->convertTo0to1 (plain);
        if (! juce::approximatelyEqual (rp->getValue(), norm)) rp->setValueNotifyingHost (norm);
    }
    else jassertfalse;
}

float SwellCompProcessor::getParam (const juce::String& id) const
{
    auto* v = apvts.getRawParameterValue (id);
    return v != nullptr ? v->load() : 0.0f;
}

void SwellCompProcessor::turnAutoThresholdOff (float keep)
{
    handoverValue = keep;
    handoverValueValid = true;
    setParam (ids::threshold, keep);
    setParam (ids::autoThr, 0.0f);
}

void SwellCompProcessor::copyModelToCustom()
{
    const auto ch = (Character) juce::jlimit (0, 5, (int) getParam (ids::character));
    if (ch == Character::Custom) return;
    const auto s = specFor (ch);
    setParam (ids::cDetector, (float) (int) s.detector);
    setParam (ids::cRms, s.rmsMs);
    setParam (ids::cCurve, (float) (int) s.curve);
    setParam (ids::cRelease, (float) (int) s.release);
    setParam (ids::cColour, (float) (int) s.colour);
    if (getParam (ids::knee) < s.minKneeDb) setParam (ids::knee, s.minKneeDb);
    setParam (ids::character, (float) (int) Character::Custom);
}

//==============================================================================
juce::ValueTree SwellCompProcessor::captureParams() { return apvts.copyState(); }

void SwellCompProcessor::snapAllParameters()
{
    // replaceState() skips a parameter whose snapped value already matches, but a bool or choice keeps the
    // raw value a host wrote: force every parameter onto the exact stored value (VST3 bool recall).
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            const float target = rp->convertTo0to1 ((float) *apvts.getRawParameterValue (rp->getParameterID()));
            if (! juce::approximatelyEqual (rp->getValue(), target)) rp->setValueNotifyingHost (target);
        }
}

void SwellCompProcessor::restoreParams (const juce::ValueTree& tree, bool keepBypass)
{
    if (! tree.isValid() || ! tree.hasType (apvts.state.getType())) return;
    const float bypassed = getParam (ids::bypass);
    apvts.replaceState (tree.createCopy());
    // replaceState only writes the raw values: push each one through the parameter so hosts and the engine agree
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            const auto child = tree.getChildWithProperty ("id", rp->getParameterID());
            if (child.isValid()) rp->setValueNotifyingHost (rp->convertTo0to1 ((float) child.getProperty ("value")));
        }
    snapAllParameters();
    if (keepBypass) setParam (ids::bypass, bypassed);
}

void SwellCompProcessor::selectSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == currentSlot) return;
    slots[(size_t) currentSlot] = captureParams();
    currentSlot = slot;
    restoreParams (slots[(size_t) slot], true);
}

void SwellCompProcessor::copyCurrentToOther()
{
    slots[(size_t) currentSlot] = captureParams();
    slots[(size_t) (1 - currentSlot)] = slots[(size_t) currentSlot].createCopy();
}

void SwellCompProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    slots[(size_t) currentSlot] = captureParams();
    juce::ValueTree root ("SwellCompState");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("slot", currentSlot, nullptr);
    root.setProperty ("preset", presetName, nullptr);
    root.setProperty ("autoThrApplied", engine.getAppliedThreshold(), nullptr);
    root.appendChild (captureParams(), nullptr);
    juce::ValueTree a ("SlotA"), b ("SlotB"), ref ("PresetRef");
    a.appendChild (slots[0].createCopy(), nullptr);
    b.appendChild (slots[1].createCopy(), nullptr);
    ref.appendChild (presetReference.createCopy(), nullptr);
    root.appendChild (a, nullptr);
    root.appendChild (b, nullptr);
    root.appendChild (ref, nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, dest);
}

void SwellCompProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto root = juce::ValueTree::fromXml (*xml);
    if (! root.hasType ("SwellCompState")) return;

    restoreParams (root.getChildWithName (apvts.state.getType()), false);
    auto a = root.getChildWithName ("SlotA").getChildWithName (apvts.state.getType());
    auto b = root.getChildWithName ("SlotB").getChildWithName (apvts.state.getType());
    auto ref = root.getChildWithName ("PresetRef").getChildWithName (apvts.state.getType());
    slots[0] = a.isValid() ? a.createCopy() : captureParams();
    slots[1] = b.isValid() ? b.createCopy() : captureParams();
    presetReference = ref.isValid() ? ref.createCopy() : captureParams();
    currentSlot = juce::jlimit (0, 1, (int) root.getProperty ("slot", 0));
    presetName = root.getProperty ("preset", "Init").toString();
    currentProgram = 0;
    const auto& bank = swell::presets::bank();
    for (int i = 0; i < (int) bank.size(); ++i)
        if (bank[(size_t) i].name == presetName) currentProgram = i + 1;
    if (getParam (ids::autoThr) > 0.5f && root.hasProperty ("autoThrApplied"))
        engine.requestAppliedThreshold ((float) root.getProperty ("autoThrApplied"));
    handoverValueValid = false;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

//==============================================================================
juce::StringArray SwellCompProcessor::getFactoryPresetNames() const
{
    juce::StringArray names;
    for (auto& p : swell::presets::bank()) names.add (p.name);
    return names;
}

void SwellCompProcessor::resetAllButBypass()
{
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (rp->getParameterID() != ids::bypass)
                rp->setValueNotifyingHost (rp->getDefaultValue());
}

void SwellCompProcessor::loadInitPreset()
{
    resetAllButBypass();
    presetName = "Init";
    presetReference = captureParams();
    currentProgram = 0;
    handoverValueValid = false;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void SwellCompProcessor::loadFactoryPreset (int index)
{
    const auto& list = swell::presets::bank();
    if (! juce::isPositiveAndBelow (index, (int) list.size())) return;
    resetAllButBypass();
    for (auto& [id, v] : list[(size_t) index].values)
    {
        if (apvts.getParameter (id) != nullptr) setParam (id, v);
        else jassertfalse;   // unknown parameter ID in the bank
    }
    presetName = list[(size_t) index].name;
    presetReference = captureParams();
    currentProgram = index + 1;
    handoverValueValid = false;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

bool SwellCompProcessor::isPresetModified() const
{
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            const auto id = rp->getParameterID();
            if (id == ids::bypass) continue;
            if (id == ids::threshold && getParam (ids::autoThr) > 0.5f) continue;   // moved by Auto Threshold
            const auto child = presetReference.getChildWithProperty ("id", id);
            if (! child.isValid()) continue;
            const float ref = rp->convertTo0to1 ((float) child.getProperty ("value"));
            if (std::abs (ref - rp->getValue()) > 1.0e-4f) return true;
        }
    return false;
}

int SwellCompProcessor::getNumPrograms() { return 1 + (int) swell::presets::bank().size(); }

void SwellCompProcessor::setCurrentProgram (int index)
{
    if (index == currentProgram || ! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    if (index == 0) loadInitPreset();
    else loadFactoryPreset (index - 1);
}

const juce::String SwellCompProcessor::getProgramName (int index)
{
    if (index == 0) return "Init";
    const auto& list = swell::presets::bank();
    return juce::isPositiveAndBelow (index - 1, (int) list.size()) ? list[(size_t) (index - 1)].name : juce::String();
}

juce::File SwellCompProcessor::getUserPresetFolder() const
{
    if (userFolderOverride != juce::File()) return userFolderOverride;
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/Swell Audio/Swell Comp");
}

juce::Array<juce::File> SwellCompProcessor::getUserPresets() const
{
    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.swellpreset");
    files.sort();
    return files;
}

bool SwellCompProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    auto folder = getUserPresetFolder();
    if (! folder.createDirectory()) return false;
    auto state = captureParams();
    state.setProperty ("presetName", clean, nullptr);
    if (auto xml = state.createXml())
        if (xml->writeTo (folder.getChildFile (clean + ".swellpreset")))
        {
            presetName = clean;
            presetReference = captureParams();
            return true;
        }
    return false;
}

bool SwellCompProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr) return false;
    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType (apvts.state.getType())) return false;
    restoreParams (tree, true);
    presetName = file.getFileNameWithoutExtension();
    presetReference = captureParams();
    currentProgram = 0;
    handoverValueValid = false;
    return true;
}

//==============================================================================
void SwellCompProcessor::startAnalyze (Intent intent)
{
    if (sessionActive) cancelAnalyze();
    sessionSnapshot = captureParams();
    sessionAppliedThr = engine.getAppliedThreshold();
    sessionAutoThr = getParam (ids::autoThr) > 0.5f;
    sessionActive = true;
    previewing = false;
    analyzer.begin (capture, intent, getParam (ids::extSc) > 0.5f);
}

Analyzer::State SwellCompProcessor::pollAnalyze()
{
    if (! sessionActive) return analyzer.getState();
    const auto s = analyzer.update (capture, readParams());
    if (s == Analyzer::Done && ! previewing)
    {
        // the reference for Cancel is the state right before the proposal touches anything
        sessionSnapshot = captureParams();
        sessionAppliedThr = engine.getAppliedThreshold();
        sessionAutoThr = getParam (ids::autoThr) > 0.5f;
    }
    return s;
}

void SwellCompProcessor::setPreview (bool on)
{
    const auto& r = analyzer.getResult();
    if (! sessionActive || analyzer.getState() != Analyzer::Done || ! r.ok) return;
    if (on && ! previewing)
    {
        previewing = true;   // set first: pollAnalyze must not refresh the snapshot any more
        const auto& b = r.best;
        if (getParam (ids::autoThr) > 0.5f) turnAutoThresholdOff (b.threshold);
        else setParam (ids::threshold, b.threshold);
        setParam (ids::ratio, b.ratio);
        setParam (ids::attack, b.attack);
        setParam (ids::release, b.release);
        setParam (ids::autoRel, 0.0f);
        setParam (ids::makeup, juce::jlimit (-12.0f, 24.0f, b.makeup));   // close perceived level
    }
    else if (! on && previewing)
    {
        restoreParams (sessionSnapshot, true);
        handoverValueValid = false;
        if (sessionAutoThr) engine.requestAppliedThreshold (sessionAppliedThr);
        previewing = false;
    }
}

void SwellCompProcessor::applyProposal()
{
    if (! sessionActive) return;
    if (! previewing) setPreview (true);
    previewing = false;
    sessionActive = false;
    analyzer.dismiss();
}

void SwellCompProcessor::cancelAnalyze()
{
    analyzer.cancel (capture);
    if (previewing)
    {
        restoreParams (sessionSnapshot, true);
        handoverValueValid = false;
        if (sessionAutoThr) engine.requestAppliedThreshold (sessionAppliedThr);
    }
    previewing = false;
    sessionActive = false;
}

//==============================================================================
juce::AudioProcessorEditor* SwellCompProcessor::createEditor() { return swell::LicenceGuard::attach (new SwellCompEditor (*this)); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SwellCompProcessor(); }
