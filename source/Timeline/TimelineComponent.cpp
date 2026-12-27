#include "TimelineComponent.h"
#include "../Progression/Variation.h"
#include "../Drums/DrumPatterns.h"
#include "../MusicTheory/Scale.h"
#include "../Progression/TimelineLayout.h"
#include <algorithm>
#include <cmath>

namespace timeline
{
    TimelineComponent::TimelineComponent (progression::ProgressionModel& modelIn, SequencePlayer& playerIn,
                                           juce::UndoManager& undoManagerIn)
        : model (modelIn), player (playerIn), undoManager (undoManagerIn)
    {
        setWantsKeyboardFocus (false);
        lastSeenModelRevision = model.getRevision();
        startTimerHz (60);
    }

    float TimelineComponent::blocksHeight() const noexcept
    {
        const float top = rulerHeight + loopMarkerHeight + 3.0f;
        return juce::jlimit (10.0f, blockHeightMax, static_cast<float> (getHeight()) - top - 4.0f
                                                       - laneHeight());
    }

    TimelineComponent::~TimelineComponent()
    {
        stopTimer();
    }

    // ---- geometry -----------------------------------------------------------

    std::vector<progression::ChordEvent> TimelineComponent::shown() const
    {
        return previewActive ? previewEvents : model.getEvents();
    }

    double TimelineComponent::totalTimelineBeats() const noexcept
    {
        if (scaleLockBeats > 0.0)
            return scaleLockBeats;

        // Fit the chords, with one bar of room after the last one to drop onto.
        return juce::jmax (2.0 * beatsPerBar, model.getTotalLengthBeats() + beatsPerBar);
    }

    float TimelineComponent::pixelsPerBeat() const noexcept
    {
        return juce::jmax (4.0f, static_cast<float> (getWidth()) / static_cast<float> (totalTimelineBeats()));
    }

    double TimelineComponent::xToBeats (int x) const noexcept
    {
        return static_cast<double> (x) / static_cast<double> (pixelsPerBeat());
    }

    int TimelineComponent::beatsToX (double beats) const noexcept
    {
        return static_cast<int> (beats * static_cast<double> (pixelsPerBeat()));
    }

    double TimelineComponent::snapDelta (double beats) const noexcept
    {
        return std::round (beats / snapBeats) * snapBeats;
    }

    bool TimelineComponent::isOutside (juce::Point<int> p) const noexcept
    {
        constexpr int margin = 14;
        return p.y < -margin || p.y > getHeight() + margin || p.x < -margin || p.x > getWidth() + margin;
    }

    juce::Rectangle<float> TimelineComponent::blockBoundsFor (const progression::ChordEvent& event) const noexcept
    {
        const float top = rulerHeight + loopMarkerHeight + 3.0f;
        const float x = static_cast<float> (beatsToX (event.startBeats));
        const float width = juce::jmax (4.0f, static_cast<float> (beatsToX (event.endBeats())) - x);
        return { x, top, width, blocksHeight() };
    }

    juce::Rectangle<float> TimelineComponent::animatedBoundsFor (const progression::ChordEvent& event) const
    {
        auto target = blockBoundsFor (event);
        const auto it = anim.find (event.id);

        if (it == anim.end())
            return target;

        const float x = static_cast<float> (beatsToX (it->second.start));
        const float right = static_cast<float> (beatsToX (it->second.start + it->second.length));
        target.setX (x);
        target.setWidth (juce::jmax (4.0f, right - x));
        return target;
    }

    bool TimelineComponent::stepAnimation()
    {
        bool moving = false;
        const auto events = shown();

        for (const auto& e : events)
        {
            auto it = anim.find (e.id);

            if (it == anim.end())
            {
                // New blocks grow open (the card being dropped in); others just appear.
                it = anim.emplace (e.id, Anim { e.startBeats, e.id == ghostId ? 0.0 : e.lengthBeats }).first;
            }

            auto& a = it->second;

            if (draggingRightEdge)
            {
                a = { e.startBeats, e.lengthBeats };   // resizing must feel immediate
                continue;
            }

            const double ds = e.startBeats - a.start, dl = e.lengthBeats - a.length;

            if (std::abs (ds) < 0.004 && std::abs (dl) < 0.004)
            {
                a = { e.startBeats, e.lengthBeats };
                continue;
            }

            a.start += ds * 0.32;
            a.length += dl * 0.32;
            moving = true;
        }

        for (auto it = anim.begin(); it != anim.end();)
        {
            const bool alive = std::any_of (events.begin(), events.end(), [&it] (const auto& e) { return e.id == it->first; });
            it = alive ? std::next (it) : anim.erase (it);
        }

        return moving;
    }

    bool TimelineComponent::eventAt (int x, int y, juce::Uuid& idOut, bool* onRightEdge) const
    {
        if (y < static_cast<int> (rulerHeight + loopMarkerHeight))
            return false;

        for (const auto& event : shown())
        {
            const auto bounds = blockBoundsFor (event);

            if (bounds.contains (static_cast<float> (x), static_cast<float> (y)))
            {
                idOut = event.id;

                if (onRightEdge != nullptr)
                    *onRightEdge = (static_cast<float> (x) > bounds.getRight() - 7.0f);

                return true;
            }
        }

        return false;
    }

    // ---- selection ----------------------------------------------------------

    bool TimelineComponent::isSelected (const juce::Uuid& id) const noexcept
    {
        return std::find (selection.begin(), selection.end(), id) != selection.end();
    }

    void TimelineComponent::setSelection (std::vector<juce::Uuid> newSelection)
    {
        if (newSelection == selection)
            return;

        selection = std::move (newSelection);
        touchSelection();

        if (onSelectionChanged != nullptr)
            onSelectionChanged();

        repaint();
    }

    void TimelineComponent::toggleInSelection (const juce::Uuid& id)
    {
        auto next = selection;
        const auto it = std::find (next.begin(), next.end(), id);

        if (it != next.end())
            next.erase (it);
        else
            next.push_back (id);

        setSelection (std::move (next));
    }

    void TimelineComponent::selectAll()
    {
        std::vector<juce::Uuid> all;

        for (int i = 0; i < model.size(); ++i)
            all.push_back (model.getEvent (i).id);

        setSelection (std::move (all));
    }

    void TimelineComponent::clearSelection()
    {
        setSelection ({});
    }

    // ---- painting -----------------------------------------------------------

    void TimelineComponent::paint (juce::Graphics& g)
    {
        homeUI::drawWell (g, getLocalBounds().toFloat(), 6.0f);

        // Recording: the timeline's background (below the ruler) turns dark red, behind the chords.
        if (recordingNow)
        {
            const auto area = juce::Rectangle<float> (1.0f, loopMarkerHeight + rulerHeight, static_cast<float> (getWidth()) - 2.0f,
                                                      static_cast<float> (getHeight()) - loopMarkerHeight - rulerHeight - 1.0f);
            g.setColour (juce::Colour (0xff6e1522).withAlpha (0.45f));
            g.fillRect (area);
        }

        const double totalBeats = totalTimelineBeats();
        const float bottom = static_cast<float> (getHeight());
        const float gridTop = rulerHeight + loopMarkerHeight;

        // ---- ruler and grid: bar numbers, beat ticks, snap lines ----
        const float ppb = pixelsPerBeat();
        const float width = static_cast<float> (getWidth());
        const float numberLimit = width - static_cast<float> (cornerWidth) - 8.0f;   // keep clear of the floating time signature

        // Ruler: a slightly lighter band with a rule under it.
        g.setColour (juce::Colours::white.withAlpha (0.055f));
        g.fillRect (juce::Rectangle<float> (0.0f, loopMarkerHeight, width, rulerHeight));
        g.setColour (juce::Colours::white.withAlpha (0.13f));
        g.fillRect (0.0f, gridTop - 0.5f, width, 1.0f);

        // Snap grid: faint lines at the current resolution (only if they'd be
        // far enough apart to read).
        if (static_cast<float> (snapBeats) * ppb >= 7.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (0.045f));

            for (double b = snapBeats; b < totalBeats; b += snapBeats)
            {
                const auto x = static_cast<float> (beatsToX (b));
                g.drawLine (x, gridTop, x, bottom, 0.6f);
            }
        }

