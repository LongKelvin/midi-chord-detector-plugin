#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>

class MidiChordDetectorAudioProcessor;

/**
 * MidiSourcePanelComponent — the "Sources" drawer.
 *
 * Three columns: a MIDI keyboard opened by the plugin itself; the MIDI file
 * player (open or drag & drop, track, transport, loop, follow DAW); options
 * (channel filter, send file/keyboard MIDI to MIDI out). Which source drives
 * detection is chosen in the editor header (SourceBarComponent).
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

    /** Open a MIDI file (also used by drops on the main window). */
    void loadFile (const juce::File& file);

    static bool isMidiFile (const juce::String& path);

    static constexpr int kPreferredHeight = 176;

private:
    void timerCallback() override;
    void chooseFile();
    void refreshFileControls();
    void refreshDevices();
    void deviceChanged();
    void setStatus (const juce::String& message, bool isError);
    static juce::String formatTime (double seconds);

    MidiChordDetectorAudioProcessor& processor_;

    // Keyboard column
    juce::Label deviceLabel_;
    juce::ComboBox deviceBox_;
    juce::TextButton refreshDevicesButton_ { "Rescan" };
    juce::Label statusLabel_;

    // File column
    juce::Label fileNameLabel_, positionLabel_, trackLabel_;
    juce::TextButton loadButton_ { "Open file..." }, ejectButton_ { "Eject" };
    juce::ComboBox trackBox_;
    juce::TextButton playButton_ { "Play" }, stopButton_ { "Stop" };
    juce::TextButton loopButton_ { "Loop" }, syncButton_ { "Follow DAW" };

    // Options column
    juce::Label channelLabel_;
    juce::ComboBox channelBox_;
    juce::TextButton forwardButton_ { "Send to MIDI out" };

    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<ComboAttachment> channelAttachment_;

    std::unique_ptr<juce::FileChooser> fileChooser_;
    juce::Array<juce::MidiDeviceInfo> devices_;
    juce::String shownDeviceId_;
    const void* shownFileInfo_ = nullptr;
    bool dragOver_ = false;
    juce::Rectangle<int> colKeyboard_, colFile_, colOptions_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiSourcePanelComponent)
};
