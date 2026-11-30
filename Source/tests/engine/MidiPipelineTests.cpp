// Tests for the JUCE-free MIDI pipeline primitives:
// MidiEvent, MidiEventBuffer, NoteStateTracker, MidiFilter,
// NoteStatePublisher, SpscQueue, RealtimeHandoff, ChordAnalyzer.

#include "TestFramework.h"
#include "midi/MidiEvent.h"
#include "midi/MidiEventBuffer.h"
#include "midi/NoteStateTracker.h"
#include "midi/NoteStatePublisher.h"
#include "midi/SpscQueue.h"
#include "midi/RealtimeHandoff.h"
#include "chord_detection/api/ChordAnalyzer.h"

#include <atomic>
#include <thread>
#include <vector>

using namespace Midi;

namespace {

std::vector<int> notesOf (const NoteMask& m)
{
    std::vector<int> v;
    m.forEach ([&v] (int n) { v.push_back (n); });
    return v;
}

MidiEvent on  (int note, int ch = 0, Source s = Source::Host) { return MidiEvent::noteOn (ch, note, 100, 0, s); }
MidiEvent off (int note, int ch = 0, Source s = Source::Host) { return MidiEvent::noteOff (ch, note, 0, s); }
MidiEvent pedal (bool down, int ch = 0, Source s = Source::Host) { return MidiEvent::controller (ch, 64, down ? 127 : 0, 0, s); }

} // namespace

// ----------------------------------------------------------------------------- MidiEvent

TEST_CASE ("MidiEvent: note-on velocity 0 is normalised to note-off")
{
    const uint8_t bytes[3] = { 0x93, 60, 0 };
    MidiEvent e;
    REQUIRE (MidiEvent::fromBytes (bytes, 3, 5, Source::File, e));
    CHECK (e.isNoteOff());
    CHECK (! e.isNoteOn());
    CHECK_EQ (e.channel(), 3);
    CHECK_EQ (e.note(), 60);
    CHECK_EQ (e.sampleOffset, 5);
    CHECK (e.source == Source::File);
    CHECK (MidiEvent::noteOn (0, 60, 0).isNoteOff());
}

TEST_CASE ("MidiEvent: non channel-voice messages are rejected")
{
    MidiEvent e;
    const uint8_t sysex[3] = { 0xF0, 1, 2 };
    const uint8_t clock[1] = { 0xF8 };
    const uint8_t running[2] = { 60, 100 };
    CHECK (! MidiEvent::fromBytes (sysex, 3, 0, Source::Host, e));
    CHECK (! MidiEvent::fromBytes (clock, 1, 0, Source::Host, e));
    CHECK (! MidiEvent::fromBytes (running, 2, 0, Source::Host, e));
    CHECK (! MidiEvent::fromBytes (nullptr, 0, 0, Source::Host, e));
}

TEST_CASE ("MidiEvent: slot combines source and channel")
{
    CHECK_EQ (MidiEvent::noteOn (0, 60, 1, 0, Source::Host).slot(), 0);
    CHECK_EQ (MidiEvent::noteOn (15, 60, 1, 0, Source::Host).slot(), 15);
    CHECK_EQ (MidiEvent::noteOn (0, 60, 1, 0, Source::File).slot(), 16);
    CHECK_EQ (MidiEvent::noteOn (2, 60, 1, 0, Source::Device).slot(), 34);
}

// ----------------------------------------------------------------------------- MidiEventBuffer

TEST_CASE ("MidiEventBuffer: stable sort keeps order of equal offsets")
{
    MidiEventBuffer buf (16);
    buf.add (MidiEvent::noteOn (0, 60, 100, 10));
    buf.add (MidiEvent::noteOff (0, 60, 5));        // out of order
    buf.add (MidiEvent::noteOn (0, 60, 90, 5));     // same offset, must stay after the note-off
    buf.add (MidiEvent::noteOn (0, 62, 90, 0));
    buf.sortStable();

    REQUIRE (buf.size() == 4);
    CHECK_EQ (buf[0].sampleOffset, 0);
    CHECK_EQ (buf[1].sampleOffset, 5);
    CHECK (buf[1].isNoteOff());
    CHECK_EQ (buf[2].sampleOffset, 5);
    CHECK (buf[2].isNoteOn());
    CHECK_EQ (buf[3].sampleOffset, 10);
}

