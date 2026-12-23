// Accuracy benchmark over jazz piano voicings, each played in all 12 keys.
// Expected names are separated by '|', preferred reading first.
// Fails when a set drops below its required accuracy.

#include "../chord_detection/detector/ChordDetector.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Voicing
{
    std::string group;
    std::string notes;
    std::string expected;
};

const std::vector<Voicing> kVoicings = {
    { "triads", "C3 E3 G3", "C" },
    { "triads", "E3 G3 C4", "C/E" },
    { "triads", "G3 C4 E4", "C/G" },
    { "triads", "C3 G3 E4", "C" },
    { "triads", "E3 C4 G4", "C/E" },
    { "triads", "G2 E3 C4", "C/G" },
    { "triads", "C3 Eb3 G3", "Cm" },
    { "triads", "Eb3 G3 C4", "Cm/Eb" },
    { "triads", "G3 C4 Eb4", "Cm/G" },
    { "triads", "Eb3 C4 G4", "Cm/Eb" },
    { "triads", "C2 C3 E3 G3 C4", "C" },
    { "triads", "E2 C4 E4 G4", "C/E" },
    { "triads", "C3 Eb3 Gb3", "Cdim" },
    { "triads", "Eb3 Gb3 C4", "Cdim/Eb|Ebm6" },
    { "triads", "C3 E3 G#3", "Caug" },

    { "shells", "C2 E3 Bb3", "C7" },
    { "shells", "C2 Bb2 E3", "C7" },
    { "shells", "C2 Eb3 Bb3", "Cm7" },
    { "shells", "C2 E3 B3", "Cmaj7" },
    { "shells", "C2 B2 E3", "Cmaj7" },
    { "shells", "C2 Eb3 B3", "Cm(maj7)" },
    { "shells", "C2 E3 A3", "C6|Am/C" },
    { "shells", "C2 Eb3 A3", "Cm6|Adim/C" },
    { "shells", "C2 F3 Bb3", "C7sus4" },
    { "shells", "C2 Gb2 Bb2 Eb3", "Cm7b5" },

    { "root + A/B", "C2 Eb3 G3 Bb3 D4", "Cm9" },
    { "root + A/B", "C2 Bb3 D4 Eb4 G4", "Cm9" },
    { "root + A/B", "C2 E3 A3 Bb3 D4", "C13" },
    { "root + A/B", "C2 Bb3 D4 E4 A4", "C13" },
    { "root + A/B", "C2 E3 G3 B3 D4", "Cmaj9" },
    { "root + A/B", "C2 B3 D4 E4 G4", "Cmaj9" },
    { "root + A/B", "C2 E3 G3 A3 D4", "C6/9" },
    { "root + A/B", "C2 A3 D4 E4 G4", "C6/9" },
    { "root + A/B", "C2 Eb3 G3 A3 D4", "Cm6/9" },
    { "root + A/B", "C2 A3 D4 Eb4 G4", "Cm6/9" },
    { "root + A/B", "C2 E3 Ab3 Bb3 Db4", "C7b9b13|C7#5b9" },
    { "root + A/B", "C2 Bb3 Db4 E4 Ab4", "C7b9b13|C7#5b9" },
    { "root + A/B", "C2 E3 Ab3 Bb3 Eb4", "C7#9b13|C7#5#9" },
    { "root + A/B", "C2 Bb3 Eb4 E4 Ab4", "C7#9b13|C7#5#9" },
    { "root + A/B", "C2 E3 A3 Bb3 Db4", "C13b9" },
    { "root + A/B", "C2 Bb3 Db4 E4 A4", "C13b9" },
    { "root + A/B", "C2 E3 G3 Bb3 Db4", "C7b9" },
    { "root + A/B", "C2 Bb3 Db4 E4 G4", "C7b9" },
    { "root + A/B", "C2 Gb3 Bb3 C4 Eb4", "Cm7b5" },
    { "root + A/B", "C2 Gb3 Bb3 D4 Eb4", "Cm9b5" },
    { "root + A/B", "C2 Eb3 F3 Gb3 Bb3", "Cm11b5" },
    { "root + A/B", "C2 Eb3 G3 B3 D4", "Cm(maj9)" },

    { "upper structures", "C2 E3 Bb3 D4 F#4 A4", "C13#11" },
    { "upper structures", "C2 Bb2 E3 F#3 A3 D4", "C13#11" },
    { "upper structures", "C2 E3 Bb3 Eb4 G4 Bb4", "C7#9" },
    { "upper structures", "C2 E3 Bb3 Gb4 Bb4 Db5", "C7b9#11|C7b5b9" },
    { "upper structures", "C2 E3 Bb3 Ab4 C5 Eb5", "C7#9b13|C7#5#9" },
    { "upper structures", "C2 Bb2 E3 A3 Db4 E4", "C13b9" },
    { "upper structures", "C2 E3 Bb3 Db4 E4 Ab4", "C7b9b13|C7#5b9" },
    { "upper structures", "C2 E3 Bb3 Eb4 Gb4 Bb4", "C7#9#11|C7b5#9" },
    { "upper structures", "C2 E3 Bb3 F#4 A4 C#5", "C13b9#11" },
    { "upper structures", "C2 E3 B3 D4 F#4 A4", "Cmaj13#11" },
    { "upper structures", "C2 E3 G3 B3 D4 F#4", "Cmaj9#11" },
    { "upper structures", "C2 E3 B3 G4 B4 D5", "Cmaj9" },

    { "drop 2", "C3 G3 B3 E4", "Cmaj7" },
    { "drop 2", "E3 B3 C4 G4", "Cmaj7/E" },
    { "drop 2", "G3 C4 E4 B4", "Cmaj7/G" },
    { "drop 2", "B2 E3 G3 C4", "Cmaj7/B" },
    { "drop 2", "C3 G3 Bb3 E4", "C7" },
    { "drop 2", "E3 Bb3 C4 G4", "C7/E" },
    { "drop 2", "G3 C4 E4 Bb4", "C7/G" },
    { "drop 2", "Bb2 E3 G3 C4", "C7/Bb" },
    { "drop 2", "C3 G3 Bb3 Eb4", "Cm7" },
    { "drop 2", "Eb3 Bb3 C4 G4", "Cm7/Eb|Eb6" },
    { "drop 2", "G3 C4 Eb4 Bb4", "Cm7/G|Eb6/G" },
    { "drop 2", "Bb2 Eb3 G3 C4", "Cm7/Bb|Eb6/Bb" },
    { "drop 2", "C3 Gb3 Bb3 Eb4", "Cm7b5" },
    { "drop 2", "Eb3 Bb3 C4 Gb4", "Cm7b5/Eb|Ebm6" },
    { "drop 2", "Gb3 C4 Eb4 Bb4", "Cm7b5/Gb|Ebm6/Gb" },
    { "drop 2", "Bb2 Eb3 Gb3 C4", "Cm7b5/Bb|Ebm6/Bb" },
    { "drop 2", "C3 G3 B3 Eb4", "Cm(maj7)" },
    { "drop 2", "Eb3 B3 C4 G4", "Cm(maj7)/Eb" },
    { "drop 2", "G3 C4 Eb4 B4", "Cm(maj7)/G" },
    { "drop 2", "C3 G3 A3 E4", "C6" },
    { "drop 2", "C3 G3 A3 Eb4", "Cm6" },

    { "extended inversions", "E3 G3 B3 C4 D4", "Cmaj9/E" },
    { "extended inversions", "G3 B3 C4 D4 E4", "Cmaj9/G" },
    { "extended inversions", "B2 E3 G3 C4 D4", "Cmaj9/B" },
    { "extended inversions", "E3 G3 Bb3 C4 D4", "C9/E" },
    { "extended inversions", "G3 Bb3 C4 D4 E4", "C9/G" },
    { "extended inversions", "Bb2 E3 G3 C4 D4", "C9/Bb" },
    { "extended inversions", "Bb2 Eb3 G3 C4 D4", "Cm9/Bb" },
    { "extended inversions", "G2 Eb3 Bb3 C4 D4", "Cm9/G" },
    { "extended inversions", "E3 G3 C4 D4", "Cadd9/E" },
    { "extended inversions", "G3 C4 D4 E4", "Cadd9/G" },
    { "extended inversions", "Eb3 G3 C4 D4", "Cm(add9)/Eb|Ebmaj13" },
    { "extended inversions", "G3 C4 D4 Eb4", "Cm(add9)/G" },
    { "extended inversions", "E3 G3 Bb3 C4 Db4", "C7b9/E" },
    { "extended inversions", "G2 E3 Bb3 C4 Db4", "C7b9/G" },
    { "extended inversions", "Bb2 E3 G3 C4 Db4", "C7b9/Bb" },
    { "extended inversions", "E3 Bb3 C4 Eb4 G4", "C7#9/E" },
    { "extended inversions", "Bb2 E3 C4 Eb4 G4", "C7#9/Bb" },
    { "extended inversions", "E3 A3 Bb3 C4 D4", "C13/E|C9/E" },
    { "extended inversions", "Bb2 E3 A3 C4 D4", "Bbmaj9#11|C13/Bb" },

    { "slash chords", "G2 F3 A3 C4", "G9sus4|F/G" },
    { "slash chords", "C2 D3 F#3 A3", "D7/C|D/C" },
    { "slash chords", "C2 B3 D#4 F#4", "B/C|Cdim(maj7)" },
    { "slash chords", "E2 Eb3 G3 Bb3", "Eb/E|Edim(maj7)" },
    { "slash chords", "C2 F#3 A#3 C#4", "F#/C" },
    { "slash chords", "C2 G3 B3 D4", "Cmaj9(no3)|G/C" },
    { "slash chords", "C2 Db3 F3 Ab3", "Dbmaj7/C|Db/C" },
    { "slash chords", "C2 E3 G#3 B3", "Cmaj7#5|E/C" },
    { "slash chords", "C2 G3 Bb3 D4", "C9(no3)|Gm/C" },
    { "slash chords", "C2 D3 F3 A3", "Dm7/C|Dm/C" },
    { "slash chords", "Bb2 C4 E4 G4", "C7/Bb|C/Bb" },
    { "slash chords", "F2 E3 G3 C4", "Fmaj9(no3)|C/F" },
    { "slash chords", "Ab2 E3 G3 C4", "Abmaj7#5|C/Ab" },
    { "slash chords", "C2 E3 A3 C#4", "A/C" },
};

