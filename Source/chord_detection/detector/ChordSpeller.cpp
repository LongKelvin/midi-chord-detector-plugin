// ChordSpeller.cpp
// Compositional chord spelling implementation. See ChordSpeller.h.

#include "ChordSpeller.h"

#include <vector>

namespace ChordDetection {
namespace ChordSpeller {

namespace {

// ---------------------------------------------------------------------------
// Cost model (lower = more idiomatic). Tuned so that:
//   * a plain root-position reading beats an inversion (detector adds ~2.5),
//   * an inversion of a textbook chord beats an exotic root-position reading
//     (C/E rather than Em♯5, Cmaj7/E rather than Em(add♭13)),
//   * tensions on 7th chords are cheap, tensions on bare triads are not.
// ---------------------------------------------------------------------------
namespace Cost {
    constexpr float sus4             = 1.0f;
    constexpr float sus2             = 1.4f;
    constexpr float noThird          = 3.0f;
    constexpr float powerChord       = 1.0f;   // root + 5th only
    constexpr float omittedFifth     = 0.3f;
    constexpr float diminishedFifth  = 0.4f;   // ♭5 under a minor 3rd (dim family)
    constexpr float alteredFifth     = 1.5f;   // ♭5 under a major 3rd
    constexpr float susFlatFifth     = 4.0f;   // ♭5 under a sus 2/4: almost never the right reading
    constexpr float augmentedFifth   = 0.8f;   // ♯5 under a major 3rd
    constexpr float susSharpFifth    = 3.5f;
    constexpr float augmentedMajor7  = 0.3f;
    constexpr float minorSharpFifth  = 3.5f;   // m♯5 is almost always a major-triad inversion
    constexpr float noThirdSharp5    = 2.5f;
    constexpr float susMajor7        = 2.0f;
    constexpr float minorMajor7      = 0.8f;
    constexpr float diminishedMajor7 = 1.8f;
    constexpr float sixth            = 0.4f;
    constexpr float sixthNoFifth     = 2.5f;   // C-E-A is Am/C, not C6(no5)
    constexpr float susSixth         = 2.0f;
    constexpr float alteredChordAdds = 4.0f;   // dim/dim7/aug triad with added tones (Edim7(add♭13) → C7♭9/E)
    constexpr float diminished7      = 0.3f;
    constexpr float susNoFifthTriad  = 1.0f;
    constexpr float bothSevenths     = 4.0f;
    constexpr float addedNatural     = 0.5f;   // "(add11)" on a 7th chord

    constexpr float flat9   = 0.9f;
    constexpr float nine    = 0.3f;
    constexpr float sharp9  = 0.9f;
    constexpr float eleven  = 0.4f;
    constexpr float elevenOverMajorThird = 1.2f;   // avoid note
    constexpr float elevenOverMajor7or6  = 3.25f;   // G6(add11) → Cmaj9/G
    constexpr float sharp11 = 0.8f;
    constexpr float flat13  = 0.9f;
    constexpr float thirteen = 0.4f;
    constexpr float thirteenOverHalfDim = 3.7f; // Dm13♭5/C → Bdim7/C
    constexpr float thirteenOverMinor7  = 1.2f; // Am13/C → C6♯11
    constexpr float thirteenOverMinorMajor7 = 2.6f; // Gm(maj13) → C9♯11/G
    constexpr float thirteenOverSharpFifth = 3.0f; // Cmaj13♯5 → Am(maj9)/C

    constexpr float onSixthChord     = 1.2f;   // multiplier for tensions on 6 chords
    constexpr float naturalOnTriad   = 1.5f;   // multiplier: add9, add11 ...
    constexpr float alteredNonDominant = 4.5f; // multiplier: ♭9, ♯9, ♭13 belong to dominants (Em7♭13 → Cmaj9/E)
}

const char* const kFlat  = "\xE2\x99\xAD";          // ♭
const char* const kSharp = "\xE2\x99\xAF";          // ♯
const char* const kDoubleFlat = "\xF0\x9D\x84\xAB"; // 𝄫

inline bool has (IntervalMask m, int i) noexcept { return ((m >> i) & 1u) != 0; }

/** One tension note above the chord's 7th-chord skeleton. */
struct Tension
{
    int interval;
    std::string label;    // "♭9", "11" ...
    std::string ascii;    // "b9", "11" ... (for the description)
    bool natural;
    float cost;
};

std::string join (const std::vector<std::string>& parts, const char* sep)
{
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0) out += sep;
        out += parts[i];
    }
    return out;
}

} // namespace

