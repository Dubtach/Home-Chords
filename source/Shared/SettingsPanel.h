#pragma once

#include "HomeSeriesUI.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <vector>

// =============================================================================
// A small settings panel, shown in a call-out under the control that opened it
// (groove options, metronome, drums). Rows are added top to bottom; every
// control is tied to a parameter, so nothing here needs saving or restoring
// and the panel can be dismissed at any time.
// =============================================================================

namespace homeUI
{
    class SettingsPanel : public juce::Component
    {
    public:
        using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
        using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
        using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

        // On/off as a small switch at the right end of the row, its text on the left (the Settings panel uses
        // this; the other panels keep their tick boxes).
        // A small pill showing a part's octave ("Oct +1"); a click opens a list to pick from, the wheel steps it.
        class OctaveChip : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            std::function<void (int)> onPick;

            void setValue (int octaves) { if (value != octaves) { value = octaves; repaint(); } }

            void paint (juce::Graphics& g) override
            {
                const auto b = getLocalBounds().toFloat().reduced (1.0f, 2.0f);
                const bool shifted = value != 0;
                g.setColour (juce::Colour (0xff101014));
                g.fillRoundedRectangle (b, 6.0f);
                g.setColour ((shifted ? homeUI::cyan : juce::Colours::white).withAlpha (shifted ? 0.7f : (hover ? 0.35f : 0.16f)));
                g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
                g.setFont (homeUI::font (homeUI::textSize));
                g.setColour (shifted ? homeUI::cyan : homeUI::textInk.withAlpha (0.8f));
                g.drawText ("Oct " + juce::String (value > 0 ? "+" : "") + juce::String (value), b, juce::Justification::centred, false);
            }

            void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
            void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

