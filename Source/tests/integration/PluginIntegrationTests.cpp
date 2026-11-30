// JUCE-based integration tests: the real AudioProcessor end-to-end
// (host MIDI → chord, built-in sound, MIDI file playback, MIDI out,
// state save/restore), the MIDI file loader, and editor construction.
//
// Build: cmake -B build -DMCD_BUILD_INTEGRATION_TESTS=ON
//        cmake --build build --config Release --target MidiChordDetectorIntegrationTests

#include <juce_audio_processors/juce_audio_processors.h>
#include "../engine/TestFramework.h"
#include "PluginProcessor.h"
#include "midi/juce/MidiFileLoader.h"

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int kBlock = 512;

/**
 * 3-track PPQ file (480 TPQ):
 *  track 1: conductor — 120 bpm, changes to 60 bpm at tick 960
 *  track 2: "Piano"   — C major (C4 E4 G4) ticks 0–480, F major (F4 A4 C5) ticks 960–1440
 *  track 3: "Bass"    — C2 ticks 0–480 on channel 2
 * Seconds: tick 480 = 0.5 s, tick 960 = 1.0 s, tick 1440 = 2.0 s.
 */
juce::MemoryBlock makeMidiFileData()
{
    juce::MidiFile file;
    file.setTicksPerQuarterNote (480);

    juce::MidiMessageSequence conductor;
    conductor.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0.0);
    conductor.addEvent (juce::MidiMessage::tempoMetaEvent (1000000), 960.0);

    juce::MidiMessageSequence piano;
    piano.addEvent (juce::MidiMessage::textMetaEvent (3, "Piano"), 0.0);
    for (int n : { 60, 64, 67 })
    {
        piano.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0.0);
        piano.addEvent (juce::MidiMessage::noteOff (1, n), 480.0);
    }
    for (int n : { 65, 69, 72 })
    {
        piano.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 960.0);
        piano.addEvent (juce::MidiMessage::noteOff (1, n), 1440.0);
    }
    piano.updateMatchedPairs();

    juce::MidiMessageSequence bass;
    bass.addEvent (juce::MidiMessage::textMetaEvent (3, "Bass"), 0.0);
    bass.addEvent (juce::MidiMessage::noteOn (2, 36, (juce::uint8) 90), 0.0);
    bass.addEvent (juce::MidiMessage::noteOff (2, 36), 480.0);

    file.addTrack (conductor);
    file.addTrack (piano);
    file.addTrack (bass);

    juce::MemoryOutputStream out;
    file.writeTo (out);
    return out.getMemoryBlock();
}

juce::File writeTempMidiFile()
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory)
                 .getNonexistentChildFile ("mcd_integration", ".mid");
    const auto data = makeMidiFileData();
    f.replaceWithData (data.getData(), data.getSize());
    return f;
}

void setParam (MidiChordDetectorAudioProcessor& p, const char* id, float plainValue)
{
    auto* param = p.getParameters().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

float rawParam (MidiChordDetectorAudioProcessor& p, const char* id)
{
    return p.getParameters().getRawParameterValue (id)->load();
}

struct Harness
{
    MidiChordDetectorAudioProcessor processor;
    juce::AudioBuffer<float> audio { 2, kBlock };
    juce::MidiBuffer midi;

    Harness()
    {
        processor.setPlayConfigDetails (0, 2, kSampleRate, kBlock);
        processor.prepareToPlay (kSampleRate, kBlock);
    }

    /** Runs one block with the given MIDI; returns the block's peak level. */
    float block (std::initializer_list<juce::MidiMessage> messages = {}, int offsetStep = 0)
    {
        return block (std::vector<juce::MidiMessage> (messages), offsetStep);
    }

    float block (const std::vector<juce::MidiMessage>& messages, int offsetStep = 0)
    {
        midi.clear();
        int offset = 0;
        for (const auto& m : messages)
        {
            midi.addEvent (m, offset);
            offset += offsetStep;
        }
        audio.clear();
        processor.processBlock (audio, midi);
        return audio.getMagnitude (0, kBlock);
    }

    float run (int numBlocks)
    {
        float peak = 0.0f;
        for (int i = 0; i < numBlocks; ++i)
            peak = std::max (peak, block());
        return peak;
    }

    std::string chordName()
    {
        auto chord = processor.getCurrentChord();
        return chord != nullptr ? chord->chordName : std::string ("N.C.");
    }
};

} // namespace

