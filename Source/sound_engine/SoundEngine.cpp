#include "SoundEngine.h"
#include "instruments/ElectricPianoInstrument.h"
#include "instruments/PianoInstrument.h"
#include "soundfont/SoundFontInstrument.h"
#include <algorithm>
#include <cmath>

namespace Sound {

static_assert (Midi::kNumSources * Midi::kNumChannels <= VoicePool::kMaxSlots,
               "VoicePool must have a sustain/voice slot for every (source, channel)");

namespace {

// Instrument order in instruments_: synth piano, synth EP, then the SF slots.
enum InstrumentId { kSynthPiano = 0, kSynthEPiano = 1, kFirstSoundFont = 2 };

struct SynthEntry
{
    int instrument;
    int preset;
};

// Synth sounds (index = synth sound number).
constexpr SynthEntry kSynths[] = {
    { kSynthPiano, 0 },  // 0 Concert Grand
    { kSynthPiano, 1 },  // 1 Bright Grand
    { kSynthPiano, 2 },  // 2 Mellow Grand
    { kSynthPiano, 3 },  // 3 Upright Piano
    { kSynthEPiano, 0 }, // 4 Classic Tine EP
    { kSynthEPiano, 1 }, // 5 Suitcase Tremolo EP
    { kSynthEPiano, 2 }, // 6 Bright FM EP
    { kSynthEPiano, 3 }, // 7 Reed EP
};

struct SoundEntry
{
    int soundFontSlot;   ///< -1 unless an SF2 sound
    int synth;           ///< synth sound (fallback for sample-based sounds)
    const char* name;
    int sfzSlot = -1;    ///< -1 unless an SFZ sound
};

// Fixed order — this index is saved as a host parameter. Append only.
constexpr SoundEntry kSounds[] = {
    { 0, 0, "Grand Piano (SF2)" },
    { 1, 3, "Upright Piano (SF2)" },
    { 2, 4, "Electric Piano (SF2)" },
    { 3, 0, "Custom SoundFont" },
    { -1, 0, "Synth Concert Grand" },
    { -1, 1, "Synth Bright Grand" },
    { -1, 2, "Synth Mellow Grand" },
    { -1, 3, "Synth Upright Piano" },
    { -1, 4, "Synth Classic Tine EP" },
    { -1, 5, "Synth Suitcase Tremolo EP" },
    { -1, 6, "Synth Bright FM EP" },
    { -1, 7, "Synth Reed EP" },
    { -1, 0, "Grand Piano (SFZ)", 0 },
    { -1, 4, "Electric Piano (SFZ)", 1 },
    { -1, 0, "Custom SFZ", 2 },
};

constexpr int kNumSounds = static_cast<int> (sizeof (kSounds) / sizeof (kSounds[0]));

constexpr float kReverbRoomSize = 0.78f;
constexpr float kReverbDamping  = 0.45f;
constexpr float kReverbWidth    = 1.0f;
constexpr double kSmoothingSeconds = 0.02;
constexpr float kSilenceThreshold = 1.0e-5f;     // -100 dBFS
constexpr double kSilenceHoldSeconds = 0.1;

bool validSlot (int slot) noexcept { return slot >= 0 && slot < SoundEngine::kNumSoundFontSlots; }
bool validSfzSlot (int slot) noexcept { return slot >= 0 && slot < SoundEngine::kNumSfzSlots; }

/** Holds the per-block SFZ locks; releases them on every exit path of process(). */
struct SfzBlockGuard
{
    std::array<std::unique_ptr<SfzPlayer>, SoundEngine::kNumSfzSlots>& players;
    std::array<bool, SoundEngine::kNumSfzSlots>& locked;

