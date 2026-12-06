// Swell Comp — overlay panels: Advanced (•••), Analyze card, and the searchable preset browser.
#pragma once
#include "CompLook.h"
#include "../PluginProcessor.h"

using SliderLink = juce::AudioProcessorValueTreeState::SliderAttachment;
using ButtonLink = juce::AudioProcessorValueTreeState::ButtonAttachment;

// Rotary knob configured for the navy look ("big", "small" or "mini").
void setupKnob (juce::Slider&, const juce::String& style, const juce::String& title, const juce::String& tip);

//==============================================================================
class AdvancedPanel final : public juce::Component
{
public:
    explicit AdvancedPanel (SwellCompProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void refresh();                         // UI timer: custom section state, sidechain status
    std::function<void()> onClose;

private:
    struct Choice { juce::OwnedArray<juce::TextButton> buttons; juce::String id; };
    void makeChoice (Choice&, const juce::String& id, const juce::StringArray& items, const juce::String& tip);

    SwellCompProcessor& proc;
    juce::Slider knee, makeup, drive, lookahead, link, hpf, lpf, rms;
    juce::TextButton ext { "EXT" }, listen { "LISTEN" }, customise { "Customise" }, close { "Close" };
    Choice detector, curve, releaseLaw, colour;
    std::vector<std::unique_ptr<SliderLink>> sliderLinks;
    std::vector<std::unique_ptr<ButtonLink>> buttonLinks;
};

//==============================================================================
class AnalyzePanel final : public juce::Component
{
public:
    explicit AnalyzePanel (SwellCompProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void refresh();                         // UI timer: polls the analysis
    void openSetup();
    std::function<void()> onClose;

    // test hooks
    juce::TextButton& getStartButton() { return start; }
    juce::TextButton& getPreviewButton() { return preview; }
    juce::TextButton& getApplyButton() { return apply; }
    juce::TextButton& getCancelButton() { return cancel; }

private:
    void layoutFor (swell::comp::Analyzer::State);
    SwellCompProcessor& proc;
    juce::OwnedArray<juce::TextButton> intents;
    int intent = 0;
    juce::TextButton start { "Start" }, cancel { "Cancel" }, preview { "Preview" }, apply { "Apply" }, again { "Try again" }, close { "Close" };
    swell::comp::Analyzer::State shown = swell::comp::Analyzer::Idle;
};

//==============================================================================
class PresetBrowser final : public juce::Component,
                            private juce::ListBoxModel,
                            private juce::TextEditor::Listener
{
public:
    explicit PresetBrowser (SwellCompProcessor&);
    ~PresetBrowser() override;
    std::function<void()> onClose, onSaveRequest;
    void refresh();
    void setQuery (const juce::String&);
    int getNumVisibleEntries() const { return (int) entries.size(); }
    juce::String getVisibleName (int i) const { return entries[(size_t) i].name; }
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Entry { bool user = false; int index = -1; juce::File file; juce::String name, category, description, level; bool sc = false; };
    int getNumRows() override { return (int) entries.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void selectedRowsChanged (int) override;
    void returnKeyPressed (int) override { if (onClose) onClose(); }
    void textEditorTextChanged (juce::TextEditor&) override { rebuild(); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override { if (onClose) onClose(); }
    void textEditorReturnKeyPressed (juce::TextEditor&) override;
    void rebuild();
    void loadEntry (int);
    void selectCategory (const juce::String&);

    SwellCompProcessor& proc;
    juce::TextEditor searchBox;
    juce::OwnedArray<juce::TextButton> chips;
    juce::TextButton initButton { "Init" }, saveButton { "Save..." }, folderButton { "Folder" }, closeButton { "Close" };
    juce::ListBox list;
    std::vector<Entry> entries;
    juce::String category;
    int detailRow = -1;
    bool loadingFromSelection = false;
};