// =============================================================================
// MIDI file loader
// =============================================================================

TEST_CASE ("MidiFileLoader: tracks, names, notes and tempo map")
{
    const auto data = makeMidiFileData();
    juce::MemoryInputStream in (data, false);
    auto result = Midi::MidiFileLoader::load (in, "test.mid");

    REQUIRE (result.ok());
    const auto& seq = *result.sequence;
    CHECK_EQ (seq.ticksPerQuarter, 480);
    REQUIRE (seq.numTracks() == 3);
    CHECK (! seq.trackInfo[0].hasNotes());
    CHECK_EQ (seq.trackInfo[1].name, std::string ("Piano"));
    CHECK_EQ (seq.trackInfo[1].noteCount, 6);
    CHECK_EQ (seq.trackInfo[2].name, std::string ("Bass"));
    CHECK_EQ (seq.trackInfo[2].channelMask, 2);

    // F major starts at tick 960 = 1.0 s; ends at tick 1440 = 2.0 s (60 bpm after the tempo change)
    bool foundF = false, foundFOff = false;
    for (const auto& e : seq.tracks[1])
    {
        if (e.isNoteOn() && e.data1 == 65)
        {
            foundF = true;
            CHECK_NEAR (e.ticks, 960.0, 1e-9);
            CHECK_NEAR (e.seconds, 1.0, 1e-6);
        }
        if (e.isNoteOff() && e.data1 == 65)
        {
            foundFOff = true;
            CHECK_NEAR (e.seconds, 2.0, 1e-6);
        }
    }
    CHECK (foundF);
    CHECK (foundFOff);
    CHECK_NEAR (seq.lengthSeconds, 2.0, 1e-6);
    CHECK_EQ (seq.allTracks.size(), size_t (14));
}

TEST_CASE ("MidiFileLoader: rejects invalid data and missing files")
{
    const char garbage[] = "this is not a midi file at all";
    juce::MemoryInputStream in (garbage, sizeof (garbage), false);
    auto result = Midi::MidiFileLoader::load (in, "garbage.mid");
    CHECK (! result.ok());
    CHECK (result.error.isNotEmpty());

    auto missing = Midi::MidiFileLoader::load (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                                   .getChildFile ("definitely_missing_9f2c.mid"));
    CHECK (! missing.ok());
}

// =============================================================================
// Processor
// =============================================================================

TEST_CASE ("Processor: host MIDI → chord; silent with sound off; MIDI passes through")
{
    Harness h;
    const float peak = h.block ({ juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100),
                                  juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100),
                                  juce::MidiMessage::noteOn (1, 67, (juce::uint8) 100) }, 10);

    CHECK_EQ (peak, 0.0f);                        // built-in sound is off by default
    CHECK_EQ (h.midi.getNumEvents(), 3);          // host MIDI unchanged
    CHECK (h.processor.hasMidiActivity());
    CHECK_EQ (h.chordName(), std::string ("C"));
    CHECK ((h.processor.getCurrentNotes() == std::vector<int> { 60, 64, 67 }));

    h.block ({ juce::MidiMessage::noteOff (1, 64) });
    h.block ({ juce::MidiMessage::noteOn (1, 63, (juce::uint8) 100) });
    CHECK_EQ (h.chordName(), std::string ("Cm"));
}

TEST_CASE ("Processor: sustain pedal and channel filter")
{
    Harness h;
    h.block ({ juce::MidiMessage::controllerEvent (1, 64, 127),
               juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100),
               juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100),
               juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100) });
    h.block ({ juce::MidiMessage::noteOff (1, 57), juce::MidiMessage::noteOff (1, 60), juce::MidiMessage::noteOff (1, 64) });
    CHECK_EQ (h.chordName(), std::string ("Am"));       // held by the pedal

    h.block ({ juce::MidiMessage::controllerEvent (1, 64, 0) });
    CHECK_EQ (h.chordName(), std::string ("N.C."));

    setParam (h.processor, MidiChordDetectorAudioProcessor::kParamMidiChannel, 2.0f);   // analyse channel 2 only
    h.block ({ juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100),
               juce::MidiMessage::noteOn (1, 67, (juce::uint8) 100) });
    CHECK_EQ (h.chordName(), std::string ("N.C."));
    h.block ({ juce::MidiMessage::noteOn (2, 62, (juce::uint8) 100), juce::MidiMessage::noteOn (2, 65, (juce::uint8) 100),
               juce::MidiMessage::noteOn (2, 69, (juce::uint8) 100) });
    CHECK_EQ (h.chordName(), std::string ("Dm"));
}

