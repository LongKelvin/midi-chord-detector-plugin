#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../chord_detection/detector/ChordCandidate.h"
#include <memory>
#include <vector>

/**
 * Theme — the plugin's visual language.
 *
 * "Lead sheet on a dark music stand": warm graphite surfaces, paper-white ink,
 * brass for controls. Colour carries one meaning only: the function of a note
 * inside the detected chord (root, 3rd, 5th, 7th, extension). The same colours
 * appear on the note chips, the staff and the keyboard, so a musician can read
 * "which key is the 7th" at a glance.
 */
namespace Theme {

// ---------------------------------------------------------------- palette
inline const juce::Colour stage     { 0xff17161b };   // window background
inline const juce::Colour surface   { 0xff201f26 };   // cards
inline const juce::Colour raised    { 0xff2a2832 };   // controls
inline const juce::Colour line      { 0xff37343f };   // hairlines / outlines
inline const juce::Colour ink       { 0xffece6da };   // primary text (paper white)
inline const juce::Colour muted     { 0xff958f9f };   // secondary text
inline const juce::Colour faint     { 0xff5d5866 };   // tertiary text
inline const juce::Colour brass     { 0xffe0a84a };   // controls / focus
inline const juce::Colour alert     { 0xffef8a5b };   // warnings
inline const juce::Colour live      { 0xff7fd18b };   // "MIDI is arriving" LED

// Chord-function colours
inline const juce::Colour fnRoot    { 0xfff2b84b };   // amber
inline const juce::Colour fnThird   { 0xff62c6b8 };   // teal
inline const juce::Colour fnFifth   { 0xff8ea2ff };   // periwinkle
inline const juce::Colour fnSeventh { 0xffe57d92 };   // rose
inline const juce::Colour fnExt     { 0xffb79cf2 };   // lilac (9, 11, 13, sus, add)
inline const juce::Colour fnNone    { 0xffc9c3b6 };   // played, no chord

// ---------------------------------------------------------------- fonts
inline juce::Font sans (float height, bool bold = false)
{
    auto f = juce::Font (juce::FontOptions().withHeight (height));
    return bold ? f.boldened() : f;
}

/** Display serif used for chord symbols (Georgia ships with Windows and macOS). */
inline juce::Font serif (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions ("Georgia", height, bold ? juce::Font::bold : juce::Font::plain));
}

/** Small-caps style label: tracked uppercase in muted ink. */
inline void drawEyebrow (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
                         juce::Justification just = juce::Justification::centredLeft)
{
    g.setColour (muted);
    g.setFont (sans (10.5f, true).withExtraKerningFactor (0.12f));
    g.drawText (text.toUpperCase(), area, just, true);
}

