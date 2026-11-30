#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <BinaryData.h>
#include "Theme.h"
#include <algorithm>
#include <map>
#include <memory>
#include <vector>

/**
 * NotationComponent — the sounding notes on a grand staff, engraved with the
 * Bravura SMuFL font.
 *
 * Notes from middle C up go on the treble staff, the rest on the bass staff.
 * Noteheads are coloured by chord function (same colours as the note chips and
 * keyboard). Seconds are displaced to the right, accidentals are stacked in
 * columns, and notes far outside the staff are written an octave closer with
 * an 8va / 8vb mark.
 */
class NotationComponent : public juce::Component
{
public:
    NotationComponent()
    {
        setOpaque (false);
        bravura_ = juce::Typeface::createSystemTypefaceFor (BinaryData::Bravura_otf, BinaryData::Bravura_otfSize);
    }

    void setNotes (const std::vector<int>& notes)
    {
        if (notes == notes_) return;
        notes_ = notes;
        repaint();
    }

    void setChord (const std::shared_ptr<ChordDetection::ChordCandidate>& chord)
    {
        if (chord == chord_) return;
        chord_ = chord;
        repaint();
    }

    /** Kept for API compatibility; the chord symbol is shown by ChordDisplayComponent. */
    void setChordName (const juce::String&) {}

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        Theme::fillCard (g, bounds, 14.0f);
        auto inner = bounds.reduced (18.0f, 14.0f);
        Theme::drawEyebrow (g, "Staff", inner.removeFromTop (18.0f).toNearestInt());

        // 20 staff spaces tall: 4 ledger spaces above, treble, 4 between, bass, 4 below (+ margin)
        const float sp = juce::jlimit (5.0f, 13.0f, inner.getHeight() / 21.0f);
        const float staffW = juce::jmin (inner.getWidth(), sp * 26.0f);
        const float left = inner.getCentreX() - staffW * 0.5f;
        const float top = inner.getCentreY() - sp * 10.0f;
        const float trebleBottom = top + sp * 8.0f;    // E4 line
        const float bassBottom = top + sp * 16.0f;     // G2 line

        // Staff lines
        g.setColour (Theme::muted.withAlpha (0.55f));
        for (int i = 0; i < 5; ++i)
        {
            g.fillRect (left, trebleBottom - sp * (float) i - 0.6f, staffW, 1.2f);
            g.fillRect (left, bassBottom - sp * (float) i - 0.6f, staffW, 1.2f);
        }
        g.fillRect (left, trebleBottom - sp * 4.0f, 1.4f, bassBottom - (trebleBottom - sp * 4.0f));
        g.fillRect (left + staffW - 1.4f, trebleBottom - sp * 4.0f, 1.4f, bassBottom - (trebleBottom - sp * 4.0f));

        const auto music = juce::Font (juce::FontOptions (bravura_).withPointHeight (sp * 4.0f));
        auto glyph = [&] (juce::juce_wchar c, float x, float y, juce::Colour col) {
            g.setColour (col);
            g.setFont (music);
            g.drawSingleLineText (juce::String::charToString (c), juce::roundToInt (x), juce::roundToInt (y));
        };

        // Brace and clefs
        g.setColour (Theme::muted);   // brace spans both staves: em = 16 spaces
        g.setFont (juce::Font (juce::FontOptions (bravura_).withPointHeight (sp * 16.0f)));
        g.drawSingleLineText (juce::String::charToString (0xE000), juce::roundToInt (left - sp * 1.4f), juce::roundToInt (bassBottom));
        glyph (0xE050, left + sp * 0.8f, trebleBottom - sp, Theme::ink.withAlpha (0.85f));        // G clef on G4 line
        glyph (0xE062, left + sp * 0.8f, bassBottom - sp * 3.0f, Theme::ink.withAlpha (0.85f));   // F clef on F3 line

        if (notes_.empty())
        {
            g.setColour (Theme::faint);
            g.setFont (Theme::sans (13.0f));
            g.drawText ("Notes you play appear here", juce::Rectangle<float> (left, bassBottom + sp * 1.5f, staffW, sp * 2.5f),
                        juce::Justification::centred);
            return;
        }