TEST_CASE ("Processor: detect-source filter ignores host MIDI when set to MIDI File")
{
    Harness h;
    setParam (h.processor, MidiChordDetectorAudioProcessor::kParamDetectSource,
              (float) MidiChordDetectorAudioProcessor::DetectFile);
    h.block ({ juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100),
               juce::MidiMessage::noteOn (1, 67, (juce::uint8) 100) });
    CHECK_EQ (h.chordName(), std::string ("N.C."));
    CHECK_EQ (h.midi.getNumEvents(), 3);   // still passed through
}

TEST_CASE ("Processor: built-in instrument produces audio and releases")
{
    Harness h;
    setParam (h.processor, MidiChordDetectorAudioProcessor::kParamSoundOn, 1.0f);

    for (int sound : { 4, 8 })   // Synth Concert Grand, Synth Classic Tine EP
    {
        setParam (h.processor, MidiChordDetectorAudioProcessor::kParamSound, (float) sound);
        const float onPeak = std::max (h.block ({ juce::MidiMessage::noteOn (1, 60, (juce::uint8) 110),
                                                  juce::MidiMessage::noteOn (1, 64, (juce::uint8) 110) }),
                                       h.run (10));
        CHECK (onPeak > 0.01f);
        CHECK (onPeak <= 1.0f);

        h.block ({ juce::MidiMessage::noteOff (1, 60), juce::MidiMessage::noteOff (1, 64) });
        h.run (static_cast<int> (4.0 * kSampleRate / kBlock));   // let dampers + reverb tail decay
        CHECK (h.block() < 1.0e-3f);
    }

    // Programs map to sounds
    h.processor.setCurrentProgram (7);
    CHECK_EQ (h.processor.getCurrentProgram(), 7);
    CHECK_EQ (h.processor.getProgramName (7), juce::String ("Synth Upright Piano"));
    CHECK_EQ (h.processor.getProgramName (1), juce::String ("Upright Piano (SF2)"));
}

TEST_CASE ("Processor: mono output bus renders without crashing")
{
    MidiChordDetectorAudioProcessor p;
    juce::AudioProcessor::BusesLayout mono;
    mono.outputBuses.add (juce::AudioChannelSet::mono());
    REQUIRE (p.setBusesLayout (mono));
    p.setPlayConfigDetails (0, 1, kSampleRate, kBlock);
    p.prepareToPlay (kSampleRate, kBlock);
    setParam (p, MidiChordDetectorAudioProcessor::kParamSoundOn, 1.0f);

    juce::AudioBuffer<float> audio (1, kBlock);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
    p.processBlock (audio, midi);
    midi.clear();
    float peak = 0.0f;
    for (int i = 0; i < 5; ++i)
    {
        p.processBlock (audio, midi);
        peak = std::max (peak, audio.getMagnitude (0, kBlock));
    }
    CHECK (peak > 0.001f);
}

TEST_CASE ("Processor: MIDI file playback drives detection and MIDI out")
{
    const auto file = writeTempMidiFile();
    {
        Harness h;
        juce::String error;
        REQUIRE (h.processor.loadMidiFile (file, error));
        REQUIRE (h.processor.getLoadedFile() != nullptr);
        CHECK_EQ (h.processor.getLoadedFile()->trackNames.size(), 3);
        CHECK (h.processor.getLoadedFile()->canSyncToHost);

        h.processor.getFilePlayer().setTrack (1);   // Piano
        h.processor.getFilePlayer().play();

        // First block: file events are forwarded to MIDI out (3 note-ons)
        h.block();
        int fileNoteOns = 0;
        for (const auto m : h.midi)
            if (m.getMessage().isNoteOn())
                ++fileNoteOns;
        CHECK_EQ (fileNoteOns, 3);
        CHECK_EQ (h.chordName(), std::string ("C"));

        // At ~1.2 s the F major chord is sounding
        h.run (static_cast<int> (1.2 * kSampleRate / kBlock));
        CHECK_EQ (h.chordName(), std::string ("F"));
        CHECK (h.processor.getFilePlayer().isPlaying());

        // Stop releases everything
        h.processor.getFilePlayer().stop();
        h.block();
        CHECK_EQ (h.chordName(), std::string ("N.C."));

        // Forwarding can be disabled
        h.processor.setForwardInternalMidi (false);
        h.processor.getFilePlayer().play();
        h.block();
        CHECK_EQ (h.midi.getNumEvents(), 0);
        CHECK_EQ (h.chordName(), std::string ("C"));

        // Host MIDI is ignored when detecting from the file only
        setParam (h.processor, MidiChordDetectorAudioProcessor::kParamDetectSource,
                  (float) MidiChordDetectorAudioProcessor::DetectFile);
        h.block ({ juce::MidiMessage::noteOn (1, 70, (juce::uint8) 100) });
        CHECK_EQ (h.chordName(), std::string ("C"));

        h.processor.unloadMidiFile();
        h.block();
        CHECK_EQ (h.chordName(), std::string ("N.C."));
    }
    file.deleteFile();
}

