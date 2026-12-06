#include "Panels.h"
#include "../presets/FactoryPresets.h"

using namespace swellui;
using namespace swell::comp;

void setupKnob (juce::Slider& s, const juce::String& style, const juce::String& title, const juce::String& tip)
{
    s.setName (style);
    s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (arcStart, arcEnd, true);
    s.setTitle (title);
    s.setTooltip (tip);
    s.setPopupDisplayEnabled (false, false, nullptr);
}

namespace
{
void panelBackground (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (juce::Colours::black.withAlpha (.35f)); g.fillRoundedRectangle (r.translated (0, 4), 10);
    g.setColour (panel); g.fillRoundedRectangle (r, 10);
    g.setColour (juce::Colours::white.withAlpha (.12f)); g.drawRoundedRectangle (r.reduced (.5f), 10, 1);
}
void heading (juce::Graphics& g, const juce::String& s, float x, float y, float w = 300)
{
    text1 (g, s, { x, y, w, 16 }, labelFont (11.5f), textDim, juce::Justification::centredLeft);
}
juce::Rectangle<int> knobBox (int cx, int cy, int size) { return { cx - size / 2, cy - size / 2, size, size }; }
}

//==============================================================================
// Advanced
//==============================================================================
AdvancedPanel::AdvancedPanel (SwellCompProcessor& p) : proc (p)
{
    setTitle ("Advanced settings");
    setWantsKeyboardFocus (true);
    struct K { juce::Slider* s; const char* id; const char* title; const char* tip; };
    const K knobs[] {
        { &knee, ids::knee, "Knee", "Knee: how gradually compression starts around the threshold. 0 dB = hard, 12 dB and more = very soft." },
        { &makeup, ids::makeup, "Makeup", "Makeup gain on the compressed signal, to bring the level back up after reduction." },
        { &drive, ids::drive, "Drive", "Drive: harmonic colour of the active character (FET grit, opto and vari-mu warmth, VCA firmness). 0 % = clean." },
        { &lookahead, ids::lookahead, "Lookahead", "Lookahead: the detector sees the signal this much earlier, so even the first edge of a peak is caught. Adds the same latency (reported to the host)." },
        { &link, ids::link, "Stereo Link", "Stereo link: 100 % = both channels get the same reduction (image stays centred), 0 % = each side is compressed on its own." },
        { &hpf, ids::scHpf, "Sidechain High-Pass", "Sidechain high-pass: the detector ignores the lows below this frequency (stops kicks, 808s or proximity bass from driving the compression)." },
        { &lpf, ids::scLpf, "Sidechain Low-Pass", "Sidechain low-pass: the detector ignores the highs above this frequency." },
        { &rms, ids::cRms, "RMS Window", "Custom: averaging window of the RMS detector. Short = reacts like peak, long = follows the loudness." },
    };
    for (auto& k : knobs)
    {
        setupKnob (*k.s, "mini", k.title, k.tip);
        addAndMakeVisible (*k.s);
        sliderLinks.push_back (std::make_unique<SliderLink> (proc.apvts, k.id, *k.s));
    }
    knee.setDoubleClickReturnValue (true, 6.0); makeup.setDoubleClickReturnValue (true, 0.0); drive.setDoubleClickReturnValue (true, 0.0);
    lookahead.setDoubleClickReturnValue (true, 0.0); link.setDoubleClickReturnValue (true, 100.0);
    hpf.setDoubleClickReturnValue (true, 20.0); lpf.setDoubleClickReturnValue (true, 20000.0);

    ext.setName ("Round"); listen.setName ("Round");
    ext.setTitle ("External sidechain"); listen.setTitle ("Detector listen");
    ext.setTooltip ("External sidechain: the compression follows the signal sent to the plugin's sidechain input (e.g. a kick to duck a bass). In FL Studio, route the key track to this mixer slot's sidechain.");
    listen.setTooltip ("Listen to what the detector hears (after the sidechain filters). Only for setting the filters: turn it off afterwards.");
    for (auto* b : { &ext, &listen }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); }
    buttonLinks.push_back (std::make_unique<ButtonLink> (proc.apvts, ids::extSc, ext));
    buttonLinks.push_back (std::make_unique<ButtonLink> (proc.apvts, ids::listen, listen));

    makeChoice (detector, ids::cDetector, detectorNames(), "Custom detector: Peak follows every edge, RMS follows the loudness.");
    makeChoice (curve, ids::cCurve, curveNames(), "Custom static curve: Hard / Soft use the Knee as set, Progressive builds the ratio over 10 dB (opto-like), Rising keeps raising the ratio with level (vari-mu-like).");
    makeChoice (releaseLaw, ids::cRelease, releaseLawNames(), "Custom release law: Smooth (exponential), Linear (constant dB per second, firm), Fast-first (quick start, slow end), Program (slower after long compression, opto-like).");
    makeChoice (colour, ids::cColour, colourNames(), "Custom character: which colour Drive adds.");

    customise.setTooltip ("Copies the active model into the Custom controls and switches to Custom, so you can change it and save it as a user preset.");
    customise.onClick = [this] { proc.copyModelToCustom(); refresh(); };
    close.setName ("Primary");
    close.setTooltip ("Close the advanced panel (Esc).");
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (customise); addAndMakeVisible (close);
    refresh();
}

