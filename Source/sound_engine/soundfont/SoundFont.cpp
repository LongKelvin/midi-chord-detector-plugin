#include "SoundFont.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace Sound {

namespace {

// ----------------------------------------------------------------------------
// SF2 generator numbers (spec 2.04 §8.1.2)
enum Gen : int
{
    kStartAddrsOffset = 0, kEndAddrsOffset = 1, kStartloopAddrsOffset = 2, kEndloopAddrsOffset = 3,
    kStartAddrsCoarseOffset = 4, kInitialFilterFc = 8, kInitialFilterQ = 9, kModEnvToFilterFc = 11,
    kEndAddrsCoarseOffset = 12, kPan = 17,
    kDelayModEnv = 25, kAttackModEnv = 26, kHoldModEnv = 27, kDecayModEnv = 28, kSustainModEnv = 29,
    kReleaseModEnv = 30, kKeynumToModEnvHold = 31, kKeynumToModEnvDecay = 32,
    kDelayVolEnv = 33, kAttackVolEnv = 34, kHoldVolEnv = 35, kDecayVolEnv = 36, kSustainVolEnv = 37,
    kReleaseVolEnv = 38, kKeynumToVolEnvHold = 39, kKeynumToVolEnvDecay = 40,
    kInstrument = 41, kKeyRange = 43, kVelRange = 44, kStartloopAddrsCoarseOffset = 45,
    kKeynum = 46, kVelocity = 47, kInitialAttenuation = 48, kEndloopAddrsCoarseOffset = 50,
    kCoarseTune = 51, kFineTune = 52, kSampleID = 53, kSampleModes = 54, kScaleTuning = 56,
    kExclusiveClass = 57, kOverridingRootKey = 58,
    kNumGenerators = 61
};

bool isInstrumentOnly (int g) noexcept
{
    switch (g)
    {
        case kStartAddrsOffset: case kEndAddrsOffset: case kStartloopAddrsOffset: case kEndloopAddrsOffset:
        case kStartAddrsCoarseOffset: case kEndAddrsCoarseOffset: case kStartloopAddrsCoarseOffset:
        case kEndloopAddrsCoarseOffset: case kKeynum: case kVelocity: case kSampleModes:
        case kExclusiveClass: case kOverridingRootKey: case kSampleID:
            return true;
        default:
            return false;
    }
}

std::array<int32_t, kNumGenerators> instrumentDefaults() noexcept
{
    std::array<int32_t, kNumGenerators> d {};
    d[kInitialFilterFc] = 13500;
    for (int g : { kDelayModEnv, kAttackModEnv, kHoldModEnv, kDecayModEnv, kReleaseModEnv,
                   kDelayVolEnv, kAttackVolEnv, kHoldVolEnv, kDecayVolEnv, kReleaseVolEnv })
        d[static_cast<size_t> (g)] = -12000;
    d[kKeynum] = -1;
    d[kVelocity] = -1;
    d[kScaleTuning] = 100;
    d[kOverridingRootKey] = -1;
    return d;
}

// ----------------------------------------------------------------------------
// Little-endian byte reading with bounds already validated by the caller.
uint16_t rdU16 (const uint8_t* p) noexcept { return static_cast<uint16_t> (p[0] | (p[1] << 8)); }
int16_t  rdS16 (const uint8_t* p) noexcept { return static_cast<int16_t> (rdU16 (p)); }
uint32_t rdU32 (const uint8_t* p) noexcept
{
    return static_cast<uint32_t> (p[0]) | (static_cast<uint32_t> (p[1]) << 8)
         | (static_cast<uint32_t> (p[2]) << 16) | (static_cast<uint32_t> (p[3]) << 24);
}
bool idIs (const uint8_t* p, const char* id) noexcept { return std::memcmp (p, id, 4) == 0; }

std::string fixedString (const uint8_t* p, size_t maxLen)
{
    size_t n = 0;
    while (n < maxLen && p[n] != 0)
        ++n;
    std::string s (reinterpret_cast<const char*> (p), n);
    while (! s.empty() && (s.back() == ' ' || s.back() == '\0'))
        s.pop_back();
    return s;
}

struct Chunk
{
    const uint8_t* data = nullptr;
    size_t size = 0;
};

/** Iterate RIFF sub-chunks in [begin, end). Returns false on a structural error. */
template <typename Fn>
bool forEachChunk (const uint8_t* begin, const uint8_t* end, Fn&& fn)
{
    const uint8_t* p = begin;
    while (end - p >= 8)
    {
        const uint32_t size = rdU32 (p + 4);
        if (static_cast<size_t> (end - p - 8) < size)
            return false;   // truncated
        fn (p, Chunk { p + 8, size });
        p += 8 + size + (size & 1u);
    }
    return true;
}

// Raw pdta records.
struct RawPreset  { std::string name; uint16_t program, bank, bagIndex; };
struct RawInst    { std::string name; uint16_t bagIndex; };
struct RawBag     { uint16_t genIndex; };
struct RawGen     { uint16_t oper; uint16_t amount; };
struct RawSample  { std::string name; uint32_t start, end, loopStart, loopEnd, sampleRate; uint8_t originalPitch; int8_t pitchCorrection; uint16_t link, type; };

/** Generators of one zone, with "is set" flags; ranges kept separately. */
struct Zone
{
    std::array<int32_t, kNumGenerators> value {};
    std::array<bool, kNumGenerators> set {};
    bool hasKeyRange = false, hasVelRange = false;
    uint8_t keyLo = 0, keyHi = 127, velLo = 0, velHi = 127;
    int index = -1;   ///< instrument (preset zone) or sample (instrument zone), -1 if none
};

Zone readZone (const std::vector<RawGen>& gens, size_t from, size_t to, int indexGen)
{
    Zone z;
    for (size_t i = from; i < to; ++i)
    {
        const int oper = gens[i].oper;
        const uint16_t amount = gens[i].amount;
        if (oper == kKeyRange)
        {
            z.hasKeyRange = true;
            z.keyLo = static_cast<uint8_t> (std::min (127, amount & 0xFF));
            z.keyHi = static_cast<uint8_t> (std::min (127, amount >> 8));
        }
        else if (oper == kVelRange)
        {
            z.hasVelRange = true;
            z.velLo = static_cast<uint8_t> (std::min (127, amount & 0xFF));
            z.velHi = static_cast<uint8_t> (std::min (127, amount >> 8));
        }
        else if (oper == indexGen)
        {
            z.index = amount;
            break;   // generators after the terminal index generator are ignored
        }
        else if (oper >= 0 && oper < kNumGenerators)
        {
            z.value[static_cast<size_t> (oper)] = static_cast<int16_t> (amount);
            z.set[static_cast<size_t> (oper)] = true;
        }
    }
    return z;
}

template <typename T> T clampT (T v, T lo, T hi) { return std::min (hi, std::max (lo, v)); }

} // namespace

