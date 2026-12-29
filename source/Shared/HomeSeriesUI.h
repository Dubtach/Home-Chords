#pragma once

#include <JuceHeader.h>
#include <functional>
#include <cmath>

// =============================================================================
// Home series look, carried over from Home-Disto / Home-Sidechain: near-
// black chassis, saturated gradient cards, dark embossed text on top of
// them. Colours, font(), and the card/well/brand painters below are the
// same tokens those two plugins use, so Home-Chords reads as the same
// product family.
//
// This file additionally defines ChordCard, the one genuinely new
// component this plugin needs -- everything else here is the existing kit.
//
// Header-only and defined inline, matching the existing convention for
// this file (each "Home" plugin currently carries its own copy rather
// than a shared submodule).
// =============================================================================

namespace homeUI
{
    inline const juce::Colour chassis  (0xff09090b);
    inline const juce::Colour face     (0xff111114);
    inline const juce::Colour faceEdge (0xff222228);
    inline const juce::Colour rule     (0xff1e1e24);
    inline const juce::Colour slot     (0xff161618);
    inline const juce::Colour slotAlt  (0xff1a1a1e);
    inline const juce::Colour slotEdge (0xff2a2a30);
    inline const juce::Colour ink      (0xff09090b);   // text sitting on a card
    inline const juce::Colour cyan     (0xff00e5ff);
    inline const juce::Colour green    (0xff00ff87);
    inline const juce::Colour purple   (0xffb900ff);
    inline const juce::Colour pink     (0xffff007f);
    inline const juce::Colour warn     (0xffff6b7a);
    inline const juce::Colour amber    (0xffffc94d);   // drums

    inline juce::Font font (float size, bool bold = true)
    {
        return juce::Font (juce::FontOptions (size).withName ("Helvetica")
                                                   .withStyle (bold ? "Bold" : "Plain"));
    }

    // ---- v9 theme: one neutral box, one label style, one text style ----------
    inline const juce::Colour boxTop    (0xff1c1d23);
    inline const juce::Colour boxBottom (0xff15161b);
    inline const juce::Colour boxEdge   (0xff2e2f38);
    inline const juce::Colour labelInk  (0xff8b8d9a);   // muted gray, for every caption
    inline const juce::Colour textInk   (0xffe9e9ee);   // off-white, for every control's text
    inline const juce::Colour arrowInk  (0xff9ea0ac);   // stepper arrows: gray, never an accent colour

    constexpr float labelSize = 9.0f;
    constexpr float textSize  = 13.0f;