const std::vector<Voicing> kInversions = {
    { "quartal / So What", "C3 F3 Bb3 Eb4 G4", "Cm11|Cm7(add11)" },
    { "quartal / So What", "C2 G2 D3 Eb3 Bb3 F4", "Cm11" },
    { "quartal / So What", "C2 F3 Bb3 Eb4", "Cm11|Cm7(add11)" },
    { "quartal / So What", "C2 E3 A3 D4 G4", "C6/9" },
    { "quartal / So What", "C2 E3 A3 D4 G4 B4", "Cmaj13" },
    { "quartal / So What", "C2 G2 E3 A3 D4", "C6/9" },
    { "quartal / So What", "C2 E3 Bb3 D4 G4", "C9" },
    { "quartal / So What", "C2 Bb3 E4 A4 D5", "C13" },
    { "quartal / So What", "C2 B3 E4 A4 D5", "Cmaj13" },
    { "quartal / So What", "C2 G2 B3 F#4 D5 E5", "Cmaj9#11" },

    { "sus", "C2 Bb3 D4 F4 A4", "C13sus4" },
    { "sus", "C2 F3 Bb3 D4 G4", "C9sus4" },
    { "sus", "C2 Bb3 Db4 F4 G4", "C7sus4b9|C7b9sus4" },
    { "sus", "C2 G2 Bb3 F4 C5", "C7sus4" },
    { "sus", "C2 E3 F3 Bb3 D4", "C11|C9(add11)" },
    { "sus", "C3 F3 G3", "Csus4" },
    { "sus", "C3 D3 G3", "Csus2" },

    { "spread voicings", "C2 G2 E3 B3", "Cmaj7" },
    { "spread voicings", "C2 G2 Bb2 E3 A3 D4", "C13" },
    { "spread voicings", "C2 G2 E3 B3 D4 G4", "Cmaj9" },
    { "spread voicings", "C2 B2 E3 A3 D4", "Cmaj13" },
    { "spread voicings", "C2 Bb2 Eb3 G3 D4 F4", "Cm11" },
    { "spread voicings", "C2 Bb2 Eb3 A3 D4 G4", "Cm13" },
    { "spread voicings", "C2 Bb2 E3 G#3 D#4", "C7#9b13|C7#5#9" },
    { "spread voicings", "C2 G2 E3 A3", "C6" },
    { "spread voicings", "C2 Gb2 Bb2 Eb3 F3", "Cm11b5" },
    { "spread voicings", "C2 A2 Eb3 Gb3", "Cdim7" },
    { "spread voicings", "C2 G2 Eb3 B3 D4", "Cm(maj9)" },
    { "spread voicings", "C2 G2 Eb3 A3 D4", "Cm6/9" },
    { "spread voicings", "C2 E3 G#3 D4 Bb4", "C9#5|C9b13" },
    { "spread voicings", "C2 E3 Bb3 Eb4 A4", "C13#9" },
    { "spread voicings", "C2 E3 B3 G#4", "Cmaj7#5" },
    { "spread voicings", "C2 Bb2 E3 F#3 D4", "C9#11|C9b5" },

    { "drop 3 / drop 2+4", "C3 B3 E4 G4", "Cmaj7" },
    { "drop 3 / drop 2+4", "E3 C4 G4 B4", "Cmaj7/E" },
    { "drop 3 / drop 2+4", "G2 E3 B3 C4", "Cmaj7/G" },
    { "drop 3 / drop 2+4", "B2 G3 C4 E4", "Cmaj7/B" },
    { "drop 3 / drop 2+4", "C3 Bb3 E4 G4", "C7" },
    { "drop 3 / drop 2+4", "E3 C4 G4 Bb4", "C7/E" },
    { "drop 3 / drop 2+4", "G2 E3 Bb3 C4", "C7/G" },
    { "drop 3 / drop 2+4", "Bb2 G3 C4 E4", "C7/Bb" },
    { "drop 3 / drop 2+4", "C3 Bb3 Eb4 G4", "Cm7" },
    { "drop 3 / drop 2+4", "G2 Eb3 Bb3 C4", "Cm7/G|Eb6/G" },
    { "drop 3 / drop 2+4", "B2 G3 C4 Eb4", "Cm(maj7)/B" },
    { "drop 3 / drop 2+4", "E3 Bb3 C4 G#4", "C7#5/E" },
    { "drop 3 / drop 2+4", "Bb2 E3 G#3 C4", "C7#5/Bb" },
    { "drop 3 / drop 2+4", "B2 E3 G#3 C4", "Cmaj7#5/B" },

    { "more inversions", "E2 C4 E4 G4 B4 D5", "Cmaj9/E" },
    { "more inversions", "E2 Bb3 C4 D4 G4", "C9/E" },
    { "more inversions", "E3 B3 C4 D4 F#4", "Cmaj9#11/E" },
    { "more inversions", "E3 G3 C4 F#4", "Cadd#11/E" },
    { "more inversions", "Bb2 E3 A3 C#4 C4", "C13b9/Bb" },
    { "more inversions", "E3 Bb3 C4 F#4 G4", "C7#11/E" },
    { "more inversions", "Bb2 C3 E3 F#3 G3", "C7#11/Bb" },
    { "more inversions", "Bb2 C4 F4 G4", "C7sus4/Bb" },
    { "more inversions", "Eb3 G3 B3 C4 D4", "Cm(maj9)/Eb|Ebmaj13#5" },
    { "more inversions", "Bb2 Eb3 F3 G3 C4 D4", "Cm11/Bb" },
    { "more inversions", "G2 C4 E4 G4 A4 D5", "C6/9/G" },
    { "more inversions", "Bb2 Eb3 Gb3 C4 D4", "Cm9b5/Bb" },
    { "more inversions", "E3 Bb3 C4 Eb4 Ab4", "Emaj7#5#11|C7#5#9/E|C7#9b13/E" },
    { "more inversions", "Bb2 E3 G3 C4 F4", "C7(add11)/Bb|C11/Bb" },

    { "more slash", "D2 C4 E4 G4", "D9sus4|C/D" },
    { "more slash", "F#2 E3 G3 C4", "C/F#|F#m7b5b9" },
    { "more slash", "Db2 E3 G3 C4", "C/Db|Dbdim(maj7)" },
    { "more slash", "C2 Eb3 Gb3 B3", "B/C|Cdim(maj7)" },
    { "more slash", "B2 A3 C4 E4", "Am/B|B7sus4b9" },
    { "more slash", "G2 F3 A3 D4", "G9(no3)|Dm/G" },
    { "more slash", "D2 F3 A3 C4 E4", "Dm9" },
    { "more slash", "G2 F3 A3 C4 E4", "G13sus4" },
    { "more slash", "F2 G3 B3 D4", "G7/F|G/F" },
    { "more slash", "C2 Ab3 C4 Eb4", "Ab/C" },
    { "more slash", "Eb2 E3 G3 C4", "C/Eb" },
};

