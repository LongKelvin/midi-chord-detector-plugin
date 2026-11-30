#include "MidiSourcePanelComponent.h"
#include "PanelStyle.h"
#include "../PluginProcessor.h"
#include "../midi/juce/MidiDeviceInput.h"

namespace {

constexpr int kAllTracksItemId = 1;   // track i → item id i + 2
constexpr int kNoDeviceItemId  = 1;   // device i → item id i + 2

bool isMidiFile (const juce::String& path)
{
    return path.endsWithIgnoreCase (".mid") || path.endsWithIgnoreCase (".midi") || path.endsWithIgnoreCase (".smf");
}

} // namespace

MidiSourcePanelComponent::MidiSourcePanelComponent (MidiChordDetectorAudioProcessor& p)
    : processor_ (p)
{
    using P = MidiChordDetectorAudioProcessor;
    auto& state = processor_.getParameters();

    // ------------------------------------------------------------ row 1
    PanelStyle::styleLabel (detectLabel_, "DETECT");
    PanelStyle::styleLabel (channelLabel_, "CH");
    PanelStyle::styleLabel (deviceLabel_, "DEVICE");
    for (auto* l : { &detectLabel_, &channelLabel_, &deviceLabel_ })
        addAndMakeVisible (l);

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (P::kParamDetectSource)))
        detectBox_.addItemList (choice->choices, 1);
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (P::kParamMidiChannel)))
        channelBox_.addItemList (choice->choices, 1);
    detectBox_.setTooltip ("Which MIDI source drives chord detection");
    channelBox_.setTooltip ("Only analyse this MIDI channel (Omni = all)");

    for (auto* box : { &detectBox_, &channelBox_, &deviceBox_, &trackBox_ })
    {
        PanelStyle::styleCombo (*box);
        addAndMakeVisible (box);
    }

    detectAttachment_  = std::make_unique<ComboAttachment> (state, P::kParamDetectSource, detectBox_);
    channelAttachment_ = std::make_unique<ComboAttachment> (state, P::kParamMidiChannel, channelBox_);

    deviceBox_.setTooltip ("Open a MIDI input device directly from the plugin. "
                           "Some Windows drivers allow only one application per device, "
                           "so a device already used by the DAW may fail to open.");
    deviceBox_.onChange = [this] { deviceChanged(); };
    refreshDevicesButton_.onClick = [this] { refreshDevices(); };
    refreshDevicesButton_.setTooltip ("Rescan MIDI input devices");

    forwardButton_.setClickingTogglesState (true);
    forwardButton_.setToggleState (processor_.getForwardInternalMidi(), juce::dontSendNotification);
    forwardButton_.setTooltip ("Send MIDI file and device events to the plugin's MIDI output");
    forwardButton_.onClick = [this] {
        processor_.setForwardInternalMidi (forwardButton_.getToggleState());
        PanelStyle::styleButton (forwardButton_, forwardButton_.getToggleState());
    };
    PanelStyle::styleButton (forwardButton_, forwardButton_.getToggleState());

    statusLabel_.setFont (juce::Font (juce::FontOptions().withHeight (11.0f)));
    statusLabel_.setJustificationType (juce::Justification::centredLeft);

    for (auto* c : std::initializer_list<juce::Component*> { &refreshDevicesButton_, &forwardButton_, &statusLabel_ })
        addAndMakeVisible (c);

    // ------------------------------------------------------------ row 2
    PanelStyle::styleLabel (fileLabel_, "FILE");
    PanelStyle::styleLabel (trackLabel_, "TRACK");
    addAndMakeVisible (fileLabel_);
    addAndMakeVisible (trackLabel_);

    fileNameLabel_.setFont (juce::Font (juce::FontOptions().withHeight (12.0f)));
    fileNameLabel_.setColour (juce::Label::textColourId, juce::Colours::white);
    fileNameLabel_.setColour (juce::Label::backgroundColourId, PanelStyle::control);
    fileNameLabel_.setColour (juce::Label::outlineColourId, PanelStyle::border);
    fileNameLabel_.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (fileNameLabel_);

    positionLabel_.setFont (juce::Font (juce::FontOptions().withHeight (12.0f)));
    positionLabel_.setColour (juce::Label::textColourId, PanelStyle::accent);
    positionLabel_.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (positionLabel_);

    trackBox_.setTooltip ("MIDI file track to play and analyse");
    trackBox_.onChange = [this] {
        const int id = trackBox_.getSelectedId();
        if (id >= kAllTracksItemId)
            processor_.getFilePlayer().setTrack (id == kAllTracksItemId ? Midi::MidiSequence::kAllTracks : id - 2);
    };

    loadButton_.onClick  = [this] { chooseFile(); };
    ejectButton_.onClick = [this] { processor_.unloadMidiFile(); refreshFileControls(); };
    playButton_.onClick  = [this] {
        auto& player = processor_.getFilePlayer();
        if (player.isPlaying()) player.pause(); else player.play();
    };
    stopButton_.onClick  = [this] { processor_.getFilePlayer().stop(); };

    loopButton_.setClickingTogglesState (true);
    loopButton_.onClick = [this] { processor_.getFilePlayer().setLooping (loopButton_.getToggleState()); };
    syncButton_.setClickingTogglesState (true);
    syncButton_.setTooltip ("Follow the DAW transport and tempo (bar 1 = start of file)");
    syncButton_.onClick = [this] { processor_.getFilePlayer().setSyncToHost (syncButton_.getToggleState()); };

    for (auto* b : { &loadButton_, &ejectButton_, &playButton_, &stopButton_, &loopButton_, &syncButton_ })
    {
        PanelStyle::styleButton (*b, false);
        addAndMakeVisible (b);
    }

    refreshDevices();
    refreshFileControls();
    startTimerHz (15);
}

