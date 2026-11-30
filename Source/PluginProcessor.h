#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "chord_detection/api/ChordAnalyzer.h"
#include "midi/MidiEventBuffer.h"
#include "midi/MidiFilePlayer.h"
#include "midi/NoteStatePublisher.h"
#include "midi/NoteStateTracker.h"
#include "midi/juce/MidiDeviceInput.h"
#include "sound_engine/SoundEngine.h"
#include "plugin/SoundFontManager.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

//==============================================================================
/**
 * MidiChordDetectorAudioProcessor
 *
 * VST3 Instrument that detects chords from MIDI and can optionally play it
 * through a built-in instrument engine.
 *
 * Common MIDI pipeline:
 *
 *   host MIDI ─┐
 *   device   ──┼─► MidiEventBuffer ─► [MidiFilter] ─► NoteStateTracker ─► NoteStatePublisher ══► ChordAnalyzer (UI thread)
 *   MIDI file ─┘         ├─► SoundEngine ─► audio out
 *                        └─► MIDI out (host pass-through + optional file/device events)
 *
 * Real-time safety: processBlock performs no allocation, locking or I/O.
 * Chord detection (which allocates) runs on the message thread, driven by
 * the editor's timer through getCurrentChord()/getCurrentNotes().
 */
class MidiChordDetectorAudioProcessor : public juce::AudioProcessor,
                                        private juce::Timer
{
public:
    //==============================================================================
    MidiChordDetectorAudioProcessor();
    ~MidiChordDetectorAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    // Programs map to the built-in instrument sounds.
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Parameters
    juce::AudioProcessorValueTreeState& getParameters() noexcept { return parameters_; }

    static constexpr const char* kParamSoundOn      = "soundOn";
    static constexpr const char* kParamSound        = "sound";
    static constexpr const char* kParamVolume       = "volume";
    static constexpr const char* kParamReverb       = "reverb";
    static constexpr const char* kParamDetectSource = "detectSource";
    static constexpr const char* kParamMidiChannel  = "midiChannel";

    /** Choices of the detectSource parameter. */
    enum DetectSource { DetectHost = 0, DetectFile, DetectDevice, DetectAll };

    //==============================================================================
    // Chord analysis — message thread only

    /** Most recent chord (nullptr = none). Re-analyses if the notes changed. */
    std::shared_ptr<ChordDetection::ChordCandidate> getCurrentChord();

    /** True once after the analysed notes/chord changed. */
    bool hasNewChord();

    /** True if any MIDI arrived since the last call. */
    bool hasMidiActivity() const;

    /** Currently sounding (held or sustained) notes, ascending. */
    std::vector<int> getCurrentNotes();

    /** Number of MIDI events received from a source since load (wraps). Any thread. */
    uint32_t getSourceEventCount (Midi::Source source) const noexcept
    {
        return sourceEventCount_[static_cast<size_t> (source)].load (std::memory_order_relaxed);
    }

    /** Number of processBlock calls since load (wraps). Any thread. */
    uint32_t getProcessBlockCount() const noexcept { return processCount_.load (std::memory_order_relaxed); }

    /** Name/colour of the host track this instance sits on (empty if the host doesn't tell). Message thread. */
    juce::String getHostTrackName() const { const juce::SpinLock::ScopedLockType l (trackLock_); return trackName_; }
    juce::Colour getHostTrackColour() const { const juce::SpinLock::ScopedLockType l (trackLock_); return trackColour_; }
    void updateTrackProperties (const TrackProperties& properties) override;

    void setSlashChordMode (ChordDetection::SlashChordMode mode);
    void setMinimumNotes (int minNotes);

    //==============================================================================
    // MIDI file — message thread only
    struct LoadedFileInfo
    {
        juce::File file;
        juce::String name;
        double lengthSeconds = 0.0;
        bool canSyncToHost = false;
        juce::StringArray trackNames;   ///< describeTrack() for each track
        std::vector<bool> trackHasNotes;
    };

    bool loadMidiFile (const juce::File& file, juce::String& error);
    void unloadMidiFile();
    const LoadedFileInfo* getLoadedFile() const noexcept { return loadedFile_.get(); }
    Midi::MidiFilePlayer& getFilePlayer() noexcept { return filePlayer_; }

    /** Forward file/device events to the plugin's MIDI output (default on). */
    void setForwardInternalMidi (bool shouldForward) noexcept { forwardInternalMidi_.store (shouldForward); }
    bool getForwardInternalMidi() const noexcept { return forwardInternalMidi_.load(); }

    //==============================================================================
    // Direct MIDI device input — message thread only
    bool openMidiDevice (const juce::String& identifier, juce::String& error);
    void closeMidiDevice();
    juce::String getMidiDeviceIdentifier() const { return deviceInput_.getDeviceIdentifier(); }
    juce::String getMidiDeviceName() const { return deviceInput_.getDeviceName(); }

    //==============================================================================
    // SoundFonts — message thread only
    SoundFontManager& getSoundFontManager() noexcept { return soundFonts_; }

    /** SoundFont slot of the currently selected sound, or -1 for a synthesized sound. */
    int getSelectedSoundFontSlot() const noexcept;

    /** Preset (index into the slot's SoundFont preset list) used for new notes. */
    void setSoundFontPreset (int slot, int presetIndex) noexcept;
    int  getSoundFontPreset (int slot) const noexcept;

    /** Use a user .sf2 file: sets the custom slot and selects the "Custom SoundFont" sound. */
    void loadCustomSoundFont (const juce::File& file);

    static constexpr int kCustomSoundIndex = 3;   ///< "Custom SoundFont" in the sound list

    // SFZ (sfizz) — message thread only
    /** SFZ slot of the currently selected sound, or -1. */
    int getSelectedSfzSlot() const noexcept;
    /** Which .sfz file of the slot's library is played (index into SlotInfo::presetNames). */
    void setSfzPreset (int sfzSlot, int presetIndex) noexcept;
    int  getSfzPreset (int sfzSlot) const noexcept;
    /** Use a user .sfz file: sets the custom SFZ slot and selects the "Custom SFZ" sound. */
    void loadCustomSfz (const juce::File& file);

    static constexpr int kCustomSfzSoundIndex = 14;   ///< "Custom SFZ" in the sound list

private:
    //==============================================================================
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void timerCallback() override;
    void refreshAnalysis();
    Midi::MidiFilter currentFilter() const noexcept;
    Midi::MidiFilePlayer::HostPosition readHostPosition() const;

    //==============================================================================
    juce::AudioProcessorValueTreeState parameters_;
    std::atomic<float>* soundOnParam_      = nullptr;
    std::atomic<float>* soundParam_        = nullptr;
    std::atomic<float>* volumeParam_       = nullptr;
    std::atomic<float>* reverbParam_       = nullptr;
    std::atomic<float>* detectSourceParam_ = nullptr;
    std::atomic<float>* midiChannelParam_  = nullptr;

    // ---- audio thread
    Midi::MidiEventBuffer   events_;
    Midi::NoteStateTracker  noteTracker_;
    Midi::MidiFilter        activeFilter_;
    Sound::SoundEngine      soundEngine_;
    juce::AudioBuffer<float> scratch_;
    std::array<std::atomic<int>, Sound::SoundEngine::kNumSoundFontSlots> soundFontPresets_ {};

    // ---- cross-thread
    Midi::NoteStatePublisher notePublisher_;
    Midi::MidiFilePlayer     filePlayer_;
    Midi::DeviceEventQueue   deviceQueue_;
    mutable std::atomic<bool> midiActivity_ { false };   // exchanged by the const hasMidiActivity()
    std::atomic<bool> forwardInternalMidi_ { true };
    std::array<std::atomic<uint32_t>, Midi::kNumSources> sourceEventCount_ {};
    std::atomic<uint32_t> processCount_ { 0 };

    // ---- message thread
    ChordDetection::ChordAnalyzer analyzer_;
    uint32_t analyzedVersion_ = ~0u;
    bool newChord_ = false;
    std::unique_ptr<LoadedFileInfo> loadedFile_;
    Midi::MidiDeviceInput deviceInput_ { deviceQueue_ };
    SoundFontManager soundFonts_ { soundEngine_ };
    std::array<int, Sound::SoundEngine::kNumSfzSlots> sfzPresets_ {};
    juce::File pendingCustomSfzRestore_;
    juce::String pendingDeviceRestore_;
    juce::File pendingFileRestore_;
    juce::File pendingCustomSoundFontRestore_;
    int pendingTrackRestore_ = Midi::MidiSequence::kAllTracks;
    bool restorePending_ = false;
    mutable juce::SpinLock trackLock_;
    juce::String trackName_;
    juce::Colour trackColour_;

    // Optional diagnostics: set MCD_DIAG_LOG=<file> to log MIDI arrival per source
    // and chord changes (message thread, 10 Hz) — used for DAW routing checks.
    juce::File diagLog_;
    std::array<uint32_t, Midi::kNumSources> diagLastCount_ {};
    juce::String diagLastChord_;
    void writeDiagnostics();

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiChordDetectorAudioProcessor)
};