TEST_CASE ("Processor: state save/restore round trip")
{
    const auto file = writeTempMidiFile();
    juce::MemoryBlock saved;
    {
        MidiChordDetectorAudioProcessor p;
        setParam (p, MidiChordDetectorAudioProcessor::kParamSoundOn, 1.0f);
        setParam (p, MidiChordDetectorAudioProcessor::kParamSound, 5.0f);
        setParam (p, MidiChordDetectorAudioProcessor::kParamVolume, -12.0f);
        setParam (p, MidiChordDetectorAudioProcessor::kParamReverb, 0.6f);
        setParam (p, MidiChordDetectorAudioProcessor::kParamDetectSource, 1.0f);
        setParam (p, MidiChordDetectorAudioProcessor::kParamMidiChannel, 3.0f);
        p.setForwardInternalMidi (false);
        p.getFilePlayer().setLooping (true);
        juce::String error;
        REQUIRE (p.loadMidiFile (file, error));
        p.getStateInformation (saved);
    }

    MidiChordDetectorAudioProcessor q;
    q.setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK_EQ (rawParam (q, MidiChordDetectorAudioProcessor::kParamSoundOn), 1.0f);
    CHECK_EQ (rawParam (q, MidiChordDetectorAudioProcessor::kParamSound), 5.0f);
    CHECK_NEAR (rawParam (q, MidiChordDetectorAudioProcessor::kParamVolume), -12.0f, 0.05f);
    CHECK_NEAR (rawParam (q, MidiChordDetectorAudioProcessor::kParamReverb), 0.6f, 0.01f);
    CHECK_EQ (rawParam (q, MidiChordDetectorAudioProcessor::kParamDetectSource), 1.0f);
    CHECK_EQ (rawParam (q, MidiChordDetectorAudioProcessor::kParamMidiChannel), 3.0f);
    CHECK (! q.getForwardInternalMidi());
    CHECK (q.getFilePlayer().isLooping());

    // The MIDI file is reloaded on the message thread (processor timer)
    for (int i = 0; i < 40 && q.getLoadedFile() == nullptr; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (25);
    REQUIRE (q.getLoadedFile() != nullptr);
    CHECK (q.getLoadedFile()->file == file);

    // Empty (v3.1) state keeps defaults and does not crash
    MidiChordDetectorAudioProcessor r;
    r.setStateInformation (nullptr, 0);
    CHECK_EQ (rawParam (r, MidiChordDetectorAudioProcessor::kParamSoundOn), 0.0f);
    CHECK_EQ (rawParam (r, MidiChordDetectorAudioProcessor::kParamDetectSource),
              (float) MidiChordDetectorAudioProcessor::DetectAll);

    file.deleteFile();
}

// =============================================================================
// SoundFonts
// =============================================================================

namespace {

bool pumpUntil (std::function<bool()> condition, int timeoutMs)
{
    for (int waited = 0; waited < timeoutMs; waited += 20)
    {
        if (condition())
            return true;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    }
    return condition();
}

float playChord (Harness& h)
{
    float peak = h.block ({ juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100),
                            juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100),
                            juce::MidiMessage::noteOn (1, 67, (juce::uint8) 100) });
    peak = std::max (peak, h.run (20));
    h.block ({ juce::MidiMessage::noteOff (1, 60), juce::MidiMessage::noteOff (1, 64), juce::MidiMessage::noteOff (1, 67) });
    h.run (static_cast<int> (3.0 * kSampleRate / kBlock));
    return peak;
}

} // namespace

