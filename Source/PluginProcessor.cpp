#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "midi/juce/JuceMidiConversion.h"
#include "midi/juce/MidiFileLoader.h"

namespace {

constexpr int kEventCapacity = 4096;

// State tree identifiers (non-parameter state)
const juce::Identifier kStateMidiFile     { "midiFile" };
const juce::Identifier kStateFileTrack    { "fileTrack" };
const juce::Identifier kStateFileLoop     { "fileLoop" };
const juce::Identifier kStateFileSync     { "fileSync" };
const juce::Identifier kStateForwardMidi  { "forwardMidi" };
const juce::Identifier kStateDevice       { "midiDevice" };
const juce::Identifier kStateCustomSf2    { "customSoundFont" };
const juce::Identifier kStateSf2Presets   { "soundFontPresets" };   // "p0,p1,p2,p3"
const juce::Identifier kStateCustomSfz    { "customSfz" };
const juce::Identifier kStateSfzPresets   { "sfzPresets" };         // "p0,p1,p2"

} // namespace

//==============================================================================
MidiChordDetectorAudioProcessor::MidiChordDetectorAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters_ (*this, nullptr, "MidiChordDetector", createParameterLayout()),
      events_ (kEventCapacity),
      analyzer_ (ChordDetection::SlashChordMode::Auto)
{
    soundOnParam_      = parameters_.getRawParameterValue (kParamSoundOn);
    soundParam_        = parameters_.getRawParameterValue (kParamSound);
    volumeParam_       = parameters_.getRawParameterValue (kParamVolume);
    reverbParam_       = parameters_.getRawParameterValue (kParamReverb);
    detectSourceParam_ = parameters_.getRawParameterValue (kParamDetectSource);
    midiChannelParam_  = parameters_.getRawParameterValue (kParamMidiChannel);

    analyzer_.setMinimumNotes (2);

    const auto diagPath = juce::SystemStats::getEnvironmentVariable ("MCD_DIAG_LOG", {});
    if (juce::File::isAbsolutePath (diagPath))
    {
        diagLog_ = juce::File (diagPath);
        diagLog_.appendText ("---- instance created, wrapper=" + juce::String (getWrapperTypeDescription (wrapperType))
                             + " host=" + juce::PluginHostType().getHostDescription() + "\n");
    }

    // Message-thread housekeeping: SoundFont loading, retired objects, restored state.
    startTimerHz (10);
}

MidiChordDetectorAudioProcessor::~MidiChordDetectorAudioProcessor()
{
    stopTimer();
    deviceInput_.close();
}

juce::AudioProcessorValueTreeState::ParameterLayout MidiChordDetectorAudioProcessor::createParameterLayout()
{
    juce::StringArray sounds;
    for (int i = 0; i < Sound::SoundEngine::getNumSounds(); ++i)
        sounds.add (Sound::SoundEngine::getSoundName (i));

    juce::StringArray channels { "Omni" };
    for (int ch = 1; ch <= 16; ++ch)
        channels.add (juce::String (ch));

    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { kParamSoundOn, 1 }, "Built-in Sound", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { kParamSound, 1 }, "Sound", sounds,
                                                        Sound::SoundEngine::getDefaultSound()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { kParamVolume, 1 }, "Volume",
                                                       NormalisableRange<float> (-48.0f, 6.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { kParamReverb, 1 }, "Reverb",
                                                       NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.25f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { kParamDetectSource, 1 }, "Detect Source",
                                                        StringArray { "Host / DAW", "MIDI File", "MIDI Device", "All Sources" },
                                                        DetectAll));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { kParamMidiChannel, 1 }, "Detect Channel",
                                                        channels, 0));
    return layout;
}

//==============================================================================
const juce::String MidiChordDetectorAudioProcessor::getName() const { return JucePlugin_Name; }

bool MidiChordDetectorAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool MidiChordDetectorAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool MidiChordDetectorAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double MidiChordDetectorAudioProcessor::getTailLengthSeconds() const
{
    return soundOnParam_->load() >= 0.5f ? 3.0 : 0.0;
}

//==============================================================================
int MidiChordDetectorAudioProcessor::getNumPrograms() { return Sound::SoundEngine::getNumSounds(); }

int MidiChordDetectorAudioProcessor::getCurrentProgram()
{
    return juce::jlimit (0, getNumPrograms() - 1, juce::roundToInt (soundParam_->load()));
}

void MidiChordDetectorAudioProcessor::setCurrentProgram (int index)
{
    if (auto* p = parameters_.getParameter (kParamSound))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (juce::jlimit (0, getNumPrograms() - 1, index))));
}

