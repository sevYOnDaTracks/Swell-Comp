// Swell Comp — the main visual: a scrolling time history of input (slate), output (white line) and gain
// reduction (cyan, hanging from the top, own dB scale on the right), synchronised column by column.
// The threshold is drawn across it and can be dragged directly; input above the threshold is lit.
#pragma once
#include "CompLook.h"
#include "../PluginProcessor.h"

class HistoryGraph final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit HistoryGraph (SwellCompProcessor&);

    void pull();                 // UI timer: read the frames produced by the audio thread
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr float levelTopDb = 0.0f, levelBottomDb = -60.0f, grRangeDb = 24.0f;
    float levelToY (float db) const noexcept;
    float yToLevel (float y) const noexcept;
    float grToY (float gr) const noexcept { return juce::jlimit (0.0f, (float) getHeight(), gr / grRangeDb * (float) getHeight()); }
    float shownThreshold() const;
    int getFramesReceived() const noexcept { return received; }

private:
    bool nearThreshold (juce::Point<float>) const;
    void setThreshold (float db);

    SwellCompProcessor& proc;
    std::vector<swell::comp::HistoryFrame> ring;
    int head = 0, received = 0;
    bool hot = false, dragging = false;
    float dragStartDb = 0, dragStartY = 0;
};
