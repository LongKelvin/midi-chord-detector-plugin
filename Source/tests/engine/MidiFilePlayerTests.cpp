// Tests for MidiSequence and MidiFilePlayer (sample-accurate playback,
// transport, looping, track selection, note flushing, host sync).

#include "TestFramework.h"
#include "midi/MidiFilePlayer.h"
#include "midi/NoteStateTracker.h"

#include <memory>
#include <vector>

using namespace Midi;

namespace {

constexpr double kSr = 48000.0;

SequenceEvent ev (double seconds, uint8_t status, uint8_t d1, uint8_t d2, double ticksPerSecond = 960.0)
{
    SequenceEvent e;
    e.seconds = seconds;
    e.ticks = seconds * ticksPerSecond;   // 120 bpm @ 480 TPQ → 960 ticks/s
    e.status = status;
    e.data1 = d1;
    e.data2 = d2;
    return e;
}

/**
 * Two tracks, 120 bpm, 480 TPQ:
 *  track 0 (ch1): C4 0.0–0.5 s, E4 0.5–1.0 s
 *  track 1 (ch2): G4 0.25–0.75 s
 */
std::unique_ptr<MidiSequence> makeSequence()
{
    auto s = std::make_unique<MidiSequence>();
    s->ticksPerQuarter = 480;
    s->tracks.resize (2);
    s->tracks[0] = { ev (0.0, 0x90, 60, 100), ev (0.5, 0x80, 60, 0), ev (0.5, 0x90, 64, 100), ev (1.0, 0x80, 64, 0) };
    s->tracks[1] = { ev (0.25, 0x91, 67, 90), ev (0.75, 0x81, 67, 0) };
    s->trackInfo.resize (2);
    s->trackInfo[0].name = "Melody";
    s->finalise();
    return s;
}

struct Rendered
{
    std::vector<MidiEvent> events;
    std::vector<int64_t>   absolute;   ///< absolute sample position of each event
};

/** Runs the player for totalSamples in blocks of blockSize. */
Rendered run (MidiFilePlayer& p, int64_t totalSamples, int blockSize,
              const MidiFilePlayer::HostPosition& host = {})
{
    Rendered r;
    MidiEventBuffer buf (4096);
    int64_t pos = 0;
    while (pos < totalSamples)
    {
        const int n = static_cast<int> (std::min<int64_t> (blockSize, totalSamples - pos));
        buf.clear();
        p.process (n, host, buf);
        for (const auto& e : buf)
        {
            r.events.push_back (e);
            r.absolute.push_back (pos + e.sampleOffset);
            CHECK (e.sampleOffset >= 0);
            CHECK (e.sampleOffset < n);
        }
        pos += n;
    }
    return r;
}

int64_t s (double seconds) { return static_cast<int64_t> (seconds * kSr + 0.5); }

} // namespace

TEST_CASE ("MidiSequence: finalise builds info, merged list and length")
{
    auto seq = makeSequence();
    REQUIRE (seq->numTracks() == 2);
    CHECK_EQ (seq->trackInfo[0].name, std::string ("Melody"));
    CHECK_EQ (seq->trackInfo[1].name, std::string ("Track 2"));
    CHECK_EQ (seq->trackInfo[0].noteCount, 2);
    CHECK_EQ (seq->trackInfo[0].channelMask, 1);
    CHECK_EQ (seq->trackInfo[1].channelMask, 2);
    CHECK_EQ (seq->trackInfo[0].lowNote, 60);
    CHECK_EQ (seq->trackInfo[0].highNote, 64);
    CHECK_EQ (seq->allTracks.size(), size_t (6));
    CHECK_NEAR (seq->lengthSeconds, 1.0, 1e-12);
    CHECK_NEAR (seq->lengthTicks, 960.0, 1e-9);
    CHECK_NEAR (seq->ticksToSeconds (480.0), 0.5, 1e-9);
    CHECK_EQ (seq->describeTrack (0), std::string ("1: Melody - 2 notes, ch 1, C4-E4"));
    CHECK_EQ (seq->describeTrack (-1), std::string ("All tracks"));

    // merged list is time-ordered and keeps note-off before note-on at 0.5 s
    for (size_t i = 1; i < seq->allTracks.size(); ++i)
        CHECK (seq->allTracks[i - 1].seconds <= seq->allTracks[i].seconds);
}