const juce::String MidiChordDetectorAudioProcessor::getProgramName (int index)
{
    return Sound::SoundEngine::getSoundName (juce::jlimit (0, getNumPrograms() - 1, index));
}

void MidiChordDetectorAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
    juce::ignoreUnused (index, newName);
}

//==============================================================================
void MidiChordDetectorAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int maxBlock = juce::jmax (1, samplesPerBlock);

    events_.reserve (kEventCapacity);
    scratch_.setSize (1, maxBlock, false, true, false);
    soundEngine_.prepare (sampleRate, maxBlock);
    filePlayer_.prepare (sampleRate);

    noteTracker_.reset();
    notePublisher_.publish (noteTracker_.getSoundingNotes());
}

void MidiChordDetectorAudioProcessor::releaseResources()
{
    soundEngine_.reset();
    noteTracker_.reset();
    notePublisher_.publish (noteTracker_.getSoundingNotes());
}

bool MidiChordDetectorAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainOutput = layouts.getMainOutputChannelSet();
    return mainOutput == juce::AudioChannelSet::mono()
        || mainOutput == juce::AudioChannelSet::stereo();
}

Midi::MidiFilter MidiChordDetectorAudioProcessor::currentFilter() const noexcept
{
    Midi::MidiFilter f;
    switch (juce::roundToInt (detectSourceParam_->load()))
    {
        case DetectHost:   f.sourceMask = Midi::MidiFilter::kHost;   break;
        case DetectFile:   f.sourceMask = Midi::MidiFilter::kFile;   break;
        case DetectDevice: f.sourceMask = Midi::MidiFilter::kDevice; break;
        default:           f.sourceMask = Midi::MidiFilter::kAll;    break;
    }
    f.channel = juce::jlimit (0, 16, juce::roundToInt (midiChannelParam_->load()));
    return f;
}

Midi::MidiFilePlayer::HostPosition MidiChordDetectorAudioProcessor::readHostPosition() const
{
    Midi::MidiFilePlayer::HostPosition hp;
    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            const auto ppq = pos->getPpqPosition();
            const auto bpm = pos->getBpm();
            if (ppq.hasValue() && bpm.hasValue())
            {
                hp.valid = true;
                hp.playing = pos->getIsPlaying();
                hp.ppq = *ppq;
                hp.bpm = *bpm;
            }
        }
    }
    return hp;
}

void MidiChordDetectorAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                                    juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    // ------------------------------------------------------------------ 1. gather events
    events_.clear();

    for (const auto metadata : midiMessages)
    {
        Midi::MidiEvent e;
        if (Midi::toMidiEvent (metadata, Midi::Source::Host, e))
            events_.add (e);
    }

    Midi::MidiEvent deviceEvent;
    while (deviceQueue_.pop (deviceEvent))
    {
        deviceEvent.sampleOffset = 0;
        events_.add (deviceEvent);
    }

    filePlayer_.process (numSamples, readHostPosition(), events_);
    events_.sortStable();

    processCount_.fetch_add (1, std::memory_order_relaxed);
    if (! events_.empty())
    {
        midiActivity_.store (true, std::memory_order_release);
        for (const auto& e : events_)
            sourceEventCount_[static_cast<size_t> (e.source)].fetch_add (1, std::memory_order_relaxed);
    }

    // ------------------------------------------------------------------ 2. chord detection input
    // The tracker follows every (source, channel); the detection filter is applied
    // when publishing, so changing it is instant even for notes already sounding.
    for (const auto& e : events_)
        noteTracker_.handleEvent (e);

    const auto filter = currentFilter();
    if (noteTracker_.consumeChanged() || filter != activeFilter_)
    {
        activeFilter_ = filter;
        notePublisher_.publish (noteTracker_.getSoundingNotes (activeFilter_));
    }

    // ------------------------------------------------------------------ 3. built-in instrument
    soundEngine_.setEnabled (soundOnParam_->load() >= 0.5f);
    soundEngine_.setSound (juce::roundToInt (soundParam_->load()));
    soundEngine_.setVolumeDb (volumeParam_->load());
    soundEngine_.setReverbMix (reverbParam_->load());
    soundEngine_.setNonRealtime (isNonRealtime());
    for (int slot = 0; slot < Sound::SoundEngine::kNumSoundFontSlots; ++slot)
        soundEngine_.setSoundFontPreset (slot, soundFontPresets_[static_cast<size_t> (slot)].load (std::memory_order_relaxed));

    const int numChannels = buffer.getNumChannels();
    if (numChannels == 0 || numSamples > scratch_.getNumSamples())
    {
        buffer.clear();   // host exceeded the announced block size: stay silent rather than overrun
    }
    else
    {
        float* left  = buffer.getWritePointer (0);
        float* right = numChannels > 1 ? buffer.getWritePointer (1) : scratch_.getWritePointer (0);
        soundEngine_.process (events_.data(), events_.size(), left, right, numSamples);

        if (numChannels == 1)
            for (int i = 0; i < numSamples; ++i)
                left[i] = 0.5f * (left[i] + right[i]);

        for (int ch = 2; ch < numChannels; ++ch)
            buffer.clear (ch, 0, numSamples);
    }

    // ------------------------------------------------------------------ 4. MIDI out
    // Host MIDI passes through untouched; file/device events are appended if enabled.
    if (forwardInternalMidi_.load (std::memory_order_relaxed))
        for (const auto& e : events_)
            if (e.source != Midi::Source::Host)
                Midi::addToMidiBuffer (midiMessages, e);
}