const std::vector<Voicing> kComping = {
    { "block chords", "C4 E4 G4 A4 C5", "C6" },
    { "block chords", "E4 G4 A4 C5 E5", "C6/E|Am7/E" },
    { "block chords", "C4 E4 G4 B4 C5", "Cmaj7" },
    { "block chords", "D4 F4 Ab4 B4 D5", "Ddim7" },
    { "block chords", "C4 Eb4 G4 A4 C5", "Cm6" },
    { "block chords", "B3 E4 G4 A4 D5", "Em11/B|Em7(add11)/B|A9sus4/B|G6/9/B" },

    { "ballad left hand", "C2 G2 D3", "Csus2|C5(add9)" },
    { "ballad left hand", "C2 G2 E3", "C" },
    { "ballad left hand", "C2 G2 Eb3 Bb3", "Cm7" },
    { "ballad left hand", "C2 G2 D3 E3", "Cadd9" },
    { "ballad left hand", "C2 G2 D3 Eb3", "Cm(add9)" },
    { "ballad left hand", "C2 Gb2 Eb3 Bb3", "Cm7b5" },
    { "ballad left hand", "C2 G2 F3 Bb3", "C7sus4" },

    { "two-hand comping", "C2 B2 E3 F#3 A3 D4", "Cmaj13#11" },
    { "two-hand comping", "C2 E3 A3 B3 D4 G4", "Cmaj13" },
    { "two-hand comping", "C2 Eb3 A3 B3 D4 G4", "Cm(maj13)" },
    { "two-hand comping", "C2 Bb2 E3 A3 D4 F#4", "C13#11" },
    { "two-hand comping", "C2 Bb2 E3 Ab3 Db4 F#4", "C7b5b9b13|C7#5b9#11|C7b9#11b13" },
    { "two-hand comping", "C2 Bb2 E3 Ab3 Db4 Eb4", "C7#5b9#9|C7b9#9b13" },
    { "two-hand comping", "C2 Bb2 E3 G3 Db4 F#4", "C7b9#11" },
    { "two-hand comping", "C2 Bb2 E3 G3 A3 Eb4", "C13#9" },
    { "two-hand comping", "C2 Bb2 D3 F3 G3 C4", "C9sus4" },
    { "two-hand comping", "C2 Bb2 F3 A3 Db4", "C13sus4b9" },
    { "two-hand comping", "C2 Gb2 Bb2 Eb3 Ab3", "Cm7b5b13|Ab9/C" },
    { "two-hand comping", "C2 Eb3 Gb3 B3 D4", "D13b9/C|Cdim(maj9)|B7#9/C|Cdim(maj7)" },
    { "two-hand comping", "C2 E3 G#3 B3 D4", "Cmaj9#5" },
    { "two-hand comping", "C2 E3 G#3 B3 F#4", "Cmaj7#5#11" },
    { "two-hand comping", "C2 Eb3 F3 G3 Bb3", "Cm11|Cm7(add11)" },
    { "two-hand comping", "C2 E3 F#3 G3 B3", "Cmaj7#11" },

    { "bass-line inversions", "E2 G3 Bb3 C4", "C7/E" },
    { "bass-line inversions", "G2 Bb3 C4 E4", "C7/G" },
    { "bass-line inversions", "Eb2 G3 Bb3 C4", "Cm7/Eb|Eb6" },
    { "bass-line inversions", "G2 C4 Eb4 Bb4", "Cm7/G|Eb6/G" },
    { "bass-line inversions", "B2 C4 E4 G4", "Cmaj7/B|C/B" },
    { "bass-line inversions", "A2 C4 Eb4 G4", "Am7b5|Cm6/A|Cm/A" },
    { "bass-line inversions", "Ab2 C4 Eb4 G4", "Abmaj7" },
    { "bass-line inversions", "D2 C4 Eb4 G4", "Cm/D|Cm(add9)/D|D7sus4b9" },
    { "bass-line inversions", "F#2 A3 C4 E4", "F#m7b5" },
    { "bass-line inversions", "F2 C4 Eb4 G4", "F9(no3)|Cm/F" },
    { "bass-line inversions", "E2 D4 F4 A4 C5", "Dm7/E|E7sus4b9b13" },
    { "bass-line inversions", "G2 D4 F4 A4 C5", "G9sus4|Dm7/G" },
    { "bass-line inversions", "B2 G3 D4 F4 A4", "G9/B" },
    { "bass-line inversions", "F2 G3 B3 D4 A4", "G9/F" },
    { "bass-line inversions", "D2 G3 B3 F4 A4", "G9/D" },
    { "bass-line inversions", "E2 G#3 D4 F4 B4", "E7b9" },
    { "bass-line inversions", "G#2 E3 B3 D4 G4", "E7#9/G#" },
    { "bass-line inversions", "D3 E3 G#3 C4 F4", "Dm9b5|E7#5b9/D|E7b9b13/D" },
    { "bass-line inversions", "G2 E3 A3 B3 C4", "Cmaj13/G|Am9/G|Am(add9)/G" },

    { "common substitutions", "Db2 B2 F3 Ab3 Eb4", "Db9" },
    { "common substitutions", "Db2 F3 B3 Eb4 G4", "Db9#11|Db9b5" },
    { "common substitutions", "Db2 F3 B3 Bb3 Eb4 G4", "Db13#11" },
    { "common substitutions", "B2 F3 G3 D4", "G7/B" },
    { "common substitutions", "C#3 E3 G3 Bb3", "C#dim7" },
    { "common substitutions", "C3 F3 A3", "F/C" },
    { "common substitutions", "C3 F3 Ab3", "Fm/C" },
    { "common substitutions", "C3 G3 B3 F4", "G7/C|Cmaj7sus4" },
    { "common substitutions", "C2 F3 Ab3 B3 D4", "Bdim7/C|G7b9/C|Ddim7/C|Fdim7/C|Abdim7/C" },
};

