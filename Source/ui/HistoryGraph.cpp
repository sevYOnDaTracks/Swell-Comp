#include "HistoryGraph.h"
#include "../SwellLang.h"

using namespace swellui;

namespace
{
constexpr float kTopMargin = 10.0f;
const juce::Colour kInput (0xff3f5470), kInputLit (0xff8aa0bf);
juce::String minus (float v, int dec = 1)
{
    auto s = juce::String (std::abs (v), dec);
    return v < -0.05f ? utf8 ("\xe2\x88\x92") + s : s;
}
}

HistoryGraph::HistoryGraph (SwellCompProcessor& p) : proc (p)
{
    ring.assign (979, { -150.0f, -150.0f, -150.0f, 0.0f });
    setTooltip (swell::tr ("Input (slate, lit above the threshold), output (white) and gain reduction (cyan, scale on the right). "
                           "Drag the threshold line up or down.",
                           "Entrée (ardoise, éclairée au-dessus du seuil), sortie (blanc) et réduction de gain (cyan, échelle à droite). "
                           "Fais glisser la ligne de seuil vers le haut ou le bas.",
                           "Entrada (pizarra, iluminada por encima del umbral), salida (blanco) y reducción de ganancia (cian, escala a la derecha). "
                           "Arrastra la línea del umbral hacia arriba o hacia abajo."));
    setTitle (swell::tr ("Compression history", "Historique de compression", "Historial de compresión"));
}

void HistoryGraph::pull()
{
    swell::comp::HistoryFrame f;
    auto& fifo = proc.getHistory();
    while (fifo.pop (f))
    {
        ring[(size_t) head] = f;
        head = (head + 1) % (int) ring.size();
        ++received;
    }
}

float HistoryGraph::levelToY (float db) const noexcept
{
    const float h = (float) getHeight();
    const float t = (levelTopDb - db) / (levelTopDb - levelBottomDb);
    return juce::jlimit (0.0f, h, kTopMargin + t * (h - kTopMargin));
}

float HistoryGraph::yToLevel (float y) const noexcept
{
    const float h = (float) getHeight();
    return levelTopDb - (y - kTopMargin) / (h - kTopMargin) * (levelTopDb - levelBottomDb);
}

float HistoryGraph::shownThreshold() const
{
    return proc.getParam (ids::autoThr) > 0.5f ? proc.getAppliedThreshold() : proc.getParam (ids::threshold);
}

bool HistoryGraph::nearThreshold (juce::Point<float> pt) const
{
    return std::abs (pt.y - levelToY (shownThreshold())) < 8.0f;
}

void HistoryGraph::setThreshold (float db)
{
    if (auto* rp = proc.apvts.getParameter (ids::threshold))
        rp->setValueNotifyingHost (rp->convertTo0to1 (juce::jlimit (-60.0f, 0.0f, db)));
}