void AdvancedPanel::makeChoice (Choice& c, const juce::String& id, const juce::StringArray& items, const juce::String& tip)
{
    c.id = id;
    for (int i = 0; i < items.size(); ++i)
    {
        auto* b = c.buttons.add (new juce::TextButton (items[i]));
        b->setName ("Seg");
        b->setTitle (items[i]);
        b->setTooltip (tip);
        b->onClick = [this, id, i]
        {
            if (auto* rp = proc.apvts.getParameter (id))
            {
                rp->beginChangeGesture();
                rp->setValueNotifyingHost (rp->convertTo0to1 ((float) i));
                rp->endChangeGesture();
            }
            refresh();
        };
        addAndMakeVisible (b);
    }
}

void AdvancedPanel::refresh()
{
    const auto ch = (Character) juce::jlimit (0, 5, (int) proc.getParam (ids::character));
    const bool custom = ch == Character::Custom;
    const ModelSpec spec = custom ? proc.readParams().custom : specFor (ch);
    auto show = [custom] (Choice& c, int index)
    {
        for (int i = 0; i < c.buttons.size(); ++i)
        {
            c.buttons[i]->setToggleState (i == index, juce::dontSendNotification);
            c.buttons[i]->setEnabled (custom);
        }
    };
    show (detector, (int) spec.detector);
    show (curve, (int) spec.curve);
    show (releaseLaw, (int) spec.release);
    show (colour, (int) spec.colour);
    rms.setEnabled (custom && spec.detector == Detector::RMS);
    if (custom) rms.getProperties().remove ("display");
    else rms.getProperties().set ("display", spec.detector == Detector::RMS ? juce::String (juce::roundToInt (spec.rmsMs)) + " ms" : juce::String ("-"));
    customise.setVisible (! custom);
    customise.setButtonText ("Customise " + characterNames()[(int) ch]);
    rms.repaint();
    repaint();
}

bool AdvancedPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    return false;
}

void AdvancedPanel::resized()
{
    const int W = getWidth();
    close.setBounds (W - 24 - 84, 10, 84, 28);
    const int cy = 108, ks = 58;
    knee.setBounds (knobBox (70, cy, ks)); makeup.setBounds (knobBox (165, cy, ks)); drive.setBounds (knobBox (260, cy, ks));
    lookahead.setBounds (knobBox (355, cy, ks)); link.setBounds (knobBox (450, cy, ks));
    hpf.setBounds (knobBox (585, cy, ks)); lpf.setBounds (knobBox (680, cy, ks));
    ext.setBounds (knobBox (780, cy, 46)); listen.setBounds (knobBox (880, cy, 46));
    customise.setBounds (W - 24 - 180, 196, 180, 28);

    auto row = [] (Choice& c, int x, int y, std::initializer_list<int> widths)
    {
        int i = 0;
        for (int w : widths) { if (i < c.buttons.size()) c.buttons[i]->setBounds (x, y, w, 26); x += w + 4; ++i; }
    };
    row (detector, 116, 236, { 60, 60 });
    rms.setBounds (knobBox (372, 249, 44));
    row (curve, 500, 236, { 64, 64, 100, 72 });
    row (releaseLaw, 116, 280, { 76, 70, 88, 84 });
    row (colour, 592, 280, { 62, 52, 58, 52, 74 });
}

void AdvancedPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    panelBackground (g, r);
    const float W = r.getWidth();
    heading (g, "ADVANCED", 24, 16);
    heading (g, "DYNAMICS", 24, 52);
    heading (g, "SIDECHAIN", 540, 52);
    g.setColour (juce::Colours::white.withAlpha (.08f));
    g.drawVerticalLine (515, 52, 170);
    g.drawHorizontalLine (186, 24, W - 24);

    auto label = [&g] (const juce::Component& c, const juce::String& s, bool hot = false)
    { drawControlLabel (g, s, (float) c.getBounds().getCentreX(), (float) c.getBottom() + 6, hot, 11.5f); };
    label (knee, "KNEE", knee.isMouseOverOrDragging()); label (makeup, "MAKEUP", makeup.isMouseOverOrDragging());
    label (drive, "DRIVE", drive.isMouseOverOrDragging()); label (lookahead, "LOOKAHEAD", lookahead.isMouseOverOrDragging());
    label (link, "LINK", link.isMouseOverOrDragging()); label (hpf, "HIGH-PASS", hpf.isMouseOverOrDragging());
    label (lpf, "LOW-PASS", lpf.isMouseOverOrDragging()); label (ext, "EXTERNAL", ext.getToggleState()); label (listen, "LISTEN", listen.getToggleState());

    if (proc.getParam (ids::extSc) > 0.5f && ! proc.isSidechainConnected())
        text1 (g, "No signal on the sidechain input: the main input drives the detector.", { 540, 166, 440, 16 }, font (12.0f), caution, juce::Justification::centredLeft);
    else if (proc.getParam (ids::listen) > 0.5f)
        text1 (g, "Listening to the detector: turn LISTEN off before mixing.", { 540, 166, 440, 16 }, font (12.0f), caution, juce::Justification::centredLeft);

    const bool custom = (int) proc.getParam (ids::character) == (int) Character::Custom;
    heading (g, "CUSTOM MODEL", 24, 200);
    text1 (g, custom ? "Edit the model, then save it from the preset browser." : "Showing the active model. Customise to edit it.",
           { 150, 200, 420, 16 }, font (12.0f), textFaint, juce::Justification::centredLeft);
    heading (g, "DETECTOR", 24, 241, 90);
    heading (g, "WINDOW", 268, 241, 80);
    heading (g, "CURVE", 430, 241, 70);
    heading (g, "RELEASE", 24, 285, 90);
    heading (g, "CHARACTER", 480, 285, 110);
}

//==============================================================================
// Analyze
//==============================================================================
namespace
{
const char* const kIntentText[] {
    "Evens out the differences between phrases.",
    "Lets the initial attack through, holds the body.",
    "A light, steady hold that ties the parts together.",
    "Contains isolated peaks, leaves the rest alone.",
};
juce::String valueText (SwellCompProcessor& p, const char* id, float v)
{
    auto* rp = p.apvts.getParameter (id);
    return rp != nullptr ? rp->getText (rp->convertTo0to1 (v), 16) : juce::String (v);
}
}

AnalyzePanel::AnalyzePanel (SwellCompProcessor& p) : proc (p)
{
    setTitle ("Analyze");
    setWantsKeyboardFocus (true);
    for (int i = 0; i < 4; ++i)
    {
        auto* b = intents.add (new juce::TextButton (intentNames()[i]));
        b->setName ("Seg");
        b->setTooltip (juce::String ("Intent: ") + intentNames()[i] + ". " + kIntentText[i]);
        b->onClick = [this, i] { intent = i; for (int k = 0; k < intents.size(); ++k) intents[k]->setToggleState (k == i, juce::dontSendNotification); repaint(); };
        addAndMakeVisible (b);
    }
    intents[0]->setToggleState (true, juce::dontSendNotification);

    start.setName ("Primary"); apply.setName ("Primary");
    start.setTooltip ("Start listening: play 8 to 12 seconds of the passage you want to treat.");
    cancel.setTooltip ("Cancel: stops the analysis and restores exactly your previous settings and Auto modes.");
    preview.setTooltip ("Preview: hear the proposal (lit) or your own settings (off), at close perceived level.");
    apply.setTooltip ("Apply: keep the proposal. Auto Threshold and Auto Release switch to manual with these values.");
    again.setTooltip ("Listen again.");
    close.setTooltip ("Close (Esc).");
    preview.setClickingTogglesState (false);
    start.onClick = [this] { proc.startAnalyze ((Intent) intent); refresh(); };
    again.onClick = [this] { proc.startAnalyze ((Intent) intent); refresh(); };
    cancel.onClick = [this] { proc.cancelAnalyze(); if (onClose) onClose(); };
    preview.onClick = [this] { proc.setPreview (! proc.isPreviewing()); refresh(); };
    apply.onClick = [this] { proc.applyProposal(); if (onClose) onClose(); };
    close.onClick = [this] { proc.cancelAnalyze(); if (onClose) onClose(); };
    for (auto* b : { &start, &cancel, &preview, &apply, &again, &close }) addChildComponent (*b);
    layoutFor (Analyzer::Idle);
}