const std::vector<Voicing> kRootless = {
    { "rootless", "Eb3 G3 Bb3 D4", "Cm9" },
    { "rootless", "Bb3 D4 Eb4 G4", "Cm9" },
    { "rootless", "E3 A3 Bb3 D4", "C13" },
    { "rootless", "Bb3 D4 E4 A4", "C13" },
    { "rootless", "E3 G3 Bb3 D4", "C9" },
    { "rootless", "Bb3 D4 E4 G4", "C9" },
    { "rootless", "E3 G3 B3 D4", "Cmaj9" },
    { "rootless", "B3 D4 E4 G4", "Cmaj9" },
    { "rootless", "E3 G3 A3 D4", "C6/9" },
    { "rootless", "A3 D4 E4 G4", "C6/9" },
    { "rootless", "Eb3 G3 A3 D4", "Cm6/9" },
    { "rootless", "A3 D4 Eb4 G4", "Cm6/9" },
    { "rootless", "E3 Ab3 Bb3 Db4", "C7b9b13|C7#5b9" },
    { "rootless", "Bb3 Db4 E4 Ab4", "C7b9b13|C7#5b9" },
    { "rootless", "E3 Ab3 Bb3 Eb4", "C7#9b13|C7#5#9" },
    { "rootless", "Bb3 Eb4 E4 Ab4", "C7#9b13|C7#5#9" },
    { "rootless", "E3 A3 Bb3 Db4", "C13b9" },
    { "rootless", "Bb3 Db4 E4 A4", "C13b9" },
    { "rootless", "E3 G3 Bb3 Db4", "C7b9" },
    { "rootless", "Bb3 Db4 E4 G4", "C7b9" },
    { "rootless", "E3 F#3 A3 Bb3 D4", "C13#11" },
    { "rootless", "Bb3 D4 E4 F#4 A4", "C13#11" },
};