//==============================================================================
// Chord analysis (message thread)

void MidiChordDetectorAudioProcessor::refreshAnalysis()
{
    const uint32_t version = notePublisher_.version();
    if (version == analyzedVersion_)
        return;

    analyzedVersion_ = version;
    if (analyzer_.update (notePublisher_.read().toBitset()))
        newChord_ = true;
}

std::shared_ptr<ChordDetection::ChordCandidate> MidiChordDetectorAudioProcessor::getCurrentChord()
{
    refreshAnalysis();
    return analyzer_.getChord();
}

bool MidiChordDetectorAudioProcessor::hasNewChord()
{
    refreshAnalysis();
    return std::exchange (newChord_, false);
}

bool MidiChordDetectorAudioProcessor::hasMidiActivity() const
{
    return midiActivity_.exchange (false, std::memory_order_acq_rel);
}

std::vector<int> MidiChordDetectorAudioProcessor::getCurrentNotes()
{
    refreshAnalysis();
    return analyzer_.getNotes();
}

void MidiChordDetectorAudioProcessor::updateTrackProperties (const TrackProperties& properties)
{
    // May be called on any (non-audio) thread by some hosts.
    const juce::SpinLock::ScopedLockType lock (trackLock_);
    trackName_ = properties.name.value_or (juce::String());
    trackColour_ = properties.colourARGB.has_value() ? juce::Colour (*properties.colourARGB) : juce::Colour();
}

void MidiChordDetectorAudioProcessor::writeDiagnostics()
{
    if (diagLog_ == juce::File())
        return;

    std::array<uint32_t, Midi::kNumSources> counts {};
    bool changed = false;
    for (size_t i = 0; i < counts.size(); ++i)
    {
        counts[i] = sourceEventCount_[i].load (std::memory_order_relaxed);
        changed = changed || counts[i] != diagLastCount_[i];
    }

    const auto chord = getCurrentChord();
    const juce::String chordName = chord != nullptr ? juce::String::fromUTF8 (chord->chordName.c_str()) : "N.C.";
    changed = changed || chordName != diagLastChord_;
    if (! changed)
        return;

    juce::String notes;
    for (int n : analyzer_.getNotes())
        notes << n << ' ';

    diagLog_.appendText (juce::Time::getCurrentTime().toString (false, true, true, true)
                         + " blocks=" + juce::String (processCount_.load())
                         + " host=" + juce::String (counts[0]) + " file=" + juce::String (counts[1])
                         + " device=" + juce::String (counts[2])
                         + " detect=" + juce::String (juce::roundToInt (detectSourceParam_->load()))
                         + " track='" + getHostTrackName() + "'"
                         + " notes=[" + notes.trim() + "] chord=" + chordName + "\n");
    diagLastCount_ = counts;
    diagLastChord_ = chordName;
}

void MidiChordDetectorAudioProcessor::setSlashChordMode (ChordDetection::SlashChordMode mode)
{
    analyzer_.setSlashChordMode (mode);
    newChord_ = true;
}

void MidiChordDetectorAudioProcessor::setMinimumNotes (int minNotes)
{
    analyzer_.setMinimumNotes (minNotes);
    newChord_ = true;
}

//==============================================================================
// MIDI file (message thread)