TEST_CASE ("MidiFilePlayer: events are sample-accurate regardless of block size")
{
    for (int block : { 1, 64, 441, 512, 4096 })
    {
        MidiFilePlayer p;
        p.prepare (kSr);
        p.setSequence (makeSequence());
        p.setTrack (MidiSequence::kAllTracks);
        p.play();

        auto r = run (p, s (1.2), block);
        REQUIRE (r.events.size() == 6);
        const int64_t expected[6] = { 0, s (0.25), s (0.5), s (0.5), s (0.75), s (1.0) };
        for (int i = 0; i < 6; ++i)
            CHECK_EQ (r.absolute[static_cast<size_t> (i)], expected[i]);

        // order at 0.5 s: C4 off before E4 on
        CHECK (r.events[2].isNoteOff());
        CHECK_EQ (r.events[2].note(), 60);
        CHECK (r.events[3].isNoteOn());
        CHECK_EQ (r.events[3].note(), 64);
        for (const auto& e : r.events)
            CHECK (e.source == Source::File);

        CHECK (! p.isPlaying());                 // reached the end, not looping
    }
}

TEST_CASE ("MidiFilePlayer: track selection")
{
    MidiFilePlayer p;
    p.prepare (kSr);
    p.setSequence (makeSequence());
    p.setTrack (1);
    p.play();
    auto r = run (p, s (1.2), 256);
    REQUIRE (r.events.size() == 2);
    CHECK_EQ (r.events[0].note(), 67);
    CHECK_EQ (r.events[0].channel(), 1);
    CHECK_EQ (r.absolute[0], s (0.25));
}

TEST_CASE ("MidiFilePlayer: changing track mid-note releases sounding notes")
{
    MidiFilePlayer p;
    p.prepare (kSr);
    p.setSequence (makeSequence());
    p.setTrack (0);
    p.play();
    run (p, s (0.1), 128);          // C4 is sounding
    p.setTrack (1);

    NoteStateTracker t;
    auto r = run (p, s (0.5), 128);
    for (const auto& e : r.events)
        t.handleEvent (e);
    CHECK (! t.getSoundingNotes().test (60));
    REQUIRE (! r.events.empty());
    CHECK (r.events[0].isNoteOff());
    CHECK_EQ (r.events[0].note(), 60);
}

TEST_CASE ("MidiFilePlayer: pause/stop/seek flush notes and resume correctly")
{
    MidiFilePlayer p;
    p.prepare (kSr);
    p.setSequence (makeSequence());
    p.play();
    run (p, s (0.3), 100);          // C4 + G4 sounding

    p.pause();
    auto paused = run (p, 1000, 100);
    NoteStateTracker t;
    t.handleEvent (MidiEvent::noteOn (0, 60, 100, 0, Source::File));
    t.handleEvent (MidiEvent::noteOn (1, 67, 100, 0, Source::File));
    for (const auto& e : paused.events)
        t.handleEvent (e);
    CHECK (! t.getSoundingNotes().any());
    CHECK (! p.isPlaying());

    // seek to 0.6 s and resume: next events are G4 off (not sounding → still emitted) at 0.75 and E4 off at 1.0
    p.seek (0.6);
    p.play();
    auto r = run (p, s (0.6), 100);
    REQUIRE (r.events.size() == 2);
    CHECK_EQ (r.absolute[0], s (0.15));
    CHECK_EQ (r.absolute[1], s (0.4));

    // stop rewinds to 0
    p.stop();
    run (p, 100, 100);
    CHECK_NEAR (p.getPositionSeconds(), 0.0, 1e-9);
}

TEST_CASE ("MidiFilePlayer: looping wraps mid-block with note-offs at the boundary")
{
    MidiFilePlayer p;
    p.prepare (kSr);
    p.setSequence (makeSequence());
    p.setTrack (0);
    p.setLooping (true);
    p.play();

    auto r = run (p, s (2.5), 1000);   // block boundaries do not align with the 1 s loop
    // Pass 1: on@0, off@0.5, on@0.5, off@1.0; pass 2 same +length; pass 3: on@~2.0..
    int noteOns = 0;
    for (const auto& e : r.events)
        if (e.isNoteOn()) ++noteOns;
    CHECK_EQ (noteOns, 5);   // C4,E4 | C4,E4 | C4
    CHECK (p.isPlaying());

    // absolute times must be non-decreasing
    for (size_t i = 1; i < r.absolute.size(); ++i)
        CHECK (r.absolute[i - 1] <= r.absolute[i]);

    // second C4 note-on starts exactly one loop length (1 s + 1 sample) later
    std::vector<int64_t> c4On;
    for (size_t i = 0; i < r.events.size(); ++i)
        if (r.events[i].isNoteOn() && r.events[i].note() == 60)
            c4On.push_back (r.absolute[i]);
    REQUIRE (c4On.size() == 3);
    CHECK_EQ (c4On[1] - c4On[0], s (1.0) + 1);
}