int pitchClassAt (const std::string& s, size_t& pos)
{
    static const int kLetter[7] = { 9, 11, 0, 2, 4, 5, 7 };   // A..G
    int pc = kLetter[s[pos++] - 'A'];
    for (; pos < s.size() && (s[pos] == '#' || s[pos] == 'b'); ++pos)
        pc += s[pos] == '#' ? 1 : 11;
    return pc % 12;
}

std::string toAscii (std::string s)
{
    for (const auto& [from, to] : std::map<std::string, std::string> { { "\xE2\x99\xAD", "b" }, { "\xE2\x99\xAF", "#" }, { " (rootless)", "" } })
        for (size_t p; (p = s.find (from)) != std::string::npos;)
            s.replace (p, from.size(), to);
    return s;
}

/** Key-independent form of a chord name: root and bass as pitch classes minus `key`. */
std::string canonical (const std::string& name, int key)
{
    const std::string s = toAscii (name);
    size_t pos = 0;
    const int root = (pitchClassAt (s, pos) + 12 - key) % 12;
    std::string symbol = s.substr (pos), bass;
    const size_t slash = symbol.rfind ('/');
    if (slash != std::string::npos && symbol[slash + 1] >= 'A' && symbol[slash + 1] <= 'G')
    {
        size_t bassPos = slash + 1;
        bass = "/" + std::to_string ((pitchClassAt (symbol, bassPos) + 12 - key) % 12);
        symbol.resize (slash);
    }
    return std::to_string (root) + ":" + symbol + bass;
}

