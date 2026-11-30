#include "SoundPanelComponent.h"
#include "PanelStyle.h"
#include "../PluginProcessor.h"

SoundPanelComponent::SoundPanelComponent (juce::AudioProcessorValueTreeState& state)
{
    using P = MidiChordDetectorAudioProcessor;

    powerButton_.setClickingTogglesState (true);
    powerButton_.setTooltip ("Play incoming MIDI through the built-in instrument");
    powerButton_.onStateChange = [this] { updatePowerButton(); };
    addAndMakeVisible (powerButton_);

    PanelStyle::styleLabel (soundLabel_, "SOUND");
    PanelStyle::styleLabel (volumeLabel_, "VOLUME");
    PanelStyle::styleLabel (reverbLabel_, "REVERB");
    addAndMakeVisible (soundLabel_);
    addAndMakeVisible (volumeLabel_);
    addAndMakeVisible (reverbLabel_);

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (P::kParamSound)))
        soundBox_.addItemList (choice->choices, 1);
    PanelStyle::styleCombo (soundBox_);
    addAndMakeVisible (soundBox_);

    PanelStyle::styleSlider (volumeSlider_);
    volumeSlider_.setTextValueSuffix (" dB");
    PanelStyle::styleSlider (reverbSlider_);
    addAndMakeVisible (volumeSlider_);
    addAndMakeVisible (reverbSlider_);

    powerAttachment_  = std::make_unique<ButtonAttachment> (state, P::kParamSoundOn, powerButton_);
    soundAttachment_  = std::make_unique<ComboAttachment>  (state, P::kParamSound, soundBox_);
    volumeAttachment_ = std::make_unique<SliderAttachment> (state, P::kParamVolume, volumeSlider_);
    reverbAttachment_ = std::make_unique<SliderAttachment> (state, P::kParamReverb, reverbSlider_);

    updatePowerButton();
}

SoundPanelComponent::~SoundPanelComponent() = default;

void SoundPanelComponent::updatePowerButton()
{
    const bool on = powerButton_.getToggleState();
    powerButton_.setButtonText (on ? "SOUND ON" : "SOUND OFF");
    PanelStyle::styleButton (powerButton_, on);
}

void SoundPanelComponent::paint (juce::Graphics& g)
{
    PanelStyle::paintPanel (g, getLocalBounds(), "INSTRUMENT");
}

void SoundPanelComponent::resized()
{
    auto area = getLocalBounds().reduced (8, 8).withTrimmedLeft (150);

    powerButton_.setBounds (area.removeFromLeft (100));
    area.removeFromLeft (16);

    soundLabel_.setBounds (area.removeFromLeft (52));
    area.removeFromLeft (6);
    soundBox_.setBounds (area.removeFromLeft (220));
    area.removeFromLeft (16);

    volumeLabel_.setBounds (area.removeFromLeft (56));
    area.removeFromLeft (6);
    volumeSlider_.setBounds (area.removeFromLeft (240));
    area.removeFromLeft (16);

    reverbLabel_.setBounds (area.removeFromLeft (56));
    area.removeFromLeft (6);
    reverbSlider_.setBounds (area.removeFromLeft (240));
}
