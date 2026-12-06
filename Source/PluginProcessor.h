#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Licence/SwellLicence.h"
#include "dsp/CompEngine.h"
#include "analysis/Capture.h"
#include "analysis/Analyzer.h"

namespace ids
{
// Stable parameter IDs (automation and session keys: never rename)
inline constexpr const char* threshold  = "threshold";
inline constexpr const char* ratio      = "ratio";
inline constexpr const char* attack     = "attack";
inline constexpr const char* release    = "release";
inline constexpr const char* mix        = "mix";
inline constexpr const char* output     = "output";
inline constexpr const char* bypass     = "bypass";
inline constexpr const char* character  = "character";
inline constexpr const char* knee       = "knee";
inline constexpr const char* makeup     = "makeup";
inline constexpr const char* drive      = "drive";
inline constexpr const char* scHpf      = "scHpf";
inline constexpr const char* scLpf      = "scLpf";
inline constexpr const char* listen     = "listen";
inline constexpr const char* extSc      = "extSc";
inline constexpr const char* lookahead  = "lookahead";
inline constexpr const char* link       = "link";
inline constexpr const char* autoThr    = "autoThr";
inline constexpr const char* autoTarget = "autoTarget";
inline constexpr const char* autoRel    = "autoRel";
inline constexpr const char* cDetector  = "cDetector";
inline constexpr const char* cRms       = "cRms";
inline constexpr const char* cCurve     = "cCurve";
inline constexpr const char* cRelease   = "cRelease";
inline constexpr const char* cColour    = "cColour";
}

//==============================================================================
class SwellCompProcessor final : public juce::AudioProcessor,
                                 private juce::Timer
{
public:
    SwellCompProcessor();
    ~SwellCompProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Host programs: 0 = Init, 1..56 = factory bank (FL Studio lists them for VST3 and AU).
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    swell::comp::Params readParams() const noexcept;   // any thread (atomics)
    const swell::comp::Engine& getEngine() const noexcept { return engine; }
    swell::comp::HistoryFifo& getHistory() noexcept { return history; }
    float getAppliedThreshold() const noexcept { return engine.getAppliedThreshold(); }
    void setParam (const juce::String& id, float plainValue);   // message thread, notifies the host
    float getParam (const juce::String& id) const;

    // Custom: copy the active model into the Custom controls and switch to Custom.
    void copyModelToCustom();

    // A/B (message thread)
    int getCurrentSlot() const noexcept { return currentSlot; }
    void selectSlot (int);
    void copyCurrentToOther();

    // Presets (message thread)
    juce::File getUserPresetFolder() const;
    void setUserPresetFolderForTesting (const juce::File& f) { userFolderOverride = f; }
    juce::StringArray getFactoryPresetNames() const;
    void loadFactoryPreset (int index);
    void loadInitPreset();
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File&);
    juce::Array<juce::File> getUserPresets() const;
    juce::String getPresetName() const { return presetName; }
    bool isPresetModified() const;

    //==========================================================================
    // Analyze (message thread). The proposal is previewed / applied through the parameters.
    swell::comp::Analyzer& getAnalyzer() noexcept { return analyzer; }
    swell::comp::Capture& getCapture() noexcept { return capture; }
    void startAnalyze (swell::comp::Intent);
    swell::comp::Analyzer::State pollAnalyze();       // call from the UI timer
    void setPreview (bool on);                        // proposal on / original settings
    bool isPreviewing() const noexcept { return previewing; }
    void applyProposal();                             // keep the proposal, affected Auto modes become manual
    void cancelAnalyze();                             // restore exactly the state before Analyze
    bool hasAnalyzeSession() const noexcept { return sessionActive; }

    // Editor helpers
    int editorZoom = 0;   // last zoom used by this instance (not saved in presets)
    bool isSidechainConnected() const noexcept { return scConnected.load(); }
    void runMessageThreadTasks() { timerCallback(); }   // tests without a message loop

private:
    // Swell licence (key, trial or pass); without it the plugin outputs silence.
    juce::SharedResourcePointer<swell::Licence> licence;

    void timerCallback() override;
    juce::ValueTree captureParams();
    void restoreParams (const juce::ValueTree&, bool keepBypass);
    void snapAllParameters();
    void resetAllButBypass();
    void turnAutoThresholdOff (float keepThreshold);
    juce::ValueTree factoryState (int index);

    swell::comp::Engine engine;
    swell::comp::HistoryFifo history;
    swell::comp::Capture capture;
    swell::comp::Analyzer analyzer;
    std::atomic<int> pendingLatency { -1 };
    std::atomic<bool> scConnected { false };

    struct Cached
    {
        std::atomic<float>* v[25] {};
    } cached;
    enum CachedIndex { cThr, cRatio, cAtt, cRel, cMix, cOut, cByp, cChar, cKnee, cMakeup, cDrive, cHpf, cLpf, cListen,
                       cExt, cLook, cLink, cAutoThr, cTarget, cAutoRel, cDet, cRmsMs, cCurveI, cRelLaw, cColourI };

    std::array<juce::ValueTree, 2> slots;
    int currentSlot = 0;
    juce::String presetName { "Init" };
    juce::ValueTree presetReference;   // state as loaded, for the "modified" mark
    int currentProgram = 0;
    juce::File userFolderOverride;

    // hand-over of the applied Auto Threshold into the manual Threshold
    bool handoverValueValid = false;
    float handoverValue = 0;

    // Analyze session
    bool sessionActive = false, previewing = false;
    juce::ValueTree sessionSnapshot;
    float sessionAppliedThr = 0;
    bool sessionAutoThr = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwellCompProcessor)
};