MidiSourcePanelComponent::~MidiSourcePanelComponent()
{
    stopTimer();
}

//==============================================================================
void MidiSourcePanelComponent::paint (juce::Graphics& g)
{
    PanelStyle::paintPanel (g, getLocalBounds(), "MIDI SOURCES");

    if (dragOver_)
    {
        g.setColour (PanelStyle::accent);
        g.drawRect (getLocalBounds(), 2);
    }
}

void MidiSourcePanelComponent::resized()
{
    auto area = getLocalBounds().reduced (8, 6).withTrimmedLeft (150);
    const int rowHeight = (area.getHeight() - 6) / 2;
    auto row1 = area.removeFromTop (rowHeight);
    area.removeFromTop (6);
    auto row2 = area.removeFromTop (rowHeight);

    auto place = [] (juce::Rectangle<int>& row, juce::Component& c, int width, int gapAfter = 6) {
        c.setBounds (row.removeFromLeft (width));
        row.removeFromLeft (gapAfter);
    };

    place (row1, detectLabel_, 52);
    place (row1, detectBox_, 140, 16);
    place (row1, channelLabel_, 24);
    place (row1, channelBox_, 76, 16);
    place (row1, deviceLabel_, 52);
    place (row1, deviceBox_, 240);
    place (row1, refreshDevicesButton_, 56, 16);
    place (row1, forwardButton_, 90, 16);
    statusLabel_.setBounds (row1);

    place (row2, fileLabel_, 52);
    place (row2, loadButton_, 70);
    place (row2, ejectButton_, 60);
    place (row2, fileNameLabel_, 220, 16);
    place (row2, trackLabel_, 52);
    place (row2, trackBox_, 300, 16);
    place (row2, playButton_, 70);
    place (row2, stopButton_, 60);
    place (row2, loopButton_, 60);
    place (row2, syncButton_, 90, 12);
    positionLabel_.setBounds (row2.removeFromLeft (140));
}

//==============================================================================
void MidiSourcePanelComponent::timerCallback()
{
    if (processor_.getLoadedFile() != shownFileInfo_)
        refreshFileControls();   // e.g. file restored from saved state

    auto& player = processor_.getFilePlayer();
    const auto* info = processor_.getLoadedFile();
    const bool playing = player.isPlaying();
    const bool synced = player.isSyncToHost() && info != nullptr && info->canSyncToHost;

    playButton_.setButtonText (playing && ! synced ? "PAUSE" : "PLAY");
    PanelStyle::styleButton (playButton_, playing);
    playButton_.setEnabled (info != nullptr && ! synced);
    stopButton_.setEnabled (info != nullptr && ! synced);

    loopButton_.setToggleState (player.isLooping(), juce::dontSendNotification);
    syncButton_.setToggleState (player.isSyncToHost(), juce::dontSendNotification);
    PanelStyle::styleButton (loopButton_, player.isLooping());
    PanelStyle::styleButton (syncButton_, player.isSyncToHost());

    if (info != nullptr)
        positionLabel_.setText (formatTime (player.getPositionSeconds()) + " / " + formatTime (info->lengthSeconds),
                                juce::dontSendNotification);
    else
        positionLabel_.setText ("--:--", juce::dontSendNotification);

    // Keep the device selector in sync when the device was opened elsewhere (state restore)
    if (processor_.getMidiDeviceIdentifier() != shownDeviceId_)
        refreshDevices();
}

