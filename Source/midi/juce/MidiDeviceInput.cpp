#include "MidiDeviceInput.h"
#include "JuceMidiConversion.h"

namespace Midi {

bool MidiDeviceInput::open (const juce::String& deviceIdentifier, juce::String& error)
{
    close();

    if (deviceIdentifier.isEmpty())
        return true;

    input_ = juce::MidiInput::openDevice (deviceIdentifier, this);
    if (input_ == nullptr)
    {
        error = "Could not open the MIDI device (it may be in use by another application or the DAW).";
        return false;
    }

    input_->start();
    return true;
}

void MidiDeviceInput::close()
{
    if (input_ != nullptr)
    {
        input_->stop();
        input_.reset();   // no callbacks after this returns
    }
}

void MidiDeviceInput::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    MidiEvent e;
    if (toMidiEvent (message, 0, Source::Device, e))
        queue_.push (e);
}

} // namespace Midi