        // ---- lay out notes
        const bool flats = Theme::prefersFlats (chord_);
        const auto roles = Theme::rolesFor (notes_, chord_);
        struct Head { int note, step, acc; bool treble; int ottava; Theme::Fn fn; float x = 0; int accCol = 0; };
        std::vector<Head> heads;
        for (const auto& r : roles)
        {
            Head h { r.note, 0, 0, r.note >= 60, 0, r.fn };
            int n = r.note;
            if (h.treble && n > 93) { n -= 12; h.ottava = 1; }      // above A6
            if (! h.treble && n < 29) { n += 12; h.ottava = -1; }   // below F1
            spell (n, flats, h.step, h.acc);
            heads.push_back (h);
        }

        const float headW = sp * 1.75f;
        const float chordX = left + staffW * 0.5f;

        auto yOf = [&] (const Head& h) {
            return h.treble ? trebleBottom - (float) (h.step - 30) * sp * 0.5f
                            : bassBottom - (float) (h.step - 18) * sp * 0.5f;
        };

        // Seconds: within one staff, a note one step above its neighbour moves to the right
        for (int staff = 0; staff < 2; ++staff)
        {
            int prevStep = -100; bool prevShifted = false;
            for (auto& h : heads)   // ascending
            {
                if (h.treble != (staff == 0)) continue;
                const bool shift = (h.step - prevStep == 1) && ! prevShifted;
                h.x = chordX + (shift ? headW * 0.92f : 0.0f);
                prevShifted = shift; prevStep = h.step;
            }
        }

        // Accidental columns, top-down: a column is reused once the notes are a 7th apart
        {
            std::vector<Head*> withAcc;
            for (auto& h : heads) if (h.acc != 0) withAcc.push_back (&h);
            std::sort (withAcc.begin(), withAcc.end(), [&] (Head* a, Head* b) { return yOf (*a) < yOf (*b); });
            std::vector<float> colLastY;
            for (auto* h : withAcc)
            {
                const float y = yOf (*h);
                int col = 0;
                while (col < (int) colLastY.size() && y - colLastY[(size_t) col] < sp * 3.0f) ++col;
                if (col == (int) colLastY.size()) colLastY.push_back (y); else colLastY[(size_t) col] = y;
                h->accCol = col;
            }
        }

        // Ledger lines
        g.setColour (Theme::muted.withAlpha (0.7f));
        for (const auto& h : heads)
        {
            const int bottomLine = h.treble ? 30 : 18, topLine = bottomLine + 8;
            auto ledger = [&] (int step) {
                const float y = h.treble ? trebleBottom - (float) (step - 30) * sp * 0.5f
                                         : bassBottom - (float) (step - 18) * sp * 0.5f;
                g.fillRect (h.x - sp * 0.45f, y - 0.6f, headW + sp * 0.9f, 1.2f);
            };
            for (int s = bottomLine - 2; s >= h.step; s -= 2) ledger (s);
            for (int s = topLine + 2; s <= h.step; s += 2) ledger (s);
        }

        // Noteheads, accidentals, ottava marks
        for (const auto& h : heads)
        {
            const float y = yOf (h);
            const auto col = Theme::colourOf (h.fn);
            glyph (0xE0A2, h.x, y, col);   // noteheadWhole
            if (h.acc != 0)
                glyph (h.acc > 0 ? 0xE262 : 0xE260, chordX - sp * (1.5f + 1.25f * (float) h.accCol), y, col);
            if (h.ottava != 0)
            {
                g.setColour (Theme::muted);
                g.setFont (Theme::serif (sp * 1.3f).italicised());
                g.drawText (h.ottava > 0 ? "8va" : "8vb",
                            juce::Rectangle<float> (h.x + headW + sp * 0.3f, y - sp, sp * 3.0f, sp * 2.0f),
                            juce::Justification::centredLeft);
            }
        }
    }

    void resized() override {}

private:
    /** Diatonic step (octave*7 + letter) and accidental (-1, 0, +1) for a MIDI note. */
    static void spell (int midi, bool flats, int& step, int& acc)
    {
        static const int sharpLetter[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
        static const int sharpAcc[12]    = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
        static const int flatLetter[12]  = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
        static const int flatAcc[12]     = { 0, -1, 0, -1, 0, 0, -1, 0, -1, 0, -1, 0 };
        const int pc = midi % 12, octave = midi / 12 - 1;
        step = octave * 7 + (flats ? flatLetter[pc] : sharpLetter[pc]);
        acc = flats ? flatAcc[pc] : sharpAcc[pc];
    }

    juce::Typeface::Ptr bravura_;
    std::vector<int> notes_;
    std::shared_ptr<ChordDetection::ChordCandidate> chord_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NotationComponent)
};