std::vector<int> parseNotes (const std::string& text)
{
    std::vector<int> notes;
    std::istringstream in (text);
    for (std::string n; in >> n;)
    {
        size_t pos = 0;
        const int pc = pitchClassAt (n, pos);
        notes.push_back (12 * (n[pos] - '0' + 1) + pc);
    }
    return notes;
}

struct Formula
{
    std::string symbol;
    std::vector<int> intervals;
};

// Chord formulas: Wikipedia "List of chords" and "Chord notation" (CC BY-SA),
// Hutchinson "Music Theory for the 21st-Century Classroom", ch. 31.
const std::vector<Formula> kFormulas = {
    { "", { 0, 4, 7 } },
    { "m", { 0, 3, 7 } },
    { "dim", { 0, 3, 6 } },
    { "aug", { 0, 4, 8 } },
    { "sus4", { 0, 5, 7 } },
    { "sus2", { 0, 2, 7 } },
    { "6", { 0, 4, 7, 9 } },
    { "m6", { 0, 3, 7, 9 } },
    { "6/9", { 0, 4, 7, 9, 2 } },
    { "m6/9", { 0, 3, 7, 9, 2 } },
    { "add9", { 0, 4, 7, 2 } },
    { "m(add9)", { 0, 3, 7, 2 } },
    { "7", { 0, 4, 7, 10 } },
    { "maj7", { 0, 4, 7, 11 } },
    { "m7", { 0, 3, 7, 10 } },
    { "m(maj7)", { 0, 3, 7, 11 } },
    { "m7b5", { 0, 3, 6, 10 } },
    { "dim7", { 0, 3, 6, 9 } },
    { "dim(maj7)", { 0, 3, 6, 11 } },
    { "7#5", { 0, 4, 8, 10 } },
    { "maj7#5", { 0, 4, 8, 11 } },
    { "7b5", { 0, 4, 6, 10 } },
    { "7sus4", { 0, 5, 7, 10 } },
    { "9", { 0, 4, 7, 10, 2 } },
    { "maj9", { 0, 4, 7, 11, 2 } },
    { "m9", { 0, 3, 7, 10, 2 } },
    { "m(maj9)", { 0, 3, 7, 11, 2 } },
    { "m9b5", { 0, 3, 6, 10, 2 } },
    { "7b9", { 0, 4, 7, 10, 1 } },
    { "7#9", { 0, 4, 7, 10, 3 } },
    { "9#5", { 0, 4, 8, 10, 2 } },
    { "9b5", { 0, 4, 6, 10, 2 } },
    { "maj9#5", { 0, 4, 8, 11, 2 } },
    { "9sus4", { 0, 5, 7, 10, 2 } },
    { "7sus4b9", { 0, 5, 7, 10, 1 } },
    { "7b5b9", { 0, 4, 6, 10, 1 } },
    { "7b5#9", { 0, 4, 6, 10, 3 } },
    { "7#5b9", { 0, 4, 8, 10, 1 } },
    { "7#5#9", { 0, 4, 8, 10, 3 } },
    { "m11", { 0, 3, 7, 10, 2, 5 } },
    { "m11b5", { 0, 3, 6, 10, 2, 5 } },
    { "7#11", { 0, 4, 7, 10, 6 } },
    { "9#11", { 0, 4, 7, 10, 2, 6 } },
    { "maj7#11", { 0, 4, 7, 11, 6 } },
    { "maj9#11", { 0, 4, 7, 11, 2, 6 } },
    { "maj7#9", { 0, 4, 7, 11, 3 } },
    { "13", { 0, 4, 7, 10, 2, 9 } },
    { "maj13", { 0, 4, 7, 11, 2, 9 } },
    { "maj13#11", { 0, 4, 7, 11, 2, 6, 9 } },
    { "13#11", { 0, 4, 7, 10, 2, 6, 9 } },
    { "13b9", { 0, 4, 7, 10, 1, 9 } },
    { "13sus4", { 0, 5, 7, 10, 2, 9 } },
    { "13b9#11", { 0, 4, 7, 10, 1, 6, 9 } },
    { "7b9#11", { 0, 4, 7, 10, 1, 6 } },
    { "7#9#11", { 0, 4, 7, 10, 3, 6 } },
    { "7b9b13", { 0, 4, 7, 10, 1, 8 } },
    { "7#9b13", { 0, 4, 7, 10, 3, 8 } },
    { "m13", { 0, 3, 7, 10, 2, 5, 9 } },
};