            void mouseDown (const juce::MouseEvent&) override
            {
                juce::PopupMenu menu;
                for (int o = 2; o >= -2; --o)
                    menu.addItem (o + 10, o == 0 ? juce::String ("Normal (0)") : juce::String (o > 0 ? "+" : "") + juce::String (o) + (std::abs (o) == 1 ? " octave" : " octaves"),
                                  true, o == value);
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<OctaveChip> (this)] (int result)
                {
                    if (result != 0 && safe != nullptr && safe->onPick != nullptr)
                        safe->onPick (result - 10);
                });
            }

            void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
            {
                if (onPick != nullptr && w.deltaY != 0.0f)
                    onPick (juce::jlimit (-2, 2, value + (w.deltaY > 0.0f ? 1 : -1)));
            }

        private:
            int value = 0;
            bool hover = false;
        };

        class Switch : public juce::Button
        {
        public:
            explicit Switch (juce::Colour accentColour) : juce::Button ("Switch"), accent (accentColour) { setClickingTogglesState (true); }

            void paintButton (juce::Graphics& g, bool over, bool) override
            {
                const auto bounds = getLocalBounds().toFloat();
                const bool on = getToggleState();
                const auto track = juce::Rectangle<float> (bounds.getRight() - 32.0f, bounds.getCentreY() - 8.0f, 30.0f, 16.0f);

                g.setFont (font (11.5f));
                g.setColour (textInk.withAlpha (over ? 1.0f : 0.9f));
                g.drawText (getButtonText(), bounds.withTrimmedRight (38.0f), juce::Justification::centredLeft, true);

                g.setColour (on ? accent.withAlpha (0.35f) : juce::Colours::white.withAlpha (0.10f));
                g.fillRoundedRectangle (track, 8.0f);
                g.setColour (on ? accent.withAlpha (0.8f) : juce::Colour (0xff3a3b46));
                g.drawRoundedRectangle (track, 8.0f, 1.0f);
                const float knobX = on ? track.getRight() - 13.0f : track.getX() + 3.0f;
                g.setColour (on ? accent.brighter (0.3f) : juce::Colour (0xff8b8d99));
                g.fillEllipse (knobX, track.getCentreY() - 5.0f, 10.0f, 10.0f);
            }

        private:
            juce::Colour accent;
        };

        // Settings panel: switches instead of tick boxes.
        void setSwitchStyle (bool shouldUse)
        {
            switchStyle = shouldUse;
            listStyle = shouldUse;
            gap = shouldUse ? 3 : 8;
            labelCol = shouldUse ? 118 : 70;
            rowH = shouldUse ? 24 : 26;
        }

        // A drop-down over a choice parameter (several options, little room).
        void addChoiceDropdownRow (const juce::String& label, const juce::String& paramId, int boxWidth = 110, int labelW = -1)
        {
            const int y = nextY();
            if (labelW < 0) labelW = labelCol;
            rows.push_back ({ label, juce::Rectangle<int> (pad, y, labelW, rowH), false });

            auto* param = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId));
            auto box = std::make_unique<juce::ComboBox>();
            box->addItemList (param->choices, 1);
            box->setColour (juce::ComboBox::backgroundColourId, juce::Colours::white.withAlpha (0.08f));
            box->setColour (juce::ComboBox::textColourId, textInk);
            box->setColour (juce::ComboBox::outlineColourId, juce::Colours::white.withAlpha (0.18f));
            box->setColour (juce::ComboBox::arrowColourId, arrowInk.withAlpha (0.6f));
            box->setBounds (listStyle ? width - pad - boxWidth : pad + labelW, y, boxWidth, rowH);
            addAndMakeVisible (*box);
            comboAttachments.push_back (std::make_unique<ComboAttachment> (apvts, paramId, *box));
            combos.push_back (std::move (box));
            advance (rowH);
        }

        SettingsPanel (juce::AudioProcessorValueTreeState& state, int panelWidth, juce::Colour accentColour)
            : apvts (state), width (panelWidth), accent (accentColour)
        {
            setSize (panelWidth, pad);
        }

        // Tracked-caps heading, optionally with an on/off toggle at its right.
        void addHeader (const juce::String& text, const juce::String& toggleParam = {})
        {
            if (listStyle && ! rows.empty())
            {
                if (! separators.empty()) separators.pop_back();   // no hairline right above a heading
                cursor += 5;
            }

            const int y = nextY();
            Row r { text, juce::Rectangle<int> (pad, y, width - 2 * pad, 22), true };
            rows.push_back (r);

            if (toggleParam.isNotEmpty())
            {
                auto* box = addToggleRaw ("On", toggleParam, juce::Rectangle<int> (width - pad - 52, y, 52, 22));
                juce::ignoreUnused (box);
            }

            advance (22);
        }

        void addStepperRow (const juce::String& label, const juce::String& paramId)
        {
            const int y = nextY();
            rows.push_back ({ label, juce::Rectangle<int> (pad, y, labelCol, 26), false });

            auto stepper = std::make_unique<ValueStepper>();
            auto* param = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId));
            auto* raw = stepper.get();
            const auto refresh = [raw, param] { raw->setText (param->getCurrentChoiceName()); };
            refresh();
            refreshers.push_back (refresh);
            stepper->onStep = [param, refresh] (int d)
            {
                const int count = param->choices.size();
                const int next = (param->getIndex() + d + count) % count;
                param->beginChangeGesture();
                *param = next;
                param->endChangeGesture();
                refresh();
            };
            stepper->setBounds (pad + labelCol, y, width - 2 * pad - labelCol, 26);
            addAndMakeVisible (*stepper);
            steppers.push_back (std::move (stepper));
            advance (26);
        }

        // A stepper over a list of choices that is not a parameter (the value lives elsewhere,
        // e.g. on the selected chords). getIndex() may return -1 for "Mixed".
        void addChoiceRow (const juce::String& label, const juce::StringArray& items,
                           std::function<int()> getIndex, std::function<void (int)> setIndex)
        {
            const int y = nextY();
            rows.push_back ({ label, juce::Rectangle<int> (pad, y, labelCol, 26), false });

            auto stepper = std::make_unique<ValueStepper>();
            auto* raw = stepper.get();
            const auto refresh = [raw, items, getIndex]
            {
                const int index = getIndex();
                raw->setText (index >= 0 && index < items.size() ? items[index] : juce::String ("Mixed"));
            };
            refresh();
            stepper->onStep = [items, getIndex, setIndex, refresh] (int d)
            {
                const int count = items.size();
                const int current = getIndex();
                const int next = current < 0 ? (d > 0 ? 0 : count - 1) : (current + d + count) % count;
                setIndex (next);
                refresh();
            };
            stepper->setBounds (pad + labelCol, y, width - 2 * pad - labelCol, 26);
            addAndMakeVisible (*stepper);
            steppers.push_back (std::move (stepper));
            advance (26);
        }

        void addSegmentedRow (const juce::String& label, const juce::StringArray& items, const juce::String& paramId,
                              std::function<void()> afterChange = {})
        {
            const int y = nextY();
            rows.push_back ({ label, juce::Rectangle<int> (pad, y, labelCol, rowH), false });

            auto segs = std::make_unique<SegmentedControl>();
            auto* param = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId));
            segs->setItems (items);
            segs->setPadding (14.0f);
            segs->setAccent (accent);
            segs->setSelected (param->getIndex());
            auto* raw = segs.get();
            refreshers.push_back ([raw, param] { raw->setSelected (param->getIndex()); });
            segs->onChange = [param, raw, afterChange] (int index)
            {
                param->beginChangeGesture();
                *param = index;
                param->endChangeGesture();
                raw->setSelected (index);

                if (afterChange != nullptr)
                    afterChange();
            };
            const int segW = juce::jmin (segs->getIdealWidth() + 4, width - 2 * pad - labelCol);
            segs->setBounds (listStyle ? width - pad - segW : pad + labelCol, y, segW, rowH);
            addAndMakeVisible (*segs);
            segments.push_back (std::move (segs));
            advance (rowH);
        }

        // A drop-down list of whole numbers (an integer parameter), e.g. a MIDI channel 1..16.
        juce::ComboBox* addNumberDropdownRow (const juce::String& label, const juce::String& paramId, const juce::String& prefix, const juce::String& suffix = {}, int labelW = -1)
        {
            const int y = nextY();
            if (labelW < 0) labelW = labelCol;
            rows.push_back ({ label, juce::Rectangle<int> (pad, y, labelW, rowH), false });

            auto* param = dynamic_cast<juce::AudioParameterInt*> (apvts.getParameter (paramId));
            auto box = std::make_unique<juce::ComboBox>();
            const int lo = param->getRange().getStart(), hi = param->getRange().getEnd();

            for (int v = lo; v <= hi; ++v)
                box->addItem (prefix + juce::String (v) + suffix, v - lo + 1);

            box->setColour (juce::ComboBox::backgroundColourId, juce::Colours::white.withAlpha (0.08f));
            box->setColour (juce::ComboBox::textColourId, textInk);
            box->setColour (juce::ComboBox::outlineColourId, accent.withAlpha (0.5f));
            box->setColour (juce::ComboBox::arrowColourId, accent);
            box->setSelectedId (param->get() - lo + 1, juce::dontSendNotification);

            auto* raw = box.get();
            refreshers.push_back ([raw, param, lo] { raw->setSelectedId (param->get() - lo + 1, juce::dontSendNotification); });
            box->onChange = [raw, param, lo]
            {
                param->beginChangeGesture();
                *param = raw->getSelectedId() + lo - 1;
                param->endChangeGesture();
            };
            box->setBounds (listStyle ? width - pad - 110 : pad + labelW, y, 110, rowH);
            addAndMakeVisible (*box);
            combos.push_back (std::move (box));
            advance (rowH);
            return raw;
        }

        // A toggle with a channel drop-down under it that only appears while the toggle is on.
        void addToggleWithChannel (const juce::String& text, const juce::String& toggleParam,
                                   const juce::String& label, const juce::String& channelParam)
        {
            const int y = nextY();
            auto* check = addToggleRaw (text, toggleParam, juce::Rectangle<int> (pad, y, width - 2 * pad, 22));
            advance (22);

            const bool on = apvts.getRawParameterValue (toggleParam)->load() >= 0.5f;
            const int y2 = cursor;
            auto* combo = addNumberDropdownRow (label, channelParam, "Channel ");
            if (! separators.empty()) separators.pop_back();   // the channel row shows and hides; it carries no hairline
            const size_t labelIndex = rows.size() - 1;
            const int h = rowH + gap;
            collapsibles.push_back (Collapsible { toggleParam, y2, h, labelIndex, static_cast<size_t> (-1), check, combo });

            if (! on)
            {
                cursor -= h;
                setSize (width, cursor);
                combo->setVisible (false);
                rows[labelIndex].hidden = true;
            }

            const size_t ci = collapsibles.size() - 1;
            check->onClick = [this, ci] { syncCollapsible (ci, collapsibles[ci].box->getToggleState()); };
        }

        void addSliderRow (const juce::String& label, const juce::String& paramId, std::function<juce::String (double)> format,
                           std::function<void()> onChange = {})
        {
            const int y = nextY();
            rows.push_back ({ label, juce::Rectangle<int> (pad, y, labelCol, 22), false });

            auto slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
            slider->setColour (juce::Slider::trackColourId, accent);
            slider->setColour (juce::Slider::thumbColourId, juce::Colours::white);
            slider->setColour (juce::Slider::backgroundColourId, juce::Colours::white.withAlpha (0.12f));
            slider->onValueChange = [this] { repaint(); };
            slider->setBounds (pad + labelCol, y, width - 2 * pad - labelCol - 56, 22);
            addAndMakeVisible (*slider);
            sliderAttachments.push_back (std::make_unique<SliderAttachment> (apvts, paramId, *slider));
            // set after the attachment: its first sync must not count as a change by the user
            slider->onValueChange = [this, onChange] { repaint(); if (onChange) onChange(); };
            sliderFormats.push_back (std::move (format));
            sliderBounds.push_back (juce::Rectangle<int> (width - pad - 52, y, 52, 22));
            sliders.push_back (std::move (slider));
            advance (22);
        }

        // One sound: its picker, then Mute / Solo buttons and a volume fader (all parameters).
        void addSoundRow (const juce::String& label, const juce::String& soundParam, const juce::String& muteParam,
                          const juce::String& soloParam, const juce::String& volumeParam,
                          const juce::String& octaveParam = {})
        {
            addStepperRow (label, soundParam);

            const int y = nextY();
            const int x0 = pad + labelCol;

            const auto addFlag = [&] (const juce::String& text, const juce::String& paramId, int x, juce::Colour on, const juce::String& tip)
            {
                auto button = std::make_unique<juce::TextButton> (text);
                button->setClickingTogglesState (true);
                button->setColour (juce::TextButton::buttonColourId, juce::Colours::white.withAlpha (0.08f));
                button->setColour (juce::TextButton::buttonOnColourId, on);
                button->setColour (juce::TextButton::textColourOffId, textInk);
                button->setColour (juce::TextButton::textColourOnId, juce::Colours::black);
                button->setTooltip (tip);
                button->setBounds (x, y, 24, 22);
                addAndMakeVisible (*button);
                buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, paramId, *button));
                buttons.push_back (std::move (button));
            };

            addFlag ("M", muteParam, x0, juce::Colour (0xffff5a5a), "Mute (what you hear from the plugin; MIDI is still sent)");
            addFlag ("S", soloParam, x0 + 28, juce::Colour (0xffffc83d), "Solo (hear only the soloed sounds; MIDI is still sent)");

            auto slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
            slider->setColour (juce::Slider::trackColourId, accent);
            slider->setColour (juce::Slider::thumbColourId, juce::Colours::white);
            slider->setColour (juce::Slider::backgroundColourId, juce::Colours::white.withAlpha (0.12f));
            slider->onValueChange = [this] { repaint(); };
            slider->setDoubleClickReturnValue (true, 0.0);
            slider->setTooltip ("Volume (double-click: 0 dB)");
            const int sliderX = x0 + 60;
            slider->setBounds (sliderX, y, width - pad - 52 - sliderX, 22);
            addAndMakeVisible (*slider);
            sliderAttachments.push_back (std::make_unique<SliderAttachment> (apvts, volumeParam, *slider));
            sliderFormats.push_back ([] (double v) { return v <= -47.9 ? juce::String ("-inf") : juce::String (v, 1) + " dB"; });
            sliderBounds.push_back (juce::Rectangle<int> (width - pad - 52, y, 52, 22));
            sliders.push_back (std::move (slider));

            if (octaveParam.isNotEmpty())
            {
                // Same line as M / S / volume, in the free space under the part's name: its octave (only the built-in
                // sound; MIDI is untouched).
                const int oy = y;
                auto octave = std::make_unique<OctaveChip>();
                auto* octParam = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (octaveParam));
                auto* octRaw = octave.get();
                const auto octRefresh = [octRaw, octParam] { octRaw->setValue (octParam->getIndex() - 2); };
                octRefresh();
                refreshers.push_back (octRefresh);
                octave->setTooltip ("Octave of this sound: click to pick, or use the mouse wheel (the plugin's own sound only: the MIDI it sends is not changed)");
                octave->onPick = [octParam, octRefresh] (int octaves)
                {
                    octParam->beginChangeGesture();
                    *octParam = juce::jlimit (0, octParam->choices.size() - 1, octaves + 2);
                    octParam->endChangeGesture();
                    octRefresh();
                };
                octave->setBounds (pad, oy, labelCol - 6, 22);
                addAndMakeVisible (*octave);
                octaveChips.push_back (std::move (octave));
            }

            advance (22);
        }

        void addToggleRow (const juce::String& text, const juce::String& paramId)
        {
            const int y = nextY();
            addToggleRaw (text, paramId, juce::Rectangle<int> (pad, y, width - 2 * pad, 22));
            advance (22);
        }

        // A toggle that is not a parameter (a UI preference held by the editor).
        void addFlagRow (const juce::String& text, bool initial, std::function<void (bool)> onChange)
        {
            const int y = nextY();
            auto box = std::make_unique<Checkbox> (accent);
            box->setButtonText (text);
            box->setToggleState (initial, juce::dontSendNotification);
            auto* raw = box.get();
            box->onClick = [raw, onChange] { onChange (raw->getToggleState()); };
            box->setBounds (pad, y, width - 2 * pad, 22);
            addAndMakeVisible (*box);
            checks.push_back (std::move (box));
            advance (22);
        }

        // A toggle with an amount slider under it that only appears while the toggle is on (the panel grows and
        // shrinks, and the call-out around it follows).
        void addToggleWithAmount (const juce::String& text, const juce::String& toggleParam,
                                  const juce::String& amountLabel, const juce::String& amountParam,
                                  std::function<juce::String (double)> format)
        {
            const int y = nextY();
            auto* box = addToggleRaw (text, toggleParam, juce::Rectangle<int> (pad, y, width - 2 * pad, 22));
            advance (22);

            const bool on = apvts.getRawParameterValue (toggleParam)->load() >= 0.5f;
            const int y2 = cursor;

            const size_t before = sliders.size();
            addSliderRow (amountLabel, amountParam, std::move (format));
            const size_t sliderIndex = before;
            const size_t labelIndex = rows.size() - 1;

            // addSliderRow advanced the cursor; hand that space back if the amount starts hidden
            const int h = 22 + gap;
            Collapsible c { toggleParam, y2, h, labelIndex, sliderIndex, box, sliders[sliderIndex].get() };
            collapsibles.push_back (c);

            if (! on)
            {
                cursor -= h;
                setSize (width, cursor);
                sliders[sliderIndex]->setVisible (false);
                rows[labelIndex].hidden = true;
            }

            const size_t ci = collapsibles.size() - 1;
            box->onClick = [this, ci] { syncCollapsible (ci, collapsibles[ci].box->getToggleState()); };
        }

        void addButtonRow (const juce::String& text, std::function<void()> onClick, juce::Colour tint = juce::Colour (0x00000000))
        {
            const int y = nextY();
            const bool custom = ! tint.isTransparent();
            auto button = std::make_unique<juce::TextButton> (text);
            button->setColour (juce::TextButton::buttonColourId, (custom ? tint : accent).withAlpha (0.18f));
            button->setColour (juce::TextButton::textColourOffId, custom ? tint.brighter (0.4f) : textInk);
            button->onClick = std::move (onClick);
            button->setBounds (pad, y, 130, 26);
            addAndMakeVisible (*button);
            buttons.push_back (std::move (button));
            advance (26);
        }

        void addNote (const juce::String& text)
        {
            const int y = nextY();
            notes.push_back ({ text, juce::Rectangle<int> (pad, y, width - 2 * pad, 42) });
            advance (42);
        }

        // Re-reads steppers / segmented controls from their parameters (after a reset, say).
        void refreshAll()
        {
            for (auto& r : refreshers) r();
            for (size_t i = 0; i < collapsibles.size(); ++i)
                syncCollapsible (i, apvts.getRawParameterValue (collapsibles[i].toggleParam)->load() >= 0.5f);
            repaint();
        }

        void finish()
        {
            if (listStyle && ! separators.empty()) separators.pop_back();
            setSize (width, cursor + pad - gap);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (boxTop);

            g.setColour (juce::Colours::white.withAlpha (0.06f));
            for (const int line : separators)
                g.fillRect (pad, line, width - 2 * pad, 1);

            for (const auto& r : rows)
            {
                if (r.hidden)
                    continue;

                if (r.heading)
                    drawLabel (g, r.text, r.bounds.toFloat(), juce::Justification::centredLeft, accent);
                else if (listStyle)
                {
                    g.setFont (font (11.5f));
                    g.setColour (textInk.withAlpha (0.9f));
                    g.drawText (r.text, r.bounds, juce::Justification::centredLeft, true);
                }
                else
                    drawLabel (g, r.text, r.bounds.toFloat(), juce::Justification::centredLeft, labelInk);
            }

            for (size_t i = 0; i < sliders.size(); ++i)
            {
                if (! sliders[i]->isVisible())
                    continue;

                g.setFont (font (11.5f));
                g.setColour (textInk);
                g.drawText (sliderFormats[i] != nullptr ? sliderFormats[i] (sliders[i]->getValue()) : juce::String (sliders[i]->getValue(), 1),
                            sliderBounds[i], juce::Justification::centredRight, false);
            }

            g.setFont (font (10.0f));
            g.setColour (labelInk);
            for (const auto& n : notes)
                g.drawFittedText (n.text, n.bounds, juce::Justification::topLeft, 3, 1.0f);
        }

        void mouseDrag (const juce::MouseEvent&) override { repaint(); }
        void mouseUp (const juce::MouseEvent&) override { repaint(); }

    private:
        struct Row { juce::String text; juce::Rectangle<int> bounds; bool heading; bool hidden = false; };
        struct Collapsible { juce::String toggleParam; int y; int height; size_t rowIndex; size_t sliderIndex; juce::Button* box; juce::Component* own = nullptr; bool shown = true; };
        struct Note { juce::String text; juce::Rectangle<int> bounds; };

        static constexpr int pad = 12;
        int gap = 8, labelCol = 70, rowH = 26;
        bool listStyle = false;           // Settings: sentence-case labels, controls on the right, hairlines between rows
        std::vector<int> separators;

        juce::AudioProcessorValueTreeState& apvts;
        int width;
        int cursor = pad;
        juce::Colour accent;

        std::vector<Row> rows;
        std::vector<Collapsible> collapsibles;
        std::vector<Note> notes;
        std::vector<std::function<void()>> refreshers;
        std::vector<std::unique_ptr<ValueStepper>> steppers;
        std::vector<std::unique_ptr<OctaveChip>> octaveChips;
        std::vector<std::unique_ptr<SegmentedControl>> segments;
        std::vector<std::unique_ptr<juce::Slider>> sliders;
        std::vector<std::unique_ptr<juce::ComboBox>> combos;
        std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
        std::vector<std::function<juce::String (double)>> sliderFormats;
        std::vector<juce::Rectangle<int>> sliderBounds;
        std::vector<std::unique_ptr<juce::Button>> checks;
        std::vector<std::unique_ptr<ComboAttachment>> comboAttachments;
        bool switchStyle = false;
        std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
        std::vector<std::unique_ptr<juce::TextButton>> buttons;

        void syncCollapsible (size_t index, bool show)
        {
            auto& c = collapsibles[index];
            const bool isShown = c.own->isVisible();
            if (show == isShown)
                return;

            const int delta = show ? c.height : -c.height;
            const int threshold = show ? c.y : c.y + c.height;   // first y that belongs to the rows below

            auto* own = c.own;

            for (auto* child : getChildren())
                if (child != own && child->getY() >= threshold)
                    child->setTopLeftPosition (child->getX(), child->getY() + delta);

            for (size_t i = 0; i < rows.size(); ++i)
                if (i != c.rowIndex && rows[i].bounds.getY() >= threshold)
                    rows[i].bounds.translate (0, delta);

            for (auto& n : notes)
                if (n.bounds.getY() >= threshold)
                    n.bounds.translate (0, delta);

            for (size_t i = 0; i < sliderBounds.size(); ++i)
                if (i != c.sliderIndex && sliderBounds[i].getY() >= threshold)
                    sliderBounds[i].translate (0, delta);

            for (auto& line : separators)
                if (line >= threshold)
                    line += delta;

            for (auto& other : collapsibles)
                if (&other != &c && other.y >= threshold)
                    other.y += delta;

            rows[c.rowIndex].hidden = ! show;
            own->setVisible (show);
            cursor += delta;
            setSize (width, getHeight() + delta);
            repaint();
        }

        int nextY() const noexcept { return cursor; }
        void advance (int h)
        {
            cursor += h + gap;
            if (listStyle) separators.push_back (cursor - gap / 2 - 1);
            setSize (width, cursor);
        }

        juce::Button* addToggleRaw (const juce::String& text, const juce::String& paramId, juce::Rectangle<int> bounds)
        {
            std::unique_ptr<juce::Button> box;
            if (switchStyle) box = std::make_unique<Switch> (accent);
            else             box = std::make_unique<Checkbox> (accent);
            box->setButtonText (text);
            box->setBounds (bounds);
            addAndMakeVisible (*box);
            buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, paramId, *box));
            checks.push_back (std::move (box));
            return checks.back().get();
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsPanel)
    };
}
