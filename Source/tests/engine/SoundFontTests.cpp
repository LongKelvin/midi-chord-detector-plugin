// Tests for Sound::SoundFont (SF2 parsing / generator resolution) and SF2
// playback through Sound::SoundEngine. SoundFonts are built in memory.

#include "TestFramework.h"
#include "sound_engine/SoundEngine.h"
#include "sound_engine/soundfont/SoundFont.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using Midi::MidiEvent;

namespace {

// ============================================================================
// Minimal SF2 writer
// ============================================================================
struct Gen { uint16_t oper; uint16_t amount; };

Gen gen (int oper, int value) { return { static_cast<uint16_t> (oper), static_cast<uint16_t> (static_cast<int16_t> (value)) }; }
Gen range (int oper, int lo, int hi) { return { static_cast<uint16_t> (oper), static_cast<uint16_t> (lo | (hi << 8)) }; }

enum
{
    G_FineTune = 52, G_CoarseTune = 51, G_Pan = 17, G_Attenuation = 48, G_KeyRange = 43, G_VelRange = 44,
    G_Instrument = 41, G_SampleID = 53, G_SampleModes = 54, G_ReleaseVolEnv = 38, G_RootKey = 58,
    G_DecayVolEnv = 36, G_SustainVolEnv = 37
};

struct Sf2Writer
{
    struct Zone { std::vector<Gen> gens; };
    struct Inst { std::string name; std::vector<Zone> zones; };
    struct Preset { std::string name; uint16_t program, bank; std::vector<Zone> zones; };
    struct Sample { std::string name; uint32_t start, end, loopStart, loopEnd, rate; uint8_t pitch; int8_t corr; uint16_t link, type; };

    std::string fontName = "Test Font";
    uint16_t versionMajor = 2;
    std::vector<int16_t> pcm;
    std::vector<Sample> samples;
    std::vector<Inst> insts;
    std::vector<Preset> presets;

    int addSample (const std::string& name, const std::vector<int16_t>& data, uint32_t loopStart, uint32_t loopEnd,
                   uint32_t rate, uint8_t pitch, uint16_t type = 1, uint16_t link = 0, int8_t corr = 0)
    {
        const auto start = static_cast<uint32_t> (pcm.size());
        pcm.insert (pcm.end(), data.begin(), data.end());
        const auto end = static_cast<uint32_t> (pcm.size());
        pcm.insert (pcm.end(), 46, 0);
        samples.push_back ({ name, start, end, start + loopStart, start + loopEnd, rate, pitch, corr, link, type });
        return static_cast<int> (samples.size()) - 1;
    }

    // --- serialisation helpers
    static void u8 (std::vector<uint8_t>& o, uint8_t v) { o.push_back (v); }
    static void u16 (std::vector<uint8_t>& o, uint16_t v) { o.push_back (uint8_t (v & 0xFF)); o.push_back (uint8_t (v >> 8)); }
    static void u32 (std::vector<uint8_t>& o, uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back (uint8_t ((v >> (8 * i)) & 0xFF)); }
    static void id (std::vector<uint8_t>& o, const char* s) { o.insert (o.end(), s, s + 4); }
    static void name20 (std::vector<uint8_t>& o, const std::string& s)
    {
        for (size_t i = 0; i < 20; ++i)
            o.push_back (i < s.size() ? uint8_t (s[i]) : uint8_t (0));
    }
    static std::vector<uint8_t> chunk (const char* cid, const std::vector<uint8_t>& body)
    {
        std::vector<uint8_t> o;
        id (o, cid);
        u32 (o, static_cast<uint32_t> (body.size()));
        o.insert (o.end(), body.begin(), body.end());
        if (body.size() & 1) o.push_back (0);
        return o;
    }
    static std::vector<uint8_t> list (const char* type, const std::vector<std::vector<uint8_t>>& chunks)
    {
        std::vector<uint8_t> body;
        id (body, type);
        for (const auto& c : chunks) body.insert (body.end(), c.begin(), c.end());
        return chunk ("LIST", body);
    }

