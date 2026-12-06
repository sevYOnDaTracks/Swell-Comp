#pragma once
#include "PluginProcessor.h"
#include "ui/CompLook.h"
#include "ui/HistoryGraph.h"
#include "ui/Panels.h"

// Swell Comp editor: navy design space 1040 x 585, zoom 75 / 100 / 125 %.
class SwellCompEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SwellCompEditor (SwellCompProcessor&);
    ~SwellCompEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    void applyZoom (int percent, bool remember = true);
    void showAdvanced (bool);
    void showAnalyze (bool);
    void showBrowser (bool);
    void refresh();                               // one UI tick (also called by the snapshot tool)

    // test / snapshot hooks
    HistoryGraph& getGraph() { return graph; }
    AnalyzePanel& getAnalyzePanel() { return analyzePanel; }
    PresetBrowser& getBrowser() { return browser; }
    AdvancedPanel& getAdvancedPanel() { return advanced; }

private:
    class PresetBox final : public juce::ComboBox
    {
    public:
        std::function<void()> onOpen;
        void showPopup() override { if (onOpen) onOpen(); }
    };

    void timerCallback() override { refresh(); }
    void place (juce::Component&, juce::Rectangle<int>);
    void stepPreset (int delta);
    void showGearMenu();
    void showZoomMenu();
    void askPresetName();

    SwellCompProcessor& proc;
    swellui::CompLook look;
    juce::Image logo;
    float scale = 1.0f;

    juce::ComboBox typeBox;
    PresetBox presetBox;
    juce::TextButton prev, next, analyzeButton { "Analyze" }, slotA { "A" }, slotB { "B" }, gear, zoom;
    HistoryGraph graph;
    juce::Slider threshold, target, ratio, attack, release, mix, output;
    juce::TextButton autoThr { "AUTO" }, autoRel { "AUTO" }, more, power;
    AdvancedPanel advanced;
    AnalyzePanel analyzePanel;
    PresetBrowser browser;
    juce::TooltipWindow tips { this, 700 };

    std::vector<std::unique_ptr<SliderLink>> sliderLinks;
    std::vector<std::unique_ptr<ButtonLink>> buttonLinks;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeLink;
    int tick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwellCompEditor)
};