inline void fillCard (juce::Graphics& g, juce::Rectangle<float> r, float radius = 10.0f)
{
    g.setColour (surface);
    g.fillRoundedRectangle (r, radius);
    g.setColour (line.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

// ---------------------------------------------------------------- chord functions
enum class Fn { None, Root, Third, Fifth, Seventh, Extension };

inline juce::Colour colourOf (Fn f)
{
    switch (f)
    {
        case Fn::Root:      return fnRoot;
        case Fn::Third:     return fnThird;
        case Fn::Fifth:     return fnFifth;
        case Fn::Seventh:   return fnSeventh;
        case Fn::Extension: return fnExt;
        case Fn::None:
        default:            return fnNone;
    }
}

/** Interval label ("R", "3", "♭7", "9" ...) for a semitone distance from the root, given the chord type. */
inline juce::String intervalLabel (int semis, const std::string& type)
{
    const bool dim     = type.find ("dim") != std::string::npos || type.find ("b5") != std::string::npos;
    const bool aug     = type.find ("aug") != std::string::npos || type.find ("#5") != std::string::npos;
    const bool dim7    = type == "diminished7";
    const bool sixth   = type.find ('6') != std::string::npos && type.find ("13") == std::string::npos;
    switch (semis)
    {
        case 0:  return "R";
        case 1:  return juce::String::fromUTF8 ("\xe2\x99\xad" "9");
        case 2:  return type.find ("sus2") != std::string::npos ? "2" : "9";
        case 3:  return (type.find ("#9") != std::string::npos && type.find ("minor") == std::string::npos)
                            ? juce::String::fromUTF8 ("\xe2\x99\xaf" "9") : juce::String::fromUTF8 ("\xe2\x99\xad" "3");
        case 4:  return "3";
        case 5:  return type.find ("sus4") != std::string::npos ? "4" : "11";
        case 6:  return dim ? juce::String::fromUTF8 ("\xe2\x99\xad" "5") : juce::String::fromUTF8 ("\xe2\x99\xaf" "11");
        case 7:  return "5";
        case 8:  return aug ? juce::String::fromUTF8 ("\xe2\x99\xaf" "5") : juce::String::fromUTF8 ("\xe2\x99\xad" "13");
        case 9:  return dim7 ? juce::String::fromUTF8 ("\xf0\x9d\x84\xab" "7") : (sixth ? "6" : "13");
        case 10: return juce::String::fromUTF8 ("\xe2\x99\xad" "7");
        case 11: return "7";
        default: return {};
    }
}

/** Function of a semitone distance from the root, given the chord type. */
inline Fn functionOf (int semis, const std::string& type)
{
    const juce::String label = intervalLabel (semis, type);
    if (label == "R") return Fn::Root;
    if (label.endsWith ("3")) return Fn::Third;
    if (label.endsWith ("5")) return Fn::Fifth;
    if (label.endsWith ("7") || label == "6") return Fn::Seventh;
    return label.isEmpty() ? Fn::None : Fn::Extension;
}

/** Per-note function for the notes currently sounding. */
struct NoteRole
{
    int note = 0;
    Fn fn = Fn::None;
    juce::String interval;   ///< "R", "3", "♭7" ... (empty without a chord)
};

inline std::vector<NoteRole> rolesFor (const std::vector<int>& notes,
                                      const std::shared_ptr<ChordDetection::ChordCandidate>& chord)
{
    std::vector<NoteRole> out;
    out.reserve (notes.size());
    for (int n : notes)
    {
        NoteRole r;
        r.note = n;
        if (chord != nullptr)
        {
            const int semis = ((n - chord->root) % 12 + 12) % 12;
            r.interval = intervalLabel (semis, chord->chordType);
            r.fn = functionOf (semis, chord->chordType);
        }
        out.push_back (r);
    }
    return out;
}

/** True if this chord is better spelled with flats (root or symbol contains a flat). */
inline bool prefersFlats (const std::shared_ptr<ChordDetection::ChordCandidate>& chord)
{
    if (chord == nullptr)
        return false;
    const auto root = juce::String::fromUTF8 (chord->rootName.c_str());
    return root.containsChar (0x266d) || (root.length() > 1 && root[1] == 'b')
        || root == "F";   // F major family reads in flats
}

inline juce::String noteName (int midiNote, bool flats, bool withOctave = true)
{
    static const char* sharpNames[] = { "C", "C\xe2\x99\xaf", "D", "D\xe2\x99\xaf", "E", "F", "F\xe2\x99\xaf", "G", "G\xe2\x99\xaf", "A", "A\xe2\x99\xaf", "B" };
    static const char* flatNames[]  = { "C", "D\xe2\x99\xad", "D", "E\xe2\x99\xad", "E", "F", "G\xe2\x99\xad", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };
    const int pc = ((midiNote % 12) + 12) % 12;
    auto name = juce::String::fromUTF8 (flats ? flatNames[pc] : sharpNames[pc]);
    return withOctave ? name + juce::String (midiNote / 12 - 1) : name;
}

/** "dominant7b9" → "dominant 7 ♭9", "half-diminished7" → "half diminished 7". */
inline juce::String describeType (const std::string& type)
{
    juce::String s = juce::String (type).replace ("-", " ");
    juce::String out;
    for (int i = 0; i < s.length(); ++i)
    {
        const auto c = s[i];
        const auto prev = i > 0 ? s[i - 1] : juce::juce_wchar (' ');
        const bool accidentalBeforeDigit = (c == 'b' || c == '#') && i + 1 < s.length() && juce::CharacterFunctions::isDigit (s[i + 1]);
        if (accidentalBeforeDigit)
        {
            if (prev != ' ') out << ' ';
            out << juce::String::fromUTF8 (c == 'b' ? "\xe2\x99\xad" : "\xe2\x99\xaf");
            continue;
        }
        if (juce::CharacterFunctions::isDigit (c) && juce::CharacterFunctions::isLetter (prev) && prev != 'b')
            out << ' ';
        out << juce::String::charToString (c);
    }
    return out.replace ("add ", "add").trim();
}

// ---------------------------------------------------------------- look and feel
class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, stage);
        setColour (juce::ComboBox::backgroundColourId, raised);
        setColour (juce::ComboBox::outlineColourId, line);
        setColour (juce::ComboBox::textColourId, ink);
        setColour (juce::ComboBox::arrowColourId, brass);
        setColour (juce::PopupMenu::backgroundColourId, surface);
        setColour (juce::PopupMenu::textColourId, ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, brass.withAlpha (0.22f));
        setColour (juce::PopupMenu::highlightedTextColourId, ink);
        setColour (juce::TextButton::buttonColourId, raised);
        setColour (juce::TextButton::buttonOnColourId, brass);
        setColour (juce::TextButton::textColourOffId, ink);
        setColour (juce::TextButton::textColourOnId, stage);
        setColour (juce::Label::textColourId, ink);
        setColour (juce::Slider::trackColourId, brass);
        setColour (juce::Slider::backgroundColourId, raised);
        setColour (juce::Slider::thumbColourId, ink);
        setColour (juce::Slider::textBoxTextColourId, ink);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TooltipWindow::backgroundColourId, surface.brighter (0.1f));
        setColour (juce::TooltipWindow::textColourId, ink);
        setColour (juce::TooltipWindow::outlineColourId, line);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return sans (juce::jmin (14.0f, buttonHeight * 0.48f), true);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return sans (13.5f); }
    juce::Font getPopupMenuFont() override { return sans (14.0f); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& background,
                               bool highlighted, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const float radius = juce::jmin (8.0f, r.getHeight() * 0.5f);
        const bool on = b.getToggleState();
        auto fill = on ? b.findColour (juce::TextButton::buttonOnColourId) : background;
        if (! b.isEnabled()) fill = fill.withMultipliedAlpha (0.45f);
        else if (down)       fill = fill.brighter (0.15f);
        else if (highlighted) fill = fill.brighter (0.07f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, radius);
        if (! on)
        {
            g.setColour (line);
            g.drawRoundedRectangle (r, radius, 1.0f);
        }
        if (b.hasKeyboardFocus (true))
        {
            g.setColour (brass);
            g.drawRoundedRectangle (r.reduced (1.0f), radius, 1.5f);
        }
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) width, (float) height).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.5f));
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (box.hasKeyboardFocus (true) ? brass : line);
        g.drawRoundedRectangle (r, 7.0f, 1.0f);

        juce::Path arrow;
        const float cx = (float) width - 15.0f, cy = height * 0.5f;
        arrow.startNewSubPath (cx - 4.0f, cy - 2.0f);
        arrow.lineTo (cx, cy + 2.5f);
        arrow.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.4f));
        g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (10, 1, box.getWidth() - 34, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const float cy = y + height * 0.5f;
        auto track = juce::Rectangle<float> ((float) x, cy - 2.0f, (float) width, 4.0f);
        g.setColour (raised.brighter (0.1f));
        g.fillRoundedRectangle (track, 2.0f);
        g.setColour (s.findColour (juce::Slider::trackColourId).withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f));
        g.fillRoundedRectangle (track.withRight (sliderPos), 2.0f);
        g.setColour (ink);
        g.fillEllipse (sliderPos - 7.0f, cy - 7.0f, 14.0f, 14.0f);
        g.setColour (stage);
        g.drawEllipse (sliderPos - 7.0f, cy - 7.0f, 14.0f, 14.0f, 1.5f);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        g.fillAll (surface);
        g.setColour (line);
        g.drawRect (0, 0, width, height);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        g.fillAll (surface.brighter (0.08f));
        g.setColour (line);
        g.drawRect (0, 0, width, height);
        g.setColour (ink);
        g.setFont (sans (13.0f));
        g.drawFittedText (text, juce::Rectangle<int> (width, height).reduced (8, 4), juce::Justification::centredLeft, 6);
    }
};

} // namespace Theme
