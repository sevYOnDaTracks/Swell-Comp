#include "PluginEditor.h"
#include "BinaryData.h"
#include "ui/UiPrefs.h"
#include "presets/FactoryPresets.h"

using namespace swellui;

namespace
{
const juce::Rectangle<int> kFrame { 30, 73, 979, 280 };
constexpr int kBigX = 247, kKnobY = 469;
constexpr int kSmallX[] { 418, 527, 636, 745 };
constexpr int kOutX = 850, kMoreX = 930, kPowerX = 985;
juce::Rectangle<int> around (int cx, int cy, int size) { return { cx - size / 2, cy - size / 2, size, size }; }
}

SwellCompEditor::SwellCompEditor (SwellCompProcessor& p)
    : AudioProcessorEditor (p), proc (p), graph (p), advanced (p), analyzePanel (p), browser (p)
{
    setLookAndFeel (&look);
    logo = juce::ImageCache::getFromMemory (BinaryData::swell_mark_png, BinaryData::swell_mark_pngSize);

    // header
    typeBox.addItemList (swell::comp::characterNames(), 1);
    typeBox.setTitle ("Compressor type");
    typeBox.setTooltip ("Compressor type. Clean: precise and neutral. FET: fast and nervous (rap vocals, bass, drums). "
                        "Opto: progressive, release with memory (sung vocals, round bass, pads). VCA: firm peak control (drums, buses). "
                        "Vari-Mu: gradual, ratio rising with level (glue). Custom: your own model (in •••).");
    typeLink = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, ids::character, typeBox);
    presetBox.setTitle ("Preset");
    presetBox.setTooltip ("Presets: click to browse and search the 56 factory presets and your own. A * means the preset was changed.");
    presetBox.onOpen = [this] { showBrowser (true); };
    prev.setName ("Prev"); next.setName ("Next");
    prev.setTitle ("Previous preset"); next.setTitle ("Next preset");
    prev.setTooltip ("Previous preset"); next.setTooltip ("Next preset");
    prev.onClick = [this] { stepPreset (-1); };
    next.onClick = [this] { stepPreset (1); };
    analyzeButton.setName ("Analyze");
    analyzeButton.setTitle ("Analyze");
    analyzeButton.setTooltip ("Analyze: listens to the passage you play and proposes Threshold, Ratio, Attack and Release for an intent (Level, Punch, Glue, Peak Control).");
    analyzeButton.onClick = [this] { showAnalyze (! analyzePanel.isVisible()); };
    for (auto* b : { &slotA, &slotB }) { b->setName ("Slot"); b->setClickingTogglesState (false); }
    slotA.setTitle ("Slot A"); slotB.setTitle ("Slot B");
    slotA.setTooltip ("A/B: settings A. Switch to compare two settings; copy one to the other from the gear menu.");
    slotB.setTooltip ("A/B: settings B. Switch to compare two settings; copy one to the other from the gear menu.");
    slotA.onClick = [this] { proc.selectSlot (0); refresh(); };
    slotB.onClick = [this] { proc.selectSlot (1); refresh(); };
    gear.setName ("Gear"); gear.setTitle ("Settings");
    gear.setTooltip ("A/B copy, user preset folder, version.");
    gear.onClick = [this] { showGearMenu(); };
    zoom.setName ("Zoom"); zoom.setTitle ("Interface size");
    zoom.setTooltip ("Interface size: 75, 100 or 125 %.");
    zoom.onClick = [this] { showZoomMenu(); };
    for (auto* c : std::initializer_list<juce::Component*> { &typeBox, &presetBox, &prev, &next, &analyzeButton, &slotA, &slotB, &gear, &zoom })
        addAndMakeVisible (*c);

    addAndMakeVisible (graph);

    // bottom bar
    setupKnob (threshold, "big", "Threshold", "Threshold: level above which compression starts (also draggable on the graph). Double-click: -18 dB.");
    setupKnob (target, "big", "Target reduction", "Auto Threshold is on: choose the reduction you want on active passages; the threshold follows the music slowly. Double-click: 3 dB.");
    setupKnob (ratio, "small", "Ratio", "Ratio: how strongly the level above the threshold is reduced (4:1 = 4 dB in, 1 dB out). Double-click: 4:1.");
    setupKnob (attack, "small", "Attack", "Attack: how fast the compression grabs. Longer lets the front of each note or hit through. Double-click: 10 ms.");
    setupKnob (release, "small", "Release", "Release: how fast the compression lets go. Double-click: 120 ms.");
    setupKnob (mix, "small", "Mix", "Mix: blend of the dry (aligned) and compressed signal. Under 100 % = parallel compression. Double-click: 100 %.");
    setupKnob (output, "small", "Output", "Output level, after the mix. Double-click: 0 dB.");
    target.getProperties().set ("sub", "dB GR");
    threshold.setDoubleClickReturnValue (true, -18.0); target.setDoubleClickReturnValue (true, 3.0);
    ratio.setDoubleClickReturnValue (true, 4.0); attack.setDoubleClickReturnValue (true, 10.0); release.setDoubleClickReturnValue (true, 120.0);
    mix.setDoubleClickReturnValue (true, 100.0); output.setDoubleClickReturnValue (true, 0.0);
    const std::pair<juce::Slider*, const char*> links[] { { &threshold, ids::threshold }, { &target, ids::autoTarget }, { &ratio, ids::ratio },
                                                          { &attack, ids::attack }, { &release, ids::release }, { &mix, ids::mix }, { &output, ids::output } };
    for (auto& [s, id] : links) { addAndMakeVisible (*s); sliderLinks.push_back (std::make_unique<SliderLink> (proc.apvts, id, *s)); }
    addChildComponent (target);

    autoThr.setName ("Pill"); autoRel.setName ("Pill");
    autoThr.setTitle ("Auto Threshold"); autoRel.setTitle ("Auto Release");
    autoThr.setTooltip ("Auto Threshold: pick a target reduction with the big knob; during active passages the threshold moves slowly to reach it, and holds during silences. Off: the applied value stays as your threshold.");
    autoRel.setTooltip ("Auto Release: recovery follows the signal. An isolated hit recovers fast, a held bass or a long vowel stays stable, with no ripple on low 808s.");
    more.setName ("Round"); more.setButtonText (utf8 ("\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2"));
    more.setTitle ("Advanced");
    more.setTooltip ("Advanced: knee, makeup, drive, sidechain filters, listen, external sidechain, lookahead, stereo link and the Custom model.");
    more.setClickingTogglesState (false);
    more.onClick = [this] { showAdvanced (! advanced.isVisible()); };
    power.setName ("Power"); power.setTitle ("Bypass");
    power.setTooltip ("Lit: Swell Comp is working. Off: bypass (the original sound, kept aligned with the lookahead).");
    for (auto* b : { &autoThr, &autoRel, &power }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); }
    addAndMakeVisible (more);
    buttonLinks.push_back (std::make_unique<ButtonLink> (proc.apvts, ids::autoThr, autoThr));
    buttonLinks.push_back (std::make_unique<ButtonLink> (proc.apvts, ids::autoRel, autoRel));
    buttonLinks.push_back (std::make_unique<ButtonLink> (proc.apvts, ids::bypass, power));

    // overlays
    addChildComponent (advanced);
    addChildComponent (analyzePanel);
    addChildComponent (browser);
    advanced.onClose = [this] { showAdvanced (false); };
    analyzePanel.onClose = [this] { showAnalyze (false); };
    browser.onClose = [this] { showBrowser (false); };
    browser.onSaveRequest = [this] { askPresetName(); };

    setResizable (false, false);
    const int wanted = proc.editorZoom > 0 ? proc.editorZoom : swell::ui::loadZoomPercent();
    applyZoom (fittingZoom (*this, wanted), false);
    refresh();
    startTimerHz (30);
}

