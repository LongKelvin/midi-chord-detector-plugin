#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace Sound {

/**
 * Voice — abstract, polyphonic sound generator for one note.
 *
 * The non-virtual part holds the bookkeeping the VoicePool needs (key, age,
 * held/sustained state) and implements a click-free fade-out used for voice
 * stealing, re-strikes and "all sound off". Subclasses implement the actual
 * synthesis via the protected hooks.
 *
 * Real-time safety: everything except prepare() is RT-safe (no allocation,
 * no locks). Voices never know about other voices or the engine.
 */
class Voice
{
public:
    virtual ~Voice() = default;

    // ------------------------------------------------------------ lifecycle
    /** NOT real-time safe. Called once per sample-rate/block-size change. */
    void prepare (double sampleRate, int maxBlockSize)
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        onPrepare (sampleRate_, maxBlockSize);
        kill();
    }

    /** Start a note. presetIndex selects the instrument-specific parameter set. */
    void start (int slot, int note, float velocity, int presetIndex, uint64_t age) noexcept
    {
        slot_ = slot;
        note_ = note;
        age_ = age;
        held_ = true;
        sustained_ = false;
        released_ = false;
        fading_ = false;
        fadeGain_ = 1.0f;
        fadeStep_ = 0.0f;
        active_ = true;
        onStart (note, velocity, presetIndex);
    }

    /** Key released (and not held by the sustain pedal): enter the natural release. */
    void release() noexcept
    {
        if (! active_)
            return;
        held_ = false;
        sustained_ = false;
        if (! released_)
        {
            released_ = true;
            onRelease();
        }
    }

    /** Key released while the pedal is down: keep sounding until pedal up. */
    void setSustained() noexcept
    {
        if (! active_ || released_)
            return;
        held_ = false;
        sustained_ = true;
    }

    /** Click-free fade to silence over the given time, then the voice becomes free. */
    void fadeOut (double seconds) noexcept
    {
        if (! active_)
            return;
        const float samples = static_cast<float> (std::max (1.0, seconds * sampleRate_));
        const float step = fadeGain_ / samples;
        if (! fading_ || step > fadeStep_)    // never slow down an existing, faster fade
            fadeStep_ = step;
        fading_ = true;
        held_ = false;
        sustained_ = false;
    }

    /** Immediate silence (may click — only used when nothing else is possible, or on reset). */
    void kill() noexcept
    {
        active_ = false;
        fading_ = false;
        held_ = false;
        sustained_ = false;
        released_ = false;
        onKill();
    }

    /** Render and ADD into left/right. */
    void render (float* left, float* right, int numSamples) noexcept
    {
        if (! active_)
            return;

        if (! fading_)
        {
            if (! renderVoice (left, right, numSamples))
                kill();
            return;
        }

        int done = 0;
        while (done < numSamples && active_)
        {
            const int n = std::min (kScratchSize, numSamples - done);
            std::fill (scratchL_.begin(), scratchL_.begin() + n, 0.0f);
            std::fill (scratchR_.begin(), scratchR_.begin() + n, 0.0f);
            const bool alive = renderVoice (scratchL_.data(), scratchR_.data(), n);

            for (int i = 0; i < n; ++i)
            {
                left[done + i]  += scratchL_[static_cast<size_t> (i)] * fadeGain_;
                right[done + i] += scratchR_[static_cast<size_t> (i)] * fadeGain_;
                fadeGain_ -= fadeStep_;
                if (fadeGain_ <= 0.0f)
                {
                    kill();
                    return;
                }
            }

            if (! alive)
            {
                kill();
                return;
            }
            done += n;
        }
    }

    // --------------------------------------------------------------- queries
    bool isActive()    const noexcept { return active_; }
    bool isHeld()      const noexcept { return active_ && held_; }
    bool isSustained() const noexcept { return active_ && sustained_; }
    bool isReleased()  const noexcept { return active_ && released_; }
    bool isFading()    const noexcept { return active_ && fading_; }
    int  getSlot()     const noexcept { return slot_; }
    int  getNote()     const noexcept { return note_; }
    uint64_t getAge()  const noexcept { return age_; }

    /** Approximate current output amplitude (used to pick the quietest voice to steal). */
    virtual float getLevel() const noexcept = 0;

protected:
    virtual void onPrepare (double sampleRate, int maxBlockSize) { (void) sampleRate; (void) maxBlockSize; }
    virtual void onStart (int note, float velocity, int presetIndex) noexcept = 0;
    virtual void onRelease() noexcept = 0;
    virtual void onKill() noexcept {}

    /** ADD numSamples into left/right. Return false once the voice has fully decayed. */
    virtual bool renderVoice (float* left, float* right, int numSamples) noexcept = 0;

    double sampleRate_ = 44100.0;

private:
    static constexpr int kScratchSize = 64;
    std::array<float, kScratchSize> scratchL_ {};
    std::array<float, kScratchSize> scratchR_ {};

    int slot_ = 0;
    int note_ = -1;
    uint64_t age_ = 0;
    bool active_ = false;
    bool held_ = false;
    bool sustained_ = false;
    bool released_ = false;
    bool fading_ = false;
    float fadeGain_ = 1.0f;
    float fadeStep_ = 0.0f;
};

} // namespace Sound