    // One box style for every group of controls: neutral border, soft vertical
    // gradient, a thin highlight along the top edge and a soft shadow.
    inline void drawBox (juce::Graphics& g, juce::Rectangle<float> bounds, float radius = 8.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.fillRoundedRectangle (bounds.translated (0.0f, 1.5f).expanded (0.5f), radius);

        g.setGradientFill (juce::ColourGradient (boxTop, bounds.getX(), bounds.getY(),
                                                 boxBottom, bounds.getX(), bounds.getBottom(), false));
        g.fillRoundedRectangle (bounds, radius);

        g.setColour (boxEdge);
        g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);

        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawLine (bounds.getX() + radius, bounds.getY() + 1.5f, bounds.getRight() - radius, bounds.getY() + 1.5f, 1.0f);
    }

    inline void drawDivider (juce::Graphics& g, float x, float y0, float y1)
    {
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.fillRect (x, y0, 1.0f, y1 - y0);
    }

    // The one label style: small, bold, upper case, widely tracked, muted gray.
    inline void drawLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                           juce::Justification justification = juce::Justification::centredLeft,
                           juce::Colour colour = labelInk, float size = labelSize, float spacing = 0.9f)
    {
        const auto upper = text.toUpperCase();

        if (upper.isEmpty())
            return;

        const auto f = font (size);
        g.setFont (f);
        g.setColour (colour);

        float total = 0.0f;
        for (int i = 0; i < upper.length(); ++i)
            total += juce::TextLayout::getStringWidth (f, upper.substring (i, i + 1)) + spacing;
        total -= spacing;

        float x = area.getX();
        if (justification.testFlags (juce::Justification::horizontallyCentred))
            x = area.getCentreX() - total * 0.5f;
        else if (justification.testFlags (juce::Justification::right))
            x = area.getRight() - total;

        for (int i = 0; i < upper.length(); ++i)
        {
            const auto glyph = upper.substring (i, i + 1);
            const float w = juce::TextLayout::getStringWidth (f, glyph);
            g.drawText (glyph, juce::Rectangle<float> (x, area.getY(), w + 2.0f, area.getHeight()),
                        juce::Justification::centredLeft, false);
            x += w + spacing;
        }
    }

    inline float labelWidth (const juce::String& text, float size = labelSize, float spacing = 0.9f)
    {
        const auto f = font (size);
        float total = 0.0f;
        const auto upper = text.toUpperCase();
        for (int i = 0; i < upper.length(); ++i)
            total += juce::TextLayout::getStringWidth (f, upper.substring (i, i + 1)) + spacing;
        return total - spacing;
    }

    inline void drawChevron (juce::Graphics& g, float cx, float cy, float half, bool pointsLeft,
                             juce::Colour colour, float thickness = 1.8f)
    {
        const float dir = pointsLeft ? -1.0f : 1.0f;
        juce::Path p;
        p.startNewSubPath (cx - dir * half * 0.5f, cy - half);
        p.lineTo (cx + dir * half * 0.5f, cy);
        p.lineTo (cx - dir * half * 0.5f, cy + half);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // A saturated card: drop shadow, vertical gradient, glass sheen along the
    // top, a fine cross-hatch, and a hard dark edge.
    inline void drawCard (juce::Graphics& g, juce::Rectangle<float> bounds, juce::Colour base)
    {
        for (int i = 1; i <= 6; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.11f * static_cast<float> (7 - i)));
            g.fillRoundedRectangle (bounds.expanded (static_cast<float> (i) * 0.4f)
                                          .translated (0.0f, 1.6f + static_cast<float> (i) * 0.45f), 8.0f);
        }

        juce::ColourGradient body (base, bounds.getX(), bounds.getY(),
                                   base.darker (0.20f), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill (body);
        g.fillRoundedRectangle (bounds, 6.0f);

        {
            const auto sheenArea = bounds.withHeight (bounds.getHeight() * 0.42f);
            juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.10f), sheenArea.getX(), sheenArea.getY(),
                                        juce::Colours::white.withAlpha (0.0f), sheenArea.getX(), sheenArea.getBottom(), false);
            juce::Path clip;
            clip.addRoundedRectangle (bounds, 6.0f);

            g.saveState();
            g.reduceClipRegion (clip);
            g.setGradientFill (sheen);
            g.fillRect (sheenArea);
            g.restoreState();
        }

        g.setColour (juce::Colours::black.withAlpha (0.12f));

        for (float y = bounds.getY() + 4.0f; y < bounds.getBottom() - 2.0f; y += 4.0f)
            g.drawLine (bounds.getX() + 2.0f, y, bounds.getRight() - 2.0f, y, 1.2f);

        for (float x = bounds.getX() + 4.0f; x < bounds.getRight() - 2.0f; x += 4.0f)
            g.drawLine (x, bounds.getY() + 2.0f, x, bounds.getBottom() - 2.0f, 1.2f);

        g.setColour (juce::Colours::black.withAlpha (0.50f));
        g.drawRoundedRectangle (bounds, 6.0f, 2.0f);
    }

    // Dark text on a card, with the same faint emboss Home-Disto uses.
    inline void drawCardText (juce::Graphics& g, const juce::String& text,
                              juce::Rectangle<float> area, float size,
                              juce::Justification justification = juce::Justification::centred,
                              float alpha = 1.0f)
    {
        g.setFont (font (size));
        g.setColour (juce::Colours::black.withAlpha (0.30f * alpha));
        g.drawText (text, area.translated (0.0f, 1.0f), justification, false);
        g.setColour (ink.withAlpha (alpha));
        g.drawText (text, area, justification, false);
    }

    inline void drawCardTitle (juce::Graphics& g, const juce::String& title, juce::Rectangle<float> card)
    {
        const auto row = juce::Rectangle<float> (card.getX(), card.getY() + 7.0f, card.getWidth(), 15.0f);
        drawCardText (g, title, row, 12.0f);

        const float width = 20.0f;
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawLine (card.getCentreX() - width, row.getBottom() + 1.0f,
                    card.getCentreX() + width, row.getBottom() + 1.0f, 1.2f);
    }

    // A recessed dark well, for anything that needs to read as a screen.
    inline void drawWell (juce::Graphics& g, juce::Rectangle<float> bounds, float radius = 5.0f)
    {
        g.setColour (chassis.withAlpha (0.92f));
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawRoundedRectangle (bounds, radius, 1.4f);
    }

    inline void drawTrackedText (juce::Graphics& g, const juce::String& text,
                                 float x, float y, float height, float totalWidth, float size)
    {
        if (text.isEmpty())
            return;

        const auto f = font (size);
        g.setFont (f);

        float natural = 0.0f;

        for (int i = 0; i < text.length(); ++i)
            natural += juce::TextLayout::getStringWidth (f, text.substring (i, i + 1));

        const float extra = text.length() > 1
            ? (totalWidth - natural) / static_cast<float> (text.length() - 1)
            : 0.0f;

        float cursor = x;

        for (int i = 0; i < text.length(); ++i)
        {
            const auto glyph = text.substring (i, i + 1);
            const auto width = juce::TextLayout::getStringWidth (f, glyph);
            g.drawText (glyph, juce::Rectangle<float> (cursor, y, width + 2.0f, height),
                        juce::Justification::centredLeft, false);
            cursor += width + extra;
        }
    }

    // The Home-series header: name, accent half, company line, hairline rule.
    inline void drawBrand (juce::Graphics& g, const juce::String& tail, juce::Colour accent,
                           float x, float y, float ruleRight)
    {
        const auto titleFont = font (22.0f);
        g.setFont (titleFont);

        const juce::String head ("Home-");
        const auto headWidth = juce::TextLayout::getStringWidth (titleFont, head);
        const auto tailWidth = juce::TextLayout::getStringWidth (titleFont, tail);

        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawText (head, juce::Rectangle<float> (x + 1.0f, y + 1.0f, headWidth, 28.0f),
                    juce::Justification::centredLeft, false);
        g.drawText (tail, juce::Rectangle<float> (x + headWidth + 1.0f, y + 1.0f, tailWidth + 8.0f, 28.0f),
                    juce::Justification::centredLeft, false);

        g.setColour (juce::Colours::white);
        g.drawText (head, juce::Rectangle<float> (x, y, headWidth, 28.0f),
                    juce::Justification::centredLeft, false);
        g.setColour (accent);
        g.drawText (tail, juce::Rectangle<float> (x + headWidth, y, tailWidth + 8.0f, 28.0f),
                    juce::Justification::centredLeft, false);

        g.setColour (juce::Colours::white.withAlpha (0.4f));
        drawTrackedText (g, "DUBTACH DSP", x + 1.0f, y + 28.0f, 11.0f, headWidth + tailWidth, 8.0f);

        g.setColour (rule);
        g.drawLine (x, y + 46.0f, ruleRight, y + 46.0f, 2.0f);
    }

    // A small square lamp with a caption, used for MIDI/link activity.
    inline void drawLamp (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& label,
                          juce::Colour colour, float activity, bool steady)
    {
        const float level = juce::jlimit (0.0f, 1.0f, (steady ? 0.55f : 0.0f) + activity * 0.75f);
        const auto dot = juce::Rectangle<float> (area.getX(), area.getCentreY() - 3.0f, 6.0f, 6.0f);

        if (level > 0.45f)
        {
            g.setColour (colour.withAlpha ((level - 0.45f) * 0.55f));
            g.fillEllipse (dot.expanded (4.0f));
        }

        g.setColour (colour.withAlpha (juce::jmax (0.16f, level)));
        g.fillEllipse (dot);

        g.setFont (font (8.5f));
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.drawText (label, area.withTrimmedLeft (11.0f), juce::Justification::centredLeft, false);
    }

    // =========================================================================
    // Controls
    // =========================================================================

    // A stepper arrow -- a triangle on a small dark tile, for "previous /
    // next" through a list or a value (Octave -/+ here).
    class ChevronButton : public juce::Button
    {
    public:
        enum Direction { left, right };

        ChevronButton (Direction directionIn, juce::Colour accentColour = juce::Colour (0xff9ea0ac))
            : juce::Button ("Chevron"), direction (directionIn), accent (accentColour)
        {
        }

        void setAccent (juce::Colour c) { accent = c; repaint(); }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.0f);
            const bool enabled = isEnabled();

            g.setColour (juce::Colours::black.withAlpha (! enabled ? 0.20f : (down ? 0.55f : (over ? 0.42f : 0.30f))));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (accent.withAlpha (! enabled ? 0.15f : (over ? 0.75f : 0.45f)));
            g.drawRoundedRectangle (r, 6.0f, 1.1f);

            const float cx = r.getCentreX();
            const float cy = r.getCentreY();
            const float size = juce::jmin (r.getWidth(), r.getHeight()) * 0.26f;

            juce::Path tri;

            if (direction == left)
                tri.addTriangle (cx + size * 0.55f, cy - size, cx + size * 0.55f, cy + size, cx - size * 0.65f, cy);
            else
                tri.addTriangle (cx - size * 0.55f, cy - size, cx - size * 0.55f, cy + size, cx + size * 0.65f, cy);

            g.setColour (juce::Colours::white.withAlpha (! enabled ? 0.2f : (over ? 0.9f : 0.42f)));
            g.fillPath (tri);
        }

    private:
        Direction direction;
        juce::Colour accent;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChevronButton)
    };

    // Matches Home-Disto's rotary slider exactly: dark body, tick ring, a
    // neon glow arc under a white arc, and a glowing pointer needle.
    class Knob : public juce::Slider
    {
    public:
        Knob (const juce::String& captionText, juce::Colour accentColour = cyan)
            : caption (captionText), accent (accentColour)
        {
            setSliderStyle (juce::Slider::RotaryVerticalDrag);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setRotaryParameters (startAngle, endAngle, true);
            setName (captionText);
        }

        std::function<juce::String (double)> valueText;

        void setCaption (const juce::String& c) { caption = c; repaint(); }
        void setAccent (juce::Colour c) { accent = c; repaint(); }
        // A colour for the caption and the value text (transparent: the normal ink), to set one knob apart from its neighbours.
        void setTextTint (juce::Colour c) { textTint = c; repaint(); }

        // A small dial with its caption over its value, beside it:
        //
        //    (dial)  VELOCITY
        //            100
        void setDialSize (float diameter) { dialDiameter = diameter; repaint(); }

        // Only the dial, no caption or value (the box around it says what it is).
        void setDialOnly (bool only) { dialOnly = only; repaint(); }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds().toFloat();

            const float dialSize = juce::jmin (area.getHeight(), dialDiameter);
            auto dialArea = area.removeFromLeft (dialSize).withSizeKeepingCentre (dialSize, dialSize);
            area.removeFromLeft (5.0f);

            const float cx = dialArea.getCentreX();
            const float cy = dialArea.getCentreY();
            const float radius = dialSize * 0.5f - 0.5f;
            const float arcRadius = radius - 2.5f;
            const auto proportion = juce::jlimit (0.0f, 1.0f,
                                                  static_cast<float> (valueToProportionOfLength (getValue())));
            const float angle = startAngle + proportion * (endAngle - startAngle);
            const bool on = isEnabled();
            const auto colour = on ? accent : juce::Colours::grey;

            g.setColour (juce::Colour (0xff101014));
            g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.0f);

            juce::Path track;
            track.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
            g.setColour (juce::Colours::white.withAlpha (0.14f));
            g.strokePath (track, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (angle > startAngle + 0.001f)
            {
                juce::Path value;
                value.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, startAngle, angle, true);
                g.setColour (colour);
                g.strokePath (value, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            g.setColour (juce::Colours::white.withAlpha (on ? 0.95f : 0.45f));
            g.drawLine (cx + std::sin (angle) * radius * 0.15f, cy - std::cos (angle) * radius * 0.15f,
                        cx + std::sin (angle) * (arcRadius - 2.5f), cy - std::cos (angle) * (arcRadius - 2.5f), 1.6f);

            if (dialOnly)
                return;

            // Caption over value.
            auto captionRow = area.removeFromTop (area.getHeight() * 0.5f);
            g.setFont (font (8.0f));
            g.setColour ((textTint.isTransparent() ? labelInk : textTint.withAlpha (0.85f)).withAlpha (on ? 1.0f : 0.5f));
            g.drawFittedText (caption.toUpperCase(), captionRow.withTrimmedTop (2.0f).toNearestInt(),
                              juce::Justification::bottomLeft, 1, 0.75f);

            g.setFont (font (11.5f));
            g.setColour ((textTint.isTransparent() ? textInk : textTint).withAlpha (on ? 1.0f : 0.5f));
            g.drawFittedText (valueText != nullptr ? valueText (getValue()) : juce::String (getValue(), 2),
                              area.withTrimmedBottom (2.0f).toNearestInt(), juce::Justification::topLeft, 1, 0.8f);
        }

    private:
        static constexpr float startAngle = juce::MathConstants<float>::pi * 1.22f;
        static constexpr float endAngle = juce::MathConstants<float>::pi * 2.78f;

        juce::String caption;
        juce::Colour accent;
        juce::Colour textTint { juce::Colours::transparentBlack };
        float dialDiameter = 24.0f;
        bool dialOnly = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
    };

    // The little "metronome + 4/4" pill that sits in the timeline's corner.
    // Click it (the editor shows the menu) to change the time signature.
    class TimeSigChip : public juce::Button
    {
    public:
        TimeSigChip() : juce::Button ("TimeSig") {}

        void setLabel (const juce::String& newLabel)
        {
            if (label != newLabel)
            {
                label = newLabel;
                repaint();
            }
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            // A square-cornered cell that sits in the ruler band like a part of it: the signature and a small caret.
            auto bounds = getLocalBounds().toFloat().reduced (0.5f);

            g.setColour (juce::Colour (0xff101014).withAlpha (down ? 1.0f : 0.9f));
            g.fillRoundedRectangle (bounds, 3.0f);
            g.setColour ((down || over ? juce::Colours::white : juce::Colour (0xff3a3b46)).withAlpha (down ? 0.55f : (over ? 0.35f : 1.0f)));
            g.drawRoundedRectangle (bounds, 3.0f, 1.0f);

            auto caret = bounds.removeFromRight (12.0f);
            juce::Path tri;
            tri.addTriangle (caret.getCentreX() - 2.5f, caret.getCentreY() - 1.2f,
                             caret.getCentreX() + 2.5f, caret.getCentreY() - 1.2f,
                             caret.getCentreX(), caret.getCentreY() + 2.2f);
            g.setColour (arrowInk.withAlpha (over ? 0.9f : 0.42f));
            g.fillPath (tri);

            g.setFont (font (11.5f, true));
            g.setColour (textInk);
            g.drawText (label, bounds.withTrimmedLeft (2.0f), juce::Justification::centred, false);
        }

    private:
        juce::String label { "4/4" };
    };

    // A small labelled on/off tile -- a tick on a dark square when on,
    // empty when off, with a text label (set via setButtonText()) to its
    // right. Used for Auto Inversion; general-purpose beyond that.
    // A small square icon button for the transport row (play/stop, restart,
    // loop, host sync). Loop and link are toggles that light up when on.
    class IconButton : public juce::Button
    {
    public:
        enum class Icon { play, stop, restart, loop, link, record };

        IconButton (Icon iconIn, juce::Colour accentColour) : juce::Button ("Icon"), icon (iconIn), accent (accentColour) {}

        // flat: no tile, just the glyph (lit when toggled on). round: the big
        // glowing play / stop button.
        void setFlat (bool shouldBeFlat) { flat = shouldBeFlat; repaint(); }
        void setRound (bool shouldBeRound) { round = shouldBeRound; repaint(); }

        void setIcon (Icon newIcon)
        {
            if (icon != newIcon)
            {
                icon = newIcon;
                repaint();
            }
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
            const bool enabled = isEnabled();
            const bool on = getToggleState() && getClickingTogglesState();
            const float fade = enabled ? 1.0f : 0.35f;

            if (round)
            {
                // The glow reaches 3 px past the disc, so the disc is kept small enough for it to fit inside the
                // button's own box (a bigger disc made the glow end in a hard square edge).
                const float side = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 6.0f;
                const auto disc = bounds.withSizeKeepingCentre (juce::jmax (14.0f, side), juce::jmax (14.0f, side));

                if (enabled)
                {
                    for (int i = 4; i >= 1; --i)
                    {
                        g.setColour (accent.withAlpha (0.045f * static_cast<float> (5 - i) * (over ? 1.3f : 1.0f)));
                        g.fillEllipse (disc.expanded (static_cast<float> (i) * 0.75f));
                    }
                }

                g.setGradientFill (juce::ColourGradient (accent.brighter (0.25f).withAlpha (fade), disc.getX(), disc.getY(),
                                                         accent.darker (0.35f).withAlpha (fade), disc.getX(), disc.getBottom(), false));
                g.fillEllipse (disc);
                g.setColour (juce::Colours::white.withAlpha (0.30f * fade));
                g.drawEllipse (disc.reduced (0.5f), 1.0f);

                g.setColour (ink.withAlpha (0.92f * fade));
                const auto cc = disc.getCentre();
                const float rr = disc.getWidth() * 0.22f;

                if (icon == Icon::stop)
                    g.fillRoundedRectangle (cc.x - rr * 0.85f, cc.y - rr * 0.85f, rr * 1.7f, rr * 1.7f, 2.0f);
                else
                {
                    juce::Path tri;
                    tri.addTriangle (cc.x - rr * 0.7f, cc.y - rr, cc.x - rr * 0.7f, cc.y + rr, cc.x + rr * 1.05f, cc.y);
                    g.fillPath (tri);
                }

                return;
            }

            if (flat)
            {
                if (on || down || (over && enabled))
                {
                    g.setColour (on ? accent.withAlpha (0.16f * fade) : juce::Colours::white.withAlpha (down ? 0.12f : 0.07f));
                    g.fillRoundedRectangle (bounds, 6.0f);
                }
            }
            else
            {
                g.setColour (on ? accent.withAlpha (0.22f * fade) : juce::Colours::white.withAlpha ((down ? 0.16f : (over && enabled ? 0.11f : 0.06f))));
                g.fillRoundedRectangle (bounds, 7.0f);
                g.setColour ((on ? accent : juce::Colours::white).withAlpha ((on ? 0.9f : (over && enabled ? 0.45f : 0.20f)) * fade));
                g.drawRoundedRectangle (bounds, 7.0f, 1.1f);
            }

            const auto colour = (on ? accent.brighter (0.25f) : (flat ? arrowInk.brighter (0.5f) : juce::Colours::white)).withAlpha (0.92f * fade);
            g.setColour (colour);

            const auto c = bounds.getCentre();
            const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.27f;
            const auto stroke = juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

            switch (icon)
            {
                case Icon::play:
                {
                    juce::Path p;
                    p.addTriangle (c.x - r * 0.7f, c.y - r, c.x - r * 0.7f, c.y + r, c.x + r * 1.0f, c.y);
                    g.fillPath (p);
                    break;
                }
                case Icon::stop:
                    g.fillRoundedRectangle (c.x - r * 0.85f, c.y - r * 0.85f, r * 1.7f, r * 1.7f, 2.0f);
                    break;
                case Icon::restart:
                {
                    g.fillRoundedRectangle (c.x - r * 1.0f, c.y - r, 2.2f, r * 2.0f, 1.0f);
                    juce::Path p;
                    p.addTriangle (c.x + r * 1.0f, c.y - r, c.x + r * 1.0f, c.y + r, c.x - r * 0.45f, c.y);
                    g.fillPath (p);
                    break;
                }
                case Icon::loop:
                {
                    // An open ring with an arrowhead: "repeat".
                    const float a0 = 0.9f, a1 = juce::MathConstants<float>::twoPi - 0.2f;
                    juce::Path ring;
                    ring.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
                    g.strokePath (ring, stroke);

                    const float tipX = c.x + std::sin (a1) * r, tipY = c.y - std::cos (a1) * r;
                    juce::Path head;
                    head.addTriangle (tipX + 4.0f, tipY - 1.5f, tipX - 3.0f, tipY - 3.5f, tipX - 1.0f, tipY + 3.5f);
                    g.fillPath (head);
                    break;
                }
                case Icon::record:
                {
                    // A red dot; while recording: a white dot inside a solid red square box.
                    if (getToggleState())
                    {
                        const auto box = bounds.reduced (1.5f);
                        g.setColour (juce::Colour (0xffff3b4e).withAlpha (fade));
                        g.fillRoundedRectangle (box, 5.0f);
                        g.setColour (juce::Colours::white.withAlpha (fade));
                    }
                    else
                    {
                        g.setColour (juce::Colour (0xffff3b4e).withAlpha (0.8f));
                    }
                    g.fillEllipse (c.x - r * 1.0f, c.y - r * 1.0f, r * 2.0f, r * 2.0f);
                    break;
                }
                case Icon::link:
                {
                    // Two interlocking chain links.
                    for (int i = 0; i < 2; ++i)
                    {
                        juce::Path link;
                        link.addRoundedRectangle (-r * 1.05f, -r * 0.5f, r * 1.4f, r * 1.0f, r * 0.5f);
                        g.strokePath (link, stroke, juce::AffineTransform::rotation (-0.6f).translated (c.x + (i == 0 ? -r * 0.35f : r * 0.35f), c.y)
                                                                      .scaled (1.0f, 1.0f, c.x, c.y));
                    }
                    break;
                }
            }
        }

    private:
        Icon icon;
        juce::Colour accent;
        bool flat = false;
        bool round = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IconButton)
    };

    class Checkbox : public juce::Button
    {
    public:
        explicit Checkbox (juce::Colour accentColour = cyan)
            : juce::Button ("Checkbox"), accent (accentColour)
        {
            setClickingTogglesState (true);
        }

        void setAccent (juce::Colour c) { accent = c; repaint(); }
        void setBackdrop (bool on) { backdrop = on; repaint(); }   // a dark plate behind it, for sitting over the timeline

        void paintButton (juce::Graphics& g, bool over, bool /*down*/) override
        {
            auto bounds = getLocalBounds().toFloat();
            if (backdrop)
            {
                g.setColour (juce::Colour (0xff101014).withAlpha (0.96f));
                g.fillRoundedRectangle (bounds, 3.0f);
                g.setColour (juce::Colour (0xff3a3b46));
                g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.0f);
                bounds.reduce (3.0f, 0.0f);
            }
            const auto box = bounds.removeFromLeft (bounds.getHeight()).reduced (2.0f);
            const bool on = getToggleState();

            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.fillRoundedRectangle (box, 3.0f);
            g.setColour ((on ? accent : juce::Colours::white).withAlpha (on ? 0.9f : (over ? 0.5f : 0.3f)));
            g.drawRoundedRectangle (box, 3.0f, 1.2f);

            if (on)
            {
                juce::Path tick;
                tick.startNewSubPath (box.getX() + box.getWidth() * 0.22f, box.getCentreY());
                tick.lineTo (box.getX() + box.getWidth() * 0.42f, box.getBottom() - box.getHeight() * 0.22f);
                tick.lineTo (box.getRight() - box.getWidth() * 0.18f, box.getY() + box.getHeight() * 0.22f);

                g.setColour (accent);
                g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            auto textArea = bounds.withTrimmedLeft (6.0f);
            g.setFont (font (10.5f, false));
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.drawText (getButtonText(), textArea, juce::Justification::centredLeft, false);
        }

    private:
        juce::Colour accent;
        bool backdrop = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Checkbox)
    };

    // =========================================================================
    // ChordCard -- new for Home-Chords.
    //
    // One diatonic-chord pad: QWERTY key cap, roman numeral, chord name.
    // Colour follows chord quality (set by the caller) rather than an
    // arbitrary per-slot rainbow, since quality is genuine information.
    // Pressed state is driven every frame from a 0-1 "lit" amount so a key
    // release fades rather than snapping off; mouse clicks audition the
    // chord through the same onPressStart/onPressEnd path a keyboard key
    // uses, via the processor's real-time-safe slot-hold API.
    // =========================================================================
    class ChordCard : public juce::Component,
                      public juce::SettableTooltipClient
    {
    public:
        ChordCard() = default;

        void setContent (const juce::String& keyLabel, const juce::String& roman,
                         const juce::String& name, juce::Colour accentColour)
        {
            keyCap = keyLabel;
            romanText = roman;
            nameText = name;
            accent = accentColour;
            repaint();
        }

        void setEmpty()
        {
            keyCap.clear();
            romanText.clear();
            nameText.clear();
            repaint();
        }

        bool hasChord() const noexcept { return nameText.isNotEmpty(); }

        // Shows a small dot in the corner when this slot has a quality/
        // extension override active, so an edited slot reads differently
        // from a plain diatonic one at a glance.
        void setHasOverride (bool overridden) noexcept
        {
            if (hasOverrideFlag != overridden)
            {
                hasOverrideFlag = overridden;
                repaint();
            }
        }

        // 0 = at rest, 1 = fully lit. The editor's Timer drives this from a
        // value that jumps to 1 on press and decays on release, so the
        // card fades out instead of switching off instantly.
        void setLitAmount (float amount01) noexcept
        {
            const auto clamped = juce::jlimit (0.0f, 1.0f, amount01);
            if (std::abs (clamped - lit) > 0.001f)
            {
                lit = clamped;
                repaint();
            }
        }

        // "What could come next" hint: rank 1 (strongest) to 3, or 0 for none.
        // Drawn as a dashed outline (plus a NEXT tag on the best one) and
        // explained in the card's tooltip.
        void setSuggestion (int rank, const juce::String& reason)
        {
            rank = juce::jlimit (0, 3, rank);

            if (suggestionRank != rank)
            {
                suggestionRank = rank;
                repaint();
            }

            setTooltip (rank > 0 ? "Next? " + reason : juce::String());
        }

        // onPressStart/onPressEnd: left click/release, auditions the chord.
        // onEditRequested: right click (or ctrl-click on macOS), opens the
        // chord's context menu -- doesn't also fire onPressStart, so a right
        // click never sounds the chord.
        // onDragRequested: the mouse moved a few pixels with the button down;
        // the audition has already been released, and the owner should start
        // a drag-and-drop (e.g. onto the timeline).
        // onShiftClicked: shift+click (e.g. append the chord to the timeline); it
        // doesn't audition the chord, and a shift-drag is still just a drag.
        std::function<void()> onPressStart, onPressEnd, onEditRequested, onDragRequested, onShiftClicked;

        void paint (juce::Graphics& g) override
        {
            auto bounds = getLocalBounds().toFloat().reduced (3.0f);

            if (! hasChord())
            {
                drawWell (g, bounds, 6.0f);
                return;
            }

            const auto lifted = bounds.translated (0.0f, -lit * 2.0f);
            drawCard (g, lifted, accent.brighter (lit * 0.30f));

            if (lit > 0.02f)
            {
                g.setColour (juce::Colours::white.withAlpha (lit * 0.55f));
                g.drawRoundedRectangle (lifted, 6.0f, 1.6f + lit * 1.2f);
            }

            if (suggestionRank > 0)
            {
                const float strength = suggestionRank == 1 ? 0.95f : (suggestionRank == 2 ? 0.60f : 0.38f);

                juce::Path outline;
                outline.addRoundedRectangle (lifted.expanded (1.0f), 7.0f);

                juce::Path dashed;
                const float dashes[] = { 5.0f, 4.0f };
                juce::PathStrokeType (1.6f).createDashedStroke (dashed, outline, dashes, 2);

                g.setColour (juce::Colours::white.withAlpha (strength));
                g.fillPath (dashed);

                if (suggestionRank == 1)
                {
                    const auto tag = juce::Rectangle<float> (lifted.getRight() - 40.0f, lifted.getBottom() - 15.0f, 34.0f, 11.0f);
                    g.setColour (juce::Colours::black.withAlpha (0.38f));
                    g.fillRoundedRectangle (tag, 3.0f);
                    drawCardText (g, "NEXT", tag, 8.0f);
                }
            }

            auto content = lifted.reduced (6.0f);
            auto keyRow = content.removeFromTop (14.0f);
            auto keyChip = keyRow.withWidth (16.0f);

            g.setColour (juce::Colours::black.withAlpha (0.32f));
            g.fillRoundedRectangle (keyChip, 3.0f);
            drawCardText (g, keyCap, keyChip, 10.0f);

            if (hasOverrideFlag)
            {
                const auto dot = juce::Rectangle<float> (lifted.getRight() - 12.0f, lifted.getY() + 5.0f, 5.0f, 5.0f);
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.fillEllipse (dot);
            }

            content.removeFromTop (2.0f);
            auto romanRow = content.removeFromTop (content.getHeight() * 0.58f);
            drawCardText (g, romanText, romanRow, juce::jmin (25.0f, romanRow.getHeight() * 0.75f));
            drawCardText (g, nameText, content, 12.5f);
        }

        void mouseDown (const juce::MouseEvent& event) override
        {
            if (! hasChord())
                return;

            dragStarted = false;
            shiftPress = false;

            if (event.mods.isPopupMenu())
            {
                if (onEditRequested != nullptr)
                    onEditRequested();
            }
            else if (event.mods.isShiftDown() && onShiftClicked != nullptr)
            {
                shiftPress = true;   // acted on at mouseUp, if it turns out not to be a drag
            }
            else if (onPressStart != nullptr)
            {
                onPressStart();
            }
        }

        void mouseDrag (const juce::MouseEvent& event) override
        {
            if (! hasChord() || dragStarted || event.mods.isPopupMenu())
                return;

            if (event.getDistanceFromDragStart() < 6)
                return;

            dragStarted = true;

            // Stop auditioning -- from here on it's a drag, not a key press.
            if (onPressEnd != nullptr)
                onPressEnd();

            if (onDragRequested != nullptr)
                onDragRequested();
        }

        void mouseUp (const juce::MouseEvent& event) override
        {
            // A right-click's mouseUp shouldn't stop a chord it never
            // started, and a drag has already released its audition.
            if (shiftPress && ! dragStarted && hasChord() && onShiftClicked != nullptr)
                onShiftClicked();
            else if (hasChord() && ! event.mods.isPopupMenu() && ! shiftPress && ! dragStarted && onPressEnd != nullptr)
                onPressEnd();

            dragStarted = false;
            shiftPress = false;
        }

    private:
        juce::String keyCap, romanText, nameText;
        juce::Colour accent = cyan;
        float lit = 0.0f;
        bool hasOverrideFlag = false;
        bool dragStarted = false;
        bool shiftPress = false;
        int suggestionRank = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordCard)
    };

    // Smaller, lighter text for combo boxes, text buttons and popup menus so
    // the compact layout doesn't look cramped.
    // A combo box drawn as `<  value  >`: click an arrow to step to the
    // previous / next item (wrapping round), click the value to open the list.
    // It is a real juce::ComboBox, so attachments, onChange and the mouse
    // wheel all work as usual; CompactLookAndFeel does the drawing.
    class StepperBox : public juce::ComboBox
    {
    public:
        static constexpr int arrowZone = 16;

        enum class Zone { left, middle, right };

        // Flat: no box of its own (it sits inside a group box, split by dividers).
        void setFlat (bool shouldBeFlat) { flat = shouldBeFlat; repaint(); }
        bool isFlat() const noexcept { return flat; }

        Zone zoneAt (int x) const noexcept
        {
            return x < arrowZone ? Zone::left : (x >= getWidth() - arrowZone ? Zone::right : Zone::middle);
        }

        void step (int delta)
        {
            const int count = getNumItems();

            if (count <= 0)
                return;

            int index = getSelectedItemIndex();

            if (index < 0)   // "Mixed" / nothing chosen yet: stepping goes to the first or last
                index = delta > 0 ? -1 : count;

            setSelectedItemIndex ((index + delta + count) % count, juce::sendNotificationSync);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! isEnabled() || e.mods.isPopupMenu())
                return;

            switch (zoneAt (e.x))
            {
                case Zone::left:   step (-1); break;
                case Zone::right:  step (1);  break;
                case Zone::middle: showPopup(); break;
            }
        }

        void mouseMove (const juce::MouseEvent& e) override { juce::ComboBox::mouseMove (e); repaint(); }
        void mouseExit (const juce::MouseEvent& e) override { juce::ComboBox::mouseExit (e); repaint(); }

    private:
        bool flat = false;
    };

    // =========================================================================
    // v9 flat controls. They sit inside group boxes with no frame of their own;
    // thin dividers (drawn by the editor) separate neighbours.
    // =========================================================================

    // `<  value  >` for anything that is not a plain list: the octave, the
    // preset, the key and scale (whose lists are drawn by the editor). Click an
    // arrow to step, click the value to open `onOpen`, wheel to step.
    class ValueStepper : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        static constexpr int arrowZone = 16;

        ValueStepper() = default;

        std::function<void (int)> onStep;
        std::function<void()> onOpen;

        void setText (const juce::String& newText)
        {
            if (text != newText)
            {
                text = newText;
                repaint();
            }
        }

        const juce::String& getText() const noexcept { return text; }

        // A small dot after the text: "edited since it was loaded".
        void setMarked (bool shouldMark)
        {
            if (marked != shouldMark)
            {
                marked = shouldMark;
                repaint();
            }
        }

        void setTextMuted (bool shouldMute) { muted = shouldMute; repaint(); }
        // A coloured value (amber = chosen automatically); a transparent colour goes back to the normal ink.
        void setTextAccent (juce::Colour c) { if (textAccent != c) { textAccent = c; repaint(); } }

        void paint (juce::Graphics& g) override
        {
            const auto bounds = getLocalBounds().toFloat();
            const bool on = isEnabled();
            const int zone = hoverZone();
            const float zoneW = static_cast<float> (arrowZone);
            const float half = juce::jmin (4.5f, bounds.getHeight() * 0.20f);
            const float fade = on ? 1.0f : 0.35f;

            if (zone == 0)
            {
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.fillRoundedRectangle (bounds.withWidth (zoneW).reduced (1.0f, 2.0f), 3.0f);
            }
            else if (zone == 2)
            {
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.fillRoundedRectangle (bounds.withLeft (bounds.getRight() - zoneW).reduced (1.0f, 2.0f), 3.0f);
            }

            drawChevron (g, zoneW * 0.5f, bounds.getCentreY(), half, true, arrowInk.withAlpha ((zone == 0 ? 0.95f : 0.42f) * fade));
            drawChevron (g, bounds.getRight() - zoneW * 0.5f, bounds.getCentreY(), half, false, arrowInk.withAlpha ((zone == 2 ? 0.95f : 0.42f) * fade));

            auto textArea = bounds.reduced (zoneW, 0.0f);
            g.setFont (font (textSize, true));
            g.setColour ((textAccent.isTransparent() ? (muted ? labelInk : textInk) : textAccent).withAlpha (fade));
            g.drawFittedText (text, textArea.toNearestInt().withTrimmedRight (marked ? 8 : 0), juce::Justification::centred, 1, 0.8f);

            if (marked)
            {
                const float w = juce::jmin (textArea.getWidth() - 8.0f, juce::TextLayout::getStringWidth (font (textSize, true), text));
                g.setColour (juce::Colours::white.withAlpha (0.55f * fade));
                g.fillEllipse (textArea.getCentreX() + w * 0.5f + 4.0f, bounds.getCentreY() - 2.0f, 4.0f, 4.0f);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! isEnabled() || e.mods.isPopupMenu())
                return;

            const int zone = zoneAt (e.x);

            if (zone == 0 && onStep != nullptr)       onStep (-1);
            else if (zone == 2 && onStep != nullptr)  onStep (1);
            else if (zone == 1 && onOpen != nullptr)  onOpen();
        }

        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
        {
            if (isEnabled() && onStep != nullptr && wheel.deltaY != 0.0f)
                onStep (wheel.deltaY > 0.0f ? 1 : -1);
        }

        void mouseMove (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }

    private:
        juce::String text;
        bool marked = false;
        juce::Colour textAccent = juce::Colours::transparentBlack;
        bool muted = false;

        int zoneAt (int x) const noexcept { return x < arrowZone ? 0 : (x >= getWidth() - arrowZone ? 2 : 1); }
        int hoverZone() const { return (isMouseOver() && isEnabled()) ? zoneAt (getMouseXYRelative().x) : 1; }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ValueStepper)
    };

    // Sustained | Arpeggio | Strum ...: one segment lit at a time. -1 lights
    // none ("Mixed"). Reports clicks through onChange; the owner decides what
    // a click means (and calls setSelected to show the result).
    // Three small icons (one, two, three bars) to pick an amount: Subtle / Medium / Wild.
    // Nothing selected (-1) means "off". Clicking reports the index; the owner decides what it means.
    class AmountStrip : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        std::function<void (int)> onSelect;

        // Lights one icon green for a moment, then lets go (the strip is a row of trigger buttons).
        void flash (int index)
        {
            setSelected (index);
            startTimer (200);
        }

        void setSelected (int index)
        {
            if (index != selected) { selected = index; repaint(); }
        }

        // 0 = rising bars (melody); 1 = a line that gets livelier: gentle wave, bigger wave, zigzag (generate progression).
        void setIconStyle (int style, juce::Colour flashColour)
        {
            iconStyle = style;
            accentColour = flashColour;
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto area = getLocalBounds().toFloat();
            const float cell = area.getWidth() / 3.0f;

            for (int i = 0; i < 3; ++i)
            {
                const auto box = juce::Rectangle<float> (area.getX() + cell * static_cast<float> (i), area.getY(), cell, area.getHeight()).reduced (1.5f, 1.0f);
                const bool on = i == selected;
                g.setColour (on ? accentColour.withAlpha (0.9f) : juce::Colour (0xff101014).withAlpha (0.96f));
                g.fillRoundedRectangle (box, 5.0f);
                g.setColour (on ? accentColour : (hover == i ? juce::Colours::white.withAlpha (0.4f) : juce::Colour (0xff3a3b46)));
                g.drawRoundedRectangle (box, 5.0f, 1.0f);

                if (iconStyle == 1)
                {
                    // A line that gets livelier: a gentle wave (a chord or two nudged), a bigger wave, a jagged zigzag (all new).
                    const float w = 17.0f, x0 = box.getCentreX() - w * 0.5f, cy = box.getCentreY();
                    juce::Path line;
                    if (i == 2)
                    {
                        const float amp = 5.0f;
                        line.startNewSubPath (x0, cy + amp * 0.4f);
                        const float xs[] = { 0.16f, 0.34f, 0.52f, 0.70f, 0.86f, 1.0f };
                        const float ys[] = { -1.0f, 0.9f, -0.9f, 1.0f, -0.8f, 0.2f };
                        for (int k = 0; k < 6; ++k)
                            line.lineTo (x0 + w * xs[k], cy + amp * ys[k]);
                    }
                    else
                    {
                        const float amp = i == 0 ? 1.6f : 3.6f;
                        const int steps = 24;
                        for (int k = 0; k <= steps; ++k)
                        {
                            const float t = static_cast<float> (k) / steps;
                            const float y = cy - amp * std::sin (t * juce::MathConstants<float>::twoPi * (i == 0 ? 1.0f : 1.5f));
                            if (k == 0) line.startNewSubPath (x0, y); else line.lineTo (x0 + w * t, y);
                        }
                    }
                    g.setColour (on ? juce::Colour (0xff1a0626) : textInk.withAlpha (0.9f));
                    g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    continue;
                }

                g.setColour (on ? juce::Colour (0xff04281a) : textInk.withAlpha (0.8f));
                const float barW = 2.2f, step = 4.2f, total = static_cast<float> (i + 1) * step - (step - barW);
                float x = box.getCentreX() - total * 0.5f;
                for (int b = 0; b <= i; ++b)
                {
                    const float h = 4.5f + static_cast<float> (b) * 3.2f;
                    g.fillRoundedRectangle (x, box.getCentreY() + 5.5f - h, barW, h, 1.0f);
                    x += step;
                }
            }
        }

        void mouseMove (const juce::MouseEvent& e) override { setHover (indexAt (e.position)); }
        void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
        void mouseDown (const juce::MouseEvent& e) override { if (onSelect != nullptr) onSelect (indexAt (e.position)); }

    private:
        void timerCallback() override { stopTimer(); setSelected (-1); }

        int selected = -1, hover = -1, iconStyle = 0;
        juce::Colour accentColour = green;

        int indexAt (juce::Point<float> p) const noexcept
        {
            return juce::jlimit (0, 2, static_cast<int> (p.x / (static_cast<float> (getWidth()) / 3.0f)));
        }

        void setHover (int index) { if (index != hover) { hover = index; repaint(); } }
    };

    class SegmentedControl : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        SegmentedControl() = default;

        std::function<void (int)> onChange;

        void setItems (const juce::StringArray& newItems)
        {
            items = newItems;
            repaint();
        }

        void setSelected (int index)
        {
            if (selected != index)
            {
                selected = index;
                repaint();
            }
        }

        void setAccent (juce::Colour c) { if (accent != c) { accent = c; repaint(); } }
        void setPadding (float p) { padding = p; repaint(); }

        // A button that does not apply right now (greyed out, not clickable).
        void setItemEnabled (int index, bool shouldBeEnabled)
        {
            if (index >= 0 && index < 8 && disabledItems[static_cast<size_t> (index)] == shouldBeEnabled)
            {
                disabledItems[static_cast<size_t> (index)] = ! shouldBeEnabled;
                repaint();
            }
        }

        int getIdealWidth() const
        {
            float total = 0.0f;
            for (const auto& item : items)
                total += juce::TextLayout::getStringWidth (font (textSize, true), item) + padding;
            return static_cast<int> (std::ceil (total));
        }

        void paint (juce::Graphics& g) override
        {
            const int count = items.size();
            if (count == 0)
                return;

            const auto widths = segmentWidths();
            float x = 0.0f;
            const auto bounds = getLocalBounds().toFloat();
            const float fade = isEnabled() ? 1.0f : 0.4f;

            for (int i = 0; i < count; ++i)
            {
                const auto seg = juce::Rectangle<float> (x, bounds.getY(), widths[static_cast<size_t> (i)], bounds.getHeight());
                const bool lit = i == selected;
                const bool hot = i == hovered && isEnabled();

                if (lit)
                {
                    g.setColour (accent.withAlpha (0.20f * fade));
                    g.fillRoundedRectangle (seg.reduced (1.0f, 2.0f), 4.0f);
                    g.setColour (accent.withAlpha (0.75f * fade));
                    g.drawRoundedRectangle (seg.reduced (1.0f, 2.0f), 4.0f, 1.0f);
                }
                else if (hot)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.07f));
                    g.fillRoundedRectangle (seg.reduced (1.0f, 2.0f), 4.0f);
                }

                g.setFont (font (textSize, true));
                g.setColour ((lit ? juce::Colours::white : textInk.withAlpha (hot ? 0.95f : 0.70f)).withMultipliedAlpha (fade * (isItemDisabled (i) ? 0.3f : 1.0f)));
                g.drawFittedText (items[i], seg.toNearestInt(), juce::Justification::centred, 1, 0.8f);

                x += widths[static_cast<size_t> (i)];
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const int index = indexAt (e.x);

            if (isEnabled() && index >= 0 && ! isItemDisabled (index) && onChange != nullptr)
                onChange (index);
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int index = indexAt (e.x);
            if (index != hovered) { hovered = index; repaint(); }
        }

        void mouseExit (const juce::MouseEvent&) override { hovered = -1; repaint(); }

    private:
        juce::StringArray items;
        int selected = -1;
        int hovered = -1;
        std::array<bool, 8> disabledItems {};
        bool isItemDisabled (int index) const noexcept { return index >= 0 && index < 8 && disabledItems[static_cast<size_t> (index)]; }
        float padding = 22.0f;
        juce::Colour accent = cyan;

        std::vector<float> segmentWidths() const
        {
            std::vector<float> natural;
            float total = 0.0f;

            for (const auto& item : items)
            {
                natural.push_back (juce::TextLayout::getStringWidth (font (textSize, true), item) + padding);
                total += natural.back();
            }

            const float scale = total > 0.0f ? static_cast<float> (getWidth()) / total : 1.0f;

            for (auto& w : natural)
                w *= scale;

            return natural;
        }

        int indexAt (int x) const
        {
            const auto widths = segmentWidths();
            float edge = 0.0f;

            for (size_t i = 0; i < widths.size(); ++i)
            {
                edge += widths[i];
                if (static_cast<float> (x) < edge)
                    return static_cast<int> (i);
            }

            return -1;
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SegmentedControl)
    };

    // Four small glyph buttons for the chord spread: dots standing for the
    // four notes of a chord, close together or far apart.
    class GlyphStrip : public juce::Component, public juce::TooltipClient
    {
    public:
        GlyphStrip() = default;

        std::function<void (int)> onChange;

        void setTooltips (const juce::StringArray& tips) { tooltips = tips; }
        void setSelected (int index) { if (selected != index) { selected = index; repaint(); } }
        void setAccent (juce::Colour c) { accent = c; repaint(); }

        juce::String getTooltip() override
        {
            return hovered >= 0 && hovered < tooltips.size() ? tooltips[hovered] : juce::String();
        }

        void paint (juce::Graphics& g) override
        {
            // Each glyph is the four notes of a chord as short dashes, at their
            // heights (in a 26 px tall cell): tight, spread, a far-away root...
            static constexpr float heights[4][4] = { {  8.0f, 11.5f, 15.0f, 18.5f },    // Close: tight stack
                                                     {  5.0f, 10.0f, 15.0f, 20.0f },    // Open: evenly spread
                                                     {  3.0f,  9.0f, 13.0f, 23.0f },    // Wide: low root far below
                                                     {  4.0f, 14.0f, 17.5f, 21.0f } };  // Piano: low root + close chord

            const float cell = static_cast<float> (getWidth()) / 4.0f;
            const float scale = static_cast<float> (getHeight()) / 26.0f;

            for (int i = 0; i < 4; ++i)
            {
                const auto r = juce::Rectangle<float> (cell * static_cast<float> (i), 0.0f, cell, static_cast<float> (getHeight()));
                const bool lit = i == selected;

                if (lit)
                {
                    g.setColour (accent.withAlpha (0.20f));
                    g.fillRoundedRectangle (r.reduced (2.0f, 1.0f), 4.0f);
                    g.setColour (accent.withAlpha (0.75f));
                    g.drawRoundedRectangle (r.reduced (2.0f, 1.0f), 4.0f, 1.0f);
                }
                else if (i == hovered)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.07f));
                    g.fillRoundedRectangle (r.reduced (2.0f, 1.0f), 4.0f);
                }

                g.setColour (lit ? juce::Colours::white : textInk.withAlpha (0.85f));

                for (int d = 0; d < 4; ++d)
                    g.fillRoundedRectangle (r.getCentreX() - 6.0f, heights[i][d] * scale - 1.1f, 12.0f, 2.2f, 1.1f);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const int index = juce::jlimit (0, 3, e.x * 4 / juce::jmax (1, getWidth()));
            if (onChange != nullptr)
                onChange (index);
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int index = juce::jlimit (0, 3, e.x * 4 / juce::jmax (1, getWidth()));
            if (index != hovered) { hovered = index; repaint(); }
        }

        void mouseExit (const juce::MouseEvent&) override { hovered = -1; repaint(); }

    private:
        int selected = 0;
        int hovered = -1;
        juce::Colour accent = green;
        juce::StringArray tooltips;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlyphStrip)
    };

    // A wave icon + caption that toggles: Smooth voicing.
    class WaveToggle : public juce::Button
    {
    public:
        explicit WaveToggle (juce::Colour accentColour = green) : juce::Button ("Wave"), accent (accentColour)
        {
            setClickingTogglesState (true);
        }

        std::function<void()> onRightClick;   // a right click does not toggle: it asks for the context menu
        void setAccent (juce::Colour c) { if (accent != c) { accent = c; repaint(); } }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onRightClick != nullptr) onRightClick(); return; }
            juce::Button::mouseDown (e);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) return;
            juce::Button::mouseUp (e);
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto bounds = getLocalBounds().toFloat();
            const bool on = getToggleState();

            if (over || down)
            {
                g.setColour (juce::Colours::white.withAlpha (down ? 0.10f : 0.06f));
                g.fillRoundedRectangle (bounds.reduced (1.0f, 2.0f), 4.0f);
            }

            auto icon = getButtonText().isEmpty() ? bounds.withSizeKeepingCentre (22.0f, 12.0f)
                                                  : bounds.withTrimmedLeft (8.0f).withWidth (22.0f).withSizeKeepingCentre (22.0f, 12.0f);
            juce::Path wave;
            wave.startNewSubPath (icon.getX(), icon.getCentreY());

            for (float t = 0.0f; t <= 1.0f; t += 0.05f)
                wave.lineTo (icon.getX() + t * icon.getWidth(), icon.getCentreY() - std::sin (t * juce::MathConstants<float>::twoPi) * icon.getHeight() * 0.45f);

            g.setColour (on ? accent : arrowInk);
            g.strokePath (wave, juce::PathStrokeType (on ? 2.0f : 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (getButtonText().isNotEmpty())
                drawLabel (g, getButtonText(), juce::Rectangle<float> (icon.getRight() + 7.0f, bounds.getY(), bounds.getRight() - icon.getRight() - 7.0f, bounds.getHeight()),
                       juce::Justification::centredLeft, on ? textInk : labelInk);
        }

    private:
        juce::Colour accent;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveToggle)
    };

    // The slim vertical "Smooth" tab beside the chord cards: a second Smooth voicing button (same setting as the footer one).
    class SmoothTab : public juce::Button
    {
    public:
        explicit SmoothTab (juce::Colour accentColour = green) : juce::Button ("SmoothTab"), accent (accentColour)
        {
            setClickingTogglesState (true);
        }

        std::function<void()> onRightClick;
        void setAccent (juce::Colour c) { if (accent != c) { accent = c; repaint(); } }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onRightClick != nullptr) onRightClick(); return; }
            juce::Button::mouseDown (e);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) return;
            juce::Button::mouseUp (e);
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            // Same top and bottom as the chord cards (they are drawn 3 px in), and only a few px from the first card.
            const auto bounds = getLocalBounds().toFloat().withTrimmedLeft (3.0f).withTrimmedTop (3.0f).withTrimmedBottom (3.0f);
            const bool on = getToggleState();

            g.setColour (on ? accent.withAlpha (down ? 0.20f : (over ? 0.15f : 0.09f))
                            : juce::Colours::white.withAlpha (down ? 0.10f : (over ? 0.07f : 0.03f)));
            g.fillRoundedRectangle (bounds, 8.0f);
            g.setColour (on ? accent.withAlpha (0.5f) : juce::Colour (0xff3a3b46));
            g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

            const auto icon = juce::Rectangle<float> (bounds.getCentreX() - 7.0f, bounds.getY() + 8.0f, 14.0f, 8.0f);
            juce::Path wave;
            wave.startNewSubPath (icon.getX(), icon.getCentreY());
            for (float t = 0.0f; t <= 1.0f; t += 0.05f)
                wave.lineTo (icon.getX() + t * icon.getWidth(), icon.getCentreY() - std::sin (t * juce::MathConstants<float>::twoPi) * icon.getHeight() * 0.45f);
            g.setColour (on ? accent.withAlpha (0.85f) : arrowInk);
            g.strokePath (wave, juce::PathStrokeType (on ? 1.8f : 1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // "Smooth" written upwards under the icon.
            const auto textArea = juce::Rectangle<float> (bounds.getX(), bounds.getY() + 18.0f, bounds.getWidth(), bounds.getHeight() - 20.0f);
            g.saveState();
            g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, textArea.getCentreX(), textArea.getCentreY()));
            const auto rotated = juce::Rectangle<float> (textArea.getCentreX() - textArea.getHeight() * 0.5f, textArea.getCentreY() - textArea.getWidth() * 0.5f,
                                                         textArea.getHeight(), textArea.getWidth());
            g.setColour (on ? accent.withAlpha (0.85f) : labelInk);
            g.setFont (font (10.5f, true));
            g.drawText ("Smooth", rotated, juce::Justification::centred, false);
            g.restoreState();
        }

    private:
        juce::Colour accent;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmoothTab)
    };

    // Flat icon button for the header and the preset section: an icon with an
    // optional label beside it.
    class GlyphButton : public juce::Button
    {
    public:
        enum class Glyph { download, save, dice, caret, trash, wand, eye, rest, layers, gear, speaker };

        explicit GlyphButton (Glyph glyphIn, const juce::String& labelText = {}) : juce::Button ("Glyph"), glyph (glyphIn), label (labelText) {}

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto bounds = getLocalBounds().toFloat();
            const bool enabled = isEnabled();
            const float fade = enabled ? 1.0f : 0.35f;

            if (outlined)
            {
                g.setColour (juce::Colour (0xff101014).withAlpha (0.96f));
                g.fillRoundedRectangle (bounds.reduced (0.5f), cornerRadius (bounds));
                g.setColour (highlight.getAlpha() > 0 ? highlight.withAlpha (0.85f)
                                                      : (over && enabled ? juce::Colours::white.withAlpha (0.4f) : juce::Colour (0xff3a3b46)));
                g.drawRoundedRectangle (bounds.reduced (0.5f), cornerRadius (bounds), 1.0f);
            }
            else if ((over || down) && enabled)
            {
                g.setColour (juce::Colours::white.withAlpha (down ? 0.11f : 0.07f));
                g.fillRoundedRectangle (bounds.reduced (1.0f, 2.0f), 4.0f);
            }

            const bool lit = getToggleState();
            const auto ink = highlight.getAlpha() > 0 ? highlight : (lit ? cyan : (over && enabled ? textInk : textInk.withAlpha (0.78f)).withMultipliedAlpha (fade));
            const float iconSize = 14.0f;
            float totalWidth = iconSize;
            const auto labelFont = font (textSize, true);

            if (label.isNotEmpty())
                totalWidth += 7.0f + juce::TextLayout::getStringWidth (labelFont, label);

            const float x0 = bounds.getCentreX() - totalWidth * 0.5f;
            const auto icon = juce::Rectangle<float> (x0, bounds.getCentreY() - iconSize * 0.5f, iconSize, iconSize);
            g.setColour (ink);
            const auto stroke = juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

            switch (glyph)
            {
                case Glyph::download:
                {
                    juce::Path p;
                    p.startNewSubPath (icon.getCentreX(), icon.getY());
                    p.lineTo (icon.getCentreX(), icon.getBottom() - 5.0f);
                    p.startNewSubPath (icon.getCentreX() - 3.5f, icon.getBottom() - 8.0f);
                    p.lineTo (icon.getCentreX(), icon.getBottom() - 4.0f);
                    p.lineTo (icon.getCentreX() + 3.5f, icon.getBottom() - 8.0f);
                    p.startNewSubPath (icon.getX() + 1.0f, icon.getBottom() - 4.0f);
                    p.lineTo (icon.getX() + 1.0f, icon.getBottom() - 0.5f);
                    p.lineTo (icon.getRight() - 1.0f, icon.getBottom() - 0.5f);
                    p.lineTo (icon.getRight() - 1.0f, icon.getBottom() - 4.0f);
                    g.strokePath (p, stroke);
                    break;
                }
                case Glyph::save:
                {
                    // A floppy disk.
                    const auto body = icon.reduced (0.5f);
                    g.drawRoundedRectangle (body, 2.0f, 1.5f);
                    g.drawRect (juce::Rectangle<float> (body.getX() + 3.0f, body.getY(), body.getWidth() - 6.0f, 4.0f), 1.3f);
                    g.drawRect (juce::Rectangle<float> (body.getX() + 3.0f, body.getBottom() - 5.0f, body.getWidth() - 6.0f, 5.0f), 1.3f);
                    break;
                }
                case Glyph::dice:
                {
                    const auto body = icon.reduced (0.5f);
                    g.drawRoundedRectangle (body, 3.0f, 1.5f);
                    for (const auto& pip : { juce::Point<float> (0.3f, 0.3f), juce::Point<float> (0.7f, 0.3f), juce::Point<float> (0.5f, 0.5f),
                                             juce::Point<float> (0.3f, 0.7f), juce::Point<float> (0.7f, 0.7f) })
                        g.fillEllipse (body.getX() + pip.x * body.getWidth() - 1.2f, body.getY() + pip.y * body.getHeight() - 1.2f, 2.4f, 2.4f);
                    break;
                }
                case Glyph::trash:
                {
                    // A bin: lid with a handle, tapered body.
                    juce::Path p;
                    p.startNewSubPath (icon.getX() + 0.5f, icon.getY() + 3.5f);
                    p.lineTo (icon.getRight() - 0.5f, icon.getY() + 3.5f);
                    p.startNewSubPath (icon.getCentreX() - 2.5f, icon.getY() + 3.5f);
                    p.lineTo (icon.getCentreX() - 2.5f, icon.getY() + 1.0f);
                    p.lineTo (icon.getCentreX() + 2.5f, icon.getY() + 1.0f);
                    p.lineTo (icon.getCentreX() + 2.5f, icon.getY() + 3.5f);
                    p.startNewSubPath (icon.getX() + 2.0f, icon.getY() + 5.5f);
                    p.lineTo (icon.getX() + 3.0f, icon.getBottom() - 0.5f);
                    p.lineTo (icon.getRight() - 3.0f, icon.getBottom() - 0.5f);
                    p.lineTo (icon.getRight() - 2.0f, icon.getY() + 5.5f);
                    g.strokePath (p, stroke);
                    break;
                }
                case Glyph::rest:
                {
                    // "Add a rest": an empty (dashed) slot with a plus in it.
                    const auto c = icon.getCentre();
                    const auto slot = juce::Rectangle<float> (c.x - 8.0f, c.y - 6.5f, 16.0f, 13.0f);
                    juce::Path outline;
                    outline.addRoundedRectangle (slot, 2.5f);
                    juce::Path dashed;
                    const float pattern[] = { 2.5f, 2.0f };
                    juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, pattern, 2);
                    g.fillPath (dashed);
                    g.drawLine (c.x - 3.0f, c.y, c.x + 3.0f, c.y, 1.6f);
                    g.drawLine (c.x, c.y - 3.0f, c.x, c.y + 3.0f, 1.6f);
                    break;
                }
                case Glyph::gear:
                {
                    // A cog: a ring with eight teeth and a hole.
                    const auto c = icon.getCentre();
                    g.drawEllipse (c.x - 4.2f, c.y - 4.2f, 8.4f, 8.4f, 1.6f);
                    for (int i = 0; i < 8; ++i)
                    {
                        const float a = static_cast<float> (i) * juce::MathConstants<float>::pi * 0.25f;
                        g.drawLine (c.x + std::cos (a) * 5.2f, c.y + std::sin (a) * 5.2f,
                                    c.x + std::cos (a) * 7.4f, c.y + std::sin (a) * 7.4f, 2.2f);
                    }
                    g.fillEllipse (c.x - 1.4f, c.y - 1.4f, 2.8f, 2.8f);
                    break;
                }
                case Glyph::speaker:
                {
                    // A speaker with two waves.
                    const auto c = icon.getCentre();
                    juce::Path sp;
                    sp.startNewSubPath (c.x - 7.0f, c.y - 2.5f); sp.lineTo (c.x - 4.0f, c.y - 2.5f); sp.lineTo (c.x - 0.5f, c.y - 5.5f);
                    sp.lineTo (c.x - 0.5f, c.y + 5.5f); sp.lineTo (c.x - 4.0f, c.y + 2.5f); sp.lineTo (c.x - 7.0f, c.y + 2.5f); sp.closeSubPath();
                    g.strokePath (sp, stroke);
                    juce::Path w1, w2;
                    w1.addCentredArc (c.x - 0.5f, c.y, 3.5f, 3.5f, 0.0f, 0.6f, 2.5f, true);
                    w2.addCentredArc (c.x - 0.5f, c.y, 6.5f, 6.5f, 0.0f, 0.6f, 2.5f, true);
                    g.strokePath (w1, stroke); g.strokePath (w2, stroke);
                    break;
                }
                case Glyph::layers:
                {
                    // Stacked layers: a diamond on top of two chevrons.
                    const auto c = icon.getCentre();
                    const float w = 8.5f, h = 3.4f;
                    for (int i = 0; i < 3; ++i)
                    {
                        const float y = c.y - 4.2f + static_cast<float> (i) * 4.2f;
                        juce::Path p2;
                        if (i == 0)
                        {
                            p2.startNewSubPath (c.x - w, y); p2.lineTo (c.x, y - h); p2.lineTo (c.x + w, y); p2.lineTo (c.x, y + h); p2.closeSubPath();
                        }
                        else
                        {
                            p2.startNewSubPath (c.x - w, y); p2.lineTo (c.x, y + h); p2.lineTo (c.x + w, y);
                        }
                        g.strokePath (p2, juce::PathStrokeType (1.4f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
                    }
                    break;
                }
                case Glyph::eye:
                {
                    // An eye: almond outline with a pupil.
                    const auto c = icon.getCentre();
                    juce::Path almond;
                    almond.startNewSubPath (icon.getX(), c.y);
                    almond.quadraticTo (c.x, icon.getY() - 3.5f, icon.getRight(), c.y);
                    almond.quadraticTo (c.x, icon.getBottom() + 3.5f, icon.getX(), c.y);
                    g.strokePath (almond, stroke);
                    g.fillEllipse (c.x - 2.2f, c.y - 2.2f, 4.4f, 4.4f);
                    break;
                }
                case Glyph::wand:
                {
                    // A magic wand with a spark.
                    juce::Path p;
                    p.startNewSubPath (icon.getX() + 0.5f, icon.getBottom() - 0.5f);
                    p.lineTo (icon.getRight() - 4.5f, icon.getY() + 4.5f);
                    g.strokePath (p, stroke);
                    const float sx = icon.getRight() - 3.0f, sy = icon.getY() + 3.0f;
                    juce::Path spark;
                    spark.startNewSubPath (sx, sy - 3.0f); spark.lineTo (sx, sy + 3.0f);
                    spark.startNewSubPath (sx - 3.0f, sy); spark.lineTo (sx + 3.0f, sy);
                    g.strokePath (spark, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    g.fillEllipse (icon.getX() + 2.0f, icon.getY() + 1.0f, 2.0f, 2.0f);
                    break;
                }
                case Glyph::caret:
                {
                    juce::Path tri;
                    tri.addTriangle (bounds.getCentreX() - 3.5f, bounds.getCentreY() - 2.0f,
                                     bounds.getCentreX() + 3.5f, bounds.getCentreY() - 2.0f,
                                     bounds.getCentreX(), bounds.getCentreY() + 2.5f);
                    g.setColour (arrowInk.withMultipliedAlpha (fade));
                    g.fillPath (tri);
                    return;
                }
            }

            if (label.isNotEmpty())
            {
                g.setFont (labelFont);
                g.setColour (ink);
                g.drawText (label, juce::Rectangle<float> (icon.getRight() + 7.0f, bounds.getY(), bounds.getRight() - icon.getRight() - 7.0f, bounds.getHeight()),
                            juce::Justification::centredLeft, false);
            }
        }

        // A small pill with its own border, for sitting on top of the timeline.
        void setOutlined (bool shouldOutline) { outlined = shouldOutline; repaint(); }
        void setSquare (bool shouldBeSquare) { square = shouldBeSquare; repaint(); }   // outlined with square corners instead of a pill
        // A colour for the icon, the label and the outline (transparent: normal look), e.g. amber while a Solo is on.
        void setHighlight (juce::Colour c) { if (c != highlight) { highlight = c; repaint(); } }

    private:
        juce::Colour highlight { 0x00000000 };
        Glyph glyph;
        juce::String label;
        bool outlined = false;
        bool square = false;
        float cornerRadius (juce::Rectangle<float> b) const noexcept { return square ? 3.0f : b.getHeight() * 0.5f; }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlyphButton)
    };

    // A small digital tempo read-out: pink, monospaced. Drag up/down to change
    // it (hold Shift for fine steps), scroll the wheel, or double-click and type
    // a number. It talks to the TEMPO parameter directly.
    class TempoBox : public juce::Component, public juce::SettableTooltipClient,
                     private juce::TextEditor::Listener
    {
    public:
        // The metronome zone at the left: an icon with a caret. Click it to open the metronome
        // settings; it is lit while the metronome is on.
        static constexpr int metroZone = 24;
        std::function<void()> onMetronomeClick;
        void setMetronomeOn (bool on) { if (metroOn != on) { metroOn = on; repaint(); } }

        explicit TempoBox (juce::RangedAudioParameter& parameterIn)
            : parameter (parameterIn),
              attachment (parameterIn, [this] (float v) { value = v; repaint(); })
        {
            attachment.sendInitialUpdate();
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        }

        ~TempoBox() override { editor.reset(); }

        juce::String valueString() const
        {
            const auto text = juce::String (value, 1);
            return text.endsWith (".0") ? text.dropLastCharacters (2) : text;
        }

        void paint (juce::Graphics& g) override
        {
            const auto bounds = getLocalBounds().toFloat();
            const float fade = isEnabled() ? 1.0f : 0.4f;

            g.setColour (juce::Colours::black.withAlpha (0.38f));
            g.fillRoundedRectangle (bounds, 5.0f);
            g.setColour ((hover && isEnabled() ? juce::Colours::white.withAlpha (0.30f) : boxEdge));
            g.drawRoundedRectangle (bounds.reduced (0.5f), 5.0f, 1.0f);

            if (editor != nullptr)
                return;

            // Metronome zone: icon + caret, then a divider.
            {
                const auto zone = bounds.withWidth (static_cast<float> (metroZone));
                const auto icon = juce::Rectangle<float> (zone.getX() + 5.0f, zone.getCentreY() - 7.0f, 10.0f, 14.0f);
                juce::Path body;
                body.startNewSubPath (icon.getCentreX() - icon.getWidth() * 0.22f, icon.getY());
                body.lineTo (icon.getCentreX() + icon.getWidth() * 0.22f, icon.getY());
                body.lineTo (icon.getRight(), icon.getBottom());
                body.lineTo (icon.getX(), icon.getBottom());
                body.closeSubPath();
                const auto ink = metroOn ? cyan : arrowInk.withAlpha (0.85f * fade);
                g.setColour (ink);
                g.strokePath (body, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
                g.drawLine (icon.getCentreX(), icon.getBottom() - 1.5f, icon.getCentreX() + icon.getWidth() * 0.25f, icon.getY() + 2.0f, 1.3f);
                juce::Path tri;
                tri.addTriangle (zone.getRight() - 9.0f, zone.getCentreY() - 1.5f, zone.getRight() - 4.0f, zone.getCentreY() - 1.5f,
                                 zone.getRight() - 6.5f, zone.getCentreY() + 2.0f);
                g.setColour (arrowInk.withAlpha (fade));
                g.fillPath (tri);
                g.setColour (boxEdge);
                g.fillRect (zone.getRight(), bounds.getY() + 4.0f, 1.0f, bounds.getHeight() - 8.0f);
            }

            // Tiny up/down hint on the right.
            const float ax = bounds.getRight() - 9.0f;
            g.setColour (arrowInk.withAlpha (0.55f * fade));
            juce::Path up, down;
            up.addTriangle (ax - 2.5f, bounds.getCentreY() - 2.0f, ax + 2.5f, bounds.getCentreY() - 2.0f, ax, bounds.getCentreY() - 5.5f);
            down.addTriangle (ax - 2.5f, bounds.getCentreY() + 2.0f, ax + 2.5f, bounds.getCentreY() + 2.0f, ax, bounds.getCentreY() + 5.5f);
            g.fillPath (up);
            g.fillPath (down);

            g.setFont (juce::Font (juce::FontOptions (16.0f).withName (juce::Font::getDefaultMonospacedFontName()).withStyle ("Bold")));
            g.setColour (pink.withAlpha (fade));
            g.drawText (valueString(), bounds.withTrimmedRight (14.0f).withTrimmedLeft (static_cast<float> (metroZone) + 2.0f), juce::Justification::centred, false);
        }

        void resized() override
        {
            if (editor != nullptr)
                editor->setBounds (getLocalBounds().reduced (2));
        }

        void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! isEnabled() || editor != nullptr)
                return;

            if (e.x < metroZone)
            {
                metroClick = true;
                return;
            }

            dragStartValue = value;
            dragFine = e.mods.isShiftDown();
            dragYOffset = 0;
            dragging = true;
            attachment.beginGesture();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging)
                return;

            // Whole BPM while dragging; hold Shift for fine steps of 0.1 (or double-click and type a value).
            const bool fine = e.mods.isShiftDown();

            if (fine != dragFine)
            {
                // Switching in the middle of a drag: carry on from where the value is now, without a jump.
                dragFine = fine;
                dragStartValue = value;
                dragYOffset = e.getDistanceFromDragStartY();
            }

            const float perPixel = fine ? 0.06f : 0.6f;
            const float raw = dragStartValue - static_cast<float> (e.getDistanceFromDragStartY() - dragYOffset) * perPixel;
            attachment.setValueAsPartOfGesture (clampToRange (fine ? raw : std::round (raw)));
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (metroClick)
            {
                metroClick = false;
                if (e.x < metroZone && onMetronomeClick != nullptr)
                    onMetronomeClick();
                return;
            }

            if (dragging)
            {
                dragging = false;
                attachment.endGesture();
            }
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            if (isEnabled() && editor == nullptr && wheel.deltaY != 0.0f)
                attachment.setValueAsCompleteGesture (clampToRange (value + (wheel.deltaY > 0.0f ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.1f : 1.0f)));
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (isEnabled() && e.x >= metroZone)
                beginTyping();
        }

        // Also reachable without a double-click (tests, keyboard).
        void beginTyping()
        {
            if (editor != nullptr)
                return;

            editor = std::make_unique<juce::TextEditor>();
            editor->setFont (juce::Font (juce::FontOptions (16.0f).withName (juce::Font::getDefaultMonospacedFontName()).withStyle ("Bold")));
            editor->setColour (juce::TextEditor::backgroundColourId, juce::Colours::black.withAlpha (0.6f));
            editor->setColour (juce::TextEditor::textColourId, pink);
            editor->setColour (juce::TextEditor::highlightColourId, pink.withAlpha (0.35f));
            editor->setColour (juce::TextEditor::highlightedTextColourId, juce::Colours::white);
            editor->setColour (juce::TextEditor::outlineColourId, pink.withAlpha (0.6f));
            editor->setColour (juce::TextEditor::focusedOutlineColourId, pink);
            editor->setJustification (juce::Justification::centred);
            editor->setInputRestrictions (6, "0123456789.");
            editor->setText (valueString(), false);
            editor->addListener (this);
            addAndMakeVisible (*editor);
            resized();
            editor->grabKeyboardFocus();
            editor->selectAll();
            repaint();
        }

        bool isTyping() const noexcept { return editor != nullptr; }
        juce::TextEditor* getEditor() noexcept { return editor.get(); }

    private:
        juce::RangedAudioParameter& parameter;
        juce::ParameterAttachment attachment;
        std::unique_ptr<juce::TextEditor> editor;
        float value = 120.0f;
        float dragStartValue = 120.0f;
        int dragYOffset = 0;
        bool dragFine = false;
        bool hover = false;
        bool dragging = false;
        bool metroOn = false;
        bool metroClick = false;

        float clampToRange (float v) const
        {
            const auto range = parameter.getNormalisableRange();
            return juce::jlimit (range.start, range.end, std::round (v * 10.0f) / 10.0f);
        }

        void finishTyping (bool apply)
        {
            if (editor == nullptr)
                return;

            const auto typed = editor->getText();
            editor->removeListener (this);

            // Deleting the editor from inside its own callback is not safe: defer it.
            auto old = std::move (editor);
            removeChildComponent (old.get());
            juce::MessageManager::callAsync ([keep = std::make_shared<std::unique_ptr<juce::TextEditor>> (std::move (old))] { keep->reset(); });

            if (apply && typed.containsAnyOf ("0123456789"))
                attachment.setValueAsCompleteGesture (clampToRange (typed.getFloatValue()));

            repaint();
        }

        void textEditorReturnKeyPressed (juce::TextEditor&) override { finishTyping (true); }
        void textEditorEscapeKeyPressed (juce::TextEditor&) override { finishTyping (false); }
        void textEditorFocusLost (juce::TextEditor&) override { finishTyping (true); }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TempoBox)
    };

    // A rounded on/off pill with a small drum icon and a tracked-caps label
    // ("DRUMS"), tinted with its accent while on.
    class PillToggle : public juce::Button
    {
    public:
        enum class Icon { drum, melody };

        explicit PillToggle (const juce::String& text, juce::Colour accentColour, Icon iconType = Icon::drum)
            : juce::Button (text), accent (accentColour), icon (iconType)
        {
            setClickingTogglesState (true);
            setButtonText (text);
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
            const bool on = getToggleState();
            const auto tint = on ? accent : arrowInk;

            g.setColour (on ? accent.withAlpha (0.16f) : juce::Colours::black.withAlpha (0.28f));
            g.fillRoundedRectangle (bounds, 6.0f);
            g.setColour (on ? accent.withAlpha (0.65f) : (over ? juce::Colours::white.withAlpha (0.35f) : boxEdge));
            g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

            if (down)
            {
                g.setColour (juce::Colours::white.withAlpha (0.06f));
                g.fillRoundedRectangle (bounds, 6.0f);
            }

            const float ix = bounds.getX() + 8.0f, cy = bounds.getCentreY();
            g.setColour (tint);

            if (icon == Icon::melody)
            {
                // Melody: three short notes at different heights, like the lane under the timeline.
                g.fillRoundedRectangle (ix, cy + 2.0f, 4.0f, 2.2f, 1.0f);
                g.fillRoundedRectangle (ix + 3.5f, cy - 2.5f, 4.0f, 2.2f, 1.0f);
                g.fillRoundedRectangle (ix + 7.0f, cy - 6.0f, 4.5f, 2.2f, 1.0f);
            }
            else
            {
                // Drum: an oval top over a short body.
                g.drawEllipse (ix, cy - 5.0f, 11.0f, 4.0f, 1.2f);
                juce::Path body;
                body.startNewSubPath (ix, cy - 3.0f); body.lineTo (ix, cy + 3.0f);
                body.quadraticTo (ix + 5.5f, cy + 6.5f, ix + 11.0f, cy + 3.0f);
                body.lineTo (ix + 11.0f, cy - 3.0f);
                g.strokePath (body, juce::PathStrokeType (1.2f));
            }

            g.setFont (font (9.5f, true));
            g.setColour (on ? accent : labelInk);
            g.drawText (getButtonText().toUpperCase(), bounds.withTrimmedLeft (24.0f), juce::Justification::centredLeft, false);
        }

    private:
        juce::Colour accent;
        Icon icon;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PillToggle)
    };

    class CompactLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        juce::Font getComboBoxFont (juce::ComboBox& box) override
        {
            return homeUI::font (juce::jmin (textSize, static_cast<float> (box.getHeight()) * 0.55f), dynamic_cast<StepperBox*> (&box) != nullptr);
        }

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
        {
            return homeUI::font (juce::jmin (12.0f, static_cast<float> (buttonHeight) * 0.5f), false);
        }

        juce::Font getPopupMenuFont() override { return homeUI::font (13.0f, false); }

        void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                           int bx, int by, int bw, int bh, juce::ComboBox& box) override
        {
            auto* stepper = dynamic_cast<StepperBox*> (&box);

            if (stepper == nullptr)
            {
                juce::LookAndFeel_V4::drawComboBox (g, width, height, isButtonDown, bx, by, bw, bh, box);
                return;
            }

            const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height));

            if (! stepper->isFlat())
            {
                g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
                g.fillRoundedRectangle (bounds, 4.0f);
                g.setColour (box.findColour (juce::ComboBox::outlineColourId));
                g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);
            }

            const bool over = box.isMouseOver (true) && box.isEnabled();
            const auto zone = over ? stepper->zoneAt (box.getMouseXYRelative().x) : StepperBox::Zone::middle;
            const auto arrow = box.findColour (juce::ComboBox::arrowColourId);
            const float cy = bounds.getCentreY();
            const float half = juce::jmin (4.5f, bounds.getHeight() * 0.20f);
            const float zoneW = static_cast<float> (StepperBox::arrowZone);

            if (zone == StepperBox::Zone::left)
            {
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.fillRoundedRectangle (bounds.withWidth (zoneW).reduced (1.0f, 2.0f), 3.0f);
            }
            else if (zone == StepperBox::Zone::right)
            {
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.fillRoundedRectangle (bounds.withLeft (bounds.getRight() - zoneW).reduced (1.0f, 2.0f), 3.0f);
            }

            const float fade = ! box.isEnabled() ? 0.35f : 1.0f;
            drawChevron (g, zoneW * 0.5f, cy, half, true, arrow.withMultipliedAlpha ((zone == StepperBox::Zone::left ? 0.95f : 0.42f) * fade));
            drawChevron (g, static_cast<float> (width) - zoneW * 0.5f, cy, half, false,
                         arrow.withMultipliedAlpha ((zone == StepperBox::Zone::right ? 0.95f : 0.42f) * fade));
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            if (dynamic_cast<StepperBox*> (&box) != nullptr)
                label.setBounds (StepperBox::arrowZone, 0, box.getWidth() - 2 * StepperBox::arrowZone, box.getHeight());
            else
                juce::LookAndFeel_V4::positionComboBoxText (box, label);
        }
    };
}
