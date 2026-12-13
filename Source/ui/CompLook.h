// Swell Comp — LookAndFeel on top of the shared navy kit (SwellNavyUi.h stays identical across plugins).
// Adds: knob values from the parameter text (4.0:1, 0.30 ms, -18.0 dB), the AUTO pill inside a knob,
// the Analyze button, segmented choices and the A/B slots.
#pragma once
#include "SwellNavyUi.h"

namespace swellui
{
class CompLook : public NavyLook
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& s) override
    {
        const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float d = std::min (r.getWidth(), r.getHeight());
        const auto circle = r.withSizeKeepingCentre (d, d);
        const bool hot = s.isMouseOverOrDragging();
        auto valueStr = s.getTextFromValue (s.getValue());
        if (s.getProperties().contains ("display")) valueStr = s.getProperties()["display"].toString();
        if (s.getName() == "big")
        {
            // number large in the centre, unit small underneath
            juce::String number = valueStr, unit;
            const int sp = valueStr.lastIndexOfChar (' ');
            if (sp > 0) { number = valueStr.substring (0, sp); unit = valueStr.substring (sp + 1); }
            number = number.replace ("-", juce::String::fromUTF8 ("\xe2\x88\x92"));
            drawBigKnob (g, circle, pos, number, hot, accent);
            const auto c = circle.getCentre();
            const juce::String sub = s.getProperties()["sub"].toString();
            text1 (g, sub.isNotEmpty() ? sub : unit, { c.x - 40, c.y + 17, 80, 16 }, labelFont (11.5f), textDim);
        }
        else if (s.getName() == "mini")
        {
            const float rArc = circle.getWidth() * .5f - 3.f, av = arcStart + pos * (arcEnd - arcStart);
            const auto c = circle.getCentre();
            juce::Path track, arc;
            track.addCentredArc (c.x, c.y, rArc, rArc, 0, arcStart, arcEnd, true);
            g.setColour (hot ? juce::Colour (0xff3a4758) : juce::Colour (0xff2e3a4a)); g.strokePath (track, roundStroke (2.2f));
            if (pos > .002f)
            {
                arc.addCentredArc (c.x, c.y, rArc, rArc, 0, arcStart, av, true);
                g.setColour (s.isEnabled() ? accent.withAlpha (hot ? 1.f : .8f) : textFaint); g.strokePath (arc, roundStroke (2.2f));
            }
            g.setColour (hot ? accent : text);
            g.drawLine ({ c.getPointOnCircumference (rArc + 2, av), c.getPointOnCircumference (rArc - 6, av) }, 1.8f);
            text1 (g, valueStr, circle.reduced (6), font (11.5f), hot ? text : textDim);
        }
        else
        {
            drawSmallKnob (g, circle, pos, valueStr, hot, accent);
        }
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down) override
    {
        const auto name = b.getName();
        const auto r = b.getLocalBounds().toFloat().reduced (.5f);
        const bool on = b.getToggleState();
        if (name == "Pill")
        {
            g.setColour (on ? accent.withAlpha (.16f) : boxFill); g.fillRoundedRectangle (r, r.getHeight() * .5f);
            g.setColour (on ? accent.withAlpha (.85f) : juce::Colours::white.withAlpha (over ? .26f : .14f));
            g.drawRoundedRectangle (r, r.getHeight() * .5f, 1);
            return;
        }
        if (name == "Seg" || name == "Slot")
        {
            g.setColour (on ? accent.withAlpha (.18f) : (over ? boxFillHot : boxFill)); g.fillRoundedRectangle (r, 4);
            g.setColour (on ? accent.withAlpha (.8f) : juce::Colours::white.withAlpha (over ? .22f : .12f)); g.drawRoundedRectangle (r, 4, 1);
            return;
        }
        if (name == "Analyze")
        {
            const bool open = b.getProperties()["menuOpen"];
            g.setColour (open ? accent.withAlpha (.16f) : (over ? boxFillHot : boxFill)); g.fillRoundedRectangle (r, 5);
            g.setColour (open ? accent.withAlpha (.85f) : accent.withAlpha (over ? .7f : .45f)); g.drawRoundedRectangle (r, 5, 1);
            return;
        }
        NavyLook::drawButtonBackground (g, b, c, over, down);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down) override
    {
        const auto name = b.getName();
        const auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        if (name == "Pill") { text1 (g, b.getButtonText(), r, labelFont (11.5f).withExtraKerningFactor (-.08f), on ? accent : (over ? text : textDim)); return; }
        if (name == "Round")
        {
            // like the shared look, but a translated word longer than LISTEN shrinks a little instead of being cut
            float size = 10.5f;
            while (size > 8.0f && juce::GlyphArrangement::getStringWidth (labelFont (size), b.getButtonText()) > r.getWidth() - 2.0f) size -= 0.5f;
            text1 (g, b.getButtonText(), r, labelFont (size), on ? accent : (over ? text : text.withAlpha (.8f)));
            return;
        }
        if (name == "Seg" || name == "Slot")
        {
            const auto col = ! b.isEnabled() ? (on ? accent.withAlpha (.55f) : textFaint) : (on ? accent : (over ? text : text.withAlpha (.8f)));
            text1 (g, b.getButtonText(), r, font (name == "Slot" ? 13.5f : 12.5f, name == "Slot"), col);
            return;
        }
        if (name == "Analyze")
        {
            // small level-bars icon + text
            const float x0 = 14, cy = r.getCentreY();
            const float hts[] { 6, 11, 16, 9, 5 };
            g.setColour (accent);
            for (int i = 0; i < 5; ++i) g.fillRoundedRectangle (x0 + (float) i * 3.6f, cy - hts[i] * .5f, 2.f, hts[i], 1.f);
            text1 (g, b.getButtonText(), r.withTrimmedLeft (36).withTrimmedRight (8), font (13.5f), over ? text : text.withAlpha (.9f),
                   juce::Justification::centredLeft);
            return;
        }
        NavyLook::drawButtonText (g, b, over, down);
    }
};
} // namespace swellui
