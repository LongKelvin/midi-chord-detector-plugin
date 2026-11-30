// RenderPresets — offline renderer + objective checks for the built-in sounds.
//
//   RenderPresets [outDir] [file.sf2 ...]
//
// For every sound: writes <outDir>/<index>_<name>.wav (48 kHz, 16-bit stereo)
// with single notes across the range at two velocities, a sustained Cmaj7
// chord and a fast repeated-note passage. Prints peak levels, CPU cost of 16
// held voices, piano fundamental T60s and spectral centroid vs. velocity.
// Depends only on Source/sound_engine and Source/midi/MidiEvent.h.

#include "sound_engine/SoundEngine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using Midi::MidiEvent;

namespace {

constexpr double kSR = 48000.0;
constexpr int kBlock = 256;
constexpr double kPi = 3.14159265358979323846;

struct TimedEvent
{
    int64_t time;
    MidiEvent event;
};

int64_t S (double seconds) { return static_cast<int64_t> (seconds * kSR); }

struct Stereo
{
    std::vector<float> l, r;
};

Stereo render (Sound::SoundEngine& engine, std::vector<TimedEvent> events, int64_t total)
{
    std::stable_sort (events.begin(), events.end(), [] (const TimedEvent& a, const TimedEvent& b) { return a.time < b.time; });
    Stereo out;
    out.l.resize (static_cast<size_t> (total));
    out.r.resize (static_cast<size_t> (total));
    std::vector<MidiEvent> block;
    size_t next = 0;
    for (int64_t start = 0; start < total; start += kBlock)
    {
        const int n = static_cast<int> (std::min<int64_t> (kBlock, total - start));
        block.clear();
        while (next < events.size() && events[next].time < start + n)
        {
            MidiEvent e = events[next].event;
            e.sampleOffset = static_cast<int32_t> (events[next].time - start);
            block.push_back (e);
            ++next;
        }
        engine.process (block.data(), static_cast<int> (block.size()), out.l.data() + start, out.r.data() + start, n);
    }
    return out;
}

void writeWav (const std::string& path, const Stereo& s)
{
    std::ofstream f (path, std::ios::binary);
    const uint32_t frames = static_cast<uint32_t> (s.l.size());
    const uint32_t dataBytes = frames * 4;
    auto u32 = [&f] (uint32_t v) { f.write (reinterpret_cast<const char*> (&v), 4); };
    auto u16 = [&f] (uint16_t v) { f.write (reinterpret_cast<const char*> (&v), 2); };
    f.write ("RIFF", 4); u32 (36 + dataBytes); f.write ("WAVE", 4);
    f.write ("fmt ", 4); u32 (16); u16 (1); u16 (2); u32 (48000); u32 (48000 * 4); u16 (4); u16 (16);
    f.write ("data", 4); u32 (dataBytes);
    for (uint32_t i = 0; i < frames; ++i)
        for (float x : { s.l[i], s.r[i] })
        {
            const auto v = static_cast<int16_t> (std::lround (std::clamp (x, -1.0f, 1.0f) * 32767.0f));
            f.write (reinterpret_cast<const char*> (&v), 2);
        }
}

float peakOf (const Stereo& s)
{
    float p = 0.0f;
    for (size_t i = 0; i < s.l.size(); ++i)
        p = std::max (p, std::max (std::abs (s.l[i]), std::abs (s.r[i])));
    return p;
}

double dB (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-12)); }

std::unique_ptr<Sound::SoundEngine> makeEngine (int sound, float reverb)
{
    auto e = std::make_unique<Sound::SoundEngine>();
    e->prepare (kSR, kBlock);
    e->setSound (sound);
    e->setVolumeDb (0.0f);
    e->setReverbMix (reverb);
    return e;
}

TimedEvent on (double t, int note, int vel) { return { S (t), MidiEvent::noteOn (0, note, vel) }; }
TimedEvent off (double t, int note) { return { S (t), MidiEvent::noteOff (0, note) }; }
TimedEvent pedal (double t, bool down) { return { S (t), MidiEvent::controller (0, 64, down ? 127 : 0) }; }

std::vector<TimedEvent> demoPhrase (double& length)
{
    std::vector<TimedEvent> ev;
    double t = 0.1;
    for (int note : { 28, 40, 52, 64, 76, 88, 100 })
    {
        ev.push_back (on (t, note, 45));        ev.push_back (off (t + 0.5, note));
        ev.push_back (on (t + 0.6, note, 112)); ev.push_back (off (t + 1.1, note));
        t += 1.25;
    }
    ev.push_back (pedal (t, true));
    for (int note : { 48, 55, 59, 64, 67, 71 })
    {
        ev.push_back (on (t, note, 92));
        ev.push_back (off (t + 0.3, note));
    }
    ev.push_back (pedal (t + 4.0, false));
    t += 4.5;
    for (int i = 0; i < 16; ++i)
    {
        const int vel = 70 + (i * 37) % 50;
        ev.push_back (on (t, 72 + (i % 2) * 7, vel));
        ev.push_back (off (t + 0.07, 72 + (i % 2) * 7));
        t += 0.1;
    }
    length = t + 3.0;
    return ev;
}

