#include "SoundPanelComponent.h"
#include "PanelStyle.h"
#include "../PluginProcessor.h"

namespace {

bool isSoundFontFile (const juce::String& path)
{
    return path.endsWithIgnoreCase (".sf2") || path.endsWithIgnoreCase (".sfz");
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

    PanelStyle::styleLabel (soundLabel_, "Instrument");
    PanelStyle::styleLabel (presetLabel_, "Preset");
    PanelStyle::styleLabel (volumeLabel_, "Volume");
    PanelStyle::styleLabel (reverbLabel_, "Reverb");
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

    presetBox_.setTooltip ("Preset of the selected SoundFont, or instrument (.sfz file) of the selected SFZ library");
    presetBox_.onChange = [this] {
        const int id = presetBox_.getSelectedId();
        if (id <= 0)
            return;
        if (const int slot = processor_.getSelectedSoundFontSlot(); slot >= 0)
            processor_.setSoundFontPreset (slot, id - 1);
        else if (const int sfz = processor_.getSelectedSfzSlot(); sfz >= 0)
            processor_.setSfzPreset (sfz, id - 1);
    };

    loadButton_.setTooltip ("Load your own SoundFont (.sf2) or SFZ instrument (.sfz) - you can also drop the file on this panel");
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
    powerButton_.setButtonText (on ? "Sound on" : "Sound off");
    PanelStyle::styleButton (powerButton_, on);
}

void SoundPanelComponent::timerCallback()
{
    refreshSoundFontControls();
}

void SoundPanelComponent::refreshSoundFontControls()
{
    using State = SoundFontManager::SlotState;

    auto& manager = processor_.getSoundFontManager();
    const int sf2Slot = processor_.getSelectedSoundFontSlot();
    const int sfzSlot = processor_.getSelectedSfzSlot();
    const bool isSfz = sfzSlot >= 0;
    const int slot = isSfz ? sfzSlot : sf2Slot;                 // -1: synthesized sound
    const auto info = isSfz ? manager.getSfzSlotInfo (sfzSlot) : manager.getSlotInfo (sf2Slot);
    const int presetCount = info.presetNames.size();
    const int slotKey = isSfz ? 100 + sfzSlot : sf2Slot;

    // Preset list: rebuild only when the slot/state/preset list changed
    if (slotKey != shownSlot_ || static_cast<int> (info.state) != shownState_ || presetCount != shownPresetCount_)
    {
        shownSlot_ = slotKey;
        shownState_ = static_cast<int> (info.state);
        shownPresetCount_ = presetCount;

        presetBox_.clear (juce::dontSendNotification);
        for (int i = 0; i < presetCount; ++i)
            presetBox_.addItem (info.presetNames[i], i + 1);
        // SFZ: the file list is known before loading, so switching is allowed whenever idle
        const bool selectable = isSfz ? (info.state == State::Ready || info.state == State::Failed)
                                      : info.state == State::Ready;
        presetBox_.setEnabled (slot >= 0 && selectable && presetCount > 1);
        presetBox_.setTextWhenNothingSelected (slot < 0 ? "(synthesized)" : "-");
    }

    if (slot >= 0 && presetCount > 0)
    {
        const int wanted = isSfz ? processor_.getSfzPreset (sfzSlot) : processor_.getSoundFontPreset (sf2Slot);
        const int preset = juce::jlimit (0, presetCount - 1, wanted);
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
        case State::Ready:   status = isSfz ? info.fontName + " (SFZ, streamed from disk)"
                                            : info.fontName + " (" + formatMegabytes (info.memoryBytes) + ")"; break;
        case State::Loading: status = "Loading " + info.file.getFileName() + "... (synth fallback until ready)"; break;
        case State::Missing:
        case State::Failed:  status = info.error + " - using synth fallback"; warn = true; break;
        case State::Empty:
        default:
            if (! powerButton_.getToggleState())
                status = "The sound loads when you switch it on";
            else
                status = (isSfz ? sfzSlot == SoundFontManager::kCustomSfzSlot : sf2Slot == SoundFontManager::kCustomSlot)
                             ? "No file yet - click Load .sf2 / .sfz (using the synth meanwhile)" : "";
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
    auto current = processor_.getSoundFontManager().getCustomSfzFile();
    if (current == juce::File())
        current = processor_.getSoundFontManager().getCustomFile();
    const auto startDir = current != juce::File() ? current.getParentDirectory()
                                                  : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    fileChooser_ = std::make_unique<juce::FileChooser> ("Load a SoundFont (.sf2) or SFZ instrument (.sfz)", startDir, "*.sf2;*.sfz");
    fileChooser_->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                               [safeThis = juce::Component::SafePointer<SoundPanelComponent> (this)] (const juce::FileChooser& chooser) {
                                   if (safeThis == nullptr)
                                       return;
                                   const auto file = chooser.getResult();
                                   if (file != juce::File())
                                       safeThis->loadSoundFile (file);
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
            loadSoundFile (juce::File (f));
            return;
        }
}

void SoundPanelComponent::loadSoundFile (const juce::File& file)
{
    if (file.hasFileExtension ("sfz"))
        processor_.loadCustomSfz (file);
    else
        processor_.loadCustomSoundFont (file);
    refreshSoundFontControls();
}

void SoundPanelComponent::paint (juce::Graphics& g)
{
    PanelStyle::paintPanel (g, getLocalBounds(), {});
    auto area = getLocalBounds().reduced (20, 14);
    PanelStyle::drawSection (g, area.removeFromTop (24), "Built-in sound");
    g.setColour (Theme::muted);
    g.setFont (Theme::sans (13.0f));
    g.drawText ("Hear what you play without another instrument. MIDI always passes through to the next instrument.",
                area.removeFromTop (20), juce::Justification::centredLeft, true);
    if (dragOver_)
    {
        g.setColour (PanelStyle::accent);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 12.0f, 2.0f);
    }
}

void SoundPanelComponent::resized()
{
    auto area = getLocalBounds().reduced (20, 14).withTrimmedTop (52);
    constexpr int rowH = 30, gap = 8;

    auto row1 = area.removeFromTop (rowH);
    auto place = [] (juce::Rectangle<int>& row, juce::Component& c, int width, int gapAfter = 8) {
        c.setBounds (row.removeFromLeft (width));
        row.removeFromLeft (gapAfter);
    };
    place (row1, powerButton_, 120, 20);
    place (row1, soundLabel_, 74);
    place (row1, soundBox_, 230, 16);
    place (row1, presetLabel_, 52);
    place (row1, presetBox_, 230, 16);
    place (row1, loadButton_, 140);

    area.removeFromTop (gap + 4);
    auto row2 = area.removeFromTop (rowH);
    row2.removeFromLeft (140);
    place (row2, volumeLabel_, 74);
    place (row2, volumeSlider_, 230, 16);
    place (row2, reverbLabel_, 52);
    place (row2, reverbSlider_, 230, 16);
    statusLabel_.setBounds (row2);
}