// Common shorter or fuller spellings of the same symbols, accepted as names only.
const std::vector<Formula> kOtherSpellings = {
    { "m11", { 0, 3, 7, 10, 5 } },
    { "m11", { 0, 3, 10, 5 } },
    { "m11b5", { 0, 3, 6, 10, 5 } },
    { "13", { 0, 4, 7, 10, 9 } },
    { "13", { 0, 4, 7, 10, 2, 5, 9 } },
    { "maj13", { 0, 4, 7, 11, 9 } },
    { "maj13", { 0, 4, 7, 11, 2, 5, 9 } },
    { "13sus4", { 0, 5, 7, 10, 9 } },
    { "7b13", { 0, 4, 7, 10, 8 } },
    { "13#11", { 0, 4, 10, 6, 9 } },
    { "maj7#5#11", { 0, 4, 8, 11, 6 } },
    { "m6", { 0, 3, 7, 9 } },
    { "m13", { 0, 3, 7, 10, 9 } },
};

// Voicings printed note by note in thejazzpianosite.com (slash chords, sus,
// quartal, So What, Barron, upper structures, four way close, open voicings).
const std::vector<Voicing> kPublished = {
    { "slash", "C3 F3 Ab3 Db4", "Dbmaj7/C|Db/C" },
    { "slash", "C3 F#3 A3 D4", "D7/C|D/C" },
    { "slash", "C3 Eb3 G3 Bb3", "Cm7" },
    { "slash", "C3 E3 G#3 B3", "Cmaj7#5" },
    { "slash", "C3 F3 A3 C4", "F/C" },
    { "slash", "C3 Gb3 Bb3 Db4", "Gb/C|C7b5b9" },
    { "slash", "C3 G3 B3 D4", "G/C|Cmaj9" },
    { "slash", "C3 Ab3 C4 Eb4", "Ab/C" },
    { "slash", "C3 A3 C#4 E4", "A/C|C13b9" },
    { "slash", "C3 Bb3 D4 F4", "Bb/C|C9sus4" },
    { "slash", "C3 B3 D#4 F#4", "B/C|Cdim(maj7)" },
    { "slash", "G2 F3 A3 C4", "F/G|G9sus4" },
    { "slash", "G2 D3 F3 A3 C4", "G9sus4|Dm7/G" },
    { "sus", "C3 F3 G3 Bb3 Db4", "C7sus4b9" },
    { "sus", "C3 D3 G3 Bb3", "C9(no3)|Gm/C" },
    { "quartal", "E3 A3 D4 G4 C5", "C6/9/E|Am11/E" },
    { "quartal", "C2 E3 A3 D4 G4 C5", "C6/9" },
    { "quartal", "C2 B2 E3 A3 D4 G4", "Cmaj13" },
    { "quartal", "D2 A2 D3 G3 C4 F4", "Dm11" },
    { "quartal", "G2 B2 F3 A3 D4 G4", "G9" },
    { "quartal", "G2 F3 B3 E4 A4 D5", "G13" },
    { "so what", "D3 G3 C4 F4 A4", "Dm11" },
    { "so what", "E3 A3 D4 G4 B4", "Em11" },
    { "so what", "A2 D3 G3 C4 E4", "Am11" },
    { "barron", "D2 A2 E3 F3 C4 G4", "Dm11" },
    { "upper structures", "C2 E3 Bb3 D4 F#4 A4", "C13#11" },
    { "upper structures", "C2 E3 Bb3 Eb4 G4 Bb4", "C7#9" },
    { "upper structures", "C2 E3 Bb3 Db4 Gb4 Bb4", "C7b5b9|C7b9#11" },
    { "upper structures", "C2 E3 Bb3 Eb4 Ab4 C5", "C7#9b13|C7#5#9" },
    { "upper structures", "C2 E3 Bb3 C#4 E4 A4", "C13b9" },
    { "upper structures", "C2 E3 Bb3 Eb4 G4 C5", "C7#9" },
    { "upper structures", "C2 E3 Bb3 Eb4 Gb4 Bb4", "C7b5#9|C7#9#11" },
    { "upper structures", "C2 E3 Bb3 C#4 F#4 A4", "C13b9#11" },
    { "upper structures", "C2 G2 Bb3 D4 F4", "C9sus4" },
    { "four way close / drop 2", "E3 G3 A3 C4", "Am7/E|C6/E" },
    { "four way close / drop 2", "A2 E3 G3 C4", "Am7" },
    { "four way close / drop 2", "G2 C3 E3 A3", "Am7/G|C6/G" },
    { "four way close / drop 2", "D3 A3 C4 F4", "Dm7" },
    { "four way close / drop 2", "F3 C4 D4 A4", "Dm7/F|F6" },
    { "four way close / drop 2", "A2 D3 F3 C4", "Dm7/A|F6/A" },
    { "four way close / drop 2", "G2 D3 F3 B3", "G7" },
    { "four way close / drop 2", "F2 B2 D3 G3", "G7/F" },
    { "four way close / drop 2", "C3 G3 A3 E4", "C6" },
    { "four way close / drop 2", "G#2 D3 F3 B3", "G#dim7|Abdim7" },
    { "spread", "D2 C3 F3 A3", "Dm7" },
    { "spread", "G2 B3 F4 D5", "G7" },
    { "spread", "C2 B2 E3 G3", "Cmaj7" },
};

std::string noteName (int note)
{
    static const char* const kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return kNames[note % 12];
}