// ============================================================================

std::unique_ptr<SoundFont> SoundFont::loadFromFile (const std::string& utf8Path, std::string& error)
{
    namespace fs = std::filesystem;
    std::error_code ec;
#if defined(__cpp_char8_t)
    const fs::path path (reinterpret_cast<const char8_t*> (utf8Path.c_str()));
#else
    const fs::path path = fs::u8path (utf8Path);
#endif
    const auto size = fs::file_size (path, ec);
    if (ec)
    {
        error = "Cannot open file: " + utf8Path;
        return nullptr;
    }
    if (size > (static_cast<uintmax_t> (1) << 31))
    {
        error = "SoundFont is larger than 2 GB";
        return nullptr;
    }

    std::ifstream in (path, std::ios::binary);
    if (! in)
    {
        error = "Cannot open file: " + utf8Path;
        return nullptr;
    }

    std::unique_ptr<SoundFont> sf (new SoundFont());
    sf->bytes_.resize (static_cast<size_t> (size));
    if (size > 0 && ! in.read (reinterpret_cast<char*> (sf->bytes_.data()), static_cast<std::streamsize> (size)))
    {
        error = "Error reading file: " + utf8Path;
        return nullptr;
    }

    if (! sf->parse (error))
        return nullptr;
    return sf;
}