int degreeNumber (const std::string& label) noexcept
{
    if (label == "R")
        return 1;
    int n = 0;
    bool any = false;
    for (char c : label)
    {
        if (c >= '0' && c <= '9')
        {
            n = n * 10 + (c - '0');
            any = true;
        }
        else if (any)
        {
            break;
        }
    }
    return any ? n : 0;
}

Spelling spell (IntervalMask mask)
{
    mask = static_cast<IntervalMask> ((mask | 1u) & 0x0FFFu);

    Spelling s;
    IntervalMask used = 0;
    auto take = [&s, &used] (int i, std::string label, bool chordTone) {
        s.degree[static_cast<size_t> (i)] = std::move (label);
        s.chordTone[static_cast<size_t> (i)] = chordTone;
        used = static_cast<IntervalMask> (used | (1u << i));
    };

    take (0, "R", true);

    const bool anySeventh = has (mask, 10) || has (mask, 11);

    // ------------------------------------------------------------------ 3rd
    if (has (mask, 4))      { s.third = Third::Major; take (4, "3", true); }
    else if (has (mask, 3)) { s.third = Third::Minor; take (3, std::string (kFlat) + "3", true); }
    else if (has (mask, 5)) { s.third = Third::Sus4;  take (5, "4", true); }
    else if (has (mask, 2) && ! anySeventh) { s.third = Third::Sus2; take (2, "2", true); }
    else                    { s.third = Third::None; }

    // ------------------------------------------------------------------ 5th
    const bool lydianAugmented = s.third == Third::Major && has (mask, 8) && has (mask, 11);
    if (has (mask, 7))
    {
        s.fifth = Fifth::Perfect;
        take (7, "5", true);
    }
    else if (has (mask, 6) && ! lydianAugmented)
    {
        // Without a perfect 5th, interval 6 is the ♭5 on a triad (C♭5) and on
        // a dominant (C7♭5, C9♭5). Under a major 3rd it is read as ♯11 with
        // the 5th left out when the chord is Lydian-coloured:
        //   maj7          C-E-B-F♯    = Cmaj7♯11 (not Cmaj7♭5)
        //   other tones   C-E-D-F♯    = C(add9,♯11)
        //   ♭7 + 13       C-E-B♭-F♯-A = C13♯11
        const bool dominant = has (mask, 10);
        const bool lydianVoicing = s.third == Third::Major && ! has (mask, 8)
                                && (dominant ? has (mask, 9)
                                             : (has (mask, 11) || has (mask, 2) || has (mask, 9)));
        if (lydianVoicing)
        {
            s.fifth = Fifth::None;
        }
        else
        {
            s.fifth = Fifth::Flat;
            take (6, std::string (kFlat) + "5", true);
        }
    }
    else if (has (mask, 8))
    {
        s.fifth = Fifth::Sharp;
        take (8, std::string (kSharp) + "5", true);
    }
    else
    {
        s.fifth = Fifth::None;
    }

    // ------------------------------------------------------------ 7th / 6th
    bool extraMajor7 = false;
    if (s.third == Third::Minor && s.fifth == Fifth::Flat && has (mask, 9) && ! anySeventh)
    {
        s.seventh = Seventh::Diminished;
        take (9, std::string (kDoubleFlat) + "7", true);
    }
    else if (has (mask, 10))
    {
        s.seventh = Seventh::Minor;
        take (10, std::string (kFlat) + "7", true);
        if (has (mask, 11))
        {
            extraMajor7 = true;   // ♭7 and ♮7 together: name the ♭7, flag the ♮7
            take (11, "7", false);
        }
    }
    else if (has (mask, 11))
    {
        s.seventh = Seventh::Major;
        take (11, "7", true);
    }
    else if (has (mask, 9))
    {
        s.seventh = Seventh::Sixth;
        take (9, "6", true);
    }

    // -------------------------------------------------------------- tensions
    const bool hasSeventh = s.seventh == Seventh::Major || s.seventh == Seventh::Minor
                         || s.seventh == Seventh::Diminished;

    std::vector<Tension> tensions;
    auto addTension = [&] (int i, const std::string& label, const std::string& ascii, bool natural, float cost) {
        if (! has (mask, i) || has (used, i))
            return;
        take (i, label, false);
        tensions.push_back ({ i, label, ascii, natural, cost });
    };
    addTension (1, std::string (kFlat) + "9", "b9", false, Cost::flat9);
    addTension (2, "9", "9", true, Cost::nine);
    addTension (3, std::string (kSharp) + "9", "#9", false, Cost::sharp9);
    const bool elevenIsForeign = s.seventh == Seventh::Sixth || (s.third == Third::Major && s.seventh == Seventh::Major);
    addTension (5, "11", "11", true,
                elevenIsForeign             ? Cost::elevenOverMajor7or6
                : s.third == Third::Major   ? Cost::elevenOverMajorThird
                                            : Cost::eleven);
    addTension (6, std::string (kSharp) + "11", "#11", false, Cost::sharp11);
    addTension (8, std::string (kFlat) + "13", "b13", false, Cost::flat13);
    const bool halfDiminished = s.third == Third::Minor && s.fifth == Fifth::Flat && s.seventh == Seventh::Minor;
    const bool lydianDominantOverFifth = s.third == Third::Minor && s.seventh == Seventh::Major && (s.fifth == Fifth::None || has (mask, 5));
    addTension (9, "13", "13", true,
                halfDiminished                                                          ? Cost::thirteenOverHalfDim
                : s.third == Third::Minor && s.seventh == Seventh::Minor                ? Cost::thirteenOverMinor7
                : lydianDominantOverFifth                                               ? Cost::thirteenOverMinorMajor7
                : s.fifth == Fifth::Sharp && s.seventh == Seventh::Major                ? Cost::thirteenOverSharpFifth
                                                                                        : Cost::thirteen);

    // ------------------------------------------------------------------ cost
    float cost = 0.0f;
    const bool powerChord = s.third == Third::None && s.fifth == Fifth::Perfect
                         && s.seventh == Seventh::None && tensions.empty();
    switch (s.third)
    {
        case Third::Major: case Third::Minor: break;
        case Third::Sus4: cost += Cost::sus4; break;
        case Third::Sus2: cost += Cost::sus2; break;
        case Third::None: cost += powerChord ? Cost::powerChord : Cost::noThird; break;
    }
    switch (s.fifth)
    {
        case Fifth::Perfect: break;
        case Fifth::None:    cost += Cost::omittedFifth; break;
        case Fifth::Flat:
            cost += s.third == Third::Minor ? Cost::diminishedFifth
                  : s.third == Third::Major ? Cost::alteredFifth
                                            : Cost::susFlatFifth;
            break;
        case Fifth::Sharp:
            cost += s.third == Third::Major ? Cost::augmentedFifth
                  : s.third == Third::Minor ? Cost::minorSharpFifth
                  : s.third == Third::None  ? Cost::noThirdSharp5
                                            : Cost::susSharpFifth;
            break;
    }
    switch (s.seventh)
    {
        case Seventh::None: break;
        case Seventh::Minor: break;
        case Seventh::Major:
            if (s.third == Third::Minor) cost += s.fifth == Fifth::Flat ? Cost::diminishedMajor7 : Cost::minorMajor7;
            if (s.third == Third::Sus4) cost += Cost::susMajor7;
            if (s.third == Third::Major && s.fifth == Fifth::Sharp) cost += Cost::augmentedMajor7;
            break;
        case Seventh::Diminished: cost += Cost::diminished7; break;
        case Seventh::Sixth:
            cost += Cost::sixth;
            if (s.fifth != Fifth::Perfect && (s.fifth != Fifth::None || ! has (mask, 2))) cost += Cost::sixthNoFifth;   // 6/9 may drop the 5th
            if (s.third == Third::Sus4 || s.third == Third::Sus2) cost += Cost::susSixth;
            break;
    }
    if ((s.third == Third::Sus4 || s.third == Third::Sus2) && s.fifth == Fifth::None && s.seventh == Seventh::None)
        cost += Cost::susNoFifthTriad;
    if (extraMajor7)
        cost += Cost::bothSevenths;
    const bool diminished = s.third == Third::Minor && s.fifth == Fifth::Flat && s.seventh != Seventh::Minor;
    const bool augmentedTriad = s.third == Third::Major && s.fifth == Fifth::Sharp && s.seventh == Seventh::None;
    if ((diminished || augmentedTriad) && ! tensions.empty())
        cost += Cost::alteredChordAdds;

    const bool dominant = s.seventh == Seventh::Minor && s.third != Third::Minor;
    const bool lydian = s.third == Third::Major && s.seventh != Seventh::Minor
                     && (s.seventh != Seventh::Sixth || s.fifth == Fifth::Perfect);
    const bool plainMajorSeventh = s.third == Third::Major && s.fifth == Fifth::Perfect && s.seventh == Seventh::Major;
    for (const auto& t : tensions)
    {
        const bool idiomatic = t.natural || dominant || (lydian && t.interval == 6)
                            || (plainMajorSeventh && t.interval == 3);
        if (! idiomatic)
            cost += t.cost * Cost::alteredNonDominant;
        else if (hasSeventh)
            cost += t.cost;
        else
            cost += t.cost * (s.seventh == Seventh::Sixth ? Cost::onSixthChord : Cost::naturalOnTriad);
    }

    // ---------------------------------------------------------------- naming
    auto tensionAt = [&tensions] (int interval) -> const Tension* {
        for (const auto& t : tensions)
            if (t.interval == interval)
                return &t;
        return nullptr;
    };
    const Tension* t9  = tensionAt (2);
    const Tension* t11 = tensionAt (5);
    const Tension* t13 = tensionAt (9);

    // Highest natural extension that replaces the "7" in the symbol.
    // 9 → "9"; 11 needs the 9 under a major 3rd (C11) but not under a minor
    // 3rd (Cm11 = C-E♭-B♭-F is idiomatic); 13 does not need 9/11 (C13 shell).
    int top = 7;
    bool used9 = false, used11 = false, used13 = false;
    if (hasSeventh && s.seventh != Seventh::Diminished)
    {
        if (t9)  { top = 9; used9 = true; }
        if (t11 && (t9 || s.third != Third::Major)) { top = 11; used11 = true; }
        if (t13) { top = 13; used13 = true; }
    }
    bool sixNine = false;
    if (s.seventh == Seventh::Sixth && t9)
    {
        sixNine = true;
        used9 = true;
    }

    const std::string topStr = std::to_string (top);
    std::string body;          // quality + 7th part of the symbol
    std::string desc;          // description, words
    bool fifthInBody = false;  // ♭5/♯5 already expressed by the body (dim, aug, m7♭5)

    const bool sus = s.third == Third::Sus4 || s.third == Third::Sus2;
    const std::string susStr = s.third == Third::Sus4 ? "sus4" : "sus2";
    const std::string sixStr = sixNine ? "6/9" : "6";

    if (s.third == Third::Minor && s.fifth == Fifth::Flat)
    {
        fifthInBody = true;
        switch (s.seventh)
        {
            case Seventh::Diminished: body = "dim7"; desc = "diminished 7"; s.quality = "diminished"; break;
            case Seventh::Minor:
                body = "m" + topStr + kFlat + "5";
                desc = "half-diminished " + topStr;
                s.quality = "half-diminished";
                break;
            case Seventh::Major: body = "dim(maj" + topStr + ")"; desc = "diminished major " + topStr; s.quality = "diminished"; break;
            case Seventh::Sixth: // unreachable (6 + ♭5 + m3 is dim7), kept for completeness
            case Seventh::None:  body = "dim"; desc = "diminished"; s.quality = "diminished"; break;
        }
    }
    else if (s.third == Third::Major)
    {
        switch (s.seventh)
        {
            case Seventh::Minor:  body = topStr;          desc = "dominant " + topStr; s.quality = "dominant"; break;
            case Seventh::Major:  body = "maj" + topStr;  desc = "major " + topStr;    s.quality = "major"; break;
            case Seventh::Sixth:  body = sixStr;          desc = "major " + sixStr;    s.quality = "major"; break;
            case Seventh::Diminished: // unreachable (needs a minor 3rd)
            case Seventh::None:
                if (s.fifth == Fifth::Sharp) { body = "aug"; desc = "augmented"; s.quality = "augmented"; fifthInBody = true; }
                else                         { body = "";    desc = "major";     s.quality = "major"; }
                break;
        }
        if (s.fifth == Fifth::Sharp && s.seventh != Seventh::None)
            s.quality = "augmented";
    }
    else if (s.third == Third::Minor)
    {
        s.quality = "minor";
        switch (s.seventh)
        {
            case Seventh::Minor: body = "m" + topStr;              desc = "minor " + topStr; break;
            case Seventh::Major: body = "m(maj" + topStr + ")";    desc = "minor major " + topStr; break;
            case Seventh::Sixth: body = "m" + sixStr;              desc = "minor " + sixStr; break;
            case Seventh::Diminished: // unreachable (needs ♭5)
            case Seventh::None:  body = "m";                       desc = "minor"; break;
        }
    }
    else if (sus)
    {
        s.quality = "suspended";
        switch (s.seventh)
        {
            case Seventh::Minor: body = topStr + susStr;           desc = "dominant " + topStr + " " + susStr; break;
            case Seventh::Major: body = "maj" + topStr + susStr;   desc = "major " + topStr + " " + susStr; break;
            case Seventh::Sixth: body = sixStr + susStr;           desc = sixStr + " " + susStr; break;
            case Seventh::Diminished:
            case Seventh::None:  body = susStr;                    desc = susStr; break;
        }
    }
    else // no 3rd
    {
        switch (s.seventh)
        {
            case Seventh::Minor: body = topStr;         desc = "dominant " + topStr + " no 3rd"; s.quality = "dominant"; break;
            case Seventh::Major: body = "maj" + topStr; desc = "major " + topStr + " no 3rd";    s.quality = "major"; break;
            case Seventh::Sixth: body = sixStr;         desc = sixStr + " no 3rd";              s.quality = "major"; break;
            case Seventh::Diminished:
            case Seventh::None:
                if (s.fifth == Fifth::Perfect) { body = "5"; desc = "power chord"; fifthInBody = true; }
                else                           { body = "";  desc = "no 3rd"; }
                s.quality = "power";
                break;
        }
    }

    // Alterations / additions after the body, in degree order.
    std::vector<std::string> alts, altsAscii;     // shown inline: ♭5 ♯5 ♭9 ♯9 ♯11 ♭13
    std::vector<std::string> adds, addsAscii;     // natural tones not covered by the body
    if (! fifthInBody)
    {
        if (s.fifth == Fifth::Flat)  { alts.push_back (std::string (kFlat) + "5");  altsAscii.push_back ("b5"); }
        if (s.fifth == Fifth::Sharp) { alts.push_back (std::string (kSharp) + "5"); altsAscii.push_back ("#5"); }
    }
    for (const auto& t : tensions)
    {
        const bool covered = (t.interval == 2 && used9) || (t.interval == 5 && used11) || (t.interval == 9 && used13);
        if (covered)
            continue;
        if (t.natural) { adds.push_back (t.label); addsAscii.push_back (t.ascii); }
        else           { alts.push_back (t.label); altsAscii.push_back (t.ascii); }
    }

    std::string symbol = body;
    const bool inlineTensions = (hasSeventh || s.seventh == Seventh::Sixth) && s.seventh != Seventh::Diminished;
    if (inlineTensions)
    {
        // 7th / 6th chords: alterations inline (C7♭9♯11), leftover naturals as add.
        for (const auto& a : alts) symbol += a;
        if (! adds.empty())
            symbol += "(add" + join (adds, ",") + ")";
        for (const auto& a : altsAscii) desc += " " + a;
        if (! addsAscii.empty())
            desc += " add " + join (addsAscii, " ");
    }
    else
    {
        // Triads and dim7: an altered 5th stays inline (C♭5, Cm♯5); every
        // tension is an added tone, in degree order.
        if (! fifthInBody && (s.fifth == Fifth::Flat || s.fifth == Fifth::Sharp))
        {
            symbol += alts.front();
            desc += " " + altsAscii.front();
        }
        std::vector<std::string> added, addedAscii;
        for (const auto& t : tensions)
        {
            added.push_back (t.label);
            addedAscii.push_back (t.ascii);
        }
        if (added.size() == 1 && symbol.empty())
            symbol = "add" + added.front();                       // Cadd9, Cadd♯11
        else if (! added.empty())
            symbol += "(add" + join (added, ",") + ")";           // Cm(add9), C(add9,♯11), Cdim7(add♭13)
        if (! addedAscii.empty())
            desc += " add " + join (addedAscii, " ");
    }

    if (extraMajor7)
        symbol += "(maj7)";
    if (s.third == Third::None && body != "5")
        symbol += "(no3)";

    s.symbol = std::move (symbol);
    s.description = std::move (desc);
    s.cost = cost;
    return s;
}

} // namespace ChordSpeller
} // namespace ChordDetection
