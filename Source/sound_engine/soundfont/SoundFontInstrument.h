#pragma once

#include "../../midi/RealtimeHandoff.h"
#include "../Instrument.h"
#include "SoundFont.h"
#include <atomic>
#include <memory>

namespace Sound {

/**
 * SoundFontInstrument — SF2 sample player (one per sound-font slot).
 *
 * Holds its SoundFont through a RealtimeHandoff so fonts can be loaded and
 * swapped from the message thread while audio runs:
 *   - message thread: setSoundFont() posts a Holder (nullptr font = unload);
 *     collectGarbage() frees holders the audio thread has retired.
 *   - audio thread: updateFont() adopts a pending holder. It first hard-kills
 *     its voices (they point into the old font's sample data), then switches.
 *     The audio thread never touches the shared_ptr reference count — it only
 *     uses holder->font.get(); holders are destroyed on the message thread.
 *
 * Each note is one SampleVoice with up to kMaxLayers layers (one per matching
 * region — stereo pairs are two layers), so the VoicePool's one voice per
 * (slot, note) semantics are preserved. Polyphony 64 (+8 reserve).
 */
class SoundFontInstrument : public Instrument
{
public:
    struct Holder
    {
        std::shared_ptr<const SoundFont> font;
    };

    static constexpr int kPolyphony = 64;
    static constexpr int kReserveVoices = 8;
    static constexpr int kMaxLayers = 8;

    /** Fixed output trim applied to every SoundFont voice (not per-file normalisation). */
    static constexpr float kOutputTrimDb = -14.0f;

    SoundFontInstrument();
    ~SoundFontInstrument() override;

    const char* getName() const noexcept override { return "SoundFont"; }
    int getNumPresets() const noexcept override;
    const char* getPresetName (int index) const noexcept override;

    /** Stores the requested preset; it is clamped to the active font at note-on. */
    void setPreset (int index) noexcept override;

    // ---------------------------------------------------------------- message thread
    void setSoundFont (std::shared_ptr<const SoundFont> font);
    void collectGarbage();

    // ------------------------------------------------------------------ audio thread
    /** Adopt a newly posted font, if any. Returns true if the active font changed. */
    bool updateFont() noexcept;
    const SoundFont* getFont() const noexcept { return font_; }

    // -------------------------------------------------------------------- any thread
    bool isFontActive() const noexcept { return fontActive_.load (std::memory_order_acquire); }

protected:
    std::unique_ptr<Voice> createVoice() override;
    void beforeNoteOn (int slot, int note, float velocity) noexcept override;

private:
    Midi::RealtimeHandoff<Holder> handoff_;
    const SoundFont* font_ = nullptr;
    std::atomic<bool> fontActive_ { false };
};

} // namespace Sound