void AnalyzePanel::openSetup()
{
    if (! proc.hasAnalyzeSession()) layoutFor (Analyzer::Idle);
    refresh();
}

bool AnalyzePanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { proc.cancelAnalyze(); if (onClose) onClose(); return true; }
    return false;
}

void AnalyzePanel::layoutFor (Analyzer::State s)
{
    shown = s;
    const bool idle = s == Analyzer::Idle, busy = s == Analyzer::Capturing || s == Analyzer::Analysing, done = s == Analyzer::Done;
    const bool okRes = done && proc.getAnalyzer().getResult().ok;
    for (auto* b : intents) b->setVisible (idle);
    start.setVisible (idle);
    close.setVisible (idle || (done && ! okRes));
    cancel.setVisible (busy || okRes);
    preview.setVisible (okRes);
    apply.setVisible (okRes);
    again.setVisible (done && ! okRes);
    resized();
    repaint();
}

void AnalyzePanel::refresh()
{
    auto s = proc.pollAnalyze();
    if (! proc.hasAnalyzeSession()) s = Analyzer::Idle;
    if (s != shown) layoutFor (s);
    preview.setToggleState (proc.isPreviewing(), juce::dontSendNotification);
    preview.setButtonText (proc.isPreviewing() ? "Previewing" : "Preview");
    if (s == Analyzer::Capturing || s == Analyzer::Analysing) repaint();
}

void AnalyzePanel::resized()
{
    const int W = getWidth(), H = getHeight();
    for (int i = 0; i < intents.size(); ++i) intents[i]->setBounds (20 + i * 97, 46, 93, 30);
    start.setBounds (W - 20 - 110, H - 52, 110, 32);
    close.setBounds (20, H - 52, 90, 32);
    again.setBounds (W - 20 - 110, H - 52, 110, 32);
    preview.setBounds (20, H - 52, 118, 32);
    apply.setBounds (W - 20 - 100, H - 52, 100, 32);
    if (shown == Analyzer::Done) cancel.setBounds (W - 20 - 100 - 8 - 92, H - 52, 92, 32);
    else cancel.setBounds (W - 20 - 100, H - 52, 100, 32);
}

void AnalyzePanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    panelBackground (g, r);
    const float W = r.getWidth();
    auto& an = proc.getAnalyzer();
    const auto& res = an.getResult();
    const juce::String title = shown == Analyzer::Idle ? juce::String ("ANALYZE") : utf8 ("ANALYZE  \xc2\xb7  ") + intentNames()[(int) an.getIntent()].toUpperCase();
    text1 (g, title, { 20, 16, W - 40, 16 }, labelFont (11.5f), textDim, juce::Justification::centredLeft);
    const auto left = juce::Justification::centredLeft;

    auto bar = [&g, W] (float y, float amount)
    {
        g.setColour (panelHi); g.fillRoundedRectangle (20, y, W - 40, 6, 3);
        g.setColour (cyan); g.fillRoundedRectangle (20, y, std::max (6.0f, (W - 40) * juce::jlimit (0.0f, 1.0f, amount)), 6, 3);
    };

    switch (shown)
    {
        case Analyzer::Idle:
            text1 (g, kIntentText[intent], { 20, 88, W - 40, 20 }, font (14.0f), text, left);
            {
                juce::AttributedString a;
                a.append ("Press Start, then play the passage you want to treat. About 10 seconds of signal are captured; "
                          "your settings do not change until you preview or apply.", font (13.0f), textDim);
                a.setWordWrap (juce::AttributedString::byWord);
                a.draw (g, { 20, 116, W - 40, 60 });
            }
            break;
        case Analyzer::Capturing:
        {
            const auto& cap = proc.getCapture();
            text1 (g, "Listening: play the passage now.", { 20, 54, W - 40, 20 }, font (15.0f), text, left);
            bar (96, (float) cap.progress());
            text1 (g, juce::String (cap.usefulSeconds(), 1) + " / 10 s of useful signal", { 20, 110, W - 40, 18 }, font (13.0f), textDim, left);
            text1 (g, "Silences are skipped.", { 20, 132, W - 40, 18 }, font (12.5f), textFaint, left);
            break;
        }
        case Analyzer::Analysing:
            text1 (g, "Testing settings on the capture...", { 20, 54, W - 40, 20 }, font (15.0f), text, left);
            bar (96, an.getProgress (proc.getCapture()));
            text1 (g, "The real compressor runs each combination offline.", { 20, 110, W - 40, 18 }, font (13.0f), textDim, left);
            break;
        case Analyzer::Done:
            if (! res.ok)
            {
                text1 (g, res.message, { 20, 62, W - 40, 26 }, font (18.0f), caution, left);
                text1 (g, "Analyze needs about 8 seconds of signal above -50 dBFS.", { 20, 96, W - 40, 18 }, font (13.0f), textDim, left);
            }
            else
            {
                const auto& b = res.best;
                const char* names[] { "THRESHOLD", "RATIO", "ATTACK", "RELEASE" };
                const juce::String vals[] { valueText (proc, ids::threshold, b.threshold), valueText (proc, ids::ratio, b.ratio),
                                            valueText (proc, ids::attack, b.attack), valueText (proc, ids::release, b.release) };
                const float cw = (W - 40) / 4.0f;
                for (int i = 0; i < 4; ++i)
                {
                    text1 (g, names[i], { 20 + cw * (float) i, 42, cw, 14 }, labelFont (11.0f), textDim, left);
                    text1 (g, vals[i], { 20 + cw * (float) i, 58, cw, 24 }, font (17.5f), cyan, left);
                }
                text1 (g, "Typical " + juce::String (b.grTypical, 1) + " dB   Max " + juce::String (b.grMax, 1) + " dB   Makeup +" + juce::String (b.makeup, 1) + " dB",
                       { 20, 92, W - 40, 18 }, font (13.0f), text.withAlpha (.85f), left);
                juce::AttributedString a;
                a.append (res.sentence, font (13.5f), text);
                a.setWordWrap (juce::AttributedString::byWord);
                a.setLineSpacing (2.0f);
                a.draw (g, { 20, 116, W - 40, 44 });
                const bool autos = proc.getParam (ids::autoThr) > 0.5f || proc.getParam (ids::autoRel) > 0.5f;
                if (autos && ! proc.isPreviewing())
                    text1 (g, "Auto modes on: Preview and Apply use these fixed values.", { 20, 164, W - 40, 16 }, font (12.0f), textFaint, left);
            }
            break;
    }
}

//==============================================================================
// Preset browser
//==============================================================================
namespace { constexpr int kListX = 14, kListY = 54, kListW = 430, kRowH = 30; }