/** Hann-windowed DFT magnitude at freq. */
double tone (const std::vector<float>& x, size_t from, size_t len, double freq)
{
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < len && from + i < x.size(); ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * double (i) / double (len));
        const double ph = 2.0 * kPi * freq * double (i) / kSR;
        re += w * x[from + i] * std::cos (ph);
        im -= w * x[from + i] * std::sin (ph);
    }
    return std::sqrt (re * re + im * im);
}

/** Seconds until the fundamental's envelope stays 60 dB below its maximum. */
double measureT60 (int note, double seconds)
{
    auto e = makeEngine (4, 0.0f)   /* Synth Concert Grand */;
    auto out = render (*e, { on (0.0, note, 100) }, S (seconds));
    const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0);
    const double B = 5.0e-5 * std::exp (0.06 * (note - 21));
    const double f1 = f0 * std::sqrt (1.0 + B);
    const size_t win = static_cast<size_t> (std::max (0.05 * kSR, 8.0 * kSR / f1));
    const size_t hop = static_cast<size_t> (0.025 * kSR);

    std::vector<double> env;
    for (size_t pos = 0; pos + win < out.l.size(); pos += hop)
        env.push_back (tone (out.l, pos, win, f1));
    if (env.empty())
        return 0.0;
    const double mx = *std::max_element (env.begin(), env.end());
    size_t last = 0;
    for (size_t i = 0; i < env.size(); ++i)
        if (env[i] > mx * 1.0e-3)
            last = i;
    return double (last) * double (hop) / kSR;
}

/** Spectral centroid (Hz) of the first 200 ms of a note, from 0..12 kHz. */
double centroid (int sound, int note, int vel)
{
    auto e = makeEngine (sound, 0.0f);
    auto out = render (*e, { on (0.0, note, vel) }, S (0.2));
    const size_t len = 4096;
    double num = 0.0, den = 0.0;
    for (int bin = 1; bin < 1024; ++bin)
    {
        const double f = bin * kSR / double (len);
        const double m = tone (out.l, 0, len, f);
        num += f * m;
        den += m;
    }
    return den > 0.0 ? num / den : 0.0;
}

} // namespace