TEST_CASE ("SoundFonts: bundled SoundFonts load lazily and play")
{
    using State = SoundFontManager::SlotState;
    Harness h;
    setParam (h.processor, MidiChordDetectorAudioProcessor::kParamSoundOn, 1.0f);

    for (int sound : { 0, 1, 2 })
    {
        setParam (h.processor, MidiChordDetectorAudioProcessor::kParamSound, (float) sound);
        const int slot = h.processor.getSelectedSoundFontSlot();
        CHECK_EQ (slot, sound);

        if (SoundFontManager::findBundledSoundFont (slot) == juce::File())
        {
            std::cout << "    (skipped: " << SoundFontManager::getBundledFileName (slot)
                      << " not downloaded - run setup_soundfonts.ps1)" << std::endl;
            pumpUntil ([&] { return h.processor.getSoundFontManager().getSlotInfo (slot).state == State::Missing; }, 1000);
            CHECK (h.processor.getSoundFontManager().getSlotInfo (slot).state == State::Missing);
            CHECK (playChord (h) > 0.01f);   // synth fallback
            continue;
        }

        REQUIRE (pumpUntil ([&] { const auto st = h.processor.getSoundFontManager().getSlotInfo (slot).state;
                                  return st == State::Ready || st == State::Failed; }, 60000));
        const auto info = h.processor.getSoundFontManager().getSlotInfo (slot);
        CHECK (info.state == State::Ready);
        CHECK (info.presetNames.size() >= 1);
        CHECK (info.memoryBytes > 1024u * 1024u);

        h.block();   // audio thread adopts the font
        const float peak = playChord (h);
        CHECK (peak > 0.01f);
        CHECK (peak <= 1.0f);
        CHECK (h.block() < 1.0e-3f);   // released and decayed
    }
}

TEST_CASE ("SoundFonts: custom SoundFont, presets and state round trip")
{
    using State = SoundFontManager::SlotState;
    const auto upright = SoundFontManager::findBundledSoundFont (1);
    if (upright == juce::File())
    {
        std::cout << "    (skipped: no SoundFont available to use as a custom file)" << std::endl;
        return;
    }

    juce::MemoryBlock saved;
    {
        Harness h;
        setParam (h.processor, MidiChordDetectorAudioProcessor::kParamSoundOn, 1.0f);
        h.processor.loadCustomSoundFont (upright);
        CHECK_EQ (rawParam (h.processor, MidiChordDetectorAudioProcessor::kParamSound),
                  (float) MidiChordDetectorAudioProcessor::kCustomSoundIndex);
        CHECK_EQ (h.processor.getSelectedSoundFontSlot(), SoundFontManager::kCustomSlot);

        REQUIRE (pumpUntil ([&] { return h.processor.getSoundFontManager().getSlotInfo (SoundFontManager::kCustomSlot).state == State::Ready; }, 60000));
        const auto info = h.processor.getSoundFontManager().getSlotInfo (SoundFontManager::kCustomSlot);
        const int lastPreset = info.presetNames.size() - 1;
        h.processor.setSoundFontPreset (SoundFontManager::kCustomSlot, lastPreset);

        h.block();
        CHECK (playChord (h) > 0.01f);
        h.processor.getStateInformation (saved);

        // Shared cache: a second instance gets the very same font object instantly
        juce::String error;
        auto a = SoundFontManager::loadShared (upright, error);
        auto b = SoundFontManager::loadShared (upright, error);
        CHECK (a != nullptr);
        CHECK (a == b);
    }

    MidiChordDetectorAudioProcessor q;
    q.setStateInformation (saved.getData(), (int) saved.getSize());
    REQUIRE (pumpUntil ([&] { return q.getSoundFontManager().getSlotInfo (SoundFontManager::kCustomSlot).state == State::Ready; }, 60000));
    CHECK (q.getSoundFontManager().getCustomFile() == upright);
    const auto info = q.getSoundFontManager().getSlotInfo (SoundFontManager::kCustomSlot);
    CHECK_EQ (q.getSoundFontPreset (SoundFontManager::kCustomSlot), info.presetNames.size() - 1);
}

