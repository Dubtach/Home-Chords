#pragma once

#include "HomeSeriesUI.h"
#include <functional>

// =============================================================================
// A small "grab me" tile: drag it out of the plugin window and drop it onto a
// DAW track or into a folder to deliver the progression as a .mid file.
//
// The tile doesn't know about MIDI. When a drag starts it calls
// `provideFile`, which should write the file and return it (or return a
// non-existent File to cancel, e.g. when the progression is empty).
// =============================================================================

namespace homeUI
{
    class MidiDragTile : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        MidiDragTile()
        {
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            setTooltip ("Drag this out to a DAW track or a folder to drop the progression as a MIDI file");
        }

        std::function<juce::File()> provideFile;

        void setActive (bool shouldBeActive)
        {
            if (active != shouldBeActive)
            {
                active = shouldBeActive;
                setMouseCursor (active ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            const auto bounds = getLocalBounds().toFloat().reduced (1.0f, 2.0f);
            const float alpha = active ? 1.0f : 0.35f;

            // Flat, with a faint green fill: it is the one control you grab.
            g.setColour (homeUI::green.withAlpha ((hover && active ? 0.16f : 0.09f) * alpha));
            g.fillRoundedRectangle (bounds, 5.0f);

            // Grip: two columns of three dots, then the label.
            g.setColour (homeUI::green.withAlpha (0.85f * alpha));
            const float cy = bounds.getCentreY();
            const float labelWidth = juce::TextLayout::getStringWidth (homeUI::font (homeUI::textSize), "Drag MIDI");
            const float x0 = bounds.getCentreX() - (11.0f + 7.0f + labelWidth) * 0.5f;

            for (int col = 0; col < 2; ++col)
                for (int row = -1; row <= 1; ++row)
                    g.fillEllipse (x0 + static_cast<float> (col) * 5.0f, cy + static_cast<float> (row) * 4.5f - 1.3f, 2.6f, 2.6f);

            g.setFont (homeUI::font (homeUI::textSize));
            g.setColour (homeUI::textInk.withAlpha (alpha));
            g.drawText ("Drag MIDI", juce::Rectangle<float> (x0 + 18.0f, bounds.getY(), labelWidth + 4.0f, bounds.getHeight()),
                        juce::Justification::centredLeft, false);
        }

        void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

        void mouseDrag (const juce::MouseEvent& event) override
        {
            if (! active || dragging || event.getDistanceFromDragStart() < 6 || provideFile == nullptr)
                return;

            const auto file = provideFile();

            if (! file.existsAsFile())
                return;

            dragging = true;

            // Static call: works without the editor being a DragAndDropContainer.
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                        [safe = juce::Component::SafePointer<MidiDragTile> (this)]
                                                                        {
                                                                            if (safe != nullptr)
                                                                                safe->dragging = false;
                                                                        });
        }

    private:
        bool active = false;
        bool hover = false;
        bool dragging = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiDragTile)
    };

    // A "copy" icon for the chords (the selected ones, or all of them): click copies their names as text; pull it out of
    // the window to deliver them as a .mid file (a DAW cannot take MIDI from the clipboard, a dropped file it can).
    class CopyChordsButton : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        CopyChordsButton() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

        std::function<void()> onClick;
        std::function<juce::File()> provideFile;

        void setActive (bool a) { if (active != a) { active = a; repaint(); } }

        // Shows a green tick for a moment: "copied".
        void flash()
        {
            copied = true;
            repaint();
            juce::Timer::callAfterDelay (1000, [safe = juce::Component::SafePointer<CopyChordsButton> (this)]
                                         { if (safe != nullptr) { safe->copied = false; safe->repaint(); } });
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat().reduced (3.0f, 3.0f);

            if (copied)
            {
                juce::Path tick;
                tick.startNewSubPath (b.getX() + 4.0f, b.getCentreY());
                tick.lineTo (b.getCentreX() - 1.0f, b.getBottom() - 5.0f);
                tick.lineTo (b.getRight() - 3.0f, b.getY() + 5.0f);
                g.setColour (homeUI::green);
                g.strokePath (tick, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                return;
            }

            const float alpha = active ? 1.0f : 0.35f;
            g.setColour (homeUI::cyan.withAlpha ((hover && active ? 0.16f : 0.0f) * alpha));
            g.fillRoundedRectangle (b, 5.0f);

            // two sheets, one on top of the other
            const auto c = b.getCentre();
            auto back = juce::Rectangle<float> (11.0f, 13.0f).withCentre (c.translated (2.5f, -2.5f));
            auto front = juce::Rectangle<float> (11.0f, 13.0f).withCentre (c.translated (-2.0f, 2.0f));
            g.setColour (homeUI::cyan.withAlpha (0.55f * alpha));
            g.drawRoundedRectangle (back, 2.0f, 1.3f);
            g.setColour (juce::Colour (0xff1b1c22));
            g.fillRoundedRectangle (front, 2.0f);
            g.setColour (homeUI::cyan.withAlpha (0.95f * alpha));
            g.drawRoundedRectangle (front, 2.0f, 1.5f);
        }

        void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

        void mouseUp (const juce::MouseEvent& event) override
        {
            if (active && ! event.mouseWasDraggedSinceMouseDown() && onClick != nullptr)
                onClick();
        }

        void mouseDrag (const juce::MouseEvent& event) override
        {
            if (! active || dragging || event.getDistanceFromDragStart() < 6 || provideFile == nullptr)
                return;

            const auto file = provideFile();
            if (! file.existsAsFile())
                return;

            dragging = true;
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                        [safe = juce::Component::SafePointer<CopyChordsButton> (this)]
                                                                        { if (safe != nullptr) safe->dragging = false; });
        }

    private:
        bool active = false, hover = false, dragging = false, copied = false;
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CopyChordsButton)
    };

    // A small "v" that opens a menu (next to a button whose extra options are otherwise only on right-click).
    class MenuArrow : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        MenuArrow() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        std::function<void()> onClick;

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            g.setColour (juce::Colours::white.withAlpha (hover ? 0.10f : 0.04f));
            g.fillRoundedRectangle (b.reduced (1.0f, 3.0f), 4.0f);
            juce::Path arrow;
            const auto c = b.getCentre();
            arrow.addTriangle (c.x - 3.5f, c.y - 1.5f, c.x + 3.5f, c.y - 1.5f, c.x, c.y + 2.5f);
            g.setColour (juce::Colours::white.withAlpha (hover ? 0.9f : 0.6f));
            g.fillPath (arrow);
        }

        void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
        void mouseUp (const juce::MouseEvent& e) override { if (onClick != nullptr && getLocalBounds().contains (e.getPosition())) onClick(); }

    private:
        bool hover = false;
    };
}