TEST_CASE ("MidiEventBuffer: capacity is never exceeded")
{
    MidiEventBuffer buf (4);
    for (int i = 0; i < 10; ++i)
        buf.add (MidiEvent::noteOn (0, 60 + i, 100, i));
    CHECK_EQ (buf.size(), 4);
    CHECK_EQ (buf.droppedCount(), 6);
    buf.clear();
    CHECK_EQ (buf.size(), 0);
    CHECK_EQ (buf.capacity(), 4);
}

// ----------------------------------------------------------------------------- NoteStateTracker

TEST_CASE ("NoteStateTracker: note on/off")
{
    NoteStateTracker t;
    t.handleEvent (on (60));
    t.handleEvent (on (64));
    t.handleEvent (on (67));
    CHECK (t.consumeChanged());
    CHECK ((notesOf (t.getSoundingNotes()) == std::vector<int> { 60, 64, 67 }));

    t.handleEvent (off (64));
    CHECK ((notesOf (t.getSoundingNotes()) == std::vector<int> { 60, 67 }));
    CHECK (t.consumeChanged());
    CHECK (! t.consumeChanged());

    t.handleEvent (off (99));   // never pressed: no change
    CHECK (! t.consumeChanged());
}

TEST_CASE ("NoteStateTracker: sustain pedal holds and releases notes")
{
    NoteStateTracker t;
    t.handleEvent (pedal (true));
    t.handleEvent (on (60));
    t.handleEvent (off (60));
    CHECK (t.getSoundingNotes().test (60));     // sustained

    t.handleEvent (on (64));
    t.handleEvent (pedal (false));
    CHECK (! t.getSoundingNotes().test (60));   // released by pedal-up
    CHECK (t.getSoundingNotes().test (64));     // still physically held
}

TEST_CASE ("NoteStateTracker: re-strike under pedal cancels pending release")
{
    NoteStateTracker t;
    t.handleEvent (pedal (true));
    t.handleEvent (on (60));
    t.handleEvent (off (60));
    t.handleEvent (on (60));       // struck again while sustained
    t.handleEvent (pedal (false));
    CHECK (t.getSoundingNotes().test (60));   // key is down
    t.handleEvent (off (60));
    CHECK (! t.getSoundingNotes().any());
}

TEST_CASE ("NoteStateTracker: channels are isolated")
{
    NoteStateTracker t;
    t.handleEvent (on (60, 0));
    t.handleEvent (on (60, 1));
    t.handleEvent (off (60, 1));
    CHECK (t.getSoundingNotes().test (60));   // still held on channel 1 (index 0)

    t.handleEvent (pedal (true, 2));
    t.handleEvent (on (62, 3));
    t.handleEvent (off (62, 3));               // pedal is on another channel
    CHECK (! t.getSoundingNotes().test (62));
}

TEST_CASE ("NoteStateTracker: sources are isolated")
{
    NoteStateTracker t;
    t.handleEvent (on (60, 0, Source::Host));
    t.handleEvent (on (60, 0, Source::File));
    t.handleEvent (off (60, 0, Source::File));
    CHECK (t.getSoundingNotes().test (60));
    t.handleEvent (off (60, 0, Source::Host));
    CHECK (! t.getSoundingNotes().test (60));
}

TEST_CASE ("NoteStateTracker: CC123 / CC120 clear their slot including pedal")
{
    NoteStateTracker t;
    t.handleEvent (pedal (true));
    t.handleEvent (on (60));
    t.handleEvent (off (60));
    t.handleEvent (on (64));
    t.handleEvent (on (67, 5));
    t.handleEvent (MidiEvent::controller (0, 123, 0));
    CHECK ((notesOf (t.getSoundingNotes()) == std::vector<int> { 67 }));
    CHECK (! t.isSustainDown (0));

    t.handleEvent (MidiEvent::controller (5, 120, 0));
    CHECK (! t.getSoundingNotes().any());
}

TEST_CASE ("NoteStateTracker: duplicate note-on needs only one note-off")
{
    NoteStateTracker t;
    t.handleEvent (on (60));
    t.handleEvent (on (60));
    t.handleEvent (off (60));
    CHECK (! t.getSoundingNotes().any());
}

TEST_CASE ("NoteStateTracker: reset clears and flags change")
{
    NoteStateTracker t;
    t.handleEvent (on (60));
    t.consumeChanged();
    t.reset();
    CHECK (t.consumeChanged());
    CHECK (! t.getSoundingNotes().any());
    t.reset();
    CHECK (! t.consumeChanged());
}