    template <typename Owner>
    static void writeZones (const std::vector<Owner>& owners, std::vector<uint8_t>& hdr, std::vector<uint8_t>& bag,
                            std::vector<uint8_t>& gens, bool isPreset, const char* terminal)
    {
        uint16_t bagIndex = 0, genIndex = 0;
        for (const auto& owner : owners)
        {
            name20 (hdr, owner.name);
            if constexpr (std::is_same_v<Owner, Preset>)
            {
                u16 (hdr, owner.program); u16 (hdr, owner.bank); u16 (hdr, bagIndex); u32 (hdr, 0); u32 (hdr, 0); u32 (hdr, 0);
            }
            else
            {
                u16 (hdr, bagIndex);
            }
            for (const auto& z : owner.zones)
            {
                u16 (bag, genIndex); u16 (bag, 0);
                for (const auto& g : z.gens) { u16 (gens, g.oper); u16 (gens, g.amount); ++genIndex; }
                ++bagIndex;
            }
        }
        name20 (hdr, terminal);
        if (isPreset) { u16 (hdr, 0); u16 (hdr, 0); u16 (hdr, bagIndex); u32 (hdr, 0); u32 (hdr, 0); u32 (hdr, 0); }
        else          { u16 (hdr, bagIndex); }
        u16 (bag, genIndex); u16 (bag, 0);
        u16 (gens, 0); u16 (gens, 0);
    }

    std::vector<uint8_t> build() const
    {
        std::vector<uint8_t> ifil, inam, smpl;
        u16 (ifil, versionMajor); u16 (ifil, 1);
        inam.insert (inam.end(), fontName.begin(), fontName.end());
        inam.push_back (0);
        for (int16_t s : pcm) u16 (smpl, static_cast<uint16_t> (s));

        std::vector<uint8_t> phdr, pbag, pgen, inst, ibag, igen, shdr, mod (10, 0);
        writeZones (presets, phdr, pbag, pgen, true, "EOP");
        writeZones (insts, inst, ibag, igen, false, "EOI");
        for (const auto& s : samples)
        {
            name20 (shdr, s.name);
            u32 (shdr, s.start); u32 (shdr, s.end); u32 (shdr, s.loopStart); u32 (shdr, s.loopEnd); u32 (shdr, s.rate);
            u8 (shdr, s.pitch); u8 (shdr, static_cast<uint8_t> (s.corr)); u16 (shdr, s.link); u16 (shdr, s.type);
        }
        name20 (shdr, "EOS");
        for (int i = 0; i < 26; ++i) shdr.push_back (0);

        std::vector<uint8_t> body;
        id (body, "sfbk");
        for (const auto& part : { list ("INFO", { chunk ("ifil", ifil), chunk ("INAM", inam) }),
                                  list ("sdta", { chunk ("smpl", smpl) }),
                                  list ("pdta", { chunk ("phdr", phdr), chunk ("pbag", pbag), chunk ("pmod", mod),
                                                  chunk ("pgen", pgen), chunk ("inst", inst), chunk ("ibag", ibag),
                                                  chunk ("imod", mod), chunk ("igen", igen), chunk ("shdr", shdr) }) })
            body.insert (body.end(), part.begin(), part.end());
        return chunk ("RIFF", body);
    }
};

/** 440 Hz sine at 44 kHz: exactly 100 samples per period, loopable. */
std::vector<int16_t> sine440 (int periods, double amplitude = 0.5)
{
    std::vector<int16_t> v (static_cast<size_t> (periods * 100));
    for (size_t i = 0; i < v.size(); ++i)
        v[i] = static_cast<int16_t> (std::lround (amplitude * 32767.0 * std::sin (2.0 * 3.14159265358979 * double (i) / 100.0)));
    return v;
}

/** A playable font: one looped 440 Hz sine (root A4), one preset "Sine". */
Sf2Writer simpleFont (int sampleModes = 1, int releaseTc = -2400)
{
    Sf2Writer w;
    const int s = w.addSample ("sine", sine440 (20), 1000, 1900, 44000, 69);
    w.insts.push_back ({ "SineInst", { { { gen (G_SampleModes, sampleModes), gen (G_ReleaseVolEnv, releaseTc), gen (G_SampleID, s) } } } });
    w.presets.push_back ({ "Sine", 0, 0, { { { gen (G_Instrument, 0) } } } });
    return w;
}

std::shared_ptr<const Sound::SoundFont> load (const Sf2Writer& w)
{
    const auto bytes = w.build();
    std::string error;
    auto sf = Sound::SoundFont::loadFromMemory (bytes.data(), bytes.size(), error);
    if (! sf)
        std::cout << "    load error: " << error << std::endl;
    return std::shared_ptr<const Sound::SoundFont> (std::move (sf));
}

// ============================================================================
// Rendering helpers
// ============================================================================
constexpr double kSR = 48000.0;
int64_t S (double seconds) { return static_cast<int64_t> (seconds * kSR); }

struct TimedEvent { int64_t time; MidiEvent event; };
TimedEvent on (int64_t t, int note, int vel = 100) { return { t, MidiEvent::noteOn (0, note, vel) }; }
TimedEvent off (int64_t t, int note) { return { t, MidiEvent::noteOff (0, note) }; }

struct Out
{
    std::vector<float> l, r;
    double rms (size_t a, size_t b, bool right = false) const
    {
        const auto& x = right ? r : l;
        b = std::min (b, x.size());
        double s = 0.0;
        for (size_t i = a; i < b; ++i) s += double (x[i]) * x[i];
        return b > a ? std::sqrt (s / double (b - a)) : 0.0;
    }
    bool finite() const
    {
        for (size_t i = 0; i < l.size(); ++i)
            if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) return false;
        return true;
    }
};