void HistoryGraph::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    drawPlotFrame (g, { 0, 0, w, h });

    // level grid (dBFS, left labels)
    for (float db : { -6.0f, -12.0f, -24.0f, -36.0f, -48.0f })
    {
        const float y = levelToY (db);
        g.setColour (juce::Colours::white.withAlpha (.05f));
        g.drawHorizontalLine (juce::roundToInt (y), 1.0f, w - 1.0f);
        text1 (g, minus (db, 0), { 7, y - 15, 40, 14 }, font (11.5f), textFaint, juce::Justification::centredLeft);
    }
    g.setColour (juce::Colours::white.withAlpha (.22f));
    g.drawHorizontalLine (juce::roundToInt (levelToY (0.0f)), 1.0f, w - 1.0f);
    text1 (g, "0 dBFS", { 7, levelToY (0.0f) + 1, 60, 14 }, font (11.5f), textFaint, juce::Justification::centredLeft);

    const int n = (int) ring.size();
    const float dx = (w - 2.0f) / (float) (n - 1);
    auto at = [this, n] (int i) -> const swell::comp::HistoryFrame& { return ring[(size_t) ((head + i) % n)]; };

    juce::Path in, out, key, grLine, grFill;
    in.startNewSubPath (1.0f, h);
    grFill.startNewSubPath (1.0f, 0.0f);
    bool keyShown = proc.getEngine().isSidechainActive();
    for (int i = 0; i < n; ++i)
    {
        const auto& f = at (i);
        const float x = 1.0f + (float) i * dx;
        in.lineTo (x, levelToY (f.inDb));
        const float yo = levelToY (f.outDb), yg = grToY (f.grDb), yk = levelToY (f.keyDb);
        if (i == 0) { out.startNewSubPath (x, yo); grLine.startNewSubPath (x, yg); key.startNewSubPath (x, yk); }
        else { out.lineTo (x, yo); grLine.lineTo (x, yg); key.lineTo (x, yk); }
        grFill.lineTo (x, yg);
    }
    in.lineTo (w - 1.0f, h); in.closeSubPath();
    grFill.lineTo (w - 1.0f, 0.0f); grFill.closeSubPath();

    const float thr = shownThreshold();
    const float ty = levelToY (thr);
    const bool autoOn = proc.getParam (ids::autoThr) > 0.5f;

    // input, lit where it goes over the threshold (what triggers the compression)
    g.setColour (kInput.withAlpha (.62f)); g.fillPath (in);
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (juce::Rectangle<int> (0, 0, getWidth(), juce::roundToInt (ty)));
        g.setColour (kInputLit.withAlpha (.75f)); g.fillPath (in);
    }
    if (keyShown)
    {
        juce::Path dashed;
        const float dashes[] { 3.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, key, dashes, 2);
        g.setColour (caution.withAlpha (.7f)); g.fillPath (dashed);
    }
    g.setColour (juce::Colours::white.withAlpha (.82f)); g.strokePath (out, roundStroke (1.3f));

    // gain reduction: cyan, from the top
    g.setColour (cyan.withAlpha (.10f)); g.fillPath (grFill);
    g.setColour (cyan.withAlpha (.16f)); g.strokePath (grLine, roundStroke (6.0f));
    g.setColour (cyan); g.strokePath (grLine, roundStroke (1.8f));

    // GR scale (right, cyan)
    for (float gdb : { 3.0f, 6.0f, 12.0f, 18.0f })
    {
        const float y = grToY (gdb);
        g.setColour (cyan.withAlpha (.45f));
        g.drawHorizontalLine (juce::roundToInt (y), w - 8.0f, w - 1.0f);
        text1 (g, utf8 ("\xe2\x88\x92") + juce::String ((int) gdb), { w - 50, y - 7, 38, 14 }, font (11.5f), cyan.withAlpha (.85f), juce::Justification::centredRight);
    }
    text1 (g, "GR dB", { w - 70, h - 18, 58, 14 }, font (11.5f), cyan.withAlpha (.7f), juce::Justification::centredRight);

    // live reduction next to the newest point
    const float grNow = at (n - 1).grDb;
    if (grNow > 0.05f)
        text1 (g, minus (-grNow), { w - 112, grToY (grNow) + 3, 54, 16 }, font (13.5f, true), cyan, juce::Justification::centredRight);

    // threshold line + handle
    {
        const auto col = autoOn ? cyan : juce::Colours::white;
        if (autoOn) { g.setColour (col.withAlpha (.85f)); g.drawLine (1.0f, ty, w - 1.0f, ty, 1.2f); }
        else
        {
            juce::Path line, dashed;
            line.startNewSubPath (1.0f, ty); line.lineTo (w - 1.0f, ty);
            const float dashes[] { 6.0f, 4.0f };
            juce::PathStrokeType (hot || dragging ? 1.6f : 1.1f).createDashedStroke (dashed, line, dashes, 2);
            g.setColour (col.withAlpha (hot || dragging ? .95f : .6f)); g.fillPath (dashed);
        }
        const juce::Point<float> c (w * .5f, ty);
        g.setColour (plotBottom); g.fillEllipse (c.x - 6, c.y - 6, 12, 12);
        g.setColour (col.withAlpha (hot || dragging ? 1.0f : .85f)); g.drawEllipse (c.x - 6, c.y - 6, 12, 12, 1.8f);
        const juce::String label = (autoOn ? "AUTO  " : "") + minus (thr) + " dB";
        const float ly = ty < 26 ? ty + 6 : ty - 22;
        text1 (g, label, { c.x + 12, ly, 140, 16 }, font (13.0f, hot || dragging || autoOn), autoOn ? cyan : text.withAlpha (hot || dragging ? 1.0f : .75f),
               juce::Justification::centredLeft);
    }
}

void HistoryGraph::mouseMove (const juce::MouseEvent& e)
{
    const bool h = nearThreshold (e.position);
    if (h != hot) { hot = h; repaint(); }
    const bool autoOn = proc.getParam (ids::autoThr) > 0.5f;
    setMouseCursor (h && ! autoOn ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void HistoryGraph::mouseExit (const juce::MouseEvent&) { if (hot) { hot = false; repaint(); } }

void HistoryGraph::mouseDown (const juce::MouseEvent& e)
{
    if (! nearThreshold (e.position) || proc.getParam (ids::autoThr) > 0.5f) return;
    dragging = true;
    dragStartDb = proc.getParam (ids::threshold);
    dragStartY = e.position.y;
    if (auto* rp = proc.apvts.getParameter (ids::threshold)) rp->beginChangeGesture();
    repaint();
}

void HistoryGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float dbPerPx = (levelTopDb - levelBottomDb) / ((float) getHeight() - kTopMargin);
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    setThreshold (dragStartDb - (e.position.y - dragStartY) * dbPerPx * fine);
    repaint();
}

void HistoryGraph::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    if (auto* rp = proc.apvts.getParameter (ids::threshold)) rp->endChangeGesture();
    repaint();
}

void HistoryGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! nearThreshold (e.position) || proc.getParam (ids::autoThr) > 0.5f) return;
    if (auto* rp = proc.apvts.getParameter (ids::threshold))
    {
        rp->beginChangeGesture();
        rp->setValueNotifyingHost (rp->getDefaultValue());
        rp->endChangeGesture();
    }
}