TEST_CASE ("NoteStateTracker: filtered view applies to notes already sounding")
{
    NoteStateTracker t;
    t.handleEvent (on (60, 0, Source::Host));
    t.handleEvent (on (64, 1, Source::Host));
    t.handleEvent (pedal (true, 0, Source::File));
    t.handleEvent (on (67, 0, Source::File));
    t.handleEvent (off (67, 0, Source::File));   // sustained by the file's pedal
    t.handleEvent (on (71, 3, Source::Device));

    MidiFilter all;
    CHECK ((notesOf (t.getSoundingNotes (all)) == std::vector<int> { 60, 64, 67, 71 }));
    CHECK (t.getSoundingNotes (all) == t.getSoundingNotes());

    MidiFilter fileOnly;
    fileOnly.sourceMask = MidiFilter::kFile;
    CHECK ((notesOf (t.getSoundingNotes (fileOnly)) == std::vector<int> { 67 }));

    MidiFilter hostCh2;
    hostCh2.sourceMask = MidiFilter::kHost;
    hostCh2.channel = 2;
    CHECK ((notesOf (t.getSoundingNotes (hostCh2)) == std::vector<int> { 64 }));

    MidiFilter deviceCh1;
    deviceCh1.sourceMask = MidiFilter::kDevice;
    deviceCh1.channel = 1;
    CHECK (! t.getSoundingNotes (deviceCh1).any());
}

TEST_CASE ("MidiFilter: source mask and channel")
{
    MidiFilter f;
    CHECK (f.passes (on (60, 9, Source::Device)));

    f.sourceMask = MidiFilter::kFile;
    CHECK (! f.passes (on (60, 0, Source::Host)));
    CHECK (f.passes (on (60, 0, Source::File)));

    f.sourceMask = MidiFilter::kAll;
    f.channel = 2;   // MIDI channel 2 = index 1
    CHECK (f.passes (on (60, 1)));
    CHECK (! f.passes (on (60, 0)));
}

// ----------------------------------------------------------------------------- NoteMask

TEST_CASE ("NoteMask: set/test/count/forEach across both words")
{
    NoteMask m;
    m.set (0); m.set (63); m.set (64); m.set (127); m.set (200); m.set (-1);
    CHECK_EQ (m.count(), 4);
    CHECK ((notesOf (m) == std::vector<int> { 0, 63, 64, 127 }));
    CHECK (m.toBitset().test (127));
    m.reset (63);
    CHECK (! m.test (63));
}

// ----------------------------------------------------------------------------- Cross-thread primitives

TEST_CASE ("NoteStatePublisher: readers never observe torn masks")
{
    NoteStatePublisher pub;
    std::atomic<bool> stop { false };
    std::atomic<int> torn { 0 };

    // Writer alternates between two masks whose words must always match each other.
    std::thread writer ([&] {
        NoteMask a, b;
        a.words[0] = a.words[1] = 0x5555555555555555ull;
        b.words[0] = b.words[1] = 0xAAAAAAAAAAAAAAAAull;
        for (int i = 0; i < 200000; ++i)
            pub.publish ((i & 1) ? a : b);
        stop = true;
    });

    while (! stop)
    {
        const auto m = pub.read();
        if (m.words[0] != m.words[1])
            ++torn;
    }
    writer.join();

    CHECK_EQ (torn.load(), 0);
    CHECK_EQ (pub.version(), 200000u);
}

TEST_CASE ("SpscQueue: FIFO order, full detection and threaded transfer")
{
    SpscQueue<int, 8> q;
    for (int i = 0; i < 7; ++i)
        CHECK (q.push (i));
    CHECK (! q.push (99));                 // full (one slot reserved)
    CHECK_EQ (q.droppedCount(), size_t (1));

    int v = -1;
    for (int i = 0; i < 7; ++i)
    {
        REQUIRE (q.pop (v));
        CHECK_EQ (v, i);
    }
    CHECK (! q.pop (v));

    SpscQueue<int, 1024> big;
    constexpr int N = 100000;
    std::thread producer ([&] {
        for (int i = 0; i < N; ++i)
            while (! big.push (i)) std::this_thread::yield();
    });

    int expected = 0;
    bool inOrder = true;
    while (expected < N)
    {
        int x;
        if (big.pop (x))
        {
            if (x != expected) inOrder = false;
            ++expected;
        }
    }
    producer.join();
    CHECK (inOrder);
}

namespace {
struct Tracked
{
    static inline int alive = 0;
    int value;
    explicit Tracked (int v) : value (v) { ++alive; }
    ~Tracked() { --alive; }
};
} // namespace

