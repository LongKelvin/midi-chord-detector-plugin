#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

/**
 * SoundPanelComponent — controls for the built-in instrument:
 * on/off, sound (instrument preset), volume and reverb.
 * All controls are attached to processor parameters (host-automatable, saved).
 */
class SoundPanelComponent : public juce::Component
{
public:
    explicit SoundPanelComponent (juce::AudioProcessorValueTreeState& state);
    ~SoundPanelComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kPreferredHeight = 44;

private:
    void updatePowerButton();

    juce::TextButton powerButton_;
    juce::Label soundLabel_, volumeLabel_, reverbLabel_;
    juce::ComboBox soundBox_;
    juce::Slider volumeSlider_, reverbSlider_;

    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    std::unique_ptr<ButtonAttachment> powerAttachment_;
    std::unique_ptr<ComboAttachment>  soundAttachment_;
    std::unique_ptr<SliderAttachment> volumeAttachment_, reverbAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoundPanelComponent)
};