        // Bars that do not start on a whole beat (9/8 = 4.5 beats, 7/8, 5/8): their bar lines and numbers.
        if (std::abs (beatsPerBar - std::round (beatsPerBar)) > 1.0e-6)
        {
            for (int bar = 1; static_cast<double> (bar) * beatsPerBar < totalBeats; ++bar)
            {
                const double at = static_cast<double> (bar) * beatsPerBar;
                if (std::abs (at - std::round (at)) < 1.0e-6)
                    continue;   // lands on a whole beat: the loop below draws it
                const auto x = static_cast<float> (beatsToX (at));
                g.setColour (juce::Colours::white.withAlpha (0.20f));
                g.drawLine (x, loopMarkerHeight, x, bottom, 1.1f);

                if (x + 18.0f < numberLimit)
                {
                    g.setFont (homeUI::font (12.0f, true));
                    g.setColour (juce::Colours::white.withAlpha (0.95f));
                    g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 4.0f, loopMarkerHeight, 26.0f, rulerHeight),
                                juce::Justification::centredLeft, false);
                }
            }
        }

        for (int beat = 0; static_cast<double> (beat) < totalBeats; ++beat)
        {
            const auto x = static_cast<float> (beatsToX (static_cast<double> (beat)));
            const double inBar = std::fmod (static_cast<double> (beat), beatsPerBar);
            const bool isBar = inBar < 1.0e-6;
            const int barNumber = static_cast<int> (static_cast<double> (beat) / beatsPerBar + 1.0e-6) + 1;

            if (isBar)
            {
                g.setColour (juce::Colours::white.withAlpha (barNumber % 4 == 1 ? 0.32f : 0.20f));
                g.drawLine (x, loopMarkerHeight, x, bottom, barNumber % 4 == 1 ? 1.4f : 1.1f);

                if (x + 18.0f < numberLimit)
                {
                    g.setFont (homeUI::font (12.0f, true));
                    g.setColour (juce::Colours::white.withAlpha (0.95f));
                    g.drawText (juce::String (barNumber), juce::Rectangle<float> (x + 4.0f, loopMarkerHeight, 26.0f, rulerHeight),
                                juce::Justification::centredLeft, false);
                }
            }
            else
            {
                g.setColour (juce::Colours::white.withAlpha (0.07f));
                g.drawLine (x, gridTop, x, bottom, 0.7f);

                g.setColour (juce::Colours::white.withAlpha (0.32f));
                g.drawLine (x, gridTop - 5.0f, x, gridTop, 1.0f);

                // Beat numbers (2, 3, 4 ...) once there's room for them.
                if (ppb >= 26.0f && x + 12.0f < numberLimit)
                {
                    g.setFont (homeUI::font (8.5f, false));
                    g.setColour (juce::Colours::white.withAlpha (0.42f));
                    g.drawText (juce::String (static_cast<int> (inBar + 1.5)),
                                juce::Rectangle<float> (x + 3.0f, loopMarkerHeight, 16.0f, rulerHeight),
                                juce::Justification::centredLeft, false);
                }
            }
        }

        // Loop region: always exactly the chords, so it is shaded, not draggable.
        {
            const auto loopX0 = static_cast<float> (beatsToX (0.0));
            const auto loopX1 = static_cast<float> (beatsToX (previewActive ? progression::layout::totalLength (previewEvents)
                                                                            : model.getTotalLengthBeats()));

            g.setColour (homeUI::cyan.withAlpha (0.07f));
            g.fillRect (juce::Rectangle<float> (loopX0, gridTop, loopX1 - loopX0, bottom - gridTop));

        }

        // The generated part of the timeline: the whole stretch from the divider to the end of the copy in dark purple.
        {
            float x0 = 0.0f, x1 = 0.0f;
            bool any = false;
            for (const auto& event : shown())
                if (event.generated)
                {
                    const auto b = animatedBoundsFor (event);
                    x0 = any ? juce::jmin (x0, b.getX()) : b.getX();
                    x1 = any ? juce::jmax (x1, b.getRight()) : b.getRight();
                    any = true;
                }

            if (any)
            {
                g.setColour (generatedColour.darker (0.2f).withAlpha (0.34f));
                g.fillRect (juce::Rectangle<float> (x0 - 1.5f, 0.0f, (x1 - x0) + 3.0f, bottom));   // from the very top, over the bar numbers too
            }
        }

        // Chord blocks. While blocks are being dragged, the ones that are not
        // moving close up around an open, dashed slot (where the drag will land),
        // and the dragged blocks float under the pointer.
        const bool removing = dragOutside && draggingBody;   // the preview already has the chords taken out
        const bool dragging = draggingBody && previewActive;

        {
            // Which chords did Smooth voicing change? They carry a * after their name.
            smoothedIds.clear();
            const auto& list = shown();
            std::vector<timeline::SequencePlayer::VoicePlan> plan;
            player.voiceForDisplay (list, getGlobalOctave != nullptr ? getGlobalOctave() : 0, &plan);

            for (size_t i = 0; i < list.size() && i < plan.size(); ++i)
                if (plan[i].smoothed)
                    smoothedIds.push_back (list[i].id);
        }

        if (notesView)
        {
            notesCache = {};
            const auto& list = shown();
            const auto voiced = player.voiceForDisplay (list, getGlobalOctave != nullptr ? getGlobalOctave() : 0);
            int low = 127, high = 0;

            for (size_t i = 0; i < list.size() && i < voiced.size(); ++i)
            {
                notesCache.ids.push_back (list[i].id);
                notesCache.notes.push_back (voiced[i]);
                for (const int n : voiced[i]) { low = juce::jmin (low, n); high = juce::jmax (high, n); }
            }

            if (low <= high) { notesCache.lowest = low; notesCache.highest = high; }
        }

        for (const auto& event : shown())
        {
            const bool isGhost = (event.id == ghostId);
            const bool isSlot = isGhost || (dragging && ! dragOutside && progression::layout::containsId (dragIds, event.id));
            const bool isReplaced = ! replaceId.isNull() && event.id == replaceId;

            // With a selection, everything else steps back so the selection is easy to see. (Graphics::setOpacity only
            // touches the current fill, so the whole card goes through a transparency layer instead.)
            const float dim = getDimAmount != nullptr ? juce::jlimit (0.0f, 0.9f, getDimAmount()) : 0.5f;
            const bool stepBack = dim > 0.001f && ! selection.empty() && ! isSelected (event.id) && ! isSlot;

            if (stepBack)
                g.beginTransparencyLayer (1.0f - dim);

            drawBlock (g, event, animatedBoundsFor (event), isSelected (event.id), false, isSlot, false, isReplaced);

            if (stepBack)
                g.endTransparencyLayer();
        }

        // Where the generated copy starts: a thin dark purple line.
        {
            const progression::ChordEvent* firstGenerated = nullptr;
            for (const auto& event : shown())
                if (event.generated && (firstGenerated == nullptr || event.startBeats < firstGenerated->startBeats))
                    firstGenerated = &event;

            if (firstGenerated != nullptr)
            {
                const auto b = animatedBoundsFor (*firstGenerated);
                const float x = b.getX() - 1.5f;
                g.setColour (generatedColour.withAlpha (0.9f));
                g.drawLine (x, 2.0f, x, b.getBottom() + 3.0f, 1.5f);
            }
        }

        if (dragging)
        {
            for (const auto& original : dragOriginal)
                if (progression::layout::containsId (dragIds, original.id))
                    drawBlock (g, original, blockBoundsFor (original).translated (static_cast<float> (dragOffset.x),
                                                                                    static_cast<float> (dragOffset.y)),
                               true, true, false, false);
        }

        // A card being dragged in floats under the pointer, the same way a block does.
        if (cardActive)
        {
            auto bounds = blockBoundsFor (dropEvent);
            const float w = juce::jlimit (70.0f, 140.0f, static_cast<float> (dropLength) * pixelsPerBeat());
            bounds.setWidth (w);
            bounds.setCentre (cardPointer.x, bounds.getCentreY() + (cardPointer.y - bounds.getCentreY()) * 0.35f);
            drawBlock (g, dropEvent, bounds, true, true, false, false);
        }

        // The lane under the chords: the Layer's notes while the Layer is on (they win over the drum
        // pattern), otherwise the drum-hit pattern.
        if (player.isLayerOn())
        {
            const auto accent = homeUI::green;

            if (player.getLayerVersion() != layerCacheVersion)
            {
                layerCache = player.getLayerNotes();
                layerCacheVersion = player.getLayerVersion();
            }

            const float laneTop = juce::jmin (bottom - layerLaneHeight - 1.0f, rulerHeight + loopMarkerHeight + 3.0f + blocksHeight() + 4.0f);
            const double endBeat = previewActive ? progression::layout::totalLength (previewEvents) : model.getTotalLengthBeats();
            const float x0 = static_cast<float> (beatsToX (0.0)), x1 = static_cast<float> (beatsToX (endBeat));
            g.setColour (accent.withAlpha (0.07f));
            g.fillRect (juce::Rectangle<float> (x0, laneTop, juce::jmax (0.0f, x1 - x0), layerLaneHeight));

            int lo = 127, hi = 0;
            for (const auto& n : layerCache) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
            const float span = static_cast<float> (juce::jmax (7, hi - lo));

            for (const auto& n : layerCache)
            {
                const float x = static_cast<float> (beatsToX (n.start));
                const float w = juce::jmax (2.0f, static_cast<float> (n.length) * pixelsPerBeat() - 1.0f);
                const float y = laneTop + 3.0f + (layerLaneHeight - 9.0f) * (1.0f - static_cast<float> (n.pitch - lo) / span);
                g.setColour (accent.withAlpha (0.35f + 0.55f * static_cast<float> (n.velocity) / 127.0f));
                g.fillRoundedRectangle (x, y, w, 3.0f, 1.5f);
            }
        }

        // Drum-hit lane: the pattern's hits drawn under the chords, so you can see how it lines up.
        if (drumLaneOn && ! player.isLayerOn())
        {
            const float laneTop = juce::jmin (bottom - drumLaneHeight - 1.0f, rulerHeight + loopMarkerHeight + 3.0f + blocksHeight() + 4.0f);
            const double endBeat = previewActive ? progression::layout::totalLength (previewEvents) : model.getTotalLengthBeats();
            const int steps = drums::stepsPerBar (beatsPerBar);
            const float laneX0 = static_cast<float> (beatsToX (0.0));
            const float laneX1 = static_cast<float> (beatsToX (endBeat));

            g.setColour (homeUI::amber.withAlpha (0.06f));
            g.fillRect (juce::Rectangle<float> (laneX0, laneTop, laneX1 - laneX0, drumLaneHeight));

            const float stepPixels = 0.25f * pixelsPerBeat();
            const auto maxStep = static_cast<long long> (std::floor (endBeat * 4.0 + 1.0e-9));

            for (long long k = 0; k < maxStep; ++k)
            {
                const long long bar = k / steps;
                const int step = static_cast<int> (k % steps);
                const bool fillNow = drumFill && (bar % drumFillEvery) == drumFillEvery - 1 && step >= steps - 4;
                const float x = static_cast<float> (beatsToX (static_cast<double> (k) * 0.25));

                for (int row = 0; row < drums::numRows; ++row)
                {
                    const int vel = fillNow ? drums::fillVelocity (row, step - (steps - 4)) : drums::hitVelocity (drumPattern, row, step);
                    if (vel <= 0 || (row == 2 && stepPixels < 4.0f))
                        continue;

                    static constexpr float heights[drums::numRows] = { 18.0f, 13.0f, 6.0f, 9.0f, 11.0f, 7.0f, 10.0f };
                    const float h = heights[row] * (0.55f + 0.45f * static_cast<float> (vel) / 127.0f);
                    g.setColour (homeUI::amber.withAlpha (row == 0 ? 0.95f : (row == 2 ? 0.55f : 0.8f)));
                    g.fillRect (juce::Rectangle<float> (x + 0.5f, laneTop + drumLaneHeight - 3.0f - h, 2.0f, h));
                }
            }
        }

        // Playhead (while stopped it shows where playing will start: a flag on the ruler and a thin line).
        if (player.isPlaying() || recordingNow)
        {
            const auto x = static_cast<float> (beatsToX (player.getPositionBeats()));
            g.setColour (recordingNow ? juce::Colour (0xffff3b4e) : juce::Colours::white.withAlpha (0.9f));
            g.drawLine (x, loopMarkerHeight, x, bottom, 2.0f);
        }

        // The start marker (a cyan flag on the ruler, plus a thin line while stopped).
        {
            const double marker = getStartMarker != nullptr ? getStartMarker() : -1.0;
            const bool running = player.isPlaying() || recordingNow;
            const double where = marker >= 0.0 ? marker : ((! running && player.getPositionBeats() > 0.001) ? player.getPositionBeats() : -1.0);

            if (where >= 0.0)
            {
                const auto x = static_cast<float> (beatsToX (where));
                if (! running)
                {
                    g.setColour (homeUI::cyan.withAlpha (0.75f));
                    g.drawLine (x, loopMarkerHeight, x, bottom, 1.5f);
                }
                juce::Path flag;
                flag.addTriangle (x - 5.0f, loopMarkerHeight, x + 5.0f, loopMarkerHeight, x, loopMarkerHeight + 8.0f);
                g.setColour (homeUI::cyan);
                g.fillPath (flag);
            }
        }

        // Recording: a small "REC" tag floats in the bottom-left corner (the red tint is drawn behind everything, at the top of paint()).
        if (recordingNow)
        {
            const auto tag = juce::Rectangle<float> (10.0f, bottom - 30.0f, 68.0f, 22.0f);
            g.setColour (juce::Colour (0xff2a0a10).withAlpha (0.88f));
            g.fillRoundedRectangle (tag, 11.0f);
            g.setColour (juce::Colour (0xffff3b4e));
            g.drawRoundedRectangle (tag.reduced (0.5f), 11.0f, 1.5f);
            g.fillEllipse (tag.getX() + 10.0f, tag.getCentreY() - 4.0f, 8.0f, 8.0f);
            g.setColour (juce::Colour (0xffff7a86));
            g.setFont (homeUI::font (13.0f, true));
            g.drawText ("REC", tag.withTrimmedLeft (24.0f), juce::Justification::centredLeft, false);
        }

        // Rubber band.
        if (marqueeActive && marqueeMoved)
        {
            const auto r = marqueeRect.toFloat();
            g.setColour (homeUI::cyan.withAlpha (0.12f));
            g.fillRect (r);
            g.setColour (homeUI::cyan.withAlpha (0.85f));
            g.drawRect (r, 1.0f);
        }

        if (removing)
        {
            const auto pill = juce::Rectangle<float> (0.0f, 0.0f, 132.0f, 20.0f).withCentre (getLocalBounds().toFloat().getCentre());
            g.setColour (juce::Colours::black.withAlpha (0.78f));
            g.fillRoundedRectangle (pill, 10.0f);
            g.setColour (homeUI::warn);
            g.drawRoundedRectangle (pill, 10.0f, 1.0f);
            g.setFont (homeUI::font (11.0f));
            g.drawText (duplicating ? "Release to cancel" : "Release to remove", pill, juce::Justification::centred, false);
        }
        else if (model.isEmpty() && ! previewActive)
        {
            // An empty timeline says what to do.
            const auto area = juce::Rectangle<float> (10.0f, gridTop + 6.0f, width - 20.0f, bottom - gridTop - 12.0f);
            juce::Path outline;
            outline.addRoundedRectangle (area, 8.0f);
            juce::Path dashed;
            const float dashes[] = { 6.0f, 5.0f };
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, dashes, 2);
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            g.fillPath (dashed);

            g.setFont (homeUI::font (13.0f, true));
            g.setColour (juce::Colours::white.withAlpha (0.62f));
            g.drawText ("Drop chords here", area.withTrimmedBottom (area.getHeight() * 0.48f), juce::Justification::centredBottom, false);
            g.setFont (homeUI::font (11.0f, false));
            g.setColour (juce::Colours::white.withAlpha (0.40f));
            g.drawText ("drag a card down, or Shift+click a card to add it",
                        area.withTrimmedTop (area.getHeight() * 0.54f), juce::Justification::centredTop, false);
        }
        else if (! previewActive && ! cardActive && ! dragging)
        {
            // After the last chord: the open spot a new chord lands in.
            progression::ChordEvent tail;
            tail.startBeats = model.getTotalLengthBeats();
            tail.lengthBeats = juce::jmax (0.5, totalBeats - tail.startBeats);
            auto spot = blockBoundsFor (tail).reduced (6.0f, 1.5f);

            if (spot.getWidth() >= 40.0f)
            {
                juce::Path outline;
                outline.addRoundedRectangle (spot, 6.0f);
                juce::Path dashed;
                const float dashes[] = { 5.0f, 4.0f };
                juce::PathStrokeType (1.1f).createDashedStroke (dashed, outline, dashes, 2);
                g.setColour (juce::Colours::white.withAlpha (0.14f));
                g.fillPath (dashed);

                g.setFont (homeUI::font (11.0f, false));
                g.setColour (juce::Colours::white.withAlpha (0.34f));
                g.drawFittedText (spot.getWidth() >= 150.0f ? "drop a chord here to add it" : "+ drop here",
                                  spot.toNearestInt().reduced (4, 0), juce::Justification::centred, 2, 0.8f);
            }
        }
    }

    void TimelineComponent::drawBlock (juce::Graphics& g, const progression::ChordEvent& event, juce::Rectangle<float> bounds,
                                       bool selected, bool floating, bool slot, bool ghost, bool replacing) const
    {
        juce::Colour accent = homeUI::green;
        switch (event.quality)
        {
            case musictheory::ChordQuality::Major:      accent = homeUI::cyan;   break;
            case musictheory::ChordQuality::Minor:      accent = homeUI::purple; break;
            case musictheory::ChordQuality::Diminished: accent = homeUI::warn;   break;
            case musictheory::ChordQuality::Augmented:  accent = homeUI::pink;   break;
            default:                                    accent = homeUI::green;  break;
        }

        const auto outline = bounds.reduced (1.5f);
        const auto dashedOutline = [&g, &outline]
        {
            juce::Path path;
            path.addRoundedRectangle (outline, 6.0f);
            juce::Path dashed;
            const float dashes[] = { 5.0f, 4.0f };
            juce::PathStrokeType (1.5f).createDashedStroke (dashed, path, dashes, 2);
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.fillPath (dashed);
        };

        g.saveState();

        if (slot)
        {
            // The open slot a dragged chord will land in: a soft, glowing place-holder.
            g.setColour (accent.withAlpha (0.14f));
            g.fillRoundedRectangle (outline, 6.0f);
            g.setColour (accent.brighter (0.4f).withAlpha (0.75f));
            g.drawRoundedRectangle (outline, 6.0f, 1.5f);
            g.restoreState();
            return;
        }

        if (ghost)
            g.setOpacity (0.62f);
        else if (floating)
            g.setOpacity (dragOutside ? 0.5f : 0.88f);
        else if (replacing)
            g.setOpacity (0.85f);

        homeUI::drawCard (g, outline, event.rest ? juce::Colour (selected ? 0xff56606c : 0xff3a424c)
                                                  : ((selected || floating) ? accent.brighter (0.3f) : accent.darker (event.enabled ? 0.0f : 0.5f)));

        if (replacing)
        {
            // Dropping a card here replaces this chord: tint it red.
            g.setColour (juce::Colour (0xffe5383b).withAlpha (0.55f));
            g.fillRoundedRectangle (outline, 6.0f);
            g.setColour (juce::Colour (0xffff4d4f));
            g.drawRoundedRectangle (outline, 6.0f, 2.5f);
        }
        else if (ghost)
            dashedOutline();
        else if (floating)
        {
            g.setColour ((dragOutside ? homeUI::warn : juce::Colours::white).withAlpha (0.95f));
            g.drawRoundedRectangle (outline, 6.0f, 2.0f);
        }
        else if (selected)
        {
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawRoundedRectangle (outline, 6.0f, 2.0f);
        }

        if (event.generated && ! slot && ! ghost && ! floating)
        {
            // Made by "Generate progression": a dashed dark purple edge.
            juce::Path edge;
            edge.addRoundedRectangle (outline.reduced (1.0f), 5.0f);
            juce::Path dashedEdge;
            const float pattern[] = { 4.0f, 3.0f };
            juce::PathStrokeType (1.4f).createDashedStroke (dashedEdge, edge, pattern, 2);
            g.setColour (generatedColour.withAlpha (0.95f));
            g.fillPath (dashedEdge);
        }

        if (event.rest)
        {
            // A silent block: dim, with diagonal hatching and a small "rest" label.
            g.saveState();
            juce::Path clip;
            clip.addRoundedRectangle (outline, 6.0f);
            g.reduceClipRegion (clip);
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            for (float x = outline.getX() - outline.getHeight(); x < outline.getRight(); x += 9.0f)
                g.drawLine (x, outline.getBottom(), x + outline.getHeight(), outline.getY(), 1.0f);
            g.restoreState();
            g.setColour (juce::Colours::white.withAlpha (0.55f));
            g.setFont (juce::FontOptions (juce::jmin (13.0f, bounds.getHeight() * 0.4f), juce::Font::italic));
            if (bounds.getWidth() > 34.0f)
                g.drawText ("rest", bounds, juce::Justification::centred, false);
            g.restoreState();
            return;
        }

        const auto rootName = musictheory::noteName (event.rootPitchClass, useFlats);
        const auto chordName = rootName + musictheory::chordQualitySuffix (event.quality)
                                        + musictheory::extensionSuffix (event.extension)
                                        + (std::find (smoothedIds.begin(), smoothedIds.end(), event.id) != smoothedIds.end() ? "*" : "");

        auto content = bounds.reduced (5.0f, 3.0f);

        const std::vector<int>* notes = nullptr;

        if (notesView)
            for (size_t i = 0; i < notesCache.ids.size(); ++i)
                if (notesCache.ids[i] == event.id)
                    notes = &notesCache.notes[i];

        if (notes == nullptr || notes->empty() || content.getHeight() < 30.0f || content.getWidth() < 24.0f)
        {
            homeUI::drawCardText (g, chordName, content, juce::jmin (15.0f, content.getHeight() * 0.5f));
            g.restoreState();
            return;
        }

        // Notes view: a small label, then the notes as bars (pitch up, time right).
        {
            const auto label = content.removeFromTop (12.0f);
            g.setFont (homeUI::font (10.5f, true));
            g.setColour (juce::Colours::black.withAlpha (0.78f));
            g.drawText (chordName, label.withTrimmedLeft (1.0f), juce::Justification::centredLeft, false);

            const auto area = content.reduced (1.0f, 2.0f);
            const int low = notesCache.lowest, high = notesCache.highest;
            const float rows = static_cast<float> (high - low + 1);
            const float rowHeight = juce::jlimit (2.0f, 9.0f, area.getHeight() / rows);
            const float barHeight = juce::jmax (1.5f, rowHeight - 1.0f);
            const float totalHeight = rowHeight * rows;
            const float top = area.getBottom() - totalHeight + (area.getHeight() - totalHeight) * 0.0f;
            const double length = juce::jmax (0.001, event.lengthBeats);
            const float widthPerBeat = area.getWidth() / static_cast<float> (length);

            const auto drawBar = [&] (int note, double startBeat, double lengthBeats)
            {
                const float y = top + static_cast<float> (high - note) * rowHeight;
                const float x = area.getX() + static_cast<float> (startBeat) * widthPerBeat;
                const float w = juce::jmax (2.0f, static_cast<float> (lengthBeats) * widthPerBeat);
                g.fillRoundedRectangle (juce::Rectangle<float> (x, y, juce::jmin (w, area.getRight() - x), barHeight), 1.5f);
            };

            g.setColour (juce::Colours::black.withAlpha (event.enabled ? 0.72f : 0.3f));
            const int count = static_cast<int> (notes->size());

            if (event.rhythm == progression::RhythmPattern::Arpeggio)
            {
                const double step = juce::jmax (0.0625, event.arpRateBeats);
                const int steps = juce::jmin (96, static_cast<int> (std::ceil (length / step - 1.0e-9)));

                for (int i = 0; i < steps; ++i)
                {
                    int index = i % count;

                    if (event.arpMode == progression::ArpMode::Down)
                        index = count - 1 - index;
                    else if (event.arpMode == progression::ArpMode::UpDown && count > 1)
                    {
                        const int period = 2 * count - 2;
                        const int k = i % period;
                        index = k < count ? k : period - k;
                    }
                    else if (event.arpMode == progression::ArpMode::Random)
                        index = (i * 5 + 1) % count;

                    drawBar ((*notes)[static_cast<size_t> (index)], i * step, juce::jmin (step, length - i * step) * juce::jmax (0.2, event.arpGate));
                }
            }
            else
            {
                double interval = 0.0;
                switch (event.rhythm)
                {
                    case progression::RhythmPattern::Whole:     interval = 4.0;  break;
                    case progression::RhythmPattern::Half:      interval = 2.0;  break;
                    case progression::RhythmPattern::Quarter:   interval = 1.0;  break;
                    case progression::RhythmPattern::Eighth:    interval = 0.5;  break;
                    case progression::RhythmPattern::Sixteenth: interval = 0.25; break;
                    default: break;
                }

                if (interval <= 0.0)
                {
                    for (int i = 0; i < count; ++i)   // sustained / strum: each note held for the whole chord
                    {
                        const double offset = event.rhythm == progression::RhythmPattern::Strum ? i * 0.06 : 0.0;
                        drawBar ((*notes)[static_cast<size_t> (i)], offset, length - offset);
                    }
                }
                else
                {
                    for (double t = 0.0; t < length - 1.0e-9; t += interval)
                        for (const int n : *notes)
                            drawBar (n, t, juce::jmin (interval, length - t) * 0.85);
                }
            }
        }

        g.restoreState();
    }

    // ---- mouse --------------------------------------------------------------

    void TimelineComponent::mouseDown (const juce::MouseEvent& event)
    {
        touchSelection();
        const int x = event.x;
        const int y = event.y;

        // A click here shouldn't leave the chord keys dead after a combo box had focus.
        if (auto* parent = getParentComponent())
            parent->grabKeyboardFocus();

        if (event.mods.isPopupMenu())
        {
            showContextMenu (event);
            return;
        }

        // The ruler: click (or drag) moves the play position.
        if (y >= static_cast<int> (loopMarkerHeight) && y < static_cast<int> (rulerHeight + loopMarkerHeight) && onSeek != nullptr
            && ! event.mods.isCommandDown() && ! event.mods.isCtrlDown() && ! event.mods.isShiftDown())
        {
            rulerScrubbing = true;
            onSeek (juce::jlimit (0.0, juce::jmax (0.0, totalTimelineBeats() - 0.25), std::round (xToBeats (x))));
            repaint();
            return;
        }

        rulerScrubbing = false;

        juce::Uuid foundId;
        bool onRightEdge = false;
        const bool found = eventAt (x, y, foundId, &onRightEdge);
        const bool toggleMod = event.mods.isCommandDown() || event.mods.isCtrlDown();
        const bool shiftMod = event.mods.isShiftDown() && ! toggleMod;
        const bool additive = shiftMod || toggleMod;

        duplicateArmed = duplicating = shiftMoved = false;

        if (found)
        {
            if (toggleMod)
            {
                toggleInSelection (foundId);

                if (! isSelected (foundId))
                    return;   // it was just removed from the selection: nothing to drag
            }
            else if (shiftMod)
            {
                // Shift+click toggles; Shift+drag duplicates the selection.
                shiftId = foundId;
                shiftWasSelected = isSelected (foundId);
                duplicateArmed = true;

                if (! shiftWasSelected)
                {
                    auto next = selection;
                    next.push_back (foundId);
                    setSelection (std::move (next));
                }
            }
            else if (! isSelected (foundId))
            {
                setSelection ({ foundId });
            }

            dragIds = selection;
            dragOriginal = model.getEvents();
            dragGroupStart = 1.0e9;
            for (const auto& e : dragOriginal)
                if (progression::layout::containsId (dragIds, e.id))
                    dragGroupStart = juce::jmin (dragGroupStart, e.startBeats);
            dragStartMouseX = x;
            dragStartMouseY = y;
            dragOffset = {};
            dragOutside = false;
            draggingRightEdge = onRightEdge;
            draggingBody = ! onRightEdge;
            scaleLockBeats = totalTimelineBeats();
            interacting = true;
        }
        else if (y >= static_cast<int> (loopMarkerHeight))
        {
            selectionBeforeMarquee = additive ? selection : std::vector<juce::Uuid>();

            if (! additive)
                setSelection ({});

            marqueeActive = true;
            marqueeMoved = false;
            marqueeStart = { x, y };
            marqueeRect = {};
            scaleLockBeats = totalTimelineBeats();
            interacting = true;
        }

        repaint();
    }

    void TimelineComponent::mouseDrag (const juce::MouseEvent& event)
    {
        touchSelection();
        if (rulerScrubbing)
        {
            if (onSeek != nullptr)
                onSeek (juce::jlimit (0.0, juce::jmax (0.0, totalTimelineBeats() - 0.25), std::round (xToBeats (event.x))));
            repaint();
            return;
        }

        if (marqueeActive)
        {
            const auto here = event.getPosition();

            if (! marqueeMoved && marqueeStart.getDistanceFrom (here) < 4)
                return;

            marqueeMoved = true;
            marqueeRect = juce::Rectangle<int> (marqueeStart, here);

            auto next = selectionBeforeMarquee;

            for (const auto& e : model.getEvents())
            {
                if (blockBoundsFor (e).intersects (marqueeRect.toFloat())
                    && std::find (next.begin(), next.end(), e.id) == next.end())
                    next.push_back (e.id);
            }

            setSelection (std::move (next));
            repaint();
            return;
        }

        if (draggingBody && duplicateArmed && ! duplicating)
        {
            if (std::abs (event.x - dragStartMouseX) + std::abs (event.y - dragStartMouseY) < 4)
                return;

            // Leave the originals where they are and drag copies of them.
            duplicating = true;
            std::vector<juce::Uuid> copyIds;

            for (const auto& e : model.getEvents())
            {
                if (! progression::layout::containsId (dragIds, e.id))
                    continue;

                auto copy = e;
                copy.id = juce::Uuid();
                copyIds.push_back (copy.id);
                dragOriginal.push_back (copy);
            }

            dragIds = copyIds;
        }

        if (draggingBody)
        {
            shiftMoved = true;
            dragOutside = isOutside (event.getPosition());
            dragOffset = { event.x - dragStartMouseX, event.y - dragStartMouseY };

            if (dragOutside)
                previewEvents = progression::layout::without (dragOriginal, dragIds);   // (a duplicate drag is simply cancelled)
            else
                previewEvents = progression::layout::moveGroup (dragOriginal, dragIds,
                                                                 dragGroupStart + xToBeats (event.x) - xToBeats (dragStartMouseX));

            previewActive = true;
            repaint();
        }
        else if (draggingRightEdge)
        {
            const double delta = snapDelta (xToBeats (event.x) - xToBeats (dragStartMouseX));

            previewEvents = progression::layout::resized (dragOriginal, dragIds, [this, delta] (const progression::ChordEvent& e)
            {
                return juce::jmax (snapBeats, e.lengthBeats + delta);
            });

            previewActive = true;
            repaint();
        }
    }

    void TimelineComponent::commit (std::vector<progression::ChordEvent> events, const juce::String& undoName)
    {
        progression::layout::assignContiguous (events);

        // Nothing to do if neither the layout nor any chord changed (a replace keeps the layout).
        const auto current = model.getEvents();
        bool unchanged = progression::layout::sameLayout (events, current);

        for (size_t i = 0; unchanged && i < events.size(); ++i)
            unchanged = events[i].rootPitchClass == current[i].rootPitchClass
                     && events[i].quality == current[i].quality
                     && events[i].extension == current[i].extension
                     && events[i].rest == current[i].rest
                     && events[i].enabled == current[i].enabled;

        if (unchanged)
            return;

        // Touching the generated copy by hand turns it into ordinary chords: ask first.
        if (onEditGenerated != nullptr && progression::editTouchesGenerated (current, events))
        {
            juce::Component::SafePointer<TimelineComponent> safe (this);

            onEditGenerated ([safe, pending = std::move (events), name = undoName] (bool goOn) mutable
            {
                if (safe == nullptr)
                    return;

                if (! goOn)
                {
                    safe->repaint();
                    return;
                }

                for (auto& e : pending)
                    e.generated = false;

                safe->undoManager.beginNewTransaction (name);
                safe->undoManager.perform (new progression::SetEventsAction (safe->model, std::move (pending)));

                if (safe->onGeneratedAdopted != nullptr)
                    safe->onGeneratedAdopted();
            });
            return;
        }

        undoManager.beginNewTransaction (undoName);
        undoManager.perform (new progression::SetEventsAction (model, std::move (events)));
    }


    void TimelineComponent::endGesture()
    {
        if (previewActive && (draggingBody || draggingRightEdge))
        {
            auto result = previewEvents;

            if (draggingBody && duplicating)
            {
                if (! dragOutside)
                {
                    const auto copies = dragIds;
                    commit (std::move (result), copies.size() > 1 ? "Duplicate chords" : "Duplicate chord");
                    setSelection (copies);
                }
            }
            else if (draggingBody && dragOutside)
            {
                commit (std::move (result), dragIds.size() > 1 ? "Delete chords" : "Delete chord");
                setSelection ({});
            }
            else
            {
                commit (std::move (result), draggingBody ? "Move chords" : "Resize chords");
            }
        }

        previewActive = false;
        previewEvents.clear();
        ghostId = juce::Uuid::null();
        draggingBody = false;
        draggingRightEdge = false;
        dragOutside = false;
        marqueeActive = false;
        marqueeMoved = false;
        marqueeRect = {};
        duplicateArmed = duplicating = false;
        dragIds.clear();
        dragOriginal.clear();
        scaleLockBeats = 0.0;
        interacting = false;
    }

    void TimelineComponent::mouseDoubleClick (const juce::MouseEvent& event)
    {
        juce::Uuid id;

        if (event.mods.isPopupMenu() || ! eventAt (event.x, event.y, id, nullptr))
            return;

        // Double-click removes the chord from the timeline.
        endGesture();
        commit (progression::layout::without (model.getEvents(), { id }), "Delete chord");
        setSelection ({});
        repaint();
    }

    void TimelineComponent::mouseUp (const juce::MouseEvent&)
    {
        if (rulerScrubbing)
        {
            rulerScrubbing = false;
            return;
        }

        // Shift+click on an already-selected chord (no drag) takes it out of the selection.
        if (duplicateArmed && ! duplicating && ! shiftMoved && shiftWasSelected)
            toggleInSelection (shiftId);

        endGesture();
        repaint();
    }

    void TimelineComponent::mouseMove (const juce::MouseEvent& event)
    {
        juce::Uuid id;
        bool onRightEdge = false;
        const bool found = eventAt (event.x, event.y, id, &onRightEdge);
        setMouseCursor (found && onRightEdge ? juce::MouseCursor::LeftRightResizeCursor
                                             : juce::MouseCursor::NormalCursor);
    }

    juce::String TimelineComponent::chordNameFor (const progression::ChordEvent& event) const
    {
        return musictheory::noteName (event.rootPitchClass, useFlats) + musictheory::chordQualitySuffix (event.quality)
                 + musictheory::extensionSuffix (event.extension);
    }

    void TimelineComponent::setLengthOfSelected (double beats)
    {
        if (selection.empty())
            return;

        auto events = model.getEvents();

        for (auto& e : events)
            if (progression::layout::containsId (selection, e.id))
                e.lengthBeats = beats;

        commit (std::move (events), "Chord length");
        repaint();
    }

    void TimelineComponent::replaceSelectedWithSlot (int slot)
    {
        progression::ChordEvent incoming;

        if (selection.empty() || makeEventFromSlot == nullptr || ! makeEventFromSlot (slot, incoming))
            return;

        auto events = model.getEvents();

        for (auto& e : events)
            if (progression::layout::containsId (selection, e.id))
                e = progression::layout::withChordOf (e, incoming);

        commit (std::move (events), "Replace chord");
        repaint();
    }

    void TimelineComponent::showContextMenu (const juce::MouseEvent& event)
    {
        juce::Uuid foundId;
        const bool onChord = eventAt (event.x, event.y, foundId, nullptr);

        if (onChord && ! isSelected (foundId))
            setSelection ({ foundId });

        static constexpr int deleteId = 1, duplicateId = 2, copyId = 3, pasteId = 4, selectAllId = 5, clearId = 6, restId = 7, toRestId = 8, toChordId = 9;
        static constexpr int replaceBase = 200, lengthBase = 300, rhythmBase = 400, bassBase = 430, arpBase = 450, snapBase = 100;

        juce::PopupMenu menu;

        const auto selectedEvents = progression::layout::extract (model.getEvents(), selection);
        const double bar = beatsPerBar;
        const double lengthChoices[] = { 1.0, 2.0, bar, bar * 2.0, bar * 4.0 };
        const char* lengthNames[] = { "1 beat", "2 beats", "1 bar", "2 bars", "4 bars" };

        // The value a playback field has across the selection (-1 when it differs).
        const auto commonChoice = [&selectedEvents] (progression::PlaybackField field)
        {
            int common = -2;

            for (const auto& e : selectedEvents)
            {
                const int c = progression::fieldChoice (e, field);
                common = common == -2 ? c : (common == c ? c : -1);
            }

            return common;
        };

        if (onChord)
        {
            juce::PopupMenu::Item duplicate ("Duplicate");
            duplicate.itemID = duplicateId;
            duplicate.shortcutKeyDescription = "Shift+drag";
            menu.addItem (duplicate);

            juce::PopupMenu::Item remove ("Delete");
            remove.itemID = deleteId;
            remove.shortcutKeyDescription = "Double-click";
            menu.addItem (remove);

            menu.addItem (copyId, "Copy");

            bool allRests = ! selectedEvents.empty();
            for (const auto& e : selectedEvents) allRests = allRests && e.rest;
            menu.addItem (allRests ? toChordId : toRestId, allRests ? "Turn back into chord" : "Turn into rest");
            menu.addSeparator();

            juce::PopupMenu replace;
            bool anySlot = false;

            for (int slot = 0; slot < 7 && makeEventFromSlot != nullptr; ++slot)
            {
                progression::ChordEvent candidate;

                if (makeEventFromSlot (slot, candidate))
                {
                    replace.addItem (replaceBase + slot, chordNameFor (candidate));
                    anySlot = true;
                }
            }

            menu.addSubMenu ("Replace with...", replace, anySlot);

            juce::PopupMenu length;

            for (int i = 0; i < 5; ++i)
            {
                const bool all = ! selectedEvents.empty()
                              && std::all_of (selectedEvents.begin(), selectedEvents.end(),
                                              [&] (const auto& e) { return std::abs (e.lengthBeats - lengthChoices[i]) < 1.0e-6; });
                length.addItem (lengthBase + i, lengthNames[i], true, all);
            }

            menu.addSubMenu ("Length", length);

            if (onApplyPlayback != nullptr)
            {
                static const char* const rhythms[] = { "Sustained", "Whole", "Half", "Quarter", "Eighth", "Sixteenth", "Strum", "Arpeggio" };
                static const char* const basses[] = { "Root", "3rd", "5th", "7th", "Auto (Smooth voicing)" };
                static const char* const arps[] = { "Up", "Down", "Up/Down", "Random" };

                juce::PopupMenu rhythm, bass, arp;
                const int currentRhythm = commonChoice (progression::PlaybackField::Rhythm);
                const int currentBass = commonChoice (progression::PlaybackField::Bass);
                const int currentArp = commonChoice (progression::PlaybackField::ArpMode);

                for (const int i : { 0, 6, 7 }) rhythm.addItem (rhythmBase + i, rhythms[i], true, i == currentRhythm);   // Sustained, Strum, Arpeggio   // Sustained, Strum, Arpeggio
                for (int i = 0; i < progression::numBassChoices; ++i)   bass.addItem (bassBase + i, basses[i], true, i == currentBass);
                for (int i = 0; i < progression::numArpModeChoices; ++i) arp.addItem (arpBase + i, arps[i], true, i == currentArp);

                juce::PopupMenu style;
                style.addSubMenu ("Rhythm", rhythm);
                style.addSubMenu ("Bass note", bass);
                style.addSubMenu ("Arpeggio direction", arp);
                menu.addSubMenu ("Playback style", style);
            }

            menu.addSeparator();
        }

        if (snapChoiceNames.size() > 0)
        {
            const int current = getSnapChoice != nullptr ? getSnapChoice() : -1;
            juce::PopupMenu grid;

            for (int i = 0; i < snapChoiceNames.size(); ++i)
                grid.addItem (snapBase + i, snapChoiceNames[i], true, i == current);

            menu.addSubMenu ("Grid snap", grid);
            menu.addSeparator();
        }

        if (! onChord)
        {
            menu.addItem (deleteId, "Delete", hasSelection());
            menu.addItem (duplicateId, "Duplicate", hasSelection());
            menu.addItem (copyId, "Copy", hasSelection());
        }

        menu.addItem (restId, hasSelection() ? "Insert rest after" : "Insert rest at end");
        menu.addItem (pasteId, "Paste at end", canPaste());

        juce::PopupMenu::Item selectAll ("Select all");
        selectAll.itemID = selectAllId;
        selectAll.isEnabled = ! model.isEmpty();
        selectAll.shortcutKeyDescription = "Ctrl+A";
        menu.addItem (selectAll);

        menu.addItem (clearId, "Clear timeline", ! model.isEmpty() && onClearTimeline != nullptr);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (
                                juce::Rectangle<int> (event.getScreenX(), event.getScreenY(), 1, 1)),
                            [safe = juce::Component::SafePointer<TimelineComponent> (this), lengthChoices = std::vector<double> (std::begin (lengthChoices), std::end (lengthChoices))] (int result)
        {
            if (safe == nullptr || result == 0)
                return;

            safe->touchSelection();

            if (result >= replaceBase && result < lengthBase)       { safe->replaceSelectedWithSlot (result - replaceBase); return; }
            if (result >= lengthBase && result < rhythmBase)        { safe->setLengthOfSelected (lengthChoices[static_cast<size_t> (result - lengthBase)]); return; }

            if (result >= rhythmBase && result < arpBase + 20 && safe->onApplyPlayback != nullptr)
            {
                const auto scope = safe->selection;

                if (result < bassBase)       safe->onApplyPlayback (progression::PlaybackField::Rhythm, result - rhythmBase, scope);
                else if (result < arpBase)   safe->onApplyPlayback (progression::PlaybackField::Bass, result - bassBase, scope);
                else                         safe->onApplyPlayback (progression::PlaybackField::ArpMode, result - arpBase, scope);
                return;
            }

            switch (result)
            {
                case deleteId:    safe->deleteSelected();    break;
                case duplicateId: safe->duplicateSelected(); break;
                case copyId:      safe->copySelected();      break;
                case pasteId:     safe->pasteAtEnd();        break;
                case restId:      safe->insertRest();        break;
                case toRestId:    safe->setSelectedAsRest (true);  break;
                case toChordId:   safe->setSelectedAsRest (false); break;
                case selectAllId: safe->selectAll();         break;
                case clearId:
                    if (safe->onClearTimeline != nullptr)
                        safe->onClearTimeline();
                    break;
                default:
                    if (result >= snapBase && result < replaceBase && safe->onSnapChoice != nullptr)
                        safe->onSnapChoice (result - snapBase);
                    break;
            }
        });
    }

    // ---- editing ------------------------------------------------------------

    void TimelineComponent::deleteSelected()
    {
        if (selection.empty())
            return;

        commit (progression::layout::without (model.getEvents(), selection),
                selection.size() > 1 ? "Delete chords" : "Delete chord");

        setSelection ({});
        repaint();
    }

    void TimelineComponent::duplicateSelected()
    {
        if (selection.empty())
            return;

        // The copies go right after the last selected chord.
        const auto events = model.getEvents();
        auto copies = progression::layout::extract (events, selection);

        if (copies.empty())
            return;

        int after = 0;
        for (size_t i = 0; i < events.size(); ++i)
            if (progression::layout::containsId (selection, events[i].id))
                after = static_cast<int> (i) + 1;

        std::vector<juce::Uuid> newSelection;

        for (auto& copy : copies)
        {
            copy.id = juce::Uuid();
            newSelection.push_back (copy.id);
        }

        commit (progression::layout::insertAt (events, copies, after),
                copies.size() > 1 ? "Duplicate chords" : "Duplicate chord");

        setSelection (std::move (newSelection));
        repaint();
    }

    void TimelineComponent::nudgeSelected (double deltaBeats)
    {
        if (selection.empty() || juce::approximatelyEqual (deltaBeats, 0.0))
            return;

        commit (progression::layout::shiftGroup (model.getEvents(), selection, deltaBeats < 0.0 ? -1 : 1), "Move chords");
        repaint();
    }

    void TimelineComponent::copySelected()
    {
        clipboard = progression::layout::extract (model.getEvents(), selection);
    }

    void TimelineComponent::insertRest()
    {
        progression::ChordEvent rest;
        rest.rest = true;
        rest.enabled = false;
        rest.lengthBeats = 1.0;

        auto events = model.getEvents();
        int index = static_cast<int> (events.size());

        // After the last selected chord, or at the end when nothing is selected.
        for (int i = static_cast<int> (events.size()) - 1; i >= 0 && ! selection.empty(); --i)
            if (progression::layout::containsId (selection, events[static_cast<size_t> (i)].id)) { index = i + 1; break; }

        commit (progression::layout::insertAt (events, { rest }, index), "Insert rest");
        setSelection ({ rest.id });
        repaint();
    }

    void TimelineComponent::toggleSelectedRest()
    {
        if (selection.empty())
            return;

        bool allRests = true;
        for (const auto& e : model.getEvents())
            if (progression::layout::containsId (selection, e.id) && ! e.rest)
                allRests = false;

        setSelectedAsRest (! allRests);
    }

    void TimelineComponent::setSelectedAsRest (bool makeRest)
    {
        if (selection.empty())
            return;

        auto events = model.getEvents();

        for (auto& e : events)
        {
            if (! progression::layout::containsId (selection, e.id))
                continue;

            e.rest = makeRest;
            e.enabled = ! makeRest;
        }

        commit (std::move (events), makeRest ? "Make rest" : "Make chord");
        repaint();
    }

    void TimelineComponent::pasteAtEnd()
    {
        if (clipboard.empty())
            return;

        auto pasted = clipboard;
        std::vector<juce::Uuid> newSelection;

        for (auto& copy : pasted)
        {
            copy.id = juce::Uuid();
            newSelection.push_back (copy.id);
        }

        auto events = model.getEvents();
        commit (progression::layout::insertAt (events, pasted, static_cast<int> (events.size())),
                pasted.size() > 1 ? "Paste chords" : "Paste chord");

        setSelection (std::move (newSelection));
        repaint();
    }

    void TimelineComponent::setUseFlats (bool shouldUseFlats)
    {
        if (useFlats != shouldUseFlats)
        {
            useFlats = shouldUseFlats;
            repaint();
        }
    }

    // ---- chord cards dropped on the strip -----------------------------------

    int TimelineComponent::slotFromDescription (const juce::var& description)
    {
        const auto text = description.toString();
        return text.startsWith ("slot:") ? text.fromFirstOccurrenceOf ("slot:", false, false).getIntValue() : -1;
    }

    bool TimelineComponent::isInterestedInDragSource (const SourceDetails& details)
    {
        return slotFromDescription (details.description) >= 0 && makeEventFromSlot != nullptr;
    }

    void TimelineComponent::itemDragEnter (const SourceDetails& details)
    {
        interacting = true;
        scaleLockBeats = totalTimelineBeats();

        // Keep the real chord (not a default C) so the ghost shows what will land.
        dropEvent = {};
        dropLength = 4.0;

        if (makeEventFromSlot != nullptr && makeEventFromSlot (slotFromDescription (details.description), dropEvent))
            dropLength = dropEvent.lengthBeats;

        ghostId = juce::Uuid();
        itemDragMove (details);
    }

    void TimelineComponent::itemDragMove (const SourceDetails& details)
    {
        const auto events = model.getEvents();
        const auto target = progression::layout::dropTargetAt (events, xToBeats (details.localPosition.x),
                                                               juce::ModifierKeys::currentModifiers.isShiftDown());

        cardActive = true;
        cardPointer = details.localPosition.toFloat();

        if (target.replace)
        {
            // Replace: nothing moves; the chord under the pointer is tinted red.
            previewEvents = events;
            replaceId = events[static_cast<size_t> (target.index)].id;
        }
        else
        {
            auto ghost = dropEvent;
            ghost.id = ghostId;
            ghost.lengthBeats = dropLength;
            replaceId = juce::Uuid::null();

            // Insert: the chords after the gap move over to make room.
            previewEvents = progression::layout::insertAt (events, { ghost }, target.index);
        }

        previewActive = true;
        repaint();
    }

    void TimelineComponent::itemDragExit (const SourceDetails&)
    {
        cardActive = false;
        replaceId = juce::Uuid::null();
        previewActive = false;
        previewEvents.clear();
        ghostId = juce::Uuid::null();
        scaleLockBeats = 0.0;
        interacting = false;
        repaint();
    }

    void TimelineComponent::itemDropped (const SourceDetails& details)
    {
        const auto events = model.getEvents();
        const auto target = progression::layout::dropTargetAt (events, xToBeats (details.localPosition.x),
                                                               juce::ModifierKeys::currentModifiers.isShiftDown());
        const int slot = slotFromDescription (details.description);

        cardActive = false;
        previewActive = false;
        previewEvents.clear();
        replaceId = juce::Uuid::null();
        ghostId = juce::Uuid::null();
        scaleLockBeats = 0.0;
        interacting = false;

        progression::ChordEvent incoming;

        if (makeEventFromSlot != nullptr && makeEventFromSlot (slot, incoming))
        {
            if (target.replace)
            {
                auto updated = events;
                auto& chosen = updated[static_cast<size_t> (target.index)];
                chosen = progression::layout::withChordOf (chosen, incoming);
                commit (std::move (updated), "Replace chord");
            }
            else
            {
                incoming.id = juce::Uuid();
                commit (progression::layout::insertAt (events, { incoming }, target.index), "Insert chord");
            }
        }

        repaint();
    }

    // ---- housekeeping -------------------------------------------------------

    void TimelineComponent::timerCallback()
    {
        // Repaint while the playhead moves, and whenever the model changed
        // without going through this component (host state restore, undo,
        // presets) -- cheaper and more reliable than every caller remembering
        // to call refreshFromModel().
        if (! selection.empty() && getAutoDeselectSeconds != nullptr)
        {
            const double secs = getAutoDeselectSeconds();
            if (isMouseButtonDown())
                touchSelection();
            else if (secs > 0.0 && juce::Time::getMillisecondCounter() - selectionStamp > static_cast<juce::uint32> (secs * 1000.0))
                clearSelection();
        }

        const auto revision = model.getRevision();
        const bool animating = stepAnimation();
        const bool modelChanged = (revision != lastSeenModelRevision);
        lastSeenModelRevision = revision;

        if (modelChanged && ! interacting)
        {
            // Drop any selected ids that an undo or a restore removed.
            std::vector<juce::Uuid> alive;

            for (const auto& id : selection)
                if (model.indexOfEvent (id) >= 0)
                    alive.push_back (id);

            if (alive.size() != selection.size())
                setSelection (std::move (alive));
        }

        const double positionNow = player.getPositionBeats();
        const bool layerOnNow = player.isLayerOn();
        const bool layerChanged = (layerOnNow != lastLayerOn) || (layerOnNow && player.getLayerVersion() != layerCacheVersion);
        lastLayerOn = layerOnNow;
        const bool positionMoved = std::abs (positionNow - lastPaintedPosition) > 1e-6;
        lastPaintedPosition = positionNow;

        if (modelChanged || animating || positionMoved || layerChanged || player.isPlaying())
            repaint();
    }
}