Out render (Sound::SoundEngine& e, std::vector<TimedEvent> ev, int64_t total, int block = 256)
{
    std::stable_sort (ev.begin(), ev.end(), [] (const TimedEvent& a, const TimedEvent& b) { return a.time < b.time; });
    Out o;
    o.l.resize (static_cast<size_t> (total));
    o.r.resize (static_cast<size_t> (total));
    std::vector<MidiEvent> be;
    size_t next = 0;
    for (int64_t start = 0; start < total; start += block)
    {
        const int n = static_cast<int> (std::min<int64_t> (block, total - start));
        be.clear();
        while (next < ev.size() && ev[next].time < start + n)
        {
            MidiEvent m = ev[next].event;
            m.sampleOffset = static_cast<int32_t> (ev[next].time - start);
            be.push_back (m);
            ++next;
        }
        e.process (be.data(), static_cast<int> (be.size()), o.l.data() + start, o.r.data() + start, n);
        e.collectGarbage();
    }
    return o;
}

double toneMag (const std::vector<float>& x, size_t from, size_t len, double f)
{
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < len; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * double (i) / double (len));
        const double ph = 2.0 * 3.14159265358979 * f * double (i) / kSR;
        re += w * x[from + i] * std::cos (ph);
        im -= w * x[from + i] * std::sin (ph);
    }
    return std::sqrt (re * re + im * im);
}

double dominant (const std::vector<float>& x, size_t from, size_t len, double lo, double hi)
{
    double best = lo, bestMag = -1.0;
    for (double f = lo; f <= hi; f += 0.5)
    {
        const double m = toneMag (x, from, len, f);
        if (m > bestMag) { bestMag = m; best = f; }
    }
    return best;
}

std::unique_ptr<Sound::SoundEngine> makeEngine (std::shared_ptr<const Sound::SoundFont> font, int sound = 0)
{
    auto e = std::make_unique<Sound::SoundEngine>();
    e->prepare (kSR, 256);
    e->setSound (sound);
    e->setVolumeDb (0.0f);
    e->setReverbMix (0.0f);
    if (font)
        e->setSoundFont (0, std::move (font));
    return e;
}

} // namespace

