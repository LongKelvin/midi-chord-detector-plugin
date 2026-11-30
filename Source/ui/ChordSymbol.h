#pragma once

#include "Theme.h"

/**
 * ChordSymbol — draws a chord name the way it appears on a lead sheet:
 * large root, raised accidental, superscript quality, slash bass.
 *
 *   "F♯m7♭5/C"  →  F ♯ m7♭5 /C
 *                  ^ ^  ^^^^ ^^
 *          root (100%) accidental (55%, raised) quality (50%, superscript) bass (60%)
 */
namespace ChordSymbol {

struct Parts
{
    juce::String root, accidental, quality, bass;
};

inline bool isAccidental (juce::juce_wchar c) { return c == 0x266f || c == 0x266d || c == '#' || c == 'b'; }

inline juce::String prettyAccidental (juce::juce_wchar c)
{
    if (c == '#' || c == 0x266f) return juce::String::fromUTF8 ("\xe2\x99\xaf");
    return juce::String::fromUTF8 ("\xe2\x99\xad");
}

inline Parts parse (const juce::String& name)
{
    Parts p;
    if (name.isEmpty() || ! juce::String ("ABCDEFG").containsChar (name[0]))
    {
        p.root = name;
        return p;
    }

    int i = 1;
    p.root = name.substring (0, 1);
    if (i < name.length() && isAccidental (name[i]))
        p.accidental = prettyAccidental (name[i++]);

    juce::String rest = name.substring (i);
    // Slash bass only if the slash is followed by a note letter ("C6/9" is not a slash chord)
    const int slash = rest.lastIndexOfChar ('/');
    if (slash >= 0 && slash + 1 < rest.length() && juce::String ("ABCDEFG").containsChar (rest[slash + 1]))
    {
        p.bass = rest.substring (slash + 1);
        rest = rest.substring (0, slash);
        if (p.bass.length() > 1 && isAccidental (p.bass[1]))
            p.bass = p.bass.substring (0, 1) + prettyAccidental (p.bass[1]) + p.bass.substring (2);
    }
    p.quality = rest.replace ("#", juce::String::fromUTF8 ("\xe2\x99\xaf"));
    return p;
}

inline float width (const juce::Font& f, const juce::String& s)
{
    return s.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (f, s);
}

/** Total width of the symbol at a given root size. */
inline float measure (const Parts& p, float size)
{
    const auto rootF = Theme::serif (size, true);
    const auto accF  = Theme::serif (size * 0.55f, true);
    const auto qualF = Theme::serif (size * 0.5f);
    const auto bassF = Theme::serif (size * 0.5f, true);
    return width (rootF, p.root) + width (accF, p.accidental) + size * 0.03f
         + width (qualF, p.quality) + (p.bass.isEmpty() ? 0.0f : size * 0.03f + width (bassF, "/" + p.bass));
}

/** Largest root size (<= maxSize) at which the symbol fits maxWidth. */
inline float fitSize (const Parts& p, float maxWidth, float maxSize)
{
    float size = maxSize;
    const float w = measure (p, size);
    if (w > maxWidth && w > 0.0f)
        size *= maxWidth / w;
    return juce::jmax (12.0f, size);
}

/** Draw centred horizontally in `area`, with the root's baseline at `baselineY`. */
inline void draw (juce::Graphics& g, const Parts& p, juce::Rectangle<float> area, float baselineY, float size,
                  juce::Colour rootColour, juce::Colour qualityColour, juce::Colour bassColour)
{
    const auto rootF = Theme::serif (size, true);
    const auto accF  = Theme::serif (size * 0.55f, true);
    const auto qualF = Theme::serif (size * 0.5f);
    const auto bassF = Theme::serif (size * 0.5f, true);

    float x = area.getCentreX() - measure (p, size) * 0.5f;
    auto put = [&g, &x] (const juce::Font& f, const juce::String& s, float baseline, juce::Colour c) {
        if (s.isEmpty()) return;
        g.setColour (c);
        g.setFont (f);
        g.drawSingleLineText (s, juce::roundToInt (x), juce::roundToInt (baseline));
        x += width (f, s);
    };

    put (rootF, p.root, baselineY, rootColour);
    put (accF, p.accidental, baselineY - size * 0.36f, rootColour);
    x += size * 0.03f;
    put (qualF, p.quality, baselineY - size * 0.34f, qualityColour);
    if (p.bass.isNotEmpty())
    {
        x += size * 0.03f;
        put (bassF, "/" + p.bass, baselineY, bassColour);
    }
}

} // namespace ChordSymbol