/** Every formula name for the pitch classes of `chord`; a root in the bass must stay the root. */
std::string namesFor (const Formula& chord, int bass)
{
    const std::set<int> wanted (chord.intervals.begin(), chord.intervals.end());
    std::string names;
    for (const auto* table : { &kFormulas, &kOtherSpellings })
        for (const auto& f : *table)
            for (int root = 0; root < 12; ++root)
            {
                std::set<int> pcs;
                for (int i : f.intervals)
                    pcs.insert ((root + i) % 12);
                if (pcs == wanted && (bass != 0 || root == 0))
                    names += (names.empty() ? "" : "|") + noteName (root) + f.symbol + (root == bass ? "" : "/" + noteName (bass));
            }
    return names;
}

bool isInversionBass (const Formula& chord, size_t index)
{
    const int bass = chord.intervals[index];
    return index > 0 && index <= 3 && bass != 2;
}

std::vector<Voicing> textbookVoicings (bool inversions)
{
    std::vector<Voicing> voicings;
    for (const auto& chord : kFormulas)
        for (size_t b = 0; b < chord.intervals.size(); ++b)
        {
            if (inversions ? ! isInversionBass (chord, b) : b != 0)
                continue;
            const int bass = chord.intervals[b];
            std::vector<int> close;
            for (int i : chord.intervals)
                close.push_back (48 + bass + (i - bass + 12) % 12);
            std::sort (close.begin(), close.end());
            std::vector<int> wide = close, open = close;
            wide[0] -= 12;
            open[0] -= 12;
            for (size_t i = 1; i < open.size(); i += 2)
                open[i] += 12;
            for (auto* notes : { &close, &wide, &open })
            {
                std::string text;
                for (int n : *notes)
                    text += noteName (n) + std::to_string (n / 12 - 1) + " ";
                voicings.push_back ({ inversions ? "3rd, 5th, 6th or 7th in the bass" : "root in the bass", text, namesFor (chord, bass) });
            }
        }
    return voicings;
}

struct Score { int first = 0, listed = 0, total = 0; };

Score evaluate (const char* title, const std::vector<Voicing>& voicings)
{
    std::cout << "=== " << title << " ===\n";
    std::vector<std::pair<std::string, Score>> groups;
    ChordDetection::ChordDetector detector;
    for (const auto& v : voicings)
    {
        std::vector<std::string> accepted;
        std::istringstream in (v.expected);
        for (std::string e; std::getline (in, e, '|');)
            accepted.push_back (canonical (e, 0));
        auto isAccepted = [&accepted] (const std::string& name, int key) {
            for (const auto& a : accepted)
                if (canonical (name, key) == a)
                    return true;
            return false;
        };

        if (groups.empty() || groups.back().first != v.group)
            groups.push_back ({ v.group, {} });
        Score& score = groups.back().second;
        for (int key = 0; key < 12; ++key)
        {
            auto notes = parseNotes (v.notes);
            for (int& n : notes)
                n += key;
            const auto chord = detector.detectChord (notes);
            const bool first = chord && isAccepted (chord->chordName, key);
            bool listed = first;
            if (chord)
                for (const auto& a : chord->alternatives)
                    listed = listed || isAccepted (a, key);
            score.first += first;
            score.listed += listed;
            ++score.total;
            if (key == 0 && ! first)
            {
                std::cout << (listed ? "  listed " : "  MISS   ") << v.notes << "  want " << v.expected
                          << "  got " << (chord ? chord->chordName : "N.C.");
                if (chord)
                    for (const auto& a : chord->alternatives)
                        std::cout << " | " << a;
                std::cout << "\n";
            }
        }
    }

    Score sum;
    groups.push_back ({ "TOTAL", {} });
    for (size_t i = 0; i < groups.size(); ++i)
    {
        const Score& s = i + 1 < groups.size() ? groups[i].second : sum;
        std::cout << "  " << groups[i].first << ": first " << 100.0 * s.first / s.total << "%, listed "
                  << 100.0 * s.listed / s.total << "% (" << s.total / 12 << " voicings)\n";
        if (i + 1 < groups.size())
        {
            sum.first += s.first;
            sum.listed += s.listed;
            sum.total += s.total;
        }
    }
    return sum;
}

} // namespace

int main()
{
    constexpr double kRequiredFirst = 0.97;
    bool passed = true;
    for (const auto& [title, voicings] : { std::pair { "VOICINGS", &kVoicings }, std::pair { "SPREAD, SUS AND INVERSIONS", &kInversions },
                                           std::pair { "COMPING AND BASS LINES", &kComping } })
    {
        const Score s = evaluate (title, *voicings);
        passed = passed && s.first >= kRequiredFirst * s.total;
    }
    const Score published = evaluate ("PUBLISHED VOICINGS", kPublished);
    passed = passed && published.first == published.total;
    const Score rootPosition = evaluate ("TEXTBOOK CHORDS, ROOT POSITION", textbookVoicings (false));
    passed = passed && rootPosition.first == rootPosition.total;
    const Score inverted = evaluate ("TEXTBOOK CHORDS, INVERSIONS", textbookVoicings (true));
    passed = passed && inverted.first >= 0.92 * inverted.total && inverted.listed >= 0.98 * inverted.total;
    const Score rootless = evaluate ("ROOTLESS (listed as alternatives)", kRootless);
    passed = passed && rootless.listed == rootless.total;
    std::cout << (passed ? "BENCHMARK PASSED" : "BENCHMARK FAILED") << "\n";
    return passed ? 0 : 1;
}