bool MidiChordDetectorAudioProcessor::loadMidiFile (const juce::File& file, juce::String& error)
{
    auto result = Midi::MidiFileLoader::load (file);
    if (! result.ok())
    {
        error = result.error;
        return false;
    }

    auto info = std::make_unique<LoadedFileInfo>();
    info->file = file;
    info->name = file.getFileName();
    info->lengthSeconds = result.sequence->lengthSeconds;
    info->canSyncToHost = result.sequence->ticksPerQuarter > 0;
    for (int t = 0; t < result.sequence->numTracks(); ++t)
    {
        info->trackNames.add (result.sequence->describeTrack (t));
        info->trackHasNotes.push_back (result.sequence->trackInfo[static_cast<size_t> (t)].hasNotes());
    }

    filePlayer_.stop();
    filePlayer_.setTrack (Midi::MidiSequence::kAllTracks);
    filePlayer_.setSequence (std::move (result.sequence));
    loadedFile_ = std::move (info);
    return true;
}

void MidiChordDetectorAudioProcessor::unloadMidiFile()
{
    filePlayer_.stop();
    filePlayer_.setSequence (nullptr);
    loadedFile_.reset();
}

//==============================================================================
// MIDI device (message thread)

bool MidiChordDetectorAudioProcessor::openMidiDevice (const juce::String& identifier, juce::String& error)
{
    return deviceInput_.open (identifier, error);
}

void MidiChordDetectorAudioProcessor::closeMidiDevice()
{
    deviceInput_.close();
}

//==============================================================================
void MidiChordDetectorAudioProcessor::timerCallback()
{
    filePlayer_.collectGarbage();
    writeDiagnostics();

    if (restorePending_)
    {
        restorePending_ = false;
        juce::String error;

        if (pendingFileRestore_ != juce::File() && loadMidiFile (pendingFileRestore_, error))
        {
            const int numTracks = loadedFile_ != nullptr ? loadedFile_->trackNames.size() : 0;
            if (pendingTrackRestore_ < numTracks)
                filePlayer_.setTrack (pendingTrackRestore_);
        }

        if (pendingDeviceRestore_.isNotEmpty())
            openMidiDevice (pendingDeviceRestore_, error);

        soundFonts_.setCustomFile (pendingCustomSoundFontRestore_);
        if (pendingCustomSfzRestore_ != juce::File())
            soundFonts_.setCustomSfzFile (pendingCustomSfzRestore_);
    }

    // Lazy SoundFont loading for the selected sound (only while the built-in sound
    // is on, so users who route MIDI elsewhere pay no memory), idle unloading,
    // engine garbage collection.
    const bool soundOn = soundOnParam_->load() >= 0.5f;
    const int sfzSlot = soundOn ? getSelectedSfzSlot() : -1;
    soundFonts_.update (soundOn ? getSelectedSoundFontSlot() : -1, sfzSlot, getSfzPreset (sfzSlot));
}

//==============================================================================
// SoundFonts (message thread)

int MidiChordDetectorAudioProcessor::getSelectedSoundFontSlot() const noexcept
{
    return Sound::SoundEngine::getSoundFontSlot (juce::roundToInt (soundParam_->load()));
}

void MidiChordDetectorAudioProcessor::setSoundFontPreset (int slot, int presetIndex) noexcept
{
    if (juce::isPositiveAndBelow (slot, Sound::SoundEngine::kNumSoundFontSlots))
        soundFontPresets_[static_cast<size_t> (slot)].store (juce::jmax (0, presetIndex));
}

int MidiChordDetectorAudioProcessor::getSoundFontPreset (int slot) const noexcept
{
    return juce::isPositiveAndBelow (slot, Sound::SoundEngine::kNumSoundFontSlots)
               ? soundFontPresets_[static_cast<size_t> (slot)].load() : 0;
}

int MidiChordDetectorAudioProcessor::getSelectedSfzSlot() const noexcept
{
    return Sound::SoundEngine::getSfzSlot (juce::roundToInt (soundParam_->load()));
}

void MidiChordDetectorAudioProcessor::setSfzPreset (int sfzSlot, int presetIndex) noexcept
{
    if (juce::isPositiveAndBelow (sfzSlot, Sound::SoundEngine::kNumSfzSlots))
        sfzPresets_[static_cast<size_t> (sfzSlot)] = juce::jmax (0, presetIndex);
}

int MidiChordDetectorAudioProcessor::getSfzPreset (int sfzSlot) const noexcept
{
    return juce::isPositiveAndBelow (sfzSlot, Sound::SoundEngine::kNumSfzSlots)
               ? sfzPresets_[static_cast<size_t> (sfzSlot)] : 0;
}

void MidiChordDetectorAudioProcessor::loadCustomSfz (const juce::File& file)
{
    setSfzPreset (SoundFontManager::kCustomSfzSlot, soundFonts_.setCustomSfzFile (file));
    if (auto* p = parameters_.getParameter (kParamSound))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (kCustomSfzSoundIndex)));
    if (auto* p = parameters_.getParameter (kParamSoundOn))
        p->setValueNotifyingHost (1.0f);
    soundFonts_.update (-1, SoundFontManager::kCustomSfzSlot, getSfzPreset (SoundFontManager::kCustomSfzSlot));
}