TEST_CASE ("SoundFonts: missing or invalid custom file falls back to the synth")
{
    using State = SoundFontManager::SlotState;
    Harness h;
    setParam (h.processor, MidiChordDetectorAudioProcessor::kParamSoundOn, 1.0f);

    h.processor.loadCustomSoundFont (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                         .getChildFile ("definitely_missing_7d1e.sf2"));
    REQUIRE (pumpUntil ([&] { return h.processor.getSoundFontManager().getSlotInfo (SoundFontManager::kCustomSlot).state == State::Missing; }, 2000));
    CHECK (playChord (h) > 0.01f);

    const auto bogus = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("mcd_bogus", ".sf2");
    bogus.replaceWithText ("RIFF....this is not a SoundFont");
    h.processor.loadCustomSoundFont (bogus);
    REQUIRE (pumpUntil ([&] { return h.processor.getSoundFontManager().getSlotInfo (SoundFontManager::kCustomSlot).state == State::Failed; }, 5000));
    CHECK (h.processor.getSoundFontManager().getSlotInfo (SoundFontManager::kCustomSlot).error.isNotEmpty());
    CHECK (playChord (h) > 0.01f);
    bogus.deleteFile();
}

// =============================================================================
// SFZ (sfizz)
// =============================================================================

TEST_CASE ("SFZ: bundled libraries load, switch instruments and play")
{
    using State = SoundFontManager::SlotState;
    if (! Sound::SoundEngine::isSfzSupported())
    {
        std::cout << "    (skipped: built without sfizz)" << std::endl;
        return;
    }

    Harness h;
    h.processor.setNonRealtime (true);   // sfizz loads streamed sample data synchronously
    setParam (h.processor, MidiChordDetectorAudioProcessor::kParamSoundOn, 1.0f);

    struct Case { int sound; int sfzSlot; int expectedFiles; };
    for (const auto& c : { Case { 12, 0, 2 }, Case { 13, 1, 3 } })
    {
        setParam (h.processor, MidiChordDetectorAudioProcessor::kParamSound, (float) c.sound);
        CHECK_EQ (h.processor.getSelectedSfzSlot(), c.sfzSlot);
        CHECK_EQ (h.processor.getSelectedSoundFontSlot(), -1);

        if (SoundFontManager::findBundledSfzFiles (c.sfzSlot).isEmpty())
        {
            std::cout << "    (skipped: " << SoundFontManager::getBundledSfzFolder (c.sfzSlot)
                      << " not downloaded - run setup_soundfonts.ps1)" << std::endl;
            CHECK (playChord (h) > 0.01f);   // synth fallback
            continue;
        }

        auto& mgr = h.processor.getSoundFontManager();
        REQUIRE (pumpUntil ([&] { const auto st = mgr.getSfzSlotInfo (c.sfzSlot).state;
                                  return st == State::Ready || st == State::Failed; }, 180000));
        auto info = mgr.getSfzSlotInfo (c.sfzSlot);
        CHECK (info.state == State::Ready);
        CHECK_EQ (info.presetNames.size(), c.expectedFiles);

        const float peak = playChord (h);
        CHECK (peak > 0.01f);
        CHECK (peak <= 1.0f);
        std::cout << "    " << info.fontName << ": chord peak " << juce::Decibels::gainToDecibels (peak) << " dBFS" << std::endl;

        // Switch to the next instrument/variant of the library
        h.processor.setSfzPreset (c.sfzSlot, 1);
        REQUIRE (pumpUntil ([&] { const auto i = mgr.getSfzSlotInfo (c.sfzSlot);
                                  return i.state == State::Ready && i.fontName == i.presetNames[1]; }, 180000));
        CHECK (playChord (h) > 0.01f);
    }
}