std::unique_ptr<SoundFont> SoundFont::loadFromMemory (const void* data, size_t size, std::string& error)
{
    if (data == nullptr && size > 0)
    {
        error = "No data";
        return nullptr;
    }
    std::unique_ptr<SoundFont> sf (new SoundFont());
    sf->bytes_.assign (static_cast<const uint8_t*> (data), static_cast<const uint8_t*> (data) + size);
    if (! sf->parse (error))
        return nullptr;
    return sf;
}

const std::string& SoundFont::getPresetName (int i) const noexcept
{
    static const std::string empty;
    return (i >= 0 && i < getNumPresets()) ? presets_[static_cast<size_t> (i)].name : empty;
}

int SoundFont::getPresetBank (int i) const noexcept
{
    return (i >= 0 && i < getNumPresets()) ? presets_[static_cast<size_t> (i)].bank : 0;
}

int SoundFont::getPresetProgram (int i) const noexcept
{
    return (i >= 0 && i < getNumPresets()) ? presets_[static_cast<size_t> (i)].program : 0;
}

size_t SoundFont::getMemoryBytes() const noexcept
{
    size_t names = 0;
    for (const auto& p : presets_)
        names += sizeof (Preset) + p.name.capacity();
    return bytes_.capacity() + regions_.capacity() * sizeof (Region) + names + sizeof (*this);
}

const SoundFont::Region* SoundFont::getRegions (int presetIndex, int& count) const noexcept
{
    if (presetIndex < 0 || presetIndex >= getNumPresets())
    {
        count = 0;
        return nullptr;
    }
    const auto& p = presets_[static_cast<size_t> (presetIndex)];
    count = static_cast<int> (p.numRegions);
    return count > 0 ? regions_.data() + p.firstRegion : nullptr;
}

// ============================================================================
// Parsing
// ============================================================================

