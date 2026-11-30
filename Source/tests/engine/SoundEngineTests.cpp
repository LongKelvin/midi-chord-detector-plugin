// Tests for Sound::SoundEngine and the built-in instruments.

#include "TestFramework.h"
#include "sound_engine/SoundEngine.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using Midi::MidiEvent;

namespace {

struct TimedEvent
{
    int64_t time;      // absolute sample position
    MidiEvent event;
};

struct Rendered
{
    std::vector<float> left, right;

    float peak (size_t from = 0, size_t to = SIZE_MAX) const
    {
        to = std::min (to, left.size());
        float p = 0.0f;
        for (size_t i = from; i < to; ++i)
            p = std::max (p, std::max (std::abs (left[i]), std::abs (right[i])));
        return p;
    }

    double rms (size_t from, size_t to) const
    {
        to = std::min (to, left.size());
        double s = 0.0;
        for (size_t i = from; i < to; ++i)
            s += 0.5 * (double (left[i]) * left[i] + double (right[i]) * right[i]);
        return to > from ? std::sqrt (s / double (to - from)) : 0.0;
    }

    bool allFinite() const
    {
        for (size_t i = 0; i < left.size(); ++i)
            if (! std::isfinite (left[i]) || ! std::isfinite (right[i]))
                return false;
        return true;
    }
};

/** Renders `totalSamples` in blocks, delivering events (sorted by time) at their sample offsets. */
Rendered render (Sound::SoundEngine& engine, std::vector<TimedEvent> events, int64_t totalSamples, int blockSize)
{
    std::stable_sort (events.begin(), events.end(), [] (const TimedEvent& a, const TimedEvent& b) { return a.time < b.time; });

    Rendered out;
    out.left.resize (static_cast<size_t> (totalSamples));
    out.right.resize (static_cast<size_t> (totalSamples));

    std::vector<MidiEvent> blockEvents;
    size_t next = 0;
    for (int64_t start = 0; start < totalSamples; start += blockSize)
    {
        const int n = static_cast<int> (std::min<int64_t> (blockSize, totalSamples - start));
        blockEvents.clear();
        while (next < events.size() && events[next].time < start + n)
        {
            MidiEvent e = events[next].event;
            e.sampleOffset = static_cast<int32_t> (events[next].time - start);
            blockEvents.push_back (e);
            ++next;
        }
        engine.process (blockEvents.data(), static_cast<int> (blockEvents.size()),
                        out.left.data() + start, out.right.data() + start, n);
    }
    return out;
}

std::unique_ptr<Sound::SoundEngine> makeEngine (double sr = 48000.0, int block = 512, int sound = 4, float reverb = 0.0f)
{
    auto engine = std::make_unique<Sound::SoundEngine>();
    engine->prepare (sr, block);
    engine->setSound (sound);
    engine->setVolumeDb (0.0f);
    engine->setReverbMix (reverb);
    engine->setEnabled (true);
    return engine;
}

TimedEvent on (int64_t t, int note, int vel = 100, int ch = 0) { return { t, MidiEvent::noteOn (ch, note, vel) }; }
TimedEvent off (int64_t t, int note, int ch = 0) { return { t, MidiEvent::noteOff (ch, note) }; }
TimedEvent cc (int64_t t, int num, int val, int ch = 0) { return { t, MidiEvent::controller (ch, num, val) }; }

/** Magnitude of the Goertzel/DFT bin at `freq` over [from, from+len) of the left channel. */
double toneMagnitude (const std::vector<float>& x, size_t from, size_t len, double freq, double sr)
{
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < len; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * double (i) / double (len));   // Hann
        const double ph = 2.0 * 3.14159265358979 * freq * double (i) / sr;
        re += w * x[from + i] * std::cos (ph);
        im -= w * x[from + i] * std::sin (ph);
    }
    return std::sqrt (re * re + im * im);
}

double dominantFrequency (const std::vector<float>& x, size_t from, size_t len, double lo, double hi, double sr)
{
    double best = lo, bestMag = -1.0;
    for (double f = lo; f <= hi; f += 0.5)
    {
        const double m = toneMagnitude (x, from, len, f, sr);
        if (m > bestMag) { bestMag = m; best = f; }
    }
    return best;
}

constexpr double kSR = 48000.0;
constexpr int64_t S (double seconds) { return static_cast<int64_t> (seconds * kSR); }

} // namespace

