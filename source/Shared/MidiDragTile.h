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
}
