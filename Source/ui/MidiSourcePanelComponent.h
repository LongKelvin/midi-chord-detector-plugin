#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>

class MidiChordDetectorAudioProcessor;

/**
 * MidiSourcePanelComponent — selects what feeds chord detection and drives
 * the MIDI file player.
 *
 * Row 1: detection source + channel, direct MIDI device, forward-to-MIDI-out.
 * Row 2: MIDI file load (button or drag & drop), track, transport, loop, host sync.
 */
class MidiSourcePanelComponent : public juce::Component,
                                 public juce::FileDragAndDropTarget,
                                 private juce::Timer
{
public:
    explicit MidiSourcePanelComponent (MidiChordDetectorAudioProcessor& processor);
    ~MidiSourcePanelComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver_ = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override              { dragOver_ = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;

    static constexpr int kPreferredHeight = 80;

private:
    void timerCallback() override;
    void chooseFile();
    void loadFile (const juce::File& file);
    void refreshFileControls();
    void refreshDevices();
    void deviceChanged();
    void setStatus (const juce::String& message, bool isError);
    static juce::String formatTime (double seconds);

    MidiChordDetectorAudioProcessor& processor_;

    // Row 1
    juce::Label detectLabel_, channelLabel_, deviceLabel_;
    juce::ComboBox detectBox_, channelBox_, deviceBox_;
    juce::TextButton refreshDevicesButton_ { "SCAN" };
    juce::TextButton forwardButton_ { "MIDI OUT" };
    juce::Label statusLabel_;

    // Row 2
    juce::Label fileLabel_, trackLabel_, fileNameLabel_, positionLabel_;
    juce::TextButton loadButton_ { "LOAD..." }, ejectButton_ { "EJECT" };
    juce::ComboBox trackBox_;
    juce::TextButton playButton_ { "PLAY" }, stopButton_ { "STOP" };
    juce::TextButton loopButton_ { "LOOP" }, syncButton_ { "SYNC HOST" };

    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<ComboAttachment> detectAttachment_, channelAttachment_;

    std::unique_ptr<juce::FileChooser> fileChooser_;
    juce::Array<juce::MidiDeviceInfo> devices_;
    juce::String shownDeviceId_;
    const void* shownFileInfo_ = nullptr;
    bool dragOver_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiSourcePanelComponent)
};