SwellCompEditor::~SwellCompEditor()
{
    stopTimer();
    juce::PopupMenu::dismissAllActiveMenus();
    setLookAndFeel (nullptr);
}

void SwellCompEditor::place (juce::Component& c, juce::Rectangle<int> r)
{
    c.setTransform (juce::AffineTransform());
    c.setBounds (r);
    c.setTransform (juce::AffineTransform::scale (scale));
}

void SwellCompEditor::resized()
{
    scale = (float) getWidth() / designW;
    place (typeBox, { 168, 11, 118, 25 });
    place (prev, { 376, 9, 28, 28 });
    place (presetBox, { 410, 11, 220, 25 });
    place (next, { 636, 9, 28, 28 });
    place (analyzeButton, { 690, 10, 110, 27 });
    place (slotA, { 822, 10, 32, 27 });
    place (slotB, { 858, 10, 32, 27 });
    place (gear, { 938, 9, 30, 30 });
    place (zoom, { 993, 9, 30, 30 });
    place (graph, kFrame);
    place (threshold, around (kBigX, kKnobY, 144));
    place (target, around (kBigX, kKnobY, 144));
    place (autoThr, { kBigX - 24, 522, 48, 19 });
    place (ratio, around (kSmallX[0], kKnobY, 84));
    place (attack, around (kSmallX[1], kKnobY, 84));
    place (release, around (kSmallX[2], kKnobY, 84));
    place (mix, around (kSmallX[3], kKnobY, 84));
    place (autoRel, { kSmallX[2] - 22, 497, 44, 17 });
    place (output, around (kOutX, kKnobY, 84));
    place (more, around (kMoreX, kKnobY, 40));
    place (power, around (kPowerX, kKnobY, 46));
    place (advanced, { 22, 62, 995, 324 });
    place (analyzePanel, { 577, 82, 424, 262 });
    place (browser, { 22, 54, 996, 525 });
}

void SwellCompEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale (scale));
    drawBackground (g);
    drawHeader (g, logo, "Comp");
    g.setColour (juce::Colours::white.withAlpha (.12f));
    g.drawVerticalLine (154, 14.f, 34.f);
    g.drawVerticalLine (808, 14.f, 34.f);

    // legend under the graph
    float x = 32;
    auto legend = [&g, &x] (const juce::String& s, juce::Colour c, bool line)
    {
        if (line) { g.setColour (c); g.fillRoundedRectangle (x, 367.5f, 14, 2, 1); }
        else { g.setColour (c); g.fillRoundedRectangle (x, 363, 14, 10, 2); }
        text1 (g, s, { x + 20, 360, 150, 16 }, labelFont (11.5f), textDim, juce::Justification::centredLeft);
        x += 20 + juce::GlyphArrangement::getStringWidth (labelFont (11.5f), s) + 26;
    };
    legend ("INPUT", juce::Colour (0xff3f5470), false);
    legend ("OVER THRESHOLD", juce::Colour (0xff8aa0bf), false);
    legend ("OUTPUT", juce::Colours::white.withAlpha (.85f), true);
    legend ("GAIN REDUCTION", cyan, true);
    juce::StringArray status;
    if (proc.getEngine().isSidechainActive()) status.add ("EXTERNAL KEY");
    const float la = proc.getParam (ids::lookahead);
    if (la > 0.05f) status.add ("LOOKAHEAD " + juce::String (la, 1) + " MS");
    if (proc.getParam (ids::listen) > 0.5f) status.add ("DETECTOR LISTEN");
    if (status.size() > 0)
        text1 (g, status.joinIntoString ("   "), { 600, 360, 409, 16 }, labelFont (11.5f), caution, juce::Justification::centredRight);

    // control labels
    const bool autoOn = proc.getParam (ids::autoThr) > 0.5f;
    drawControlLabel (g, autoOn ? "TARGET GR" : "THRESHOLD", (float) kBigX, 547, threshold.isMouseOverOrDragging() || target.isMouseOverOrDragging());
    const char* names[] { "RATIO", "ATTACK", "RELEASE", "MIX" };
    juce::Slider* small[] { &ratio, &attack, &release, &mix };
    for (int i = 0; i < 4; ++i) drawControlLabel (g, names[i], (float) kSmallX[i], 517, small[i]->isMouseOverOrDragging());
    drawControlLabel (g, "OUTPUT", (float) kOutX, 517, output.isMouseOverOrDragging());
}

void SwellCompEditor::refresh()
{
    graph.pull();
    graph.repaint();
    const bool autoOn = proc.getParam (ids::autoThr) > 0.5f;
    if (target.isVisible() != autoOn)
    {
        target.setVisible (autoOn);
        threshold.setVisible (! autoOn);
        repaint();
    }
    if (analyzePanel.isVisible()) analyzePanel.refresh();
    else if (proc.hasAnalyzeSession()) proc.pollAnalyze();
    analyzeButton.getProperties().set ("menuOpen", analyzePanel.isVisible());

    if (++tick % 4 == 0)   // ~8 Hz: text
    {
        const auto name = proc.getPresetName() + (proc.isPresetModified() ? " *" : "");
        if (presetBox.getText() != name) presetBox.setText (name, juce::dontSendNotification);
        slotA.setToggleState (proc.getCurrentSlot() == 0, juce::dontSendNotification);
        slotB.setToggleState (proc.getCurrentSlot() == 1, juce::dontSendNotification);
        if (advanced.isVisible()) advanced.refresh();
        repaint (0, 0, getWidth(), getHeight());
    }
}

