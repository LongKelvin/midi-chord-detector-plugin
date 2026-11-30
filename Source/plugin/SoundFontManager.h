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
 * SoundFontManager — message-thread side of the sample-based sound slots of
 * Sound::SoundEngine:
 *
 *  - SF2 slots 0..2: bundled SoundFonts; SF2 slot 3: user .sf2 file.
 *    Loaded into memory, shared between plugin instances (weak cache).
 *  - SFZ slots 0..1: bundled SFZ libraries; SFZ slot 2: user .sfz file.
 *    Played by sfizz (disk streaming). A slot's "presets" are its .sfz files
 *    (bundled library files, or the .sfz files next to a custom pick).
 *
 * Loading is lazy and runs on one background thread: only the slot of the
 * currently selected sound is loaded; slots not selected for
 * kIdleUnloadSeconds are unloaded. While a slot is not ready the engine plays
 * the sound's synthesized fallback, so there is always audio.
 *
 * Bundled files are searched (in order) in: the plugin bundle's
 * Contents/Resources/SoundFonts, a SoundFonts folder next to the binary, the
 * per-user data folder, and (test builds) MCD_DEV_SOUNDFONT_DIR.
 *
 * Threading: all public members are message-thread only; the loader thread
 * only touches the private results queue (mutex, never the audio thread).
 */
class SoundFontManager
{
public:
    static constexpr int kNumSlots = Sound::SoundEngine::kNumSoundFontSlots;
    static constexpr int kCustomSlot = kNumSlots - 1;
    static constexpr int kNumSfzSlots = Sound::SoundEngine::kNumSfzSlots;
    static constexpr int kCustomSfzSlot = kNumSfzSlots - 1;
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

    // ------------------------------------------------------------------ locations
    /** Bundled file name for SF2 slots 0..2 (e.g. "GrandPiano-YDP.sf2"); empty for the custom slot. */
    static juce::String getBundledFileName (int slot);
    /** Bundled library folder for SFZ slots 0..1 (e.g. "SalamanderGrandPiano"); empty for the custom slot. */
    static juce::String getBundledSfzFolder (int sfzSlot);

    static juce::Array<juce::File> getSearchDirectories();
    static juce::File findBundledSoundFont (int slot);
    /** .sfz files of a bundled SFZ library (sorted, preferred file first), or empty. */
    static juce::Array<juce::File> findBundledSfzFiles (int sfzSlot);

    // ------------------------------------------------------------------ housekeeping
    /**
     * Periodic update (message-thread timer). Pass -1 for slots that are not
     * selected (or when the built-in sound is off); sfzPreset selects the .sfz
     * file of the selected SFZ slot.
     */
    void update (int selectedSlot, int selectedSfzSlot = -1, int sfzPreset = 0);

    // ------------------------------------------------------------------ custom files
    void setCustomFile (const juce::File& file);
    juce::File getCustomFile() const { return customFile_; }

    /** Sets the custom .sfz file; returns its index among the .sfz files of its folder (= preset index). */
    int setCustomSfzFile (const juce::File& file);
    juce::File getCustomSfzFile() const { return customSfzFile_; }

    SlotInfo getSlotInfo (int slot) const;
    SlotInfo getSfzSlotInfo (int sfzSlot) const;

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

    struct SfzSlot
    {
        SlotInfo info;
        juce::Array<juce::File> files;   ///< selectable .sfz files ("presets")
        juce::File loadedFile;
        double lastSelectedMs = 0.0;
        int generation = 0;
        bool busy = false;               ///< a load/unload job is queued or running
    };

    struct LoadResult
    {
        bool isSfz = false;
        int slot = 0;
        int generation = 0;
        std::shared_ptr<const Sound::SoundFont> font;   // SF2 only
        bool ok = false;                                 // SFZ only
        juce::File file;
        juce::String error;
    };

    void startLoad (int slot, const juce::File& file);
    void startSfzJob (int sfzSlot, const juce::File& fileOrNone);
    void applyResults();
    void unload (int slot);
    void updateSfzSlot (int sfzSlot, int preset, double now);
    void refreshSfzFiles (int sfzSlot);

    Sound::SoundEngine& engine_;
    std::array<Slot, kNumSlots> slots_;
    std::array<SfzSlot, kNumSfzSlots> sfzSlots_;
    juce::File customFile_, customSfzFile_;
    juce::ThreadPool loader_ { 1 };

    std::mutex resultsMutex_;
    std::vector<LoadResult> results_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoundFontManager)
};
