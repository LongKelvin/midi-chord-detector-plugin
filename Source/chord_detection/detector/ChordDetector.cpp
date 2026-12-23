// ChordDetector.cpp
// Chord detection: try every sounding pitch class as the root, spell the
// chord from that root with ChordSpeller, and keep the most idiomatic reading.

#include "ChordDetector.h"
#include "ChordSpeller.h"

#include <algorithm>
#include <bitset>
#include <cmath>

namespace ChordDetection {

namespace {

// Inversion cost model (added on top of ChordSpeller's cost).
constexpr float kInversionCost        = 2.5f;  // root not in the bass
constexpr float kTensionInBassCost    = 1.0f;  // bass is a tension (Cmaj9/D) rather than 3rd/5th/7th
constexpr float kUpperRootBonus       = 0.4f;  // the root is the lowest note above a separate bass (B♭2 | C4 F4 G4)
constexpr int   kSeparateBassGap      = 9;     // semitones
constexpr float kInvertedSixthCost    = 0.8f;  // an inverted 6 chord reads as a m7 (C-E-G-A over E = Am7/E, not C6/E)

/** Chord-root spellings: the common lead-sheet choice for each pitch class. */
const char* const kRootMajor[12] = { "C", "D\xE2\x99\xAD", "D", "E\xE2\x99\xAD", "E", "F",
                                     "F\xE2\x99\xAF", "G", "A\xE2\x99\xAD", "A", "B\xE2\x99\xAD", "B" };
const char* const kRootMinor[12] = { "C", "C\xE2\x99\xAF", "D", "E\xE2\x99\xAD", "E", "F",
                                     "F\xE2\x99\xAF", "G", "G\xE2\x99\xAF", "A", "B\xE2\x99\xAD", "B" };

constexpr int kNaturalPc[7] = { 0, 2, 4, 5, 7, 9, 11 };   // C D E F G A B

int letterIndex (char c) noexcept
{
    switch (c)
    {
        case 'C': return 0; case 'D': return 1; case 'E': return 2; case 'F': return 3;
        case 'G': return 4; case 'A': return 5; case 'B': return 6;
        default:  return -1;
    }
}

/**
 * Spell a note relative to a chord root using its scale degree, so the
 * letter follows the chord: D7 → F♯ (not G♭), A♭ → C/E♭, E7 → G♯, B♭7 → A♭.
 * Falls back to the plain root table when the result would need a double
 * accidental.
 */
std::string spellRelative (const std::string& rootName, int rootPc, int interval, const std::string& degreeLabel,
                           bool preferFlats)
{
    const int pc = (rootPc + interval) % 12;
    const int rootLetter = rootName.empty() ? -1 : letterIndex (rootName[0]);
    const int degree = ChordSpeller::degreeNumber (degreeLabel);
    if (rootLetter >= 0 && degree > 0)
    {
        const int letter = (rootLetter + (degree - 1)) % 7;
        int acc = pc - kNaturalPc[letter];
        if (acc > 6)  acc -= 12;
        if (acc < -6) acc += 12;
        static const char* const letters = "CDEFGAB";
        std::string out (1, letters[letter]);
        if (acc == 0)  return out;
        if (acc == 1)  return out + "\xE2\x99\xAF";
        if (acc == -1) return out + "\xE2\x99\xAD";
    }
    return preferFlats ? NoteUtils::getNoteName (pc, false) : NoteUtils::getNoteName (pc, true);
}

std::string inversionName (const std::string& bassDegree)
{
    switch (ChordSpeller::degreeNumber (bassDegree))
    {
        case 3:         return "1st Inversion";
        case 5:         return "2nd Inversion";
        case 6: case 7: return "3rd Inversion";
        default:        return "Slash Chord";   // sus tone or tension in the bass
    }
}

// Upper-structure slash chords (F♯/C, E♭/E): a simple chord over a bass note
// that does not belong to it.
constexpr float kForeignBassCost      = 3.2f;
constexpr float kMaxUpperChordCost    = 0.35f; // only major/minor triads, plain 7ths and dim7 qualify as the upper chord

/** Neutral interval names, used for a foreign bass note under an upper chord. */
const char* const kIntervalLabel[12] = { "R", "\xE2\x99\xAD" "9", "9", "\xE2\x99\xAD" "3", "3", "11",
                                         "\xE2\x99\xAF" "11", "5", "\xE2\x99\xAD" "13", "13", "\xE2\x99\xAD" "7", "7" };

struct Reading
{
    int root = 0;
    ChordSpeller::Spelling spelling;
    float cost = 0.0f;
    bool foreignBass = false;   // spelling describes the notes above the bass only
    bool rootless = false;
};

constexpr float  kAlternativeCostRange    = 2.5f;
constexpr float  kMaxAlternativeSpelling  = 1.5f;
constexpr size_t kMaxInvertedAlternatives = 2;
constexpr float  kMaxRootlessCost         = 1.9f;
constexpr size_t kMaxRootlessAlternatives = 3;
constexpr float  kRootlessCost            = 3.0f;  // a missing root wins only when every sounding root reads badly

std::string rootNameOf (const Reading& r)
{
    return (r.spelling.third == ChordSpeller::Third::Minor ? kRootMinor : kRootMajor)[r.root];
}

bool prefersFlats (const Reading& r)
{
    return r.root == 5 || rootNameOf (r).find ("♭") != std::string::npos;
}

std::string noteNameIn (const Reading& r, int pc, int bassPc)
{
    if (r.foreignBass && pc == bassPc)
        return kRootMajor[pc];
    const int interval = NoteUtils::intervalBetween (r.root, pc);
    return spellRelative (rootNameOf (r), r.root, interval, r.spelling.degree[static_cast<size_t> (interval)], prefersFlats (r));
}

/** Chord-relative bass name (D/F♯, C7/B♭), avoiding theory-only spellings like F♭ or B♯. */
std::string slashBassName (const Reading& r, int bassPc)
{
    const std::string name = noteNameIn (r, bassPc, bassPc);
    for (const char* awkward : { "F♭", "C♭", "E♯", "B♯" })
        if (name == awkward)
            return (prefersFlats (r) ? kRootMajor : kRootMinor)[bassPc];
    return name;
}

/**
 * Rootless jazz voicings: a 7th or 6/9 chord with a tension and its 3rd, 6th or
 * 7th in the bass (F-A-C-E = Dm9, B-E-F-A = G13). Tritone substitutes share
 * their guide tones, so more than one name can fit.
 */
std::vector<Reading> rootlessReadings (ChordSpeller::IntervalMask pcMask, int bassPc)
{
    std::vector<Reading> found;
    for (int bassInterval : { 4, 3, 10, 11, 9 })
    {
        Reading r;
        r.root = NoteUtils::intervalBetween (bassInterval, bassPc);
        r.rootless = true;
        if ((pcMask >> r.root) & 1u)
            continue;
        r.spelling = ChordSpeller::spell (ChordSpeller::relativeMask (pcMask, r.root));
        const auto& sp = r.spelling;
        const bool hasThird = sp.third == ChordSpeller::Third::Major || sp.third == ChordSpeller::Third::Minor;
        const bool dominant = sp.third == ChordSpeller::Third::Major && sp.seventh == ChordSpeller::Seventh::Minor;
        const auto sounds = [&sp] (size_t interval) { return ! sp.degree[interval].empty(); };
        const bool clashes = dominant && (bassInterval == 3 || sounds (5) || (sounds (2) && (sounds (1) || sounds (3))) || (sounds (8) && sounds (9)));
        const bool plainFifth = sp.fifth == ChordSpeller::Fifth::Perfect || sp.fifth == ChordSpeller::Fifth::None;
        const bool sixNine = sp.seventh == ChordSpeller::Seventh::Sixth && ! sp.degree[2].empty();
        const bool seventh = (sp.seventh == ChordSpeller::Seventh::Major || sp.seventh == ChordSpeller::Seventh::Minor)
                          && bassInterval != 9;
        const bool enoughNotes = dominant || std::bitset<12> (pcMask).count() >= 4;
        r.cost = sp.cost + kRootlessCost;
        if (enoughNotes && ! clashes && hasThird && (sixNine || seventh) && (dominant || plainFifth) && sp.cost < kMaxRootlessCost)
            found.push_back (std::move (r));
    }
    std::stable_sort (found.begin(), found.end(), [] (const Reading& a, const Reading& b) {
        return a.spelling.cost < b.spelling.cost - 1.0e-4f;
    });
    if (found.size() > kMaxRootlessAlternatives)
        found.resize (kMaxRootlessAlternatives);
    return found;
}

std::string rootlessName (const Reading& r)
{
    return rootNameOf (r) + r.spelling.symbol + " (rootless)";
}

} // namespace

// ============================================================================
// CONSTRUCTOR
// ============================================================================

ChordDetector::ChordDetector (bool enableContext, SlashChordMode slashMode)
    : enableContext_ (enableContext)
    , slashChordMode_ (slashMode)
{
}

ChordDetector::~ChordDetector() = default;

// ============================================================================
// MAIN DETECTION METHOD
// ============================================================================

std::shared_ptr<ChordCandidate> ChordDetector::detectChord (const std::vector<int>& midiNotes)
{
    if (midiNotes.size() < static_cast<size_t> (kDefaultMinimumNotes))
        return nullptr;

    std::vector<int> sortedNotes = midiNotes;
    std::sort (sortedNotes.begin(), sortedNotes.end());
    sortedNotes.erase (std::unique (sortedNotes.begin(), sortedNotes.end()), sortedNotes.end());

    ChordSpeller::IntervalMask pcMask = 0;
    for (int n : sortedNotes)
        pcMask = static_cast<ChordSpeller::IntervalMask> (pcMask | (1u << NoteUtils::midiToPitchClass (n)));

    std::vector<int> uniquePitchClasses;
    for (int pc = 0; pc < kPitchClassCount; ++pc)
        if ((pcMask >> pc) & 1u)
            uniquePitchClasses.push_back (pc);

    if (uniquePitchClasses.size() < static_cast<size_t> (kDefaultMinimumNotes))
        return nullptr;

    // A semitone or tritone on its own is not a chord (anything we printed
    // would be a guess like "D♭maj7(no3)/C").
    if (uniquePitchClasses.size() == 2)
    {
        const int ic = uniquePitchClasses[1] - uniquePitchClasses[0];
        if (ic == 1 || ic == 11 || ic == 6)
            return nullptr;
    }

    const int bassPc = NoteUtils::midiToPitchClass (sortedNotes.front());
    const bool separateBass = sortedNotes[1] - sortedNotes[0] >= kSeparateBassGap;
    const int upperRoot = separateBass ? NoteUtils::midiToPitchClass (sortedNotes[1]) : -1;

    // ---- spell the chord from every sounding pitch class -------------------
    std::vector<Reading> readings;
    readings.reserve (uniquePitchClasses.size());
    for (int root : uniquePitchClasses)
    {
        Reading r;
        r.root = root;
        r.spelling = ChordSpeller::spell (ChordSpeller::relativeMask (pcMask, root));
        r.cost = r.spelling.cost;
        if (root != bassPc)
        {
            const auto bassInterval = static_cast<size_t> (NoteUtils::intervalBetween (root, bassPc));
            r.cost += kInversionCost;
            if (! r.spelling.chordTone[bassInterval])
                r.cost += kTensionInBassCost;
            if (root == upperRoot)
                r.cost -= kUpperRootBonus;
            else if (r.spelling.seventh == ChordSpeller::Seventh::Sixth)
                r.cost += kInvertedSixthCost;
        }
        readings.push_back (std::move (r));
    }

    // ---- upper chord over a foreign bass (only when the bass pitch class is
    //      not doubled above, and the rest is a plain chord of 3+ notes) ------
    bool bassDoubled = false;
    for (size_t i = 1; i < sortedNotes.size(); ++i)
        bassDoubled = bassDoubled || NoteUtils::midiToPitchClass (sortedNotes[i]) == bassPc;
    const auto upperMask = static_cast<ChordSpeller::IntervalMask> (pcMask & ~(1u << bassPc));
    if (! bassDoubled && uniquePitchClasses.size() >= 4)
    {
        for (int root : uniquePitchClasses)
        {
            // A bass that is the upper chord's own 5th or 7th is an inversion, not a foreign bass.
            const int bassToRoot = NoteUtils::intervalBetween (root, bassPc);
            if (root == bassPc || bassToRoot == 7 || bassToRoot == 10 || bassToRoot == 11)
                continue;
            Reading r;
            r.root = root;
            r.foreignBass = true;
            r.spelling = ChordSpeller::spell (ChordSpeller::relativeMask (upperMask, root));
            const bool sharpNineInBass = (bassToRoot == 3 || bassToRoot == 4) && r.spelling.seventh == ChordSpeller::Seventh::Minor;
            const bool rootlessThirteenth = bassToRoot == 6 && r.spelling.seventh == ChordSpeller::Seventh::Major && r.spelling.fifth == ChordSpeller::Fifth::None;
            const bool plain = (r.spelling.cost <= kMaxUpperChordCost && ! rootlessThirteenth) || r.spelling.symbol == "dim7";
            if (! plain || sharpNineInBass)
                continue;
            r.cost = r.spelling.cost + kForeignBassCost - (root == upperRoot ? kUpperRootBonus : 0.0f);
            const auto bassInterval = static_cast<size_t> (NoteUtils::intervalBetween (root, bassPc));
            r.spelling.degree[bassInterval] = kIntervalLabel[bassInterval];
            r.spelling.chordTone[bassInterval] = false;
            readings.push_back (std::move (r));
        }
    }

    // Cheapest reading wins; ties go to the shorter symbol, then the root nearest above the bass.
    std::sort (readings.begin(), readings.end(), [bassPc] (const Reading& a, const Reading& b) {
        if (std::abs (a.cost - b.cost) > 1.0e-4f) return a.cost < b.cost;
        if (a.spelling.symbol.size() != b.spelling.symbol.size()) return a.spelling.symbol.size() < b.spelling.symbol.size();
        return NoteUtils::intervalBetween (bassPc, a.root) < NoteUtils::intervalBetween (bassPc, b.root);
    });

    std::vector<Reading> rootless = rootlessReadings (pcMask, bassPc);
    const auto dominant = std::find_if (rootless.begin(), rootless.end(), [] (const Reading& r) {
        return r.spelling.third == ChordSpeller::Third::Major && r.spelling.seventh == ChordSpeller::Seventh::Minor;
    });
    if (dominant != rootless.end() && dominant->cost < readings.front().cost + 1.0e-4f)
    {
        readings.insert (readings.begin(), std::move (*dominant));
        rootless.erase (dominant);
    }

    const Reading& best = readings.front();
    const float runnerUpCost = readings.size() > 1 ? readings[1].cost : best.cost + 10.0f;

    // ---- build the result --------------------------------------------------
    auto candidate = std::make_shared<ChordCandidate>();
    const auto& sp = best.spelling;

    candidate->root = best.root;
    candidate->rootName = rootNameOf (best);
    candidate->chordType = sp.description;
    candidate->quality = sp.quality;
    candidate->voicingType = VoicingAnalyzer::classifyVoicing (sortedNotes);
    candidate->noteNumbers = sortedNotes;
    candidate->pitchClasses = uniquePitchClasses;
    candidate->score = 100.0f - 10.0f * best.cost;

    for (int i = 0; i < kPitchClassCount; ++i)
    {
        const auto idx = static_cast<size_t> (i);
        if (sp.degree[idx].empty() || (best.rootless && i == 0))
            continue;
        candidate->intervals.push_back (i);
        candidate->degrees.push_back (sp.degree[idx]);
        if (sp.chordTone[idx])
            candidate->pattern.push_back (i);
    }

    for (int n : sortedNotes)
        candidate->noteNames.push_back (noteNameIn (best, NoteUtils::midiToPitchClass (n), bassPc));

    // Position + slash notation
    std::string slash;
    if (best.root == bassPc)
    {
        candidate->position = "Root Position";
    }
    else if (best.rootless)
    {
        candidate->position = "Rootless";
    }
    else
    {
        const int bassInterval = NoteUtils::intervalBetween (best.root, bassPc);
        const auto& bassDegree = sp.degree[static_cast<size_t> (bassInterval)];
        const std::string bassName = slashBassName (best, bassPc);
        const bool chordToneInBass = sp.chordTone[static_cast<size_t> (bassInterval)];
        const std::string inversion = chordToneInBass ? inversionName (bassDegree) : "Slash Chord";

        switch (slashChordMode_)
        {
            case SlashChordMode::Never:
                candidate->position = inversion;
                break;
            case SlashChordMode::Always:
                candidate->position = "Slash/" + bassName;
                slash = "/" + bassName;
                break;
            case SlashChordMode::Auto:
            default:
                candidate->position = inversion == "Slash Chord" ? "Slash/" + bassName
                                                                 : inversion + " (/" + bassName + ")";
                slash = "/" + bassName;
                break;
        }
    }
    candidate->chordName = best.rootless ? rootlessName (best) : candidate->rootName + sp.symbol + slash;

    for (size_t i = 1; i < readings.size() && candidate->alternatives.size() < kMaxInvertedAlternatives; ++i)
    {
        const Reading& r = readings[i];
        if (r.cost - best.cost > kAlternativeCostRange)
            break;
        if (r.root == best.root || r.spelling.cost > kMaxAlternativeSpelling)
            continue;
        std::string name = rootNameOf (r) + r.spelling.symbol;
        if (r.root != bassPc && slashChordMode_ != SlashChordMode::Never)
            name += "/" + slashBassName (r, bassPc);
        candidate->alternatives.push_back (std::move (name));
    }
    for (const Reading& r : rootless)
        candidate->alternatives.push_back (rootlessName (r));

    // Confidence: how textbook the reading is, and how clearly it beats the
    // next-best root.
    const float clarity = std::exp (-sp.cost / 4.0f);
    const float margin = std::min (1.0f, (runnerUpCost - best.cost) / 2.5f);
    candidate->confidence = std::clamp (0.55f * clarity + 0.45f * margin, 0.05f, 1.0f);

    if (enableContext_)
    {
        chordHistory_.push_back (candidate);
        if (chordHistory_.size() > kMaxChordHistorySize)
            chordHistory_.erase (chordHistory_.begin());
    }

    return candidate;
}

} // namespace ChordDetection