TEST_CASE ("RealtimeHandoff: post, adopt, retire and collect")
{
    {
        RealtimeHandoff<Tracked> h;
        CHECK (h.get() == nullptr);
        CHECK (! h.update());

        h.post (std::make_unique<Tracked> (1));
        CHECK (h.update());
        REQUIRE (h.get() != nullptr);
        CHECK_EQ (h.get()->value, 1);

        h.post (std::make_unique<Tracked> (2));
        CHECK (h.update());                 // 1 is retired
        CHECK_EQ (h.get()->value, 2);

        CHECK_EQ (Tracked::alive, 2);       // 2 current + 1 retired (audio thread never deletes)

        h.post (std::make_unique<Tracked> (3));   // post() collects the retired object first
        CHECK_EQ (Tracked::alive, 2);       // 2 current + 3 pending
        CHECK (h.update());
        CHECK_EQ (h.get()->value, 3);

        h.collectGarbage();
        CHECK_EQ (Tracked::alive, 1);

        // Replacing an unconsumed pending object deletes it on the posting thread
        h.post (std::make_unique<Tracked> (4));
        h.post (std::make_unique<Tracked> (5));
        CHECK_EQ (Tracked::alive, 2);       // 3 current + 5 pending
    }
    CHECK_EQ (Tracked::alive, 0);
}

TEST_CASE ("RealtimeHandoff: concurrent post/update never leaks or double-frees")
{
    {
        RealtimeHandoff<Tracked> h;
        std::atomic<bool> done { false };
        std::thread audio ([&] {
            long sum = 0;
            while (! done)
            {
                h.update();
                if (auto* p = h.get())
                    sum += p->value;   // touch the object
            }
            (void) sum;
        });

        for (int i = 0; i < 20000; ++i)
        {
            h.post (std::make_unique<Tracked> (i));
            if ((i & 7) == 0)
                h.collectGarbage();
        }
        done = true;
        audio.join();
        h.collectGarbage();
        CHECK (Tracked::alive >= 1);
        CHECK (Tracked::alive <= 3);
    }
    CHECK_EQ (Tracked::alive, 0);
}

// ----------------------------------------------------------------------------- ChordAnalyzer

TEST_CASE ("ChordAnalyzer: matches ChordDetector and caches")
{
    ChordDetection::ChordAnalyzer analyzer;
    ChordDetection::ChordDetector reference;

    std::bitset<128> notes;
    notes.set (60); notes.set (64); notes.set (67); notes.set (71);

    CHECK (analyzer.update (notes));
    REQUIRE (analyzer.getChord() != nullptr);
    auto ref = reference.detectChord ({ 60, 64, 67, 71 });
    REQUIRE (ref != nullptr);
    CHECK_EQ (analyzer.getChord()->chordName, ref->chordName);
    CHECK ((analyzer.getNotes() == std::vector<int> { 60, 64, 67, 71 }));

    auto first = analyzer.getChord();
    CHECK (! analyzer.update (notes));                 // unchanged → no re-detection
    CHECK (analyzer.getChord() == first);
}

TEST_CASE ("ChordAnalyzer: minimum notes and clear")
{
    ChordDetection::ChordAnalyzer analyzer;
    std::bitset<128> notes;
    notes.set (60);
    analyzer.update (notes);
    CHECK (analyzer.getChord() == nullptr);

    notes.set (64); notes.set (67);
    analyzer.update (notes);
    CHECK (analyzer.getChord() != nullptr);

    analyzer.setMinimumNotes (4);
    CHECK (analyzer.getChord() == nullptr);
    analyzer.setMinimumNotes (3);
    CHECK (analyzer.getChord() != nullptr);

    analyzer.clear();
    CHECK (analyzer.getChord() == nullptr);
    CHECK (analyzer.getNotes().empty());
}

TEST_CASE ("Pipeline: tracker → publisher → analyzer gives the sustained chord")
{
    NoteStateTracker tracker;
    NoteStatePublisher pub;
    ChordDetection::ChordAnalyzer analyzer;

    tracker.handleEvent (pedal (true));
    for (int n : { 57, 60, 64 })
    {
        tracker.handleEvent (on (n));
        tracker.handleEvent (off (n));
    }
    if (tracker.consumeChanged())
        pub.publish (tracker.getSoundingNotes());

    analyzer.update (pub.read().toBitset());
    REQUIRE (analyzer.getChord() != nullptr);
    CHECK_EQ (analyzer.getChord()->chordName, std::string ("Am"));
}