bool SoundFont::parse (std::string& error)
{
    {
        const uint16_t probe = 1;
        if (*reinterpret_cast<const uint8_t*> (&probe) != 1)
        {
            error = "Big-endian hosts are not supported";
            return false;
        }
    }

    const uint8_t* const base = bytes_.data();
    const size_t total = bytes_.size();

    if (total < 12 || ! idIs (base, "RIFF") || ! idIs (base + 8, "sfbk"))
    {
        error = "Not a SoundFont 2 file (missing RIFF/sfbk header)";
        return false;
    }

    const uint32_t riffSize = rdU32 (base + 4);
    if (riffSize < 4 || static_cast<size_t> (riffSize) + 8 > total)
    {
        error = "SoundFont file is truncated";
        return false;
    }
    const uint8_t* const riffEnd = base + 8 + riffSize;

    Chunk info, sdta, pdta;
    if (! forEachChunk (base + 12, riffEnd, [&] (const uint8_t* hdr, Chunk c) {
            if (idIs (hdr, "LIST") && c.size >= 4)
            {
                const Chunk body { c.data + 4, c.size - 4 };
                if (idIs (c.data, "INFO")) info = body;
                else if (idIs (c.data, "sdta")) sdta = body;
                else if (idIs (c.data, "pdta")) pdta = body;
            }
        }))
    {
        error = "SoundFont file is truncated or corrupt (RIFF structure)";
        return false;
    }

    if (sdta.data == nullptr || pdta.data == nullptr)
    {
        error = "SoundFont is missing its sample or preset data";
        return false;
    }

    // ---- INFO
    int versionMajor = 2;
    if (info.data != nullptr)
    {
        forEachChunk (info.data, info.data + info.size, [&] (const uint8_t* hdr, Chunk c) {
            if (idIs (hdr, "INAM"))
                name_ = fixedString (c.data, c.size);
            else if (idIs (hdr, "ifil") && c.size >= 4)
                versionMajor = rdU16 (c.data);
        });
    }
    if (versionMajor >= 3)
    {
        error = "SF3 (compressed) SoundFonts are not supported - please use an uncompressed .sf2";
        return false;
    }

    // ---- sdta / smpl
    Chunk smpl;
    if (! forEachChunk (sdta.data, sdta.data + sdta.size, [&] (const uint8_t* hdr, Chunk c) {
            if (idIs (hdr, "smpl")) smpl = c;
        }))
    {
        error = "SoundFont sample data is truncated";
        return false;
    }
    if (smpl.data == nullptr || smpl.size < 2)
    {
        error = "SoundFont contains no sample data";
        return false;
    }
    if (((smpl.data - base) & 1) != 0)
    {
        error = "SoundFont sample data is misaligned";
        return false;
    }
    samples_ = reinterpret_cast<const int16_t*> (smpl.data);
    numFrames_ = smpl.size / 2;

    // ---- pdta hydra
    Chunk phdr, pbag, pgen, inst, ibag, igen, shdr;
    bool hasPmod = false, hasImod = false;
    if (! forEachChunk (pdta.data, pdta.data + pdta.size, [&] (const uint8_t* hdr, Chunk c) {
            if (idIs (hdr, "phdr")) phdr = c;
            else if (idIs (hdr, "pbag")) pbag = c;
            else if (idIs (hdr, "pmod")) hasPmod = true;
            else if (idIs (hdr, "pgen")) pgen = c;
            else if (idIs (hdr, "inst")) inst = c;
            else if (idIs (hdr, "ibag")) ibag = c;
            else if (idIs (hdr, "imod")) hasImod = true;
            else if (idIs (hdr, "igen")) igen = c;
            else if (idIs (hdr, "shdr")) shdr = c;
        }))
    {
        error = "SoundFont preset data is truncated";
        return false;
    }
    (void) hasPmod;
    (void) hasImod;

    auto checkChunk = [&error] (const Chunk& c, size_t recordSize, size_t minRecords, const char* id) {
        if (c.data == nullptr || c.size % recordSize != 0 || c.size / recordSize < minRecords)
        {
            error = std::string ("SoundFont is corrupt (bad '") + id + "' chunk)";
            return false;
        }
        return true;
    };
    if (! checkChunk (phdr, 38, 2, "phdr") || ! checkChunk (pbag, 4, 1, "pbag") || ! checkChunk (pgen, 4, 1, "pgen")
        || ! checkChunk (inst, 22, 2, "inst") || ! checkChunk (ibag, 4, 1, "ibag") || ! checkChunk (igen, 4, 1, "igen")
        || ! checkChunk (shdr, 46, 2, "shdr"))
        return false;

    std::vector<RawPreset> presets (phdr.size / 38);
    for (size_t i = 0; i < presets.size(); ++i)
    {
        const uint8_t* r = phdr.data + i * 38;
        presets[i] = { fixedString (r, 20), rdU16 (r + 20), rdU16 (r + 22), rdU16 (r + 24) };
    }
    std::vector<RawInst> insts (inst.size / 22);
    for (size_t i = 0; i < insts.size(); ++i)
    {
        const uint8_t* r = inst.data + i * 22;
        insts[i] = { fixedString (r, 20), rdU16 (r + 20) };
    }
    auto readBags = [] (const Chunk& c) {
        std::vector<RawBag> bags (c.size / 4);
        for (size_t i = 0; i < bags.size(); ++i)
            bags[i] = { rdU16 (c.data + i * 4) };
        return bags;
    };
    auto readGens = [] (const Chunk& c) {
        std::vector<RawGen> gens (c.size / 4);
        for (size_t i = 0; i < gens.size(); ++i)
            gens[i] = { rdU16 (c.data + i * 4), rdU16 (c.data + i * 4 + 2) };
        return gens;
    };
    const auto pbags = readBags (pbag), ibags = readBags (ibag);
    const auto pgens = readGens (pgen), igens = readGens (igen);

    std::vector<RawSample> samples (shdr.size / 46);
    for (size_t i = 0; i < samples.size(); ++i)
    {
        const uint8_t* r = shdr.data + i * 46;
        samples[i] = { fixedString (r, 20), rdU32 (r + 20), rdU32 (r + 24), rdU32 (r + 28), rdU32 (r + 32),
                       rdU32 (r + 36), r[40], static_cast<int8_t> (r[41]), rdU16 (r + 42), rdU16 (r + 44) };
    }
    const size_t numSamples = samples.size() - 1;   // last is the EOS terminal
    for (size_t i = 0; i < numSamples; ++i)
        if (samples[i].type & 0x10)
        {
            error = "SF3 (compressed) samples are not supported - please use an uncompressed .sf2";
            return false;
        }

    // Bag/generator index validation (monotonic and in range).
    auto validateIndices = [&error] (const auto& owners, size_t numBags, const std::vector<RawBag>& bags, size_t numGens, const char* what) {
        for (size_t i = 0; i + 1 < owners.size(); ++i)
            if (owners[i].bagIndex > owners[i + 1].bagIndex || owners[i + 1].bagIndex >= numBags)
            {
                error = std::string ("SoundFont is corrupt (") + what + " zone indices)";
                return false;
            }
        for (size_t i = 0; i + 1 < bags.size(); ++i)
            if (bags[i].genIndex > bags[i + 1].genIndex || bags[i + 1].genIndex > numGens)
            {
                error = std::string ("SoundFont is corrupt (") + what + " generator indices)";
                return false;
            }
        return true;
    };
    if (! validateIndices (presets, pbags.size(), pbags, pgens.size(), "preset")
        || ! validateIndices (insts, ibags.size(), ibags, igens.size(), "instrument"))
        return false;

    // ---- instruments → resolved zones
    struct InstZone { std::array<int32_t, kNumGenerators> v; uint8_t keyLo, keyHi, velLo, velHi; int sample; };
    const size_t numInsts = insts.size() - 1;
    std::vector<std::vector<InstZone>> instZones (numInsts);
    const auto defaults = instrumentDefaults();

    for (size_t i = 0; i < numInsts; ++i)
    {
        const size_t b0 = insts[i].bagIndex, b1 = insts[i + 1].bagIndex;
        Zone global;
        bool haveGlobal = false;
        for (size_t b = b0; b < b1; ++b)
        {
            Zone z = readZone (igens, ibags[b].genIndex, ibags[b + 1].genIndex, kSampleID);
            if (z.index < 0)
            {
                if (b == b0) { global = z; haveGlobal = true; }
                continue;
            }
            if (static_cast<size_t> (z.index) >= numSamples)
                continue;   // invalid sample reference: skip zone

            InstZone iz;
            iz.v = defaults;
            for (int g = 0; g < kNumGenerators; ++g)
            {
                const auto k = static_cast<size_t> (g);
                if (z.set[k])                    iz.v[k] = z.value[k];
                else if (haveGlobal && global.set[k]) iz.v[k] = global.value[k];
            }
            iz.keyLo = z.hasKeyRange ? z.keyLo : (haveGlobal && global.hasKeyRange ? global.keyLo : uint8_t (0));
            iz.keyHi = z.hasKeyRange ? z.keyHi : (haveGlobal && global.hasKeyRange ? global.keyHi : uint8_t (127));
            iz.velLo = z.hasVelRange ? z.velLo : (haveGlobal && global.hasVelRange ? global.velLo : uint8_t (0));
            iz.velHi = z.hasVelRange ? z.velHi : (haveGlobal && global.hasVelRange ? global.velHi : uint8_t (127));
            iz.sample = z.index;
            instZones[i].push_back (iz);
        }
    }

    // ---- presets → flattened regions
    const size_t numPresets = presets.size() - 1;
    struct Flat { Preset preset; std::vector<std::pair<Region, int>> regions; };   // region + sample index
    std::vector<Flat> flat;
    flat.reserve (numPresets);

    for (size_t p = 0; p < numPresets; ++p)
    {
        Flat f;
        f.preset.name = presets[p].name;
        f.preset.bank = presets[p].bank;
        f.preset.program = presets[p].program;

        const size_t b0 = presets[p].bagIndex, b1 = presets[p + 1].bagIndex;
        Zone global;
        bool haveGlobal = false;
        for (size_t b = b0; b < b1; ++b)
        {
            Zone pz = readZone (pgens, pbags[b].genIndex, pbags[b + 1].genIndex, kInstrument);
            if (pz.index < 0)
            {
                if (b == b0) { global = pz; haveGlobal = true; }
                continue;
            }
            if (static_cast<size_t> (pz.index) >= numInsts)
                continue;

            // Preset-level additive values: local overrides preset-global, default 0.
            std::array<int32_t, kNumGenerators> add {};
            for (int g = 0; g < kNumGenerators; ++g)
            {
                const auto k = static_cast<size_t> (g);
                if (isInstrumentOnly (g)) continue;
                if (pz.set[k])                         add[k] = pz.value[k];
                else if (haveGlobal && global.set[k])  add[k] = global.value[k];
            }
            const uint8_t pKeyLo = pz.hasKeyRange ? pz.keyLo : (haveGlobal && global.hasKeyRange ? global.keyLo : uint8_t (0));
            const uint8_t pKeyHi = pz.hasKeyRange ? pz.keyHi : (haveGlobal && global.hasKeyRange ? global.keyHi : uint8_t (127));
            const uint8_t pVelLo = pz.hasVelRange ? pz.velLo : (haveGlobal && global.hasVelRange ? global.velLo : uint8_t (0));
            const uint8_t pVelHi = pz.hasVelRange ? pz.velHi : (haveGlobal && global.hasVelRange ? global.velHi : uint8_t (127));

            for (const auto& iz : instZones[static_cast<size_t> (pz.index)])
            {
                Region r;
                r.keyLo = std::max (pKeyLo, iz.keyLo);
                r.keyHi = std::min (pKeyHi, iz.keyHi);
                r.velLo = std::max (pVelLo, iz.velLo);
                r.velHi = std::min (pVelHi, iz.velHi);
                if (r.keyLo > r.keyHi || r.velLo > r.velHi)
                    continue;

                auto val = [&] (int g) { return iz.v[static_cast<size_t> (g)] + add[static_cast<size_t> (g)]; };
                auto ival = [&] (int g) { return iz.v[static_cast<size_t> (g)]; };

                const RawSample& s = samples[static_cast<size_t> (iz.sample)];
                if (s.type & 0x8000)
                    continue;   // ROM sample: not available

                // Addresses (instrument-only generators).
                const int64_t frames = static_cast<int64_t> (numFrames_);
                int64_t start = int64_t (s.start) + ival (kStartAddrsOffset) + 32768LL * ival (kStartAddrsCoarseOffset);
                int64_t end   = int64_t (s.end) + ival (kEndAddrsOffset) + 32768LL * ival (kEndAddrsCoarseOffset);
                int64_t ls    = int64_t (s.loopStart) + ival (kStartloopAddrsOffset) + 32768LL * ival (kStartloopAddrsCoarseOffset);
                int64_t le    = int64_t (s.loopEnd) + ival (kEndloopAddrsOffset) + 32768LL * ival (kEndloopAddrsCoarseOffset);
                start = clampT<int64_t> (start, 0, frames);
                end = clampT<int64_t> (end, start, frames);
                if (end - start < 2)
                    continue;
                ls = clampT<int64_t> (ls, start, end);
                le = clampT<int64_t> (le, ls, end);

                r.start = static_cast<uint32_t> (start);
                r.end = static_cast<uint32_t> (end);
                r.loopStart = static_cast<uint32_t> (ls);
                r.loopEnd = static_cast<uint32_t> (le);
                r.sampleRate = s.sampleRate >= 400 && s.sampleRate <= 400000 ? s.sampleRate : 44100;

                int mode = ival (kSampleModes) & 3;
                if (mode == 2) mode = 0;
                if (mode != 0 && le - ls < 2) mode = 0;
                r.loopMode = static_cast<uint8_t> (mode);

                const int overrideRoot = ival (kOverridingRootKey);
                r.rootKey = static_cast<int16_t> (overrideRoot >= 0 && overrideRoot <= 127 ? overrideRoot
                                                  : (s.originalPitch <= 127 ? s.originalPitch : 60));
                const int keynum = ival (kKeynum), velocity = ival (kVelocity);
                r.fixedKey = static_cast<int16_t> (keynum >= 0 && keynum <= 127 ? keynum : -1);
                r.fixedVelocity = static_cast<int16_t> (velocity >= 1 && velocity <= 127 ? velocity : -1);
                r.tuneCents = static_cast<float> (clampT (val (kCoarseTune), -120, 120) * 100
                                                  + clampT (val (kFineTune), -99, 99) + s.pitchCorrection);
                r.scaleTuning = static_cast<float> (clampT (val (kScaleTuning), 0, 1200));

                r.attenuationCb = 0.4f * static_cast<float> (clampT (val (kInitialAttenuation), 0, 1440));
                r.pan = static_cast<float> (clampT (val (kPan), -500, 500)) / 1000.0f;

                auto tc = [&] (int g, int lo, int hi) { return static_cast<float> (clampT (val (g), lo, hi)); };
                r.volDelay = tc (kDelayVolEnv, -12000, 5000);
                r.volAttack = tc (kAttackVolEnv, -12000, 8000);
                r.volHold = tc (kHoldVolEnv, -12000, 5000);
                r.volDecay = tc (kDecayVolEnv, -12000, 8000);
                r.volSustainCb = tc (kSustainVolEnv, 0, 1440);
                r.volRelease = tc (kReleaseVolEnv, -12000, 8000);
                r.keyToVolHold = tc (kKeynumToVolEnvHold, -1200, 1200);
                r.keyToVolDecay = tc (kKeynumToVolEnvDecay, -1200, 1200);

                r.modDelay = tc (kDelayModEnv, -12000, 5000);
                r.modAttack = tc (kAttackModEnv, -12000, 8000);
                r.modHold = tc (kHoldModEnv, -12000, 5000);
                r.modDecay = tc (kDecayModEnv, -12000, 8000);
                r.modSustain = tc (kSustainModEnv, 0, 1000);
                r.modRelease = tc (kReleaseModEnv, -12000, 8000);
                r.keyToModHold = tc (kKeynumToModEnvHold, -1200, 1200);
                r.keyToModDecay = tc (kKeynumToModEnvDecay, -1200, 1200);
                r.modEnvToFilterFc = tc (kModEnvToFilterFc, -12000, 12000);

                r.filterFc = tc (kInitialFilterFc, 1500, 13500);
                r.filterQ = tc (kInitialFilterQ, 0, 960);
                r.exclusiveClass = static_cast<int16_t> (clampT (ival (kExclusiveClass), 0, 127));

                f.regions.emplace_back (r, iz.sample);
            }
        }

        // Linked stereo samples with centred pan: spread them hard L/R when
        // both halves of the pair are used by this preset.
        for (auto& [region, sampleIndex] : f.regions)
        {
            const RawSample& s = samples[static_cast<size_t> (sampleIndex)];
            const uint16_t kind = s.type & 0x0F;
            if (region.pan != 0.0f || (kind != 2 && kind != 4))
                continue;
            const bool partnerUsed = std::any_of (f.regions.begin(), f.regions.end(), [&] (const auto& other) {
                return other.second == s.link;
            });
            if (partnerUsed)
                region.pan = (kind == 4) ? -0.5f : 0.5f;   // 4 = left, 2 = right
        }

        flat.push_back (std::move (f));
    }

    std::stable_sort (flat.begin(), flat.end(), [] (const Flat& a, const Flat& b) {
        return a.preset.bank != b.preset.bank ? a.preset.bank < b.preset.bank : a.preset.program < b.preset.program;
    });

    size_t totalRegions = 0;
    for (const auto& f : flat)
        totalRegions += f.regions.size();
    regions_.reserve (totalRegions);
    presets_.reserve (flat.size());
    for (auto& f : flat)
    {
        f.preset.firstRegion = static_cast<uint32_t> (regions_.size());
        f.preset.numRegions = static_cast<uint32_t> (f.regions.size());
        for (const auto& r : f.regions)
            regions_.push_back (r.first);
        presets_.push_back (std::move (f.preset));
    }

    if (presets_.empty())
    {
        error = "SoundFont contains no presets";
        return false;
    }
    return true;
}

} // namespace Sound