// ============================================================================
// Parsing
// ============================================================================

TEST_CASE ("SoundFont: parses name, presets sorted by bank then program")
{
    Sf2Writer w = simpleFont();
    w.presets.push_back ({ "Bank1", 0, 1, { { { gen (G_Instrument, 0) } } } });
    w.presets.push_back ({ "Prog5", 5, 0, { { { gen (G_Instrument, 0) } } } });
    w.presets.push_back ({ "Prog2", 2, 0, { { { gen (G_Instrument, 0) } } } });

    auto sf = load (w);
    REQUIRE (sf != nullptr);
    CHECK_EQ (sf->getName(), std::string ("Test Font"));
    REQUIRE (sf->getNumPresets() == 4);
    CHECK_EQ (sf->getPresetName (0), std::string ("Sine"));
    CHECK_EQ (sf->getPresetName (1), std::string ("Prog2"));
    CHECK_EQ (sf->getPresetName (2), std::string ("Prog5"));
    CHECK_EQ (sf->getPresetName (3), std::string ("Bank1"));
    CHECK_EQ (sf->getPresetBank (3), 1);
    CHECK_EQ (sf->getPresetProgram (2), 5);
    CHECK_EQ (sf->getPresetName (99), std::string (""));
    CHECK (sf->getMemoryBytes() >= w.build().size());
    CHECK_EQ (sf->getNumSampleFrames(), w.pcm.size());
}

TEST_CASE ("SoundFont: generator inheritance, preset additivity, range intersection")
{
    Sf2Writer w;
    const int s = w.addSample ("sine", sine440 (20), 1000, 1900, 44000, 69, 1, 0, 5 /* pitch correction */);
    w.insts.push_back ({ "Inst", {
        { { gen (G_Attenuation, 100), gen (G_SampleModes, 1) } },                                           // global
        { { range (G_KeyRange, 0, 60), range (G_VelRange, 0, 100), gen (G_Pan, 200), gen (G_SampleID, s) } }, // inherits atten 100
        { { range (G_KeyRange, 61, 127), gen (G_Attenuation, 200), gen (G_SampleID, s) } },                  // overrides atten
    } });
    w.presets.push_back ({ "P", 0, 0, {
        { { gen (G_FineTune, 10) } },                                                                        // preset global
        { { range (G_KeyRange, 40, 80), range (G_VelRange, 50, 127), gen (G_Attenuation, 50),
            gen (G_CoarseTune, 1), gen (G_RootKey, 30) /* instrument-only: ignored */, gen (G_Instrument, 0) } },
    } });

    auto sf = load (w);
    REQUIRE (sf != nullptr);
    int count = 0;
    const auto* r = sf->getRegions (0, count);
    REQUIRE (count == 2);

    // Region 1: keys 40..60, vel 50..100
    CHECK_EQ (int (r[0].keyLo), 40); CHECK_EQ (int (r[0].keyHi), 60);
    CHECK_EQ (int (r[0].velLo), 50); CHECK_EQ (int (r[0].velHi), 100);
    CHECK_NEAR (r[0].attenuationCb, 0.4 * (100 + 50), 1e-3);   // inherited + preset additive
    CHECK_NEAR (r[0].pan, 0.2, 1e-6);
    CHECK_NEAR (r[0].tuneCents, 100 + 10 + 5, 1e-3);           // coarse*100 + fine (preset global) + correction
    CHECK_EQ (int (r[0].rootKey), 69);                          // preset-level root key ignored
    CHECK_EQ (int (r[0].loopMode), 1);

    // Region 2: keys 61..80, vel 50..127
    CHECK_EQ (int (r[1].keyLo), 61); CHECK_EQ (int (r[1].keyHi), 80);
    CHECK_EQ (int (r[1].velLo), 50); CHECK_EQ (int (r[1].velHi), 127);
    CHECK_NEAR (r[1].attenuationCb, 0.4 * (200 + 50), 1e-3);
    CHECK_NEAR (r[1].pan, 0.0, 1e-6);

    // Sample addressing
    CHECK_EQ (r[0].end - r[0].start, 2000u);
    CHECK_EQ (r[0].loopStart - r[0].start, 1000u);
    CHECK_EQ (r[0].loopEnd - r[0].start, 1900u);
    CHECK_EQ (r[0].sampleRate, 44000u);
}