TEST_CASE ("SFZ: custom .sfz file and state round trip")
{
    using State = SoundFontManager::SlotState;
    if (! Sound::SoundEngine::isSfzSupported())
        return;

    const auto epFiles = SoundFontManager::findBundledSfzFiles (1);
    if (epFiles.isEmpty())
    {
        std::cout << "    (skipped: no SFZ library available to use as a custom file)" << std::endl;
        return;
    }
    const auto wurli = epFiles[epFiles.size() - 1];

    juce::MemoryBlock saved;
    {
        Harness h;
        h.processor.setNonRealtime (true);
        h.processor.loadCustomSfz (wurli);
        CHECK_EQ (rawParam (h.processor, MidiChordDetectorAudioProcessor::kParamSound),
                  (float) MidiChordDetectorAudioProcessor::kCustomSfzSoundIndex);
        CHECK_EQ (rawParam (h.processor, MidiChordDetectorAudioProcessor::kParamSoundOn), 1.0f);

        auto& mgr = h.processor.getSoundFontManager();
        REQUIRE (pumpUntil ([&] { return mgr.getSfzSlotInfo (SoundFontManager::kCustomSfzSlot).state == State::Ready; }, 60000));
        CHECK_EQ (mgr.getSfzSlotInfo (SoundFontManager::kCustomSfzSlot).fontName, wurli.getFileNameWithoutExtension());
        CHECK (playChord (h) > 0.01f);
        h.processor.getStateInformation (saved);
    }

    MidiChordDetectorAudioProcessor q;
    q.setStateInformation (saved.getData(), (int) saved.getSize());
    REQUIRE (pumpUntil ([&] { return q.getSoundFontManager().getSfzSlotInfo (SoundFontManager::kCustomSfzSlot).state == State::Ready; }, 60000));
    CHECK (q.getSoundFontManager().getCustomSfzFile() == wurli);
}

TEST_CASE ("Editor: can be created, laid out and destroyed")
{
    Harness h;
    std::unique_ptr<juce::AudioProcessorEditor> editor (h.processor.createEditor());
    REQUIRE (editor != nullptr);
    const int w = juce::SystemStats::getEnvironmentVariable ("MCD_SNAPSHOT_W", "1280").getIntValue();
    const int hgt = juce::SystemStats::getEnvironmentVariable ("MCD_SNAPSHOT_H", "780").getIntValue();
    editor->setSize (w, hgt);

    // A short progression (fills "recent chords"), ending on a slash chord that is held.
    auto playChord = [&h] (std::initializer_list<int> notes, int holdMs) {
        std::vector<juce::MidiMessage> on, off;
        for (int n : notes)
        {
            on.push_back (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100));
            off.push_back (juce::MidiMessage::noteOff (1, n));
        }
        h.block (on);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (holdMs);   // let timers tick
        return off;
    };
    h.block (playChord ({ 50, 60, 65, 69 }, 300));          // Dm7
    h.block (playChord ({ 43, 59, 65, 67 }, 300));          // G7
    h.block (playChord ({ 48, 55, 64, 70 }, 300));          // C7
    h.block (playChord ({ 41, 57, 60, 64, 67 }, 300));      // Fmaj9
    playChord ({ 40, 48, 55, 59, 62 }, 300);                // Cmaj9/E, held

    // Optional visual check: MCD_SNAPSHOT_DIR=<dir> writes editor.png
    const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("MCD_SNAPSHOT_DIR", {});
    if (snapshotDir.isNotEmpty())
    {
        auto snap = [&] (const juce::String& name) {
            const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
            juce::File out (juce::File (snapshotDir).getChildFile (name));
            out.deleteFile();
            juce::FileOutputStream stream (out);
            juce::PNGImageFormat png;
            CHECK (stream.openedOk() && png.writeImageToStream (image, stream));
        };

        // Clicks a (possibly nested) TextButton by its label
        std::function<bool (juce::Component&, const juce::String&)> click = [&] (juce::Component& c, const juce::String& text) {
            for (auto* child : c.getChildren())
            {
                if (auto* b = dynamic_cast<juce::TextButton*> (child); b != nullptr && b->getButtonText() == text)
                {
                    b->triggerClick();
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
                    return true;
                }
                if (click (*child, text))
                    return true;
            }
            return false;
        };

        snap ("editor.png");
        CHECK (click (*editor, "Sources"));
        snap ("editor_sources.png");
        CHECK (click (*editor, "Sound"));
        snap ("editor_sound.png");
        CHECK (click (*editor, "Sound"));
        CHECK (click (*editor, "How to connect") || click (*editor, "?"));   // "?" in the compact header
        snap ("editor_help.png");
    }

    editor.reset();
    CHECK (true);
}

// =============================================================================

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    return TestFramework::runAll (argc > 1 ? argv[1] : nullptr, "PLUGIN INTEGRATION TESTS");
}