TEST_CASE ("MidiFilePlayer: sustain pedal from file is released on stop")
{
    auto seq = std::make_unique<MidiSequence>();
    seq->ticksPerQuarter = 480;
    seq->tracks.resize (1);
    seq->tracks[0] = { ev (0.0, 0xB0, 64, 127), ev (0.0, 0x90, 60, 100), ev (0.1, 0x80, 60, 0), ev (2.0, 0xB0, 64, 0) };
    seq->finalise();

    MidiFilePlayer p;
    p.prepare (kSr);
    p.setSequence (std::move (seq));
    p.play();

    NoteStateTracker t;
    for (const auto& e : run (p, s (0.5), 256).events)
        t.handleEvent (e);
    CHECK (t.getSoundingNotes().test (60));   // sustained by file pedal

    p.stop();
    for (const auto& e : run (p, 256, 256).events)
        t.handleEvent (e);
    CHECK (! t.getSoundingNotes().any());
}

TEST_CASE ("MidiFilePlayer: new sequence replaces old and releases notes")
{
    MidiFilePlayer p;
    p.prepare (kSr);
    p.setSequence (makeSequence());
    p.play();
    run (p, s (0.1), 128);

    p.setSequence (nullptr);   // unload
    NoteStateTracker t;
    t.handleEvent (MidiEvent::noteOn (0, 60, 100, 0, Source::File));
    auto r = run (p, 512, 128);
    for (const auto& e : r.events)
        t.handleEvent (e);
    CHECK (! t.getSoundingNotes().any());
    CHECK (! p.isPlaying());
    p.collectGarbage();
}

TEST_CASE ("MidiFilePlayer: host sync follows PPQ and tempo")
{
    MidiFilePlayer p;
    p.prepare (kSr);
    p.setSequence (makeSequence());
    p.setSyncToHost (true);
    p.setTrack (0);

    // Host at 60 bpm → file (written at 120 bpm) plays at half speed:
    // C4 off / E4 on at quarter 1 (480 ticks) = 1.0 s of host time.
    MidiFilePlayer::HostPosition host;
    host.valid = true;
    host.playing = true;
    host.bpm = 60.0;

    MidiEventBuffer buf (256);
    std::vector<int64_t> absolute;
    std::vector<MidiEvent> events;
    const int block = 480;
    for (int64_t pos = 0; pos < s (2.2); pos += block)
    {
        host.ppq = static_cast<double> (pos) / kSr * host.bpm / 60.0;
        buf.clear();
        p.process (block, host, buf);
        for (const auto& e : buf)
        {
            events.push_back (e);
            absolute.push_back (pos + e.sampleOffset);
        }
    }
    REQUIRE (events.size() == 4);
    CHECK_EQ (absolute[0], int64_t (0));
    CHECK (std::abs (absolute[1] - s (1.0)) <= 1);
    CHECK (std::abs (absolute[3] - s (2.0)) <= 1);
    CHECK (p.isPlaying());
}

TEST_CASE ("MidiFilePlayer: host stop and relocation flush notes")
{
    MidiFilePlayer p;
    p.prepare (kSr);
    p.setSequence (makeSequence());
    p.setSyncToHost (true);
    p.setTrack (0);

    MidiFilePlayer::HostPosition host;
    host.valid = true;
    host.playing = true;
    host.bpm = 120.0;
    host.ppq = 0.0;

    NoteStateTracker t;
    MidiEventBuffer buf (256);
    auto block = [&] (int n) {
        buf.clear();
        p.process (n, host, buf);
        for (const auto& e : buf) t.handleEvent (e);
        host.ppq += n / kSr * host.bpm / 60.0;
    };

    block (512);
    CHECK (t.getSoundingNotes().test (60));

    host.ppq = 1.5;   // host jumps (locate) into the E4 note: no chase, C4 must be released
    block (512);
    CHECK (! t.getSoundingNotes().test (60));

    host.ppq = 0.0;   // jump back: C4 on at tick 0 replays
    block (512);
    CHECK (t.getSoundingNotes().test (60));

    host.playing = false;
    block (512);
    CHECK (! t.getSoundingNotes().any());
    CHECK (! p.isPlaying());
}

TEST_CASE ("MidiFilePlayer: sample-rate change keeps position")
{
    MidiFilePlayer p;
    p.prepare (44100.0);
    p.setSequence (makeSequence());
    p.play();
    MidiEventBuffer buf (256);
    for (int i = 0; i < 100; ++i) { buf.clear(); p.process (441, {}, buf); }   // 1.0 s... minus end
    p.pause();
    p.seek (0.4);
    buf.clear();
    p.process (16, {}, buf);
    p.prepare (96000.0);
    CHECK_NEAR (p.getPositionSeconds(), 0.4, 1.0 / 44100.0);
    p.play();
    buf.clear();
    p.process (static_cast<int> (0.2 * 96000.0), {}, buf);   // 0.4 → 0.6 s: C4 off / E4 on at 0.5
    int count = 0;
    for (const auto& e : buf)
    {
        if (e.note() == 64 && e.isNoteOn())
        {
            CHECK_EQ (e.sampleOffset, static_cast<int> (0.1 * 96000.0));
            ++count;
        }
    }
    CHECK_EQ (count, 1);
}