//==============================================================================
void MidiSourcePanelComponent::chooseFile()
{
    const auto* info = processor_.getLoadedFile();
    const auto startDir = info != nullptr ? info->file.getParentDirectory()
                                          : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    fileChooser_ = std::make_unique<juce::FileChooser> ("Open a MIDI file", startDir, "*.mid;*.midi;*.smf");
    fileChooser_->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                               [safeThis = juce::Component::SafePointer<MidiSourcePanelComponent> (this)] (const juce::FileChooser& chooser) {
                                   if (safeThis == nullptr)
                                       return;
                                   const auto file = chooser.getResult();
                                   if (file != juce::File())
                                       safeThis->loadFile (file);
                               });
}

void MidiSourcePanelComponent::loadFile (const juce::File& file)
{
    juce::String error;
    if (processor_.loadMidiFile (file, error))
        setStatus ("Loaded " + file.getFileName(), false);
    else
        setStatus (error, true);
    refreshFileControls();
}

bool MidiSourcePanelComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isMidiFile (f))
            return true;
    return false;
}

void MidiSourcePanelComponent::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver_ = false;
    repaint();
    for (const auto& f : files)
        if (isMidiFile (f))
        {
            loadFile (juce::File (f));
            return;
        }
}

void MidiSourcePanelComponent::refreshFileControls()
{
    const auto* info = processor_.getLoadedFile();
    shownFileInfo_ = info;

    trackBox_.clear (juce::dontSendNotification);
    if (info == nullptr)
    {
        fileNameLabel_.setText ("Drop a .mid file here", juce::dontSendNotification);
        fileNameLabel_.setColour (juce::Label::textColourId, PanelStyle::dimText);
        trackBox_.setEnabled (false);
        ejectButton_.setEnabled (false);
        syncButton_.setEnabled (true);
        return;
    }

    fileNameLabel_.setText (info->name, juce::dontSendNotification);
    fileNameLabel_.setColour (juce::Label::textColourId, juce::Colours::white);
    fileNameLabel_.setTooltip (info->file.getFullPathName());
    ejectButton_.setEnabled (true);
    trackBox_.setEnabled (true);
    syncButton_.setEnabled (info->canSyncToHost);
    syncButton_.setTooltip (info->canSyncToHost ? "Follow the DAW transport and tempo (bar 1 = start of file)"
                                                : "This file uses SMPTE timing and cannot follow the host tempo");

    trackBox_.addItem ("All tracks", kAllTracksItemId);
    for (int t = 0; t < info->trackNames.size(); ++t)
    {
        trackBox_.addItem (info->trackNames[t], t + 2);
        trackBox_.setItemEnabled (t + 2, info->trackHasNotes[static_cast<size_t> (t)]);
    }

    const int track = processor_.getFilePlayer().getTrack();
    trackBox_.setSelectedId (track < 0 ? kAllTracksItemId : track + 2, juce::dontSendNotification);
}

void MidiSourcePanelComponent::refreshDevices()
{
    devices_ = Midi::MidiDeviceInput::getAvailableDevices();
    const auto openId = processor_.getMidiDeviceIdentifier();
    shownDeviceId_ = openId;

    deviceBox_.clear (juce::dontSendNotification);
    deviceBox_.addItem ("None", kNoDeviceItemId);
    int selected = kNoDeviceItemId;
    for (int i = 0; i < devices_.size(); ++i)
    {
        deviceBox_.addItem (devices_[i].name, i + 2);
        if (devices_[i].identifier == openId)
            selected = i + 2;
    }
    deviceBox_.setSelectedId (selected, juce::dontSendNotification);
}

void MidiSourcePanelComponent::deviceChanged()
{
    const int index = deviceBox_.getSelectedId() - 2;
    if (! juce::isPositiveAndBelow (index, devices_.size()))
    {
        processor_.closeMidiDevice();
        shownDeviceId_ = {};
        setStatus ({}, false);
        return;
    }

    juce::String error;
    if (processor_.openMidiDevice (devices_[index].identifier, error))
        setStatus ("Listening to " + devices_[index].name, false);
    else
    {
        setStatus (error, true);
        deviceBox_.setSelectedId (kNoDeviceItemId, juce::dontSendNotification);
    }
    shownDeviceId_ = processor_.getMidiDeviceIdentifier();
}

void MidiSourcePanelComponent::setStatus (const juce::String& message, bool isError)
{
    statusLabel_.setText (message, juce::dontSendNotification);
    statusLabel_.setColour (juce::Label::textColourId, isError ? PanelStyle::warning : PanelStyle::dimText);
    statusLabel_.setTooltip (message);
}

juce::String MidiSourcePanelComponent::formatTime (double seconds)
{
    const int total = juce::jmax (0, static_cast<int> (seconds));
    const int tenths = juce::jlimit (0, 9, static_cast<int> ((seconds - std::floor (seconds)) * 10.0));
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2) + "." + juce::String (tenths);
}