TEST_CASE ("SoundEngine: sound list is fixed and named")
{
    const char* expected[] = { "Grand Piano (SF2)", "Upright Piano (SF2)", "Electric Piano (SF2)", "Custom SoundFont",
                               "Synth Concert Grand", "Synth Bright Grand", "Synth Mellow Grand", "Synth Upright Piano",
                               "Synth Classic Tine EP", "Synth Suitcase Tremolo EP", "Synth Bright FM EP", "Synth Reed EP",
                               "Grand Piano (SFZ)", "Electric Piano (SFZ)", "Custom SFZ" };
    CHECK_EQ (Sound::SoundEngine::getNumSounds(), 15);
    for (int i = 0; i < 15; ++i)
        CHECK_EQ (std::string (Sound::SoundEngine::getSoundName (i)), std::string (expected[i]));
    CHECK_EQ (std::string (Sound::SoundEngine::getSoundName (15)), std::string (""));
    CHECK_EQ (Sound::SoundEngine::getDefaultSound(), 0);

    for (int i = 0; i < 4; ++i)
        CHECK_EQ (Sound::SoundEngine::getSoundFontSlot (i), i);
    for (int i = 4; i < 12; ++i)
        CHECK_EQ (Sound::SoundEngine::getSoundFontSlot (i), -1);
    CHECK_EQ (Sound::SoundEngine::getSoundFontSlot (-1), -1);
}

TEST_CASE ("SoundEngine: note-on produces signal for every sound")
{
    for (int s = 0; s < Sound::SoundEngine::getNumSounds(); ++s)
    {
        auto engine = makeEngine (kSR, 512, s);
        auto out = render (*engine, { on (0, 60, 100) }, S (0.3), 512);
        CHECK (out.rms (0, out.left.size()) > 1.0e-3);
        CHECK (engine->getActiveVoiceCount() == 1);
    }
}

TEST_CASE ("SoundEngine: note-off decays to silence")
{
    for (int s : { 4, 8 })
    {
        auto engine = makeEngine (kSR, 512, s);
        auto out = render (*engine, { on (0, 60, 100), off (S (0.5), 60) }, S (3.5), 512);
        CHECK_EQ (engine->getActiveVoiceCount(), 0);
        CHECK (engine->isSilent());
        CHECK (out.peak (static_cast<size_t> (S (3.0))) < 1.0e-4f);
        CHECK (out.peak (0, static_cast<size_t> (S (0.5))) > 1.0e-2f);
    }
}

TEST_CASE ("SoundEngine: sustain pedal holds notes until pedal up")
{
    auto engine = makeEngine();
    auto out = render (*engine, { cc (0, 64, 127), on (10, 60, 100), off (S (0.1), 60) }, S (1.5), 512);
    CHECK_EQ (engine->getActiveVoiceCount(), 1);
    CHECK (out.rms (static_cast<size_t> (S (1.3)), static_cast<size_t> (S (1.5))) > 1.0e-3);

    auto tail = render (*engine, { cc (0, 64, 0) }, S (3.0), 512);
    CHECK_EQ (engine->getActiveVoiceCount(), 0);
    CHECK (tail.peak (static_cast<size_t> (S (2.5))) < 1.0e-4f);
}

TEST_CASE ("SoundEngine: note onset is sample-accurate")
{
    for (int s : { 4, 8 })
    {
        auto engine = makeEngine (kSR, 512, s);
        auto out = render (*engine, { on (300, 64, 110) }, 512, 512);
        CHECK_EQ (out.peak (0, 300), 0.0f);
        CHECK (out.peak (300, 340) > 1.0e-4f);
    }
}

TEST_CASE ("SoundEngine: fff 10-note chords stay finite and below full scale")
{
    const int chord[] = { 36, 43, 48, 52, 55, 60, 64, 67, 72, 76 };
    for (int s = 0; s < Sound::SoundEngine::getNumSounds(); ++s)
    {
        auto engine = makeEngine (kSR, 512, s, 0.4f);
        std::vector<TimedEvent> ev;
        for (int n : chord)
            ev.push_back (on (0, n, 127));
        auto out = render (*engine, ev, S (2.0), 512);
        CHECK (out.allFinite());
        CHECK (out.peak() <= 1.0f);
        CHECK (out.peak() > 0.05f);
    }
}

TEST_CASE ("SoundEngine: disabled engine ignores note-ons but finishes tails")
{
    auto engine = makeEngine();
    engine->setEnabled (false);
    auto silent = render (*engine, { on (0, 60, 100) }, S (0.2), 512);
    CHECK_EQ (silent.peak(), 0.0f);
    CHECK_EQ (engine->getActiveVoiceCount(), 0);
    render (*engine, { off (0, 60) }, 512, 512);

    engine->setEnabled (true);
    render (*engine, { on (0, 60, 100) }, S (0.2), 512);
    engine->setEnabled (false);              // releases the held note, no hard cut
    auto tail = render (*engine, {}, S (0.05), 512);
    CHECK (tail.peak (0, 64) > 1.0e-3f);    // still sounding right after disabling

    auto later = render (*engine, { on (0, 72, 100) }, S (3.0), 512);
    CHECK_EQ (engine->getActiveVoiceCount(), 0);
    CHECK (engine->isSilent());
    CHECK (later.peak (static_cast<size_t> (S (2.5))) == 0.0f);
}