TEST_CASE ("SoundFont: non-overlapping ranges produce no region")
{
    Sf2Writer w;
    const int s = w.addSample ("sine", sine440 (20), 1000, 1900, 44000, 69);
    w.insts.push_back ({ "Inst", { { { range (G_KeyRange, 0, 30), gen (G_SampleID, s) } } } });
    w.presets.push_back ({ "P", 0, 0, { { { range (G_KeyRange, 60, 70), gen (G_Instrument, 0) } } } });
    auto sf = load (w);
    REQUIRE (sf != nullptr);
    int count = -1;
    sf->getRegions (0, count);
    CHECK_EQ (count, 0);
}

TEST_CASE ("SoundFont: stereo linked pair is spread left/right")
{
    Sf2Writer w;
    const int left = w.addSample ("L", sine440 (20), 1000, 1900, 44000, 69, 4 /*left*/, 1);
    const int right = w.addSample ("R", std::vector<int16_t> (2000, 0), 1000, 1900, 44000, 69, 2 /*right*/, 0);
    w.insts.push_back ({ "Stereo", { { { gen (G_SampleModes, 1), gen (G_SampleID, left) } },
                                     { { gen (G_SampleModes, 1), gen (G_SampleID, right) } } } });
    w.presets.push_back ({ "Stereo", 0, 0, { { { gen (G_Instrument, 0) } } } });
    auto sf = load (w);
    REQUIRE (sf != nullptr);
    int count = 0;
    const auto* r = sf->getRegions (0, count);
    REQUIRE (count == 2);
    CHECK_NEAR (r[0].pan, -0.5, 1e-6);
    CHECK_NEAR (r[1].pan, 0.5, 1e-6);

    // Left sample is the sine, right is silent → output almost only on the left.
    auto e = makeEngine (sf);
    auto out = render (*e, { on (0, 69, 127) }, S (0.3));
    CHECK (out.rms (S (0.1), S (0.3)) > 0.01);
    CHECK (out.rms (S (0.1), S (0.3), true) < 1e-4);
}

TEST_CASE ("SoundFont: rejects garbage, truncated, corrupt and SF3 data without crashing")
{
    std::string error;
    CHECK (Sound::SoundFont::loadFromMemory (nullptr, 0, error) == nullptr);
    const char junk[] = "this is definitely not a soundfont file at all";
    CHECK (Sound::SoundFont::loadFromMemory (junk, sizeof (junk), error) == nullptr);
    CHECK (! error.empty());

    const auto good = simpleFont().build();
    for (size_t len = 0; len < good.size(); len += 3)
        CHECK (Sound::SoundFont::loadFromMemory (good.data(), len, error) == nullptr);

    // Byte corruption anywhere must never crash (result may be valid or an error).
    uint32_t seed = 12345;
    for (int trial = 0; trial < 400; ++trial)
    {
        auto bad = good;
        for (int k = 0; k < 4; ++k)
        {
            seed = seed * 1664525u + 1013904223u;
            bad[(seed >> 8) % bad.size()] = static_cast<uint8_t> (seed >> 24);
        }
        auto sf = Sound::SoundFont::loadFromMemory (bad.data(), bad.size(), error);
        if (sf)
        {
            for (int p = 0; p < sf->getNumPresets(); ++p)
            {
                int count = 0;
                const auto* regions = sf->getRegions (p, count);
                for (int i = 0; i < count; ++i)
                {
                    CHECK (regions[i].start < regions[i].end);
                    CHECK (regions[i].end <= sf->getNumSampleFrames());
                    CHECK (regions[i].loopStart >= regions[i].start && regions[i].loopEnd <= regions[i].end);
                }
            }
            // And it must be playable.
            auto e = makeEngine (std::shared_ptr<const Sound::SoundFont> (std::move (sf)));
            auto out = render (*e, { on (0, 60, 100), on (0, 69, 127) }, 2048);
            CHECK (out.finite());
        }
    }

    Sf2Writer sf3 = simpleFont();
    sf3.samples[0].type = 0x11;   // compressed (Ogg) sample flag
    const auto sf3Bytes = sf3.build();
    CHECK (Sound::SoundFont::loadFromMemory (sf3Bytes.data(), sf3Bytes.size(), error) == nullptr);
    CHECK (error.find ("SF3") != std::string::npos);

    Sf2Writer v3 = simpleFont();
    v3.versionMajor = 3;
    const auto v3Bytes = v3.build();
    CHECK (Sound::SoundFont::loadFromMemory (v3Bytes.data(), v3Bytes.size(), error) == nullptr);
}

