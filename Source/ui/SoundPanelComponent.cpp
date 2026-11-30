#include "SoundPanelComponent.h"
#include "PanelStyle.h"
#include "../PluginProcessor.h"

namespace {

bool isSoundFontFile (const juce::String& path)
{
    return path.endsWithIgnoreCase (".sf2");
}

juce::String formatMegabytes (size_t bytes)
{
    return juce::String (static_cast<double> (bytes) / (1024.0 * 1024.0), 1) + " MB";
}

} // namespace

SoundPanelComponent::SoundPanelComponent (MidiChordDetectorAudioProcessor& p)
    : processor_ (p)
{
    using P = MidiChordDetectorAudioProcessor;
    auto& state = processor_.getParameters();

    powerButton_.setClickingTogglesState (true);
    powerButton_.setTooltip ("Play incoming MIDI through the built-in instrument");
    powerButton_.onStateChange = [this] { updatePowerButton(); };
    addAndMakeVisible (powerButton_);

    PanelStyle::styleLabel (soundLabel_, "SOUND");
    PanelStyle::styleLabel (presetLabel_, "PRESET");
    PanelStyle::styleLabel (volumeLabel_, "VOLUME");
    PanelStyle::styleLabel (reverbLabel_, "REVERB");
    for (auto* l : { &soundLabel_, &presetLabel_, &volumeLabel_, &reverbLabel_ })
        addAndMakeVisible (l);

    statusLabel_.setFont (juce::Font (juce::FontOptions().withHeight (11.0f)));
    statusLabel_.setJustificationType (juce::Justification::centredLeft);
    statusLabel_.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (statusLabel_);

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (P::kParamSound)))
        soundBox_.addItemList (choice->choices, 1);
    PanelStyle::styleCombo (soundBox_);
    PanelStyle::styleCombo (presetBox_);
    addAndMakeVisible (soundBox_);
    addAndMakeVisible (presetBox_);

    presetBox_.setTooltip ("Preset inside the selected SoundFont");
    presetBox_.onChange = [this] {
        const int slot = processor_.getSelectedSoundFontSlot();
        if (slot >= 0 && presetBox_.getSelectedId() > 0)
            processor_.setSoundFontPreset (slot, presetBox_.getSelectedId() - 1);
    };

    loadButton_.setTooltip ("Load your own SoundFont (.sf2) - you can also drop a .sf2 file on this panel");
    loadButton_.onClick = [this] { chooseSoundFont(); };
    PanelStyle::styleButton (loadButton_, false);
    addAndMakeVisible (loadButton_);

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
    refreshSoundFontControls();
    startTimerHz (8);
}

SoundPanelComponent::~SoundPanelComponent()
{
    stopTimer();
}

void SoundPanelComponent::updatePowerButton()
{
    const bool on = powerButton_.getToggleState();
    powerButton_.setButtonText (on ? "SOUND ON" : "SOUND OFF");
    PanelStyle::styleButton (powerButton_, on);
}

void SoundPanelComponent::timerCallback()
{
    refreshSoundFontControls();
}

void SoundPanelComponent::refreshSoundFontControls()
{
    using State = SoundFontManager::SlotState;

    const int slot = processor_.getSelectedSoundFontSlot();
    const auto info = processor_.getSoundFontManager().getSlotInfo (slot);
    const int presetCount = info.presetNames.size();

    // Preset list: rebuild only when the slot/state/preset list changed
    if (slot != shownSlot_ || static_cast<int> (info.state) != shownState_ || presetCount != shownPresetCount_)
    {
        shownSlot_ = slot;
        shownState_ = static_cast<int> (info.state);
        shownPresetCount_ = presetCount;

        presetBox_.clear (juce::dontSendNotification);
        for (int i = 0; i < presetCount; ++i)
            presetBox_.addItem (info.presetNames[i], i + 1);
        presetBox_.setEnabled (slot >= 0 && info.state == State::Ready && presetCount > 1);
        presetBox_.setTextWhenNothingSelected (slot < 0 ? "(synthesized)" : "-");
    }

    if (slot >= 0 && presetCount > 0)
    {
        const int preset = juce::jlimit (0, presetCount - 1, processor_.getSoundFontPreset (slot));
        if (presetBox_.getSelectedId() != preset + 1)
            presetBox_.setSelectedId (preset + 1, juce::dontSendNotification);
    }

    // Status line
    juce::String status;
    bool warn = false;
    if (slot < 0)
        status = "Synthesized instrument";
    else switch (info.state)
    {
        case State::Ready:   status = info.fontName + " (" + formatMegabytes (info.memoryBytes) + ")"; break;
        case State::Loading: status = "Loading " + info.file.getFileName() + "... (synth fallback until ready)"; break;
        case State::Missing:
        case State::Failed:  status = info.error + " - using synth fallback"; warn = true; break;
        case State::Empty:
        default:
            if (! powerButton_.getToggleState())
                status = "SoundFont loads when SOUND is on";
            else
                status = slot == SoundFontManager::kCustomSlot ? "No SoundFont loaded - click LOAD SF2 (synth fallback)" : "";
            break;
    }

    if (statusLabel_.getText() != status)
    {
        statusLabel_.setText (status, juce::dontSendNotification);
        statusLabel_.setTooltip (status);
    }
    statusLabel_.setColour (juce::Label::textColourId, warn ? PanelStyle::warning : PanelStyle::dimText);
}

void SoundPanelComponent::chooseSoundFont()
{
    const auto current = processor_.getSoundFontManager().getCustomFile();
    const auto startDir = current != juce::File() ? current.getParentDirectory()
                                                  : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    fileChooser_ = std::make_unique<juce::FileChooser> ("Load a SoundFont", startDir, "*.sf2");
    fileChooser_->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                               [safeThis = juce::Component::SafePointer<SoundPanelComponent> (this)] (const juce::FileChooser& chooser) {
                                   if (safeThis == nullptr)
                                       return;
                                   const auto file = chooser.getResult();
                                   if (file != juce::File())
                                   {
                                       safeThis->processor_.loadCustomSoundFont (file);
                                       safeThis->refreshSoundFontControls();
                                   }
                               });
}

bool SoundPanelComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isSoundFontFile (f))
            return true;
    return false;
}

void SoundPanelComponent::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver_ = false;
    repaint();
    for (const auto& f : files)
        if (isSoundFontFile (f))
        {
            processor_.loadCustomSoundFont (juce::File (f));
            refreshSoundFontControls();
            return;
        }
}

void SoundPanelComponent::paint (juce::Graphics& g)
{
    PanelStyle::paintPanel (g, getLocalBounds(), "INSTRUMENT");
    if (dragOver_)
    {
        g.setColour (PanelStyle::accent);
        g.drawRect (getLocalBounds(), 2);
    }
}

void SoundPanelComponent::resized()
{
    auto area = getLocalBounds().reduced (8, 8).withTrimmedLeft (150);

    auto place = [&area] (juce::Component& c, int width, int gapAfter = 6) {
        c.setBounds (area.removeFromLeft (width));
        area.removeFromLeft (gapAfter);
    };

    place (powerButton_, 96, 14);
    place (soundLabel_, 48);
    place (soundBox_, 200, 12);
    place (presetLabel_, 50);
    place (presetBox_, 180);
    place (loadButton_, 92, 14);
    place (volumeLabel_, 54);
    place (volumeSlider_, 190, 12);
    place (reverbLabel_, 54);
    place (reverbSlider_, 150, 12);
    statusLabel_.setBounds (area);
}
