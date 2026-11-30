#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "ChordSymbol.h"
#include <deque>

/**
 * ChordHistoryComponent — the last chords played, as a strip of lead-sheet
 * bars (oldest left, newest right). A chord is committed once it has been held
 * for a moment, so passing notes while changing voicings don't flood the strip.
 */
class ChordHistoryComponent : public juce::Component
{
public:
    ChordHistoryComponent() { setOpaque (false); }

    /** Call at the UI refresh rate with the current chord name (empty = none). */
    void tick (const juce::String& chordName)
    {
        if (chordName != pending_)
        {
            pending_ = chordName;
            pendingTicks_ = 0;
            return;
        }
        if (pending_.isEmpty() || ++pendingTicks_ != kHoldTicks)
            return;
        if (! history_.empty() && history_.back() == pending_)
            return;
        history_.push_back (pending_);
        while (history_.size() > kMax) history_.pop_front();
        repaint();
    }

    void clear() { history_.clear(); repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        Theme::fillCard (g, bounds, 12.0f);
        auto inner = bounds.reduced (16.0f, 8.0f);
        auto label = inner.removeFromLeft (84.0f);
        Theme::drawEyebrow (g, "Recent", label.toNearestInt());

        if (history_.empty())
        {
            g.setColour (Theme::faint);
            g.setFont (Theme::sans (13.0f));
            g.drawText ("Chords you play are collected here", inner, juce::Justification::centredLeft);
            return;
        }

        const int slots = juce::jmax (1, juce::jmin ((int) kMax, (int) (inner.getWidth() / 110.0f)));
        const float slotW = inner.getWidth() / (float) slots;
        const int first = juce::jmax (0, (int) history_.size() - slots);
        for (int i = first; i < (int) history_.size(); ++i)
        {
            const int col = slots - ((int) history_.size() - i);
            auto cell = juce::Rectangle<float> (inner.getX() + slotW * (float) col, inner.getY(), slotW, inner.getHeight());
            const bool newest = i == (int) history_.size() - 1;
            const float age = (float) ((int) history_.size() - 1 - i) / (float) slots;

            // bar line, like a lead sheet
            g.setColour (Theme::line);
            g.fillRect (cell.getX(), cell.getY() + 4.0f, 1.0f, cell.getHeight() - 8.0f);

            const auto parts = ChordSymbol::parse (history_[(size_t) i]);
            const float size = ChordSymbol::fitSize (parts, slotW - 18.0f, cell.getHeight() * 0.62f);
            const auto c = newest ? Theme::ink : Theme::ink.withAlpha (juce::jmax (0.35f, 0.85f - age));
            ChordSymbol::draw (g, parts, cell, cell.getCentreY() + size * 0.36f, size, c,
                               newest ? Theme::fnRoot : c, c);
        }
    }

private:
    static constexpr size_t kMax = 16;
    static constexpr int kHoldTicks = 5;   // ~165 ms at 30 Hz
    std::deque<juce::String> history_;
    juce::String pending_;
    int pendingTicks_ = 0;
};