    ~SfzBlockGuard()
    {
        for (size_t i = 0; i < locked.size(); ++i)
            if (locked[i])
            {
                players[i]->endBlock();
                locked[i] = false;
            }
    }
};

} // namespace

SoundEngine::SoundEngine()
{
    // Order must match InstrumentId.
    instruments_.push_back (std::make_unique<PianoInstrument>());
    instruments_.push_back (std::make_unique<ElectricPianoInstrument>());
    for (int i = 0; i < kNumSoundFontSlots; ++i)
    {
        auto sf = std::make_unique<SoundFontInstrument>();
        soundFonts_[static_cast<size_t> (i)] = sf.get();
        instruments_.push_back (std::move (sf));
    }

    for (auto& p : sfz_)
        p = std::make_unique<SfzPlayer>();

    gain_.snapTo (1.0f);
    reverbMix_.snapTo (0.2f);
    setSound (getDefaultSound());
}

SoundEngine::~SoundEngine() = default;

int SoundEngine::getNumSounds() noexcept { return kNumSounds; }

const char* SoundEngine::getSoundName (int soundIndex) noexcept
{
    return (soundIndex >= 0 && soundIndex < kNumSounds) ? kSounds[soundIndex].name : "";
}

int SoundEngine::getSoundFontSlot (int soundIndex) noexcept
{
    return (soundIndex >= 0 && soundIndex < kNumSounds) ? kSounds[soundIndex].soundFontSlot : -1;
}

int SoundEngine::getSfzSlot (int soundIndex) noexcept
{
    return (soundIndex >= 0 && soundIndex < kNumSounds) ? kSounds[soundIndex].sfzSlot : -1;
}

bool SoundEngine::loadSfz (int slot, const std::string& utf8Path, std::string& error)
{
    if (! validSfzSlot (slot))
    {
        error = "Invalid SFZ slot";
        return false;
    }
    return sfz_[static_cast<size_t> (slot)]->load (utf8Path, error);
}

void SoundEngine::unloadSfz (int slot)
{
    if (validSfzSlot (slot))
        sfz_[static_cast<size_t> (slot)]->unload();
}

bool SoundEngine::isSfzLoaded (int slot) const noexcept
{
    return validSfzSlot (slot) && sfz_[static_cast<size_t> (slot)]->isLoaded();
}

void SoundEngine::prepare (double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    const int blockSize = std::max (1, maxBlockSize);

    for (auto& inst : instruments_)
        inst->prepare (sampleRate_, blockSize);
    for (auto& p : sfz_)
        p->prepare (sampleRate_, blockSize);   // waits for a running SFZ load

    reverb_.prepare (sampleRate_);
    reverb_.setParameters (kReverbRoomSize, kReverbDamping, kReverbWidth);

    gain_.prepare (sampleRate_, kSmoothingSeconds);
    reverbMix_.prepare (sampleRate_, kSmoothingSeconds);
    gain_.snap();
    reverbMix_.snap();

    dcL_.prepare (sampleRate_);
    dcR_.prepare (sampleRate_);

    tailSilent_ = true;
    quietSamples_ = 0;
    prepared_ = true;
    setSound (sound_);
}

void SoundEngine::reset() noexcept
{
    for (auto& inst : instruments_)
        inst->reset();
    for (auto& p : sfz_)
        if (p->beginBlock())
        {
            p->allSoundOff();
            p->endBlock();
        }
    sfzWasActive_ = false;
    reverb_.clear();
    dcL_.reset();
    dcR_.reset();
    gain_.snap();
    reverbMix_.snap();
    tailSilent_ = true;
    quietSamples_ = 0;
}

void SoundEngine::setEnabled (bool enabled) noexcept
{
    if (enabled == enabled_)
        return;
    enabled_ = enabled;
    if (! enabled_)
    {
        for (auto& inst : instruments_)
            inst->releaseAll();   // natural release, tails ring out
        sfzReleasePending_ = true;
    }
}

void SoundEngine::setSound (int soundIndex) noexcept
{
    sound_ = std::clamp (soundIndex, 0, kNumSounds - 1);
    Instrument* unused = nullptr;
    selectSynth (kSounds[sound_].synth, unused);   // keeps synth instrument FX (e.g. tremolo) in sync
}

void SoundEngine::selectSynth (int synthIndex, Instrument*& instrument) noexcept
{
    const auto& s = kSynths[std::clamp (synthIndex, 0, 7)];
    instrument = instruments_[static_cast<size_t> (s.instrument)].get();
    instrument->setPreset (s.preset);
}

void SoundEngine::setVolumeDb (float dB) noexcept
{
    gain_.setTarget (dB <= -100.0f ? 0.0f : dsp::dbToGain (std::min (dB, 24.0f)));
}

void SoundEngine::setReverbMix (float mix01) noexcept
{
    reverbMix_.setTarget (std::clamp (mix01, 0.0f, 1.0f));
}

void SoundEngine::setSoundFontPreset (int slot, int presetIndex) noexcept
{
    if (validSlot (slot))
        soundFonts_[static_cast<size_t> (slot)]->setPreset (presetIndex);
}

void SoundEngine::setSoundFont (int slot, std::shared_ptr<const SoundFont> font)
{
    if (validSlot (slot))
        soundFonts_[static_cast<size_t> (slot)]->setSoundFont (std::move (font));
}

void SoundEngine::collectGarbage()
{
    for (auto* sf : soundFonts_)
        sf->collectGarbage();
}

bool SoundEngine::isSoundFontActive (int slot) const noexcept
{
    return validSlot (slot) && soundFonts_[static_cast<size_t> (slot)]->isFontActive();
}

int SoundEngine::getActiveVoiceCount() const noexcept
{
    int n = 0;
    for (const auto& inst : instruments_)
        n += inst->getActiveVoiceCount();
    return n;
}

bool SoundEngine::anyInstrumentActive() const noexcept
{
    for (const auto& inst : instruments_)
        if (inst->isActive())
            return true;
    return sfzWasActive_;
}

bool SoundEngine::isSilent() const noexcept
{
    return tailSilent_ && ! anyInstrumentActive();
}

void SoundEngine::noteOn (int slot, int note, float velocity) noexcept
{
    const auto& entry = kSounds[sound_];
    if (entry.sfzSlot >= 0)
    {
        const auto s = static_cast<size_t> (entry.sfzSlot);
        if (sfzLocked_[s] && sfz_[s]->isLoaded())
        {
            sfz_[s]->noteOn (note, velocity);
            sfzWasActive_ = true;
            return;
        }
    }

    if (entry.soundFontSlot >= 0)
    {
        auto* sf = soundFonts_[static_cast<size_t> (entry.soundFontSlot)];
        if (sf->getFont() != nullptr && sf->getFont()->getNumPresets() > 0)
        {
            sf->noteOn (slot, note, velocity);
            return;
        }
    }

    Instrument* synth = nullptr;
    selectSynth (entry.synth, synth);
    synth->noteOn (slot, note, velocity);
}

void SoundEngine::handleEvent (const Midi::MidiEvent& e) noexcept
{
    const int slot = e.slot();

    if (e.isNoteOn())
    {
        if (enabled_)
            noteOn (slot, e.note(), e.velocityNormalised());
    }
    else if (e.isNoteOff())
    {
        for (auto& inst : instruments_)
            inst->noteOff (slot, e.note());
        for (size_t i = 0; i < sfz_.size(); ++i)
            if (sfzLocked_[i])
                sfz_[i]->noteOff (e.note());
    }
    else if (e.isSustain())
    {
        for (auto& inst : instruments_)
            inst->setSustain (slot, e.isSustainDown());
        for (size_t i = 0; i < sfz_.size(); ++i)
            if (sfzLocked_[i])
                sfz_[i]->controller (64, e.data2);   // sfizz keeps one MIDI state (pedal noise, sustain)
    }
    else if (e.isAllNotesOff())
    {
        for (auto& inst : instruments_)
            inst->allNotesOff (slot);
        for (size_t i = 0; i < sfz_.size(); ++i)
            if (sfzLocked_[i])
                sfz_[i]->controller (123, 0);
    }
    else if (e.isAllSoundOff())
    {
        for (auto& inst : instruments_)
            inst->allSoundOff (slot);
        for (size_t i = 0; i < sfz_.size(); ++i)
            if (sfzLocked_[i])
                sfz_[i]->allSoundOff();
    }
}

void SoundEngine::renderInstruments (float* left, float* right, int numSamples) noexcept
{
    if (numSamples <= 0)
        return;
    for (auto& inst : instruments_)
        inst->render (left, right, numSamples);
    for (size_t i = 0; i < sfz_.size(); ++i)
        if (sfzLocked_[i] && sfz_[i]->isLoaded())
            sfz_[i]->render (left, right, numSamples);
}

void SoundEngine::process (const Midi::MidiEvent* events, int numEvents, float* left, float* right, int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    std::fill (left, left + numSamples, 0.0f);
    std::fill (right, right + numSamples, 0.0f);

    if (! prepared_)
        return;

    // Adopt newly posted SoundFonts (kills that slot's voices, never allocates).
    for (auto* sf : soundFonts_)
        sf->updateFont();

    // SFZ players: try-lock for this block (a player being loaded stays silent).
    SfzBlockGuard sfzGuard { sfz_, sfzLocked_ };
    bool sfzAnyLocked = false;
    for (size_t i = 0; i < sfz_.size(); ++i)
    {
        sfzLocked_[i] = sfz_[i]->beginBlock();
        if (! sfzLocked_[i])
            continue;
        sfzAnyLocked = true;
        sfz_[i]->setFreeWheeling (nonRealtime_);
        if (sfzReleasePending_)
        {
            sfz_[i]->controller (64, 0);
            sfz_[i]->controller (123, 0);
        }
    }
    if (sfzAnyLocked)
        sfzReleasePending_ = false;

    const bool activeAtStart = anyInstrumentActive();

    // Sample-accurate segment rendering between events.
    int pos = 0;
    bool startedVoice = false;
    for (int i = 0; i < numEvents; ++i)
    {
        const auto& e = events[i];
        const int offset = std::clamp (static_cast<int> (e.sampleOffset), 0, numSamples - 1);
        if (offset > pos)
        {
            renderInstruments (left + pos, right + pos, offset - pos);
            pos = offset;
        }
        handleEvent (e);
        startedVoice = startedVoice || (e.isNoteOn() && enabled_);
    }
    if (pos < numSamples)
        renderInstruments (left + pos, right + pos, numSamples - pos);

    // Track SFZ voice activity (only observable while locked; a loading player is silent).
    bool sfzActive = false;
    for (size_t i = 0; i < sfz_.size(); ++i)
        if (sfzLocked_[i] && sfz_[i]->isLoaded() && sfz_[i]->getActiveVoiceCount() > 0)
            sfzActive = true;
    sfzWasActive_ = sfzActive;

    if (tailSilent_ && ! activeAtStart && ! startedVoice)
        return;   // fully idle: output stays zero, ~no CPU

    if (tailSilent_)
    {
        // Leaving the idle state: nothing was audible, so jump straight to the
        // current settings instead of ramping from stale values.
        gain_.snap();
        reverbMix_.snap();
        tailSilent_ = false;
    }

    // Master chain.
    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = gain_.next();
        const float mix = reverbMix_.next();
        float l = left[i] * g;
        float r = right[i] * g;

        float wetL, wetR;
        reverb_.process (l, r, wetL, wetR);
        l += wetL * mix;
        r += wetR * mix;

        l = dsp::safetyClip (dcL_.process (l));
        r = dsp::safetyClip (dcR_.process (r));

        left[i] = l;
        right[i] = r;
        peak = std::max (peak, std::max (std::abs (l), std::abs (r)));
    }

    // Idle detection: no voices and the reverb tail has died away.
    if (! anyInstrumentActive() && peak < kSilenceThreshold)
    {
        quietSamples_ += numSamples;
        if (quietSamples_ >= static_cast<int> (kSilenceHoldSeconds * sampleRate_))
        {
            reverb_.clear();
            dcL_.reset();
            dcR_.reset();
            tailSilent_ = true;
            quietSamples_ = 0;
        }
    }
    else
    {
        quietSamples_ = 0;
    }
}

} // namespace Sound
