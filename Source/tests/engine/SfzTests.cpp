// Tests for SFZ playback through sfizz (SfzPlayer inside SoundEngine).
// A sine WAV and a small .sfz file are generated in a temp folder.

#include "TestFramework.h"
#include "sound_engine/SoundEngine.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using Sound::SoundEngine;
namespace fs = std::filesystem;

namespace {

constexpr double kSr = 48000.0;
constexpr int kBlock = 256;
constexpr int kGrandSfz = 12, kCustomSfz = 14;

void writeLE (std::ofstream& f, uint32_t v, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        f.put (static_cast<char> ((v >> (8 * i)) & 0xFF));
}

/** 16-bit mono WAV containing a sine at `freq`. */
void writeSineWav (const fs::path& path, double freq, double seconds, int sampleRate = 48000)
{
    const auto frames = static_cast<uint32_t> (seconds * sampleRate);
    std::ofstream f (path, std::ios::binary);
    f.write ("RIFF", 4); writeLE (f, 36 + frames * 2, 4); f.write ("WAVE", 4);
    f.write ("fmt ", 4); writeLE (f, 16, 4); writeLE (f, 1, 2); writeLE (f, 1, 2);
    writeLE (f, static_cast<uint32_t> (sampleRate), 4); writeLE (f, static_cast<uint32_t> (sampleRate * 2), 4);
    writeLE (f, 2, 2); writeLE (f, 16, 2);
    f.write ("data", 4); writeLE (f, frames * 2, 4);
    for (uint32_t i = 0; i < frames; ++i)
    {
        const double s = 0.5 * std::sin (2.0 * 3.14159265358979323846 * freq * i / sampleRate);
        writeLE (f, static_cast<uint32_t> (static_cast<int16_t> (s * 32767.0)) & 0xFFFF, 2);
    }
}

struct TempInstrument
{
    fs::path dir;
    fs::path sfz;

