#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include "../MidiEvent.h"
#include "../SpscQueue.h"
#include <memory>

namespace Midi {

using DeviceEventQueue = SpscQueue<MidiEvent, 1024>;

/**
 * Opens one MIDI input device directly (bypassing the host) and forwards
 * its channel-voice messages into a lock-free queue as Source::Device
 * events. The audio thread drains the queue at the start of each block.
 *
 * open()/close() must be called on the message thread. The device callback
 * thread is the queue's only producer: a device is always stopped and
 * destroyed before another one is opened.
 *
 * Note: on Windows some MIDI drivers are single-client, so a device that the
 * DAW already uses may fail to open.
 */
class MidiDeviceInput : private juce::MidiInputCallback
{
public:
    explicit MidiDeviceInput (DeviceEventQueue& queue) : queue_ (queue) {}
    ~MidiDeviceInput() override { close(); }

    static juce::Array<juce::MidiDeviceInfo> getAvailableDevices() { return juce::MidiInput::getAvailableDevices(); }

    /** Returns true on success; on failure `error` describes the problem. */
    bool open (const juce::String& deviceIdentifier, juce::String& error);
    void close();

    bool isOpen() const noexcept { return input_ != nullptr; }
    juce::String getDeviceIdentifier() const { return input_ != nullptr ? input_->getIdentifier() : juce::String(); }
    juce::String getDeviceName() const       { return input_ != nullptr ? input_->getName() : juce::String(); }

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message) override;

    DeviceEventQueue& queue_;
    std::unique_ptr<juce::MidiInput> input_;

    JUCE_DECLARE_NON_COPYABLE (MidiDeviceInput)
};

} // namespace Midi
