#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"
#include <array>
#include <memory>
#include <vector>

/**
 * ChordKeyboardComponent — 88-key display keyboard. Sounding keys light up in
 * the colour of their chord function and carry their interval ("R", "3", "♭7")
 * so the chord's shape is visible on the instrument musicians know best.
 * Display only (no mouse input).
 */
class ChordKeyboardComponent : public juce::Component
{
public:
    ChordKeyboardComponent() { setOpaque (false); }

    void setState (const std::vector<int>& notes, const std::shared_ptr<ChordDetection::ChordCandidate>& chord)
    {
        if (notes == notes_ && chord == chord_) return;
        notes_ = notes;
        chord_ = chord;
        lit_.fill (false);
        for (const auto& r : Theme::rolesFor (notes_, chord_))
            if (r.note >= 0 && r.note < 128)
            {
                lit_[(size_t) r.note] = true;
                fn_[(size_t) r.note] = r.fn;
                label_[(size_t) r.note] = r.interval;
            }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        int whiteCount = 0;
        for (int n = kLow; n <= kHigh; ++n) if (! isBlack (n)) ++whiteCount;
        const float ww = area.getWidth() / (float) whiteCount;
        const float h = area.getHeight();
        const float bw = ww * 0.62f, bh = h * 0.62f;

        // White keys
        float x = area.getX();
        for (int n = kLow; n <= kHigh; ++n)
        {
            if (isBlack (n)) continue;
            auto key = juce::Rectangle<float> (x, area.getY(), ww, h).reduced (0.6f, 0.0f);
            const bool on = lit_[(size_t) n];
            const auto col = Theme::colourOf (fn_[(size_t) n]);
            g.setColour (on ? col : juce::Colour (0xffe9e4d8));
            g.fillRoundedRectangle (key.withTrimmedTop (-4.0f), 3.0f);
            if (! on)
            {
                g.setColour (juce::Colours::black.withAlpha (0.08f));
                g.fillRect (key.withTop (key.getBottom() - 5.0f));
            }
            if (on && label_[(size_t) n].isNotEmpty() && ww > 13.0f)
            {
                g.setColour (Theme::stage);
                g.setFont (Theme::sans (juce::jmin (12.0f, ww * 0.5f), true));
                g.drawText (label_[(size_t) n], key.withTop (key.getBottom() - 20.0f), juce::Justification::centred);
            }
            else if (n % 12 == 0)
            {
                g.setColour (juce::Colour (0xff9a9488));
                g.setFont (Theme::sans (juce::jmin (10.0f, ww * 0.45f), true));
                g.drawText ("C" + juce::String (n / 12 - 1), key.withTop (key.getBottom() - 18.0f), juce::Justification::centred);
            }
            x += ww;
        }

        // Black keys
        x = area.getX();
        for (int n = kLow; n <= kHigh; ++n)
        {
            if (! isBlack (n)) { x += ww; continue; }
            auto key = juce::Rectangle<float> (x - bw * 0.5f, area.getY(), bw, bh);
            const bool on = lit_[(size_t) n];
            const auto col = Theme::colourOf (fn_[(size_t) n]);
            g.setColour (on ? col : juce::Colour (0xff1d1b21));
            g.fillRoundedRectangle (key.withTrimmedTop (-4.0f), 2.5f);
            if (! on)
            {
                g.setColour (juce::Colours::white.withAlpha (0.07f));
                g.fillRect (key.reduced (bw * 0.18f, 0.0f).withTop (key.getBottom() - 6.0f));
            }
            else if (label_[(size_t) n].isNotEmpty() && bw > 10.0f)
            {
                g.setColour (Theme::stage);
                g.setFont (Theme::sans (juce::jmin (11.0f, bw * 0.55f), true));
                g.drawText (label_[(size_t) n], key.withTop (key.getBottom() - 18.0f), juce::Justification::centred);
            }
        }

        // Felt strip over the top edge
        g.setColour (juce::Colour (0xff5a2430));
        g.fillRect (area.withHeight (3.0f));
    }

private:
    static constexpr int kLow = 21, kHigh = 108;
    static bool isBlack (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

    std::vector<int> notes_;
    std::shared_ptr<ChordDetection::ChordCandidate> chord_;
    std::array<bool, 128> lit_ {};
    std::array<Theme::Fn, 128> fn_ {};
    std::array<juce::String, 128> label_ {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordKeyboardComponent)
};