TEST_CASE ("SoundEngine: switching sound keeps previous tails")
{
    auto engine = makeEngine (kSR, 512, 4);
    render (*engine, { on (0, 48, 100) }, S (0.1), 512);
    engine->setSound (8);
    render (*engine, { on (0, 72, 100) }, S (0.1), 512);
    CHECK_EQ (engine->getActiveVoiceCount(), 2);

    // Note-off reaches the piano voice even though the EP is selected now.
    render (*engine, { off (0, 48), off (0, 72) }, S (3.0), 512);
    CHECK_EQ (engine->getActiveVoiceCount(), 0);
}

TEST_CASE ("SoundEngine: reset silences immediately")
{
    auto engine = makeEngine (kSR, 512, 4, 0.5f);
    render (*engine, { on (0, 60, 120), on (0, 64, 120) }, S (0.2), 512);
    engine->reset();
    auto out = render (*engine, {}, 1024, 512);
    CHECK_EQ (out.peak(), 0.0f);
    CHECK_EQ (engine->getActiveVoiceCount(), 0);
}

TEST_CASE ("SoundEngine: all-notes-off and all-sound-off controllers")
{
    auto engine = makeEngine();
    render (*engine, { cc (0, 64, 127), on (0, 60), on (0, 64), off (100, 60), off (100, 64) }, S (0.1), 512);
    CHECK_EQ (engine->getActiveVoiceCount(), 2);
    render (*engine, { cc (0, 123, 0) }, S (2.0), 512);
    CHECK_EQ (engine->getActiveVoiceCount(), 0);

    render (*engine, { on (0, 60) }, S (0.1), 512);
    render (*engine, { cc (0, 120, 0) }, S (0.05), 512);
    CHECK_EQ (engine->getActiveVoiceCount(), 0);
}

TEST_CASE ("SoundEngine: block sizes and sample rates")
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        Rendered reference;
        for (int block : { 512, 1, 7, 64, 333 })
        {
            auto engine = makeEngine (sr, 512, 4, 0.2f);
            const auto len = static_cast<int64_t> (0.25 * sr);
            auto out = render (*engine, { on (0, 60, 100), on (static_cast<int64_t> (0.1 * sr), 67, 90) }, len, block);
            CHECK (out.allFinite());
            CHECK (out.rms (0, out.left.size()) > 1.0e-3);

            if (block == 512)
                reference = out;
            else
            {
                float maxDiff = 0.0f;
                for (size_t i = 0; i < out.left.size(); ++i)
                    maxDiff = std::max (maxDiff, std::abs (out.left[i] - reference.left[i]));
                CHECK (maxDiff < 1.0e-3f);
            }
        }
    }
}

TEST_CASE ("SoundEngine: pitch of A4 is 440 Hz (piano and EP)")
{
    for (int s : { 4, 8 })
    {
        auto engine = makeEngine (kSR, 512, s);
        auto out = render (*engine, { on (0, 69, 90) }, S (0.8), 512);
        const double f = dominantFrequency (out.left, static_cast<size_t> (S (0.2)), static_cast<size_t> (S (0.5)), 300.0, 600.0, kSR);
        CHECK_NEAR (f, 440.0, 2.0);
    }
}

TEST_CASE ("SoundEngine: louder velocity is louder")
{
    for (int s : { 4, 8 })
    {
        double prev = 0.0;
        for (int vel : { 20, 60, 100, 127 })
        {
            auto engine = makeEngine (kSR, 512, s);
            auto out = render (*engine, { on (0, 60, vel) }, S (0.3), 512);
            const double r = out.rms (0, out.left.size());
            CHECK (r > prev);
            prev = r;
        }
    }
}

TEST_CASE ("SoundEngine: full keyboard range at 44.1 kHz stays finite and bounded")
{
    for (int s = 0; s < Sound::SoundEngine::getNumSounds(); ++s)
    {
        auto engine = makeEngine (44100.0, 256, s, 0.2f);
        std::vector<TimedEvent> ev;
        for (int note = 0; note < 128; ++note)
        {
            const auto t = static_cast<int64_t> (note) * 400;
            ev.push_back (on (t, note, 127));
            ev.push_back (off (t + 300, note));
        }
        auto out = render (*engine, ev, 128 * 400 + 44100, 256);
        CHECK (out.allFinite());
        CHECK (out.peak() <= 1.0f);
    }
}