TEST_CASE ("SoundFont: loadFromFile handles Unicode paths and missing files")
{
    namespace fs = std::filesystem;
    const auto bytes = simpleFont().build();
    const std::string utf8Name = "sf_t\xC3\xABst_\xE3\x83\x94\xE3\x82\xA2\xE3\x83\x8E.sf2";   // "sf_tëst_ピアノ.sf2"
    const fs::path dir = fs::temp_directory_path();
#if defined(__cpp_char8_t)
    const fs::path file = dir / fs::path (reinterpret_cast<const char8_t*> (utf8Name.c_str()));
#else
    const fs::path file = dir / fs::u8path (utf8Name);
#endif
    {
        std::ofstream out (file, std::ios::binary);
        out.write (reinterpret_cast<const char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));
    }
#if defined(__cpp_char8_t)
    const auto u8 = file.u8string();
    const std::string utf8Path (u8.begin(), u8.end());
#else
    const std::string utf8Path = file.u8string();
#endif

    std::string error;
    auto sf = Sound::SoundFont::loadFromFile (utf8Path, error);
    CHECK (sf != nullptr);
    if (sf)
        CHECK_EQ (sf->getNumPresets(), 1);
    std::error_code ec;
    fs::remove (file, ec);

    CHECK (Sound::SoundFont::loadFromFile (utf8Path + ".missing", error) == nullptr);
    CHECK (! error.empty());
}

// ============================================================================
// Playback through SoundEngine
// ============================================================================

TEST_CASE ("SoundFont playback: pitch follows root key and transposition")
{
    auto font = load (simpleFont());
    REQUIRE (font != nullptr);
    auto e = makeEngine (font);
    render (*e, {}, 256);
    CHECK (e->isSoundFontActive (0));

    auto a4 = render (*e, { on (0, 69, 100) }, S (0.6));
    CHECK_NEAR (dominant (a4.l, S (0.1), S (0.4), 300, 600), 440.0, 1.5);

    render (*e, { off (0, 69) }, S (1.0));
    auto a5 = render (*e, { on (0, 81, 100) }, S (0.6));
    CHECK_NEAR (dominant (a5.l, S (0.1), S (0.4), 700, 1000), 880.0, 2.0);
}

