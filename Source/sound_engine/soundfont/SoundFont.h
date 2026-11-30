#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Sound {

/**
 * SoundFont — an immutable, parsed SoundFont 2 (.sf2) file.
 *
 * Loading (non-real-time) parses the RIFF structure, resolves the SF2 2.04
 * generator model (instrument defaults / global / local zones, additive
 * preset-level generators, key/velocity range intersection) and flattens
 * every preset into a list of playable Regions. The raw file bytes are kept
 * in one buffer and the 16-bit sample data is read straight out of it, so
 * memory use ~= file size.
 *
 * After loading the object is immutable and may be shared (read-only) by any
 * number of threads/plugin instances. Unsupported: SF3 / compressed samples
 * (rejected with an error), 24-bit sm24 data (ignored), ROM samples (skipped),
 * modulator lists (only the SF2 default velocity modulators are applied by
 * the sampler).
 */
class SoundFont
{
public:
    /** One playable zone: a sample with its fully resolved parameters. */
    struct Region
    {
        uint8_t keyLo = 0, keyHi = 127, velLo = 0, velHi = 127;

        // Sample playback (absolute frame indices into getSampleData()).
        uint32_t start = 0, end = 0, loopStart = 0, loopEnd = 0;
        uint32_t sampleRate = 44100;
        uint8_t loopMode = 0;          ///< 0 none, 1 continuous, 3 loop until release
        int16_t rootKey = 60;
        int16_t fixedKey = -1;         ///< keynum generator (-1 = played key)
        int16_t fixedVelocity = -1;    ///< velocity generator (-1 = played velocity)
        float tuneCents = 0.0f;        ///< coarse*100 + fine + sample pitch correction
        float scaleTuning = 100.0f;    ///< cents per key

        // Level / pan.
        float attenuationCb = 0.0f;    ///< initialAttenuation with the EMU 0.4 factor applied
        float pan = 0.0f;              ///< -0.5 (left) .. +0.5 (right)

        // Volume envelope (timecents; sustain in cB of attenuation).
        float volDelay = -12000, volAttack = -12000, volHold = -12000, volDecay = -12000;
        float volSustainCb = 0, volRelease = -12000;
        float keyToVolHold = 0, keyToVolDecay = 0;

        // Modulation envelope (timecents; sustain in 0.1 % units) — used for the filter.
        float modDelay = -12000, modAttack = -12000, modHold = -12000, modDecay = -12000;
        float modSustain = 0, modRelease = -12000;
        float keyToModHold = 0, keyToModDecay = 0;
        float modEnvToFilterFc = 0;    ///< cents

        // Filter.
        float filterFc = 13500;        ///< absolute cents
        float filterQ = 0;             ///< cB

        int16_t exclusiveClass = 0;
    };

    struct Preset
    {
        std::string name;
        int bank = 0;
        int program = 0;
        uint32_t firstRegion = 0;
        uint32_t numRegions = 0;
    };

    /** Non-real-time. On failure returns nullptr and sets `error`. utf8Path may contain any Unicode. */
    static std::unique_ptr<SoundFont> loadFromFile (const std::string& utf8Path, std::string& error);
    static std::unique_ptr<SoundFont> loadFromMemory (const void* data, size_t size, std::string& error);

    SoundFont (const SoundFont&) = delete;
    SoundFont& operator= (const SoundFont&) = delete;

    const std::string& getName() const noexcept { return name_; }

    /** Presets sorted by bank, then program. */
    int getNumPresets() const noexcept { return static_cast<int> (presets_.size()); }
    const std::string& getPresetName (int i) const noexcept;
    int getPresetBank (int i) const noexcept;
    int getPresetProgram (int i) const noexcept;

    /** Approximate memory held by this object (file buffer + region tables). */
    size_t getMemoryBytes() const noexcept;

    // ----------------------------------------------------- playback access (RT-safe)
    const Region* getRegions (int presetIndex, int& count) const noexcept;
    const int16_t* getSampleData() const noexcept { return samples_; }
    size_t getNumSampleFrames() const noexcept { return numFrames_; }

private:
    SoundFont() = default;
    bool parse (std::string& error);

    std::vector<uint8_t> bytes_;
    const int16_t* samples_ = nullptr;
    size_t numFrames_ = 0;
    std::string name_;
    std::vector<Preset> presets_;
    std::vector<Region> regions_;
};

} // namespace Sound