void MidiChordDetectorAudioProcessor::loadCustomSoundFont (const juce::File& file)
{
    soundFonts_.setCustomFile (file);
    setSoundFontPreset (SoundFontManager::kCustomSlot, 0);
    if (auto* p = parameters_.getParameter (kParamSound))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (kCustomSoundIndex)));
    if (auto* p = parameters_.getParameter (kParamSoundOn))
        p->setValueNotifyingHost (1.0f);                   // loading a SoundFont means "I want to hear it"
    soundFonts_.update (SoundFontManager::kCustomSlot);   // start loading right away
}

//==============================================================================
bool MidiChordDetectorAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* MidiChordDetectorAudioProcessor::createEditor()
{
    return new MidiChordDetectorAudioProcessorEditor (*this);
}

//==============================================================================
void MidiChordDetectorAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters_.copyState();
    state.setProperty (kStateMidiFile, loadedFile_ != nullptr ? loadedFile_->file.getFullPathName() : juce::String(), nullptr);
    state.setProperty (kStateFileTrack, filePlayer_.getTrack(), nullptr);
    state.setProperty (kStateFileLoop, filePlayer_.isLooping(), nullptr);
    state.setProperty (kStateFileSync, filePlayer_.isSyncToHost(), nullptr);
    state.setProperty (kStateForwardMidi, getForwardInternalMidi(), nullptr);
    state.setProperty (kStateDevice, deviceInput_.getDeviceIdentifier(), nullptr);
    state.setProperty (kStateCustomSf2, soundFonts_.getCustomFile().getFullPathName(), nullptr);

    juce::StringArray presets;
    for (int slot = 0; slot < Sound::SoundEngine::kNumSoundFontSlots; ++slot)
        presets.add (juce::String (getSoundFontPreset (slot)));
    state.setProperty (kStateSf2Presets, presets.joinIntoString (","), nullptr);

    state.setProperty (kStateCustomSfz, soundFonts_.getCustomSfzFile().getFullPathName(), nullptr);
    juce::StringArray sfzPresets;
    for (int slot = 0; slot < Sound::SoundEngine::kNumSfzSlots; ++slot)
        sfzPresets.add (juce::String (getSfzPreset (slot)));
    state.setProperty (kStateSfzPresets, sfzPresets.joinIntoString (","), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MidiChordDetectorAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters_.state.getType()))
        return;   // empty/legacy (v3.1 saved no state): keep defaults

    auto state = juce::ValueTree::fromXml (*xml);
    parameters_.replaceState (state);

    filePlayer_.setLooping (state.getProperty (kStateFileLoop, false));
    filePlayer_.setSyncToHost (state.getProperty (kStateFileSync, false));
    setForwardInternalMidi (state.getProperty (kStateForwardMidi, true));

    // File loading and device opening happen on the message thread (timer).
    const juce::String path = state.getProperty (kStateMidiFile).toString();
    pendingFileRestore_ = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    pendingTrackRestore_ = state.getProperty (kStateFileTrack, Midi::MidiSequence::kAllTracks);
    pendingDeviceRestore_ = state.getProperty (kStateDevice).toString();

    const juce::String sf2Path = state.getProperty (kStateCustomSf2).toString();
    pendingCustomSoundFontRestore_ = juce::File::isAbsolutePath (sf2Path) ? juce::File (sf2Path) : juce::File();

    const auto presets = juce::StringArray::fromTokens (state.getProperty (kStateSf2Presets).toString(), ",", {});
    for (int slot = 0; slot < Sound::SoundEngine::kNumSoundFontSlots; ++slot)
        setSoundFontPreset (slot, slot < presets.size() ? presets[slot].getIntValue() : 0);

    const juce::String sfzPath = state.getProperty (kStateCustomSfz).toString();
    pendingCustomSfzRestore_ = juce::File::isAbsolutePath (sfzPath) ? juce::File (sfzPath) : juce::File();

    const auto sfzPresets = juce::StringArray::fromTokens (state.getProperty (kStateSfzPresets).toString(), ",", {});
    for (int slot = 0; slot < Sound::SoundEngine::kNumSfzSlots; ++slot)
        setSfzPreset (slot, slot < sfzPresets.size() ? sfzPresets[slot].getIntValue() : 0);

    restorePending_ = true;
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MidiChordDetectorAudioProcessor();
}