PresetBrowser::PresetBrowser (SwellCompProcessor& p) : proc (p)
{
    setTitle ("Presets");
    searchBox.setTextToShowWhenEmpty ("Search: SM7B, 808, pad, peaks, glue...", textFaint);
    searchBox.setFont (font (14.0f));
    searchBox.setColour (juce::TextEditor::backgroundColourId, boxFill);
    searchBox.setColour (juce::TextEditor::textColourId, text);
    searchBox.setColour (juce::TextEditor::outlineColourId, juce::Colours::white.withAlpha (.14f));
    searchBox.setColour (juce::TextEditor::focusedOutlineColourId, cyan.withAlpha (.7f));
    searchBox.setColour (juce::CaretComponent::caretColourId, text);
    searchBox.setIndents (10, 7);
    searchBox.addListener (this);
    searchBox.setTitle ("Search presets");
    searchBox.setTooltip ("Type a source or a problem: every word must match the name, category or description.");
    addAndMakeVisible (searchBox);

    juce::StringArray cats { "All" };
    cats.addArray (swell::presets::categories());
    cats.add ("User");
    for (auto& c : cats)
    {
        auto* chip = chips.add (new juce::TextButton (c));
        chip->setName ("Seg");
        chip->setTooltip (c == "All" ? juce::String ("Every preset") : (c == "User" ? juce::String ("Your saved presets") : "Category: " + c));
        chip->onClick = [this, c] { selectCategory (c == "All" ? juce::String() : c); };
        addAndMakeVisible (chip);
    }

    list.setModel (this);
    list.setRowHeight (kRowH);
    list.setColour (juce::ListBox::backgroundColourId, plotBottom);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::white.withAlpha (.1f));
    list.setOutlineThickness (1);
    list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, slate);
    list.setTitle ("Preset list");
    addAndMakeVisible (list);

    initButton.setTooltip ("Load the neutral starting point.");
    saveButton.setTooltip ("Save the current settings as a user preset.");
    folderButton.setTooltip ("Open the user preset folder in the Finder.");
    closeButton.setTooltip ("Close the browser (Esc).");
    closeButton.setName ("Primary");
    for (auto* b : { &initButton, &saveButton, &folderButton, &closeButton }) addAndMakeVisible (*b);
    initButton.onClick = [this] { proc.loadInitPreset(); rebuild(); };
    saveButton.onClick = [this] { if (onSaveRequest) onSaveRequest(); };
    folderButton.onClick = [this] { proc.getUserPresetFolder().createDirectory(); proc.getUserPresetFolder().revealToUser(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };
    setWantsKeyboardFocus (true);
    selectCategory ({});
}

PresetBrowser::~PresetBrowser() { list.setModel (nullptr); }
void PresetBrowser::refresh() { rebuild(); }
void PresetBrowser::setQuery (const juce::String& q) { searchBox.setText (q, true); rebuild(); }

void PresetBrowser::selectCategory (const juce::String& c)
{
    category = c;
    for (auto* chip : chips) chip->setToggleState ((chip->getButtonText() == "All" ? juce::String() : chip->getButtonText()) == c, juce::dontSendNotification);
    rebuild();
}

void PresetBrowser::rebuild()
{
    entries.clear();
    const auto query = searchBox.getText();
    if (category != "User")
    {
        const auto& bank = swell::presets::bank();
        for (int i : swell::presets::search (query, category))
        {
            const auto& pr = bank[(size_t) i];
            entries.push_back ({ false, i, {}, pr.name, pr.category, pr.description, pr.level, pr.needsSidechain });
        }
    }
    if (category.isEmpty() || category == "User")
    {
        juce::StringArray tokens;
        tokens.addTokens (query.toLowerCase(), " \t", "");
        tokens.removeEmptyStrings();
        for (auto& f : proc.getUserPresets())
        {
            const auto name = f.getFileNameWithoutExtension();
            bool all = true;
            for (auto& t : tokens) all = all && (name.toLowerCase().contains (t) || juce::String ("user").contains (t));
            if (all) entries.push_back ({ true, -1, f, name, "User", "Your preset, saved in " + proc.getUserPresetFolder().getFullPathName() + ".", {}, false });
        }
    }
    list.updateContent();
    detailRow = -1;
    for (int i = 0; i < (int) entries.size(); ++i)
        if (entries[(size_t) i].name == proc.getPresetName()) detailRow = i;
    loadingFromSelection = true;
    if (detailRow >= 0) { list.selectRow (detailRow); list.scrollToEnsureRowIsOnscreen (detailRow); }
    else list.deselectAllRows();
    loadingFromSelection = false;
    repaint();
}

void PresetBrowser::loadEntry (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) entries.size())) return;
    const auto& e = entries[(size_t) row];
    if (e.user) proc.loadUserPreset (e.file);
    else proc.loadFactoryPreset (e.index);
    detailRow = row;
    repaint();
}