    TempInstrument()
    {
        dir = fs::temp_directory_path() / ("mcd_sfz_test_" + std::to_string (std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories (dir / "samples");
        writeSineWav (dir / "samples" / "a4.wav", 440.0, 2.0);
        sfz = dir / "test.sfz";
        std::ofstream f (sfz);
        f << "<control> default_path=samples/\n"
             "<global> ampeg_release=0.05\n"
             "<region> sample=a4.wav pitch_keycenter=69 lokey=0 hikey=127\n";
    }
    ~TempInstrument()
    {
        std::error_code ec;
        fs::remove_all (dir, ec);
    }
};

struct Rig
{
    SoundEngine engine;
    std::vector<float> l = std::vector<float> (kBlock), r = std::vector<float> (kBlock);

    Rig()
    {
        engine.prepare (kSr, kBlock);
        engine.setReverbMix (0.0f);
        engine.setNonRealtime (true);   // synchronous sample streaming → deterministic tests
    }

    /** Renders `blocks` blocks; events go into the first block. Returns all left samples. */
    std::vector<float> run (int blocks, std::vector<Midi::MidiEvent> events = {})
    {
        std::vector<float> out;
        for (int b = 0; b < blocks; ++b)
        {
            engine.process (b == 0 ? events.data() : nullptr, b == 0 ? static_cast<int> (events.size()) : 0,
                            l.data(), r.data(), kBlock);
            out.insert (out.end(), l.begin(), l.end());
        }
        return out;
    }
};

float peak (const std::vector<float>& x, size_t from = 0, size_t to = SIZE_MAX)
{
    float p = 0.0f;
    for (size_t i = from; i < std::min (to, x.size()); ++i)
        p = std::max (p, std::abs (x[i]));
    return p;
}

double zeroCrossingFrequency (const std::vector<float>& x, size_t from, size_t count)
{
    int crossings = 0;
    for (size_t i = from + 1; i < from + count && i < x.size(); ++i)
        if ((x[i - 1] < 0.0f) != (x[i] < 0.0f))
            ++crossings;
    return crossings / 2.0 / (static_cast<double> (count) / kSr);
}

} // namespace

TEST_CASE ("SFZ: sound list exposes SFZ slots")
{
    CHECK_EQ (SoundEngine::getNumSounds(), 15);
    CHECK_EQ (std::string (SoundEngine::getSoundName (kGrandSfz)), std::string ("Grand Piano (SFZ)"));
    CHECK_EQ (std::string (SoundEngine::getSoundName (13)), std::string ("Electric Piano (SFZ)"));
    CHECK_EQ (std::string (SoundEngine::getSoundName (kCustomSfz)), std::string ("Custom SFZ"));
    CHECK_EQ (SoundEngine::getSfzSlot (kGrandSfz), 0);
    CHECK_EQ (SoundEngine::getSfzSlot (kCustomSfz), 2);
    CHECK_EQ (SoundEngine::getSfzSlot (0), -1);
    CHECK_EQ (SoundEngine::getSoundFontSlot (kGrandSfz), -1);
}

TEST_CASE ("SFZ: unsupported build or missing file fails gracefully")
{
    Rig rig;
    std::string error;
    CHECK (! rig.engine.loadSfz (2, "Z:/definitely/missing/file.sfz", error));
    CHECK (! error.empty());
    CHECK (! rig.engine.isSfzLoaded (2));
    CHECK (! rig.engine.loadSfz (7, "x.sfz", error));   // invalid slot
}

TEST_CASE ("SFZ: loads, plays at the right pitch, releases and unloads")
{
    if (! SoundEngine::isSfzSupported())
    {
        std::cout << "    (skipped: built without sfizz)" << std::endl;
        return;
    }

    TempInstrument inst;
    Rig rig;
    std::string error;
    REQUIRE (rig.engine.loadSfz (2, inst.sfz.u8string(), error));
    CHECK (rig.engine.isSfzLoaded (2));

    rig.engine.setSound (kCustomSfz);
    auto out = rig.run (40, { Midi::MidiEvent::noteOn (0, 69, 110, 0) });
    CHECK (peak (out) > 0.01f);
    CHECK (peak (out) <= 1.0f);
    CHECK_NEAR (zeroCrossingFrequency (out, 2048, 4096), 440.0, 6.0);

    // An octave down: the sample is transposed
    rig.run (60, { Midi::MidiEvent::noteOff (0, 69, 0) });
    out = rig.run (40, { Midi::MidiEvent::noteOn (0, 57, 110, 0) });
    CHECK_NEAR (zeroCrossingFrequency (out, 2048, 4096), 220.0, 4.0);

    // Release: decays to silence
    rig.run (1, { Midi::MidiEvent::noteOff (0, 57, 0) });
    out = rig.run (100);
    CHECK (peak (out, out.size() - kBlock) < 1.0e-4f);

    // Unload: the slot plays its synth fallback instead
    rig.engine.unloadSfz (2);
    CHECK (! rig.engine.isSfzLoaded (2));
    out = rig.run (20, { Midi::MidiEvent::noteOn (0, 69, 110, 0) });
    CHECK (peak (out) > 0.01f);
}

TEST_CASE ("SFZ: sustain pedal is forwarded")
{
    if (! SoundEngine::isSfzSupported())
        return;

    TempInstrument inst;
    Rig rig;
    std::string error;
    REQUIRE (rig.engine.loadSfz (2, inst.sfz.u8string(), error));
    rig.engine.setSound (kCustomSfz);

    rig.run (4, { Midi::MidiEvent::controller (0, 64, 127, 0), Midi::MidiEvent::noteOn (0, 69, 110, 0) });
    rig.run (4, { Midi::MidiEvent::noteOff (0, 69, 0) });
    auto held = rig.run (20);
    CHECK (peak (held, held.size() - kBlock) > 0.01f);   // still sounding: pedal down

    rig.run (1, { Midi::MidiEvent::controller (0, 64, 0, 0) });
    auto released = rig.run (60);
    CHECK (peak (released, released.size() - kBlock) < 1.0e-4f);
}

TEST_CASE ("SFZ: falls back to the synth while empty, and loading during playback is safe")
{
    Rig rig;
    rig.engine.setSound (kGrandSfz);   // slot 0 is empty → synth fallback
    auto out = rig.run (20, { Midi::MidiEvent::noteOn (0, 60, 100, 0) });
    CHECK (peak (out) > 0.01f);
    rig.run (1, { Midi::MidiEvent::noteOff (0, 60, 0) });

    if (! SoundEngine::isSfzSupported())
        return;

    TempInstrument inst;
    std::atomic<bool> done { false };
    std::atomic<int> loads { 0 };
    std::thread loader ([&] {
        std::string error;
        for (int i = 0; i < 20; ++i)
        {
            if (rig.engine.loadSfz (0, inst.sfz.u8string(), error))
                ++loads;
            if (i % 3 == 0)
                rig.engine.unloadSfz (0);
        }
        done = true;
    });

    bool finite = true;
    int note = 48;
    while (! done)
    {
        auto block = rig.run (1, { Midi::MidiEvent::noteOn (0, note, 90, 0), Midi::MidiEvent::noteOff (0, note - 1, 0) });
        for (float v : block)
            finite = finite && std::isfinite (v) && std::abs (v) <= 1.0f;
        note = note >= 84 ? 48 : note + 1;
    }
    loader.join();

    CHECK (finite);
    CHECK_EQ (loads.load(), 20);
}