TEST_CASE ("SoundFont playback: loop sustains, release decays, one-shot ends")
{
    auto e = makeEngine (load (simpleFont (1, -2400)));   // looped, 0.25 s release
    auto held = render (*e, { on (0, 69, 100) }, S (2.0));
    CHECK (held.rms (S (1.8), S (2.0)) > 0.01);   // sample is only 45 ms long: loop keeps it going
    CHECK_EQ (e->getActiveVoiceCount(), 1);

    auto rel = render (*e, { off (0, 69) }, S (1.5));
    CHECK_EQ (e->getActiveVoiceCount(), 0);
    CHECK (rel.rms (S (1.3), S (1.5)) < 1e-5);

    auto e2 = makeEngine (load (simpleFont (0, -2400)));  // no loop
    auto oneShot = render (*e2, { on (0, 69, 100) }, S (0.3));
    CHECK_EQ (e2->getActiveVoiceCount(), 0);              // ended after ~45 ms although key is held
    CHECK (oneShot.rms (S (0.1), S (0.3)) < 1e-4);   // only the DC blocker's residual tail
    CHECK (oneShot.rms (0, S (0.04)) > 0.01);
}

TEST_CASE ("SoundFont playback: velocity raises level monotonically")
{
    auto font = load (simpleFont());
    double prev = 0.0;
    for (int vel : { 10, 40, 80, 127 })
    {
        auto e = makeEngine (font);
        auto out = render (*e, { on (0, 69, vel) }, S (0.3));
        const double r = out.rms (S (0.1), S (0.3));
        CHECK (r > prev);
        prev = r;
    }
}

TEST_CASE ("SoundFont playback: empty slot falls back to the synth sound")
{
    auto e = makeEngine (nullptr, 1);   // Upright Piano (SF2), slot 1 empty
    CHECK (! e->isSoundFontActive (1));
    auto out = render (*e, { on (0, 60, 100) }, S (0.3));
    CHECK (out.rms (0, S (0.3)) > 1e-3);
    CHECK_EQ (e->getActiveVoiceCount(), 1);
}

TEST_CASE ("SoundFont playback: swapping and unloading fonts while notes sound is safe")
{
    auto fontA = load (simpleFont());
    auto e = makeEngine (fontA);
    render (*e, { on (0, 69, 100), on (0, 72, 100) }, S (0.2));
    CHECK_EQ (e->getActiveVoiceCount(), 2);

    // Swap to a new font mid-note: old voices are cut, new notes use the new font.
    e->setSoundFont (0, load (simpleFont (1, -1200)));
    auto swapped = render (*e, { on (100, 64, 100) }, S (0.3));
    CHECK (swapped.finite());
    CHECK (e->isSoundFontActive (0));
    CHECK_EQ (e->getActiveVoiceCount(), 1);

    // Hammer it: several posts in quick succession while playing.
    for (int i = 0; i < 10; ++i)
    {
        e->setSoundFont (0, i % 3 == 0 ? nullptr : load (simpleFont()));
        auto out = render (*e, { on (0, 60 + i, 100) }, 512);
        CHECK (out.finite());
    }

    // Unload: fallback synth plays.
    e->setSoundFont (0, nullptr);
    render (*e, {}, 512);
    render (*e, {}, 512);
    CHECK (! e->isSoundFontActive (0));
    render (*e, { { 0, MidiEvent::controller (0, 120, 0) } }, S (0.1));
    auto fallback = render (*e, { on (0, 60, 100) }, S (0.2));
    CHECK (fallback.rms (0, S (0.2)) > 1e-3);

    // The original shared font is still referenced only by this test now.
    CHECK_EQ (fontA.use_count(), 1L);
}

TEST_CASE ("SoundFont playback: preset index is clamped and per-slot")
{
    Sf2Writer w = simpleFont();
    w.presets.push_back ({ "Second", 1, 0, { { { gen (G_CoarseTune, 12), gen (G_Instrument, 0) } } } });
    auto e = makeEngine (load (w));
    e->setSoundFontPreset (0, 1);   // "Second": one octave up
    auto out = render (*e, { on (0, 69, 100) }, S (0.5));
    CHECK_NEAR (dominant (out.l, S (0.1), S (0.3), 700, 1000), 880.0, 2.0);

    e->setSoundFontPreset (0, 99);  // clamped to the last preset, still plays
    auto out2 = render (*e, { on (0, 57, 100) }, S (0.3));
    CHECK (out2.rms (S (0.1), S (0.3)) > 1e-3);
}