int main (int argc, char* argv[])
{
    const std::string outDir = argc > 1 ? argv[1] : "render_out";
    std::filesystem::create_directories (outDir);

    std::printf ("%-22s %10s %12s %12s %10s %10s\n", "sound", "demo pk", "ff6 dry pk", "ff6 rev pk", "CPU 16v", "x realtime");

    for (int s = 0; s < Sound::SoundEngine::getNumSounds(); ++s)
    {
        if (Sound::SoundEngine::getSoundFontSlot (s) >= 0)
            continue;   // SoundFont sounds are rendered below, per file
        const std::string name = Sound::SoundEngine::getSoundName (s);

        double len = 0.0;
        auto phrase = demoPhrase (len);
        auto demoEngine = makeEngine (s, 0.2f);
        auto demo = render (*demoEngine, phrase, S (len));

        std::string file = name;
        std::replace (file.begin(), file.end(), ' ', '_');
        writeWav (outDir + "/" + std::to_string (s) + "_" + file + ".wav", demo);

        std::vector<TimedEvent> chord;
        for (int n : { 48, 52, 55, 60, 64, 67 })
            chord.push_back (on (0.0, n, 127));
        auto dry = makeEngine (s, 0.0f);
        const float ffDry = peakOf (render (*dry, chord, S (1.0)));
        auto wet = makeEngine (s, 0.2f);
        const float ffWet = peakOf (render (*wet, chord, S (1.0)));
        // True (pre-safety-clip) peak: render 24 dB quieter and compensate.
        auto cal = makeEngine (s, 0.0f);
        cal->setVolumeDb (-24.0f);
        const double ffTrue = dB (peakOf (render (*cal, chord, S (1.0)))) + 24.0;
        std::printf ("  [calibration] %-22s ff6 true dry peak %6.1f dBFS\n", name.c_str(), ffTrue);

        // CPU: 16 held voices for 10 s.
        std::vector<TimedEvent> held;
        for (int i = 0; i < 16; ++i)
            held.push_back (on (0.0, 36 + i * 3, 100));
        auto cpuEngine = makeEngine (s, 0.2f);
        const auto t0 = std::chrono::steady_clock::now();
        render (*cpuEngine, held, S (10.0));
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();

        std::printf ("%-22s %8.1fdB %10.1fdB %10.1fdB %9.2f%% %10.0f\n",
                     name.c_str(), dB (peakOf (demo)), dB (ffDry), dB (ffWet), secs / 10.0 * 100.0, 10.0 / secs);
    }

    std::printf ("\nPiano (Concert Grand) fundamental T60 at velocity 100:\n");
    for (auto [note, label, secs] : { std::make_tuple (21, "A0", 40.0), std::make_tuple (60, "C4", 30.0),
                                      std::make_tuple (84, "C6", 15.0), std::make_tuple (108, "C8", 6.0) })
        std::printf ("  %-3s %6.2f s\n", label, measureT60 (note, secs));

    std::printf ("\nSpectral centroid of C4 (first 200 ms) vs velocity:\n");
    for (int s : { 4, 5, 6, 7, 8, 10 })
    {
        std::printf ("  %-22s", Sound::SoundEngine::getSoundName (s));
        for (int vel : { 30, 64, 100, 127 })
            std::printf ("  v%-3d %6.0f Hz", vel, centroid (s, 60, vel));
        std::printf ("\n");
    }

    // ------------------------------------------------------------ SoundFont files
    for (int argi = 2; argi < argc; ++argi)
    {
        const std::string path = argv[argi];
        std::printf ("\n=== SoundFont: %s\n", path.c_str());

        std::string error;
        const auto t0 = std::chrono::steady_clock::now();
        std::shared_ptr<const Sound::SoundFont> font (Sound::SoundFont::loadFromFile (path, error));
        const double loadMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        if (! font)
        {
            std::printf ("  load FAILED: %s\n", error.c_str());
            continue;
        }

        std::printf ("  name \"%s\", %d preset(s), load %.0f ms, memory %.1f MB\n", font->getName().c_str(),
                     font->getNumPresets(), loadMs, double (font->getMemoryBytes()) / (1024.0 * 1024.0));
        for (int p = 0; p < font->getNumPresets() && p < 20; ++p)
        {
            int regions = 0;
            font->getRegions (p, regions);
            std::printf ("    [%d] %03d:%03d %-24s %d region(s)\n", p, font->getPresetBank (p), font->getPresetProgram (p),
                         font->getPresetName (p).c_str(), regions);
        }

        auto makeSf = [&font] (float reverb) {
            auto e = makeEngine (3, reverb);   // "Custom SoundFont" → slot 3
            e->setSoundFont (3, font);
            return e;
        };

        double len = 0.0;
        auto demoEngine = makeSf (0.2f);
        auto sfPhrase = demoPhrase (len);   // must run before S (len) is evaluated
        auto demo = render (*demoEngine, sfPhrase, S (len));
        std::string stem = std::filesystem::path (path).stem().string();
        writeWav (outDir + "/sf2_" + stem + ".wav", demo);

        std::vector<TimedEvent> chord;
        for (int n : { 48, 52, 55, 60, 64, 67 })
            chord.push_back (on (0.0, n, 127));
        auto cal = makeSf (0.0f);
        cal->setVolumeDb (-24.0f);
        const double ffTrue = dB (peakOf (render (*cal, chord, S (1.0)))) + 24.0;

        std::vector<TimedEvent> held;
        for (int i = 0; i < 16; ++i)
            held.push_back (on (0.0, 36 + i * 3, 100));
        auto cpu = makeSf (0.2f);
        const auto c0 = std::chrono::steady_clock::now();
        render (*cpu, held, S (10.0));
        const double cpuSecs = std::chrono::duration<double> (std::chrono::steady_clock::now() - c0).count();

        auto pitchEngine = makeSf (0.0f);
        auto a4 = render (*pitchEngine, { on (0.0, 69, 100) }, S (0.8));
        double bestF = 0.0, bestM = -1.0;
        for (double f = 380.0; f <= 500.0; f += 0.5)
        {
            const double m = tone (a4.l, static_cast<size_t> (S (0.2)), static_cast<size_t> (S (0.5)), f);
            if (m > bestM) { bestM = m; bestF = f; }
        }

        auto decayEngine = makeSf (0.0f);
        auto c4 = render (*decayEngine, { on (0.0, 60, 100), off (4.0, 60) }, S (5.0));
        auto rmsDb = [&c4] (double a, double b) {
            double s = 0.0;
            const auto i0 = static_cast<size_t> (S (a)), i1 = static_cast<size_t> (S (b));
            for (size_t i = i0; i < i1; ++i) s += 0.5 * (double (c4.l[i]) * c4.l[i] + double (c4.r[i]) * c4.r[i]);
            return dB (std::sqrt (s / double (i1 - i0)));
        };

        std::printf ("  demo peak %.1f dBFS | ff6 dry true peak %.1f dBFS | CPU 16 voices %.2f%% | A4 measured %.1f Hz\n",
                     dB (peakOf (demo)), ffTrue, cpuSecs / 10.0 * 100.0, bestF);
        std::printf ("  held C4 RMS: 0.1-0.3 s %.1f dB, 1.9-2.1 s %.1f dB, 3.7-3.9 s %.1f dB; 0.5 s after release %.1f dB\n",
                     rmsDb (0.1, 0.3), rmsDb (1.9, 2.1), rmsDb (3.7, 3.9), rmsDb (4.5, 4.7));
    }

    std::printf ("\nWAV files written to %s\n", outDir.c_str());
    return 0;
}