void SwellCompEditor::showAdvanced (bool show)
{
    if (show) { showAnalyze (false); showBrowser (false); advanced.refresh(); advanced.toFront (true); advanced.grabKeyboardFocus(); }
    advanced.setVisible (show);
    more.setToggleState (show, juce::dontSendNotification);
}

void SwellCompEditor::showAnalyze (bool show)
{
    if (show) { showAdvanced (false); showBrowser (false); analyzePanel.openSetup(); analyzePanel.toFront (true); analyzePanel.grabKeyboardFocus(); }
    analyzePanel.setVisible (show);
}

void SwellCompEditor::showBrowser (bool show)
{
    if (show) { showAdvanced (false); showAnalyze (false); browser.refresh(); browser.toFront (true); browser.grabKeyboardFocus(); }
    browser.setVisible (show);
}

void SwellCompEditor::stepPreset (int delta)
{
    const int count = (int) swell::presets::bank().size();
    int cur = proc.getCurrentProgram() - 1;
    if (cur < 0) cur = delta > 0 ? -1 : 0;
    const int nextIndex = ((cur + delta) % count + count) % count;
    proc.loadFactoryPreset (nextIndex);
    refresh();
}

void SwellCompEditor::applyZoom (int percent, bool remember)
{
    const auto r = sizeForZoom (percent);
    setSize (r.getWidth(), r.getHeight());
    proc.editorZoom = percent;
    if (remember) swell::ui::saveZoomPercent (percent);
}

void SwellCompEditor::showZoomMenu()
{
    showHeaderMenu (zoom, zoomMenu (*this, look), 108, [safe = juce::Component::SafePointer<SwellCompEditor> (this)] (int r)
    {
        if (safe != nullptr && r >= 1 && r <= 3) safe->applyZoom (zoomLevels[r - 1]);
    });
}

void SwellCompEditor::showGearMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&look);
    const bool onA = proc.getCurrentSlot() == 0;
    m.addItem (1, onA ? "Copy A to B" : "Copy B to A");
    m.addItem (2, "Open user preset folder");
    m.addSeparator();
    juce::String line = "Swell Comp " JucePlugin_VersionString;
    if (proc.wrapperType != juce::AudioProcessor::wrapperType_Undefined)
        line << "  " << juce::AudioProcessor::getWrapperTypeDescription (proc.wrapperType);
    m.addItem (juce::PopupMenu::Item (line).setEnabled (false));
    showHeaderMenu (gear, m, 240, [safe = juce::Component::SafePointer<SwellCompEditor> (this)] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->proc.copyCurrentToOther();
        if (r == 2) { safe->proc.getUserPresetFolder().createDirectory(); safe->proc.getUserPresetFolder().revealToUser(); }
    });
}

void SwellCompEditor::askPresetName()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name of the user preset:", juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&look);
    w->addTextEditor ("name", proc.getPresetName(), {});
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SwellCompEditor> (this), w] (int result)
    {
        if (safe != nullptr && result == 1)
        {
            const auto name = w->getTextEditorContents ("name");
            const auto file = safe->proc.getUserPresetFolder().getChildFile (juce::File::createLegalFileName (name.trim()) + ".swellpreset");
            if (file.existsAsFile())
            {
                // never overwrite an existing user preset silently
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Replace preset?",
                    "\"" + name + "\" already exists. Replace it?", "Replace", "Cancel", safe.getComponent(),
                    juce::ModalCallbackFunction::create ([safe, name] (int accepted)
                    {
                        if (safe != nullptr && accepted == 1) { safe->proc.saveUserPreset (name); safe->browser.refresh(); }
                    }));
            }
            else { safe->proc.saveUserPreset (name); safe->browser.refresh(); }
        }
    }), true);
}
