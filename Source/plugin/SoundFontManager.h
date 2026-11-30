#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include "sound_engine/SoundEngine.h"
#include "sound_engine/soundfont/SoundFont.h"
#include <array>
#include <memory>
#include <mutex>
#include <vector>

/**
 * SoundFontManager — message-thread side of the SoundFont slots of
 * Sound::SoundEngine.
 *
 * Slots 0..2 are the bundled SoundFonts (found next to the plugin binary),
 * slot 3 is a user-chosen ("custom") .sf2 file. Loading is lazy and happens
 * on a background thread: only the slot of the currently selected sound is
 * loaded; a slot that has not been selected for kIdleUnloadSeconds is
 * unloaded to free memory. Loaded SoundFonts are shared between all plugin
 * instances in the process (weak cache keyed by path).
 *
 * While a slot is not ready, the engine plays the sound's synthesized
 * fallback, so there is always audio.
 *
 * Threading: every public member is message-thread only, except that the
 * loader thread touches the private results queue (mutex, never the audio
 * thread).
 */
class SoundFontManager
{
public:
    static constexpr int kNumSlots = Sound::SoundEngine::kNumSoundFontSlots;
    static constexpr int kCustomSlot = kNumSlots - 1;
    static constexpr double kIdleUnloadSeconds = 20.0;

    enum class SlotState { Empty, Missing, Loading, Ready, Failed };

    struct SlotInfo
    {
        SlotState state = SlotState::Empty;
        juce::File file;
        juce::String fontName;
        juce::String error;
        juce::StringArray presetNames;
        size_t memoryBytes = 0;
    };

    explicit SoundFontManager (Sound::SoundEngine& engine);
    ~SoundFontManager();

    /** Bundled file name for slots 0..2 (e.g. "GrandPiano-YDP.sf2"); empty for the custom slot. */
    static juce::String getBundledFileName (int slot);

    /** Directories searched for bundled SoundFonts, in priority order. */
    static juce::Array<juce::File> getSearchDirectories();

    /** Located bundled file for a slot, or juce::File() if not found. */
    static juce::File findBundledSoundFont (int slot);

    /** Periodic housekeeping (call from a message-thread timer). */
    void update (int selectedSlot);

    /** Choose the custom .sf2 file (empty File = none). Loads when the custom sound is selected. */
    void setCustomFile (const juce::File& file);
    juce::File getCustomFile() const { return customFile_; }

    SlotInfo getSlotInfo (int slot) const;

    /** Process-wide cache: returns an already loaded font for this file or loads it. Thread-safe. */
    static std::shared_ptr<const Sound::SoundFont> loadShared (const juce::File& file, juce::String& error);

private:
    struct Slot
    {
        SlotInfo info;
        std::shared_ptr<const Sound::SoundFont> font;
        double lastSelectedMs = 0.0;
        int generation = 0;
    };

    struct LoadResult
    {
        int slot = 0;
        int generation = 0;
        std::shared_ptr<const Sound::SoundFont> font;
        juce::String error;
    };

    void startLoad (int slot, const juce::File& file);
    void applyResults();
    void unload (int slot);

    Sound::SoundEngine& engine_;
    std::array<Slot, kNumSlots> slots_;
    juce::File customFile_;
    juce::ThreadPool loader_ { 1 };

    std::mutex resultsMutex_;
    std::vector<LoadResult> results_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoundFontManager)
};