void PresetBrowser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) entries.size())) return;
    const auto& e = entries[(size_t) row];
    if (selected)
    {
        g.setColour (panelHi); g.fillRect (0, 0, w, h);
        g.setColour (cyan); g.fillRect (0, 0, 3, h);
    }
    text1 (g, e.name, { 14, 0, (float) w - 150, (float) h }, font (14.0f, selected), selected ? text : text.withAlpha (.86f), juce::Justification::centredLeft);
    text1 (g, e.sc ? utf8 ("SC  \xc2\xb7  ") + e.category : e.category, { (float) w - 150, 0, 138, (float) h }, font (11.5f), e.sc ? caution.withAlpha (.85f) : textFaint,
           juce::Justification::centredRight);
}

void PresetBrowser::listBoxItemClicked (int row, const juce::MouseEvent&) { loadEntry (row); }
void PresetBrowser::selectedRowsChanged (int row) { if (! loadingFromSelection && row >= 0 && row != detailRow) loadEntry (row); }
void PresetBrowser::textEditorReturnKeyPressed (juce::TextEditor&) { if (! entries.empty()) { list.selectRow (0); loadEntry (0); list.grabKeyboardFocus(); } }

bool PresetBrowser::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    return false;
}

void PresetBrowser::paint (juce::Graphics& g)
{
    panelBackground (g, getLocalBounds().toFloat());
    const juce::Rectangle<int> d (kListX + kListW + 16, kListY, getWidth() - (kListX + kListW + 16) - 14, getHeight() - kListY - 60);
    g.setColour (plotBottom); g.fillRoundedRectangle (d.toFloat(), 6);
    auto area = d.reduced (20, 18);
    if (juce::isPositiveAndBelow (detailRow, (int) entries.size()))
    {
        const auto& e = entries[(size_t) detailRow];
        text1 (g, e.category.toUpperCase(), area.removeFromTop (16).toFloat(), labelFont (11.5f), cyan, juce::Justification::centredLeft);
        text1 (g, e.name, area.removeFromTop (34).toFloat(), font (21.0f, true), text, juce::Justification::centredLeft);
        area.removeFromTop (8);
        auto para = [&g, &area] (const juce::String& title, const juce::String& body, juce::Colour c)
        {
            if (body.isEmpty()) return;
            text1 (g, title, area.removeFromTop (16).toFloat(), labelFont (11.5f), textDim, juce::Justification::centredLeft);
            juce::AttributedString as;
            as.append (body, font (14.0f), c);
            as.setLineSpacing (3.0f);
            as.setWordWrap (juce::AttributedString::byWord);
            juce::TextLayout tl;
            tl.createLayout (as, (float) area.getWidth());
            tl.draw (g, area.removeFromTop ((int) std::ceil (tl.getHeight())).toFloat());
            area.removeFromTop (14);
        };
        para ("WHEN TO USE IT", e.description, text);
        para ("INPUT LEVEL", e.level, text.withAlpha (.78f));
        if (e.sc) para ("SIDECHAIN", "Needs an external sidechain: send the key signal to the plugin's sidechain input.", caution);
    }
    else
        text1 (g, entries.empty() ? "No preset matches this search." : "Click a preset to load it while the music plays. Arrows browse, Esc closes.",
               area.removeFromTop (40).toFloat(), font (14.0f), textDim, juce::Justification::topLeft);

    text1 (g, juce::String ((int) entries.size()) + " preset" + (entries.size() == 1 ? "" : "s"),
           { (float) kListX, (float) getHeight() - 40, (float) kListW, 18 }, font (11.5f), textFaint, juce::Justification::centredLeft);
}

void PresetBrowser::resized()
{
    searchBox.setBounds (kListX, 12, 280, 32);
    const int widths[] { 40, 62, 88, 58, 104, 138, 92, 50 };
    int x = kListX + 290;
    for (int i = 0; i < chips.size(); ++i) { chips[i]->setBounds (x, 14, widths[juce::jmin (i, 7)], 28); x += widths[juce::jmin (i, 7)] + 5; }
    list.setBounds (kListX, kListY, kListW, getHeight() - kListY - 48);
    const int bx = kListX + kListW + 16, by = getHeight() - 46;
    initButton.setBounds (bx, by, 70, 32);
    saveButton.setBounds (bx + 78, by, 84, 32);
    folderButton.setBounds (bx + 170, by, 80, 32);
    closeButton.setBounds (getWidth() - 14 - 90, by, 90, 32);
}
