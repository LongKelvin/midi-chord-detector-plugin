#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Version.h"
#include <BinaryData.h>

namespace {
constexpr int kHeaderH = 84;
constexpr int kPad = 16;
constexpr int kLogoSize = 44;
constexpr int kTitleX = kPad + 4 + kLogoSize + 12;   // title text starts right of the logo
}

//==============================================================================
MidiChordDetectorAudioProcessorEditor::MidiChordDetectorAudioProcessorEditor (MidiChordDetectorAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      sourceBar_ (p),
      sourcePanel_ (p),
      soundPanel_ (p)
{
    setLookAndFeel (&lookAndFeel_);

    for (auto* c : std::initializer_list<juce::Component*> { &chordDisplay_, &notation_, &history_, &keyboard_, &sourceBar_,
                                                              &sourcesButton_, &soundButton_, &viewButton_ })
        addAndMakeVisible (c);
    addChildComponent (sourcePanel_);
    addChildComponent (soundPanel_);
    addChildComponent (help_);

    sourcesButton_.setTooltip ("Keyboard, MIDI file and channel settings");
    soundButton_.setTooltip ("Built-in instrument: on/off, sound, volume");
    viewButton_.setTooltip ("Show or hide the staff, keyboard and recent chords");
    sourcesButton_.onClick = [this] { setDrawer (drawer_ == Drawer::Sources ? Drawer::None : Drawer::Sources); };
    soundButton_.onClick   = [this] { setDrawer (drawer_ == Drawer::Sound ? Drawer::None : Drawer::Sound); };
    viewButton_.onClick    = [this] { showViewMenu(); };

    sourceBar_.onHelp = [this] { help_.setVisible (true); help_.toFront (false); };
    sourceBar_.onOpenSources = [this] { setDrawer (Drawer::Sources); };
    help_.onClose = [this] { help_.setVisible (false); };

    updateHeaderButtons();

    websiteLink_.setButtonText (MidiChordDetector::Version::COMPANY_NAME);
    websiteLink_.setURL (juce::URL (MidiChordDetector::Version::WEBSITE));
    websiteLink_.setFont (Theme::sans (11.5f), false, juce::Justification::centredLeft);
    websiteLink_.setColour (juce::HyperlinkButton::textColourId, Theme::muted);
    websiteLink_.setTooltip (MidiChordDetector::Version::WEBSITE);
    addAndMakeVisible (websiteLink_);

    logo_ = juce::Drawable::createFromImageData (BinaryData::symbolcolordarkbg_svg, BinaryData::symbolcolordarkbg_svgSize);

    setResizable (true, true);
    setResizeLimits (1000, 600, 2560, 1440);
    setSize (1280, 780);

    startTimerHz (30);
}

MidiChordDetectorAudioProcessorEditor::~MidiChordDetectorAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void MidiChordDetectorAudioProcessorEditor::setDrawer (Drawer d)
{
    drawer_ = d;
    updateHeaderButtons();
    resized();
    repaint();
}

void MidiChordDetectorAudioProcessorEditor::updateHeaderButtons()
{
    sourcesButton_.setToggleState (drawer_ == Drawer::Sources, juce::dontSendNotification);
    soundButton_.setToggleState (drawer_ == Drawer::Sound, juce::dontSendNotification);
}

void MidiChordDetectorAudioProcessorEditor::showViewMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Staff", true, showStaff_);
    m.addItem (2, "Keyboard", true, showKeyboard_);
    m.addItem (3, "Recent chords", true, showHistory_);
    m.addSeparator();
    m.addItem (4, "Detection details", true, showDetails_);
    m.addItem (5, "Clear recent chords");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (viewButton_),
                     [safe = juce::Component::SafePointer<MidiChordDetectorAudioProcessorEditor> (this)] (int r) {
                         if (safe == nullptr || r == 0) return;
                         auto& e = *safe;
                         switch (r)
                         {
                             case 1: e.showStaff_ = ! e.showStaff_; break;
                             case 2: e.showKeyboard_ = ! e.showKeyboard_; break;
                             case 3: e.showHistory_ = ! e.showHistory_; break;
                             case 4: e.showDetails_ = ! e.showDetails_; e.chordDisplay_.setDebugMode (e.showDetails_); break;
                             case 5: e.history_.clear(); break;
                             default: break;
                         }
                         e.resized();
                     });
}

//==============================================================================
void MidiChordDetectorAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::stage);

    // Header band
    auto header = getLocalBounds().removeFromTop (kHeaderH);
    g.setColour (Theme::surface.withAlpha (0.55f));
    g.fillRect (header);
    g.setColour (Theme::line);
    g.fillRect (header.removeFromBottom (1));

    if (logo_ != nullptr)
        logo_->drawWithin (g, juce::Rectangle<float> ((float) (kPad + 4), (float) (kHeaderH - kLogoSize) * 0.5f,
                                                      (float) kLogoSize, (float) kLogoSize),
                           juce::RectanglePlacement::centred, 1.0f);

    auto title = getLocalBounds().removeFromTop (kHeaderH).withTrimmedLeft (kTitleX).removeFromLeft (210);
    g.setColour (Theme::ink);
    g.setFont (Theme::serif (24.0f, true));
    g.drawText ("Chord Detector", title.withTrimmedTop (16).withHeight (30), juce::Justification::centredLeft);
    g.setColour (Theme::faint);
    g.setFont (Theme::sans (11.5f));
    g.drawText (juce::String ("v") + MidiChordDetector::Version::VERSION_STRING + "  " + juce::String::fromUTF8 ("\xc2\xb7"),
                title.withTrimmedTop (48).withHeight (18), juce::Justification::centredLeft);
}

void MidiChordDetectorAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();
    help_.setBounds (bounds);

    // Header
    websiteLink_.setBounds (kTitleX + 46, 48, 110, 18);   // after "v3.2.0  ·"
    auto header = bounds.removeFromTop (kHeaderH).reduced (kPad, 12);
    header.removeFromLeft (kTitleX - kPad + 186);   // logo + "Chord Detector" title
    const bool wide = getWidth() >= 1200;
    const int bw = wide ? 96 : 80;
    auto buttons = header.removeFromRight (bw * 3 + 16).withHeight (34).withY (header.getY() + 2);
    viewButton_.setBounds (buttons.removeFromRight (bw - 12));
    buttons.removeFromRight (8);
    soundButton_.setBounds (buttons.removeFromRight (bw));
    buttons.removeFromRight (8);
    sourcesButton_.setBounds (buttons);
    header.removeFromRight (20);
    sourceBar_.setBounds (header);

    bounds.reduce (kPad, kPad);

    // Drawer
    sourcePanel_.setVisible (drawer_ == Drawer::Sources);
    soundPanel_.setVisible (drawer_ == Drawer::Sound);
    if (drawer_ == Drawer::Sources)
    {
        sourcePanel_.setBounds (bounds.removeFromTop (MidiSourcePanelComponent::kPreferredHeight));
        bounds.removeFromTop (12);
    }
    else if (drawer_ == Drawer::Sound)
    {
        soundPanel_.setBounds (bounds.removeFromTop (SoundPanelComponent::kPreferredHeight));
        bounds.removeFromTop (12);
    }

    // When space is tight (small window or open drawer) the chord keeps priority:
    // the keyboard shrinks and the recent-chords strip steps aside.
    const bool tight = bounds.getHeight() < 520;

    // Keyboard
    keyboard_.setVisible (showKeyboard_);
    if (showKeyboard_)
    {
        const int kh = tight ? juce::jlimit (64, 110, bounds.getHeight() / 5)
                             : juce::jlimit (90, 150, bounds.getHeight() / 4);
        keyboard_.setBounds (bounds.removeFromBottom (kh));
        bounds.removeFromBottom (12);
    }

    // Recent chords
    history_.setVisible (showHistory_ && ! tight);
    if (showHistory_ && ! tight)
    {
        history_.setBounds (bounds.removeFromBottom (62));
        bounds.removeFromBottom (12);
    }

    // Chord + staff
    notation_.setVisible (showStaff_);
    if (showStaff_)
    {
        notation_.setBounds (bounds.removeFromRight (juce::jlimit (300, 520, (int) (bounds.getWidth() * 0.38f))));
        bounds.removeFromRight (12);
    }
    chordDisplay_.setBounds (bounds);
}

//==============================================================================
bool MidiChordDetectorAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (MidiSourcePanelComponent::isMidiFile (f))
            return true;
    return false;
}

void MidiChordDetectorAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (const auto& f : files)
        if (MidiSourcePanelComponent::isMidiFile (f))
        {
            sourcePanel_.loadFile (juce::File (f));
            return;
        }
}

//==============================================================================
void MidiChordDetectorAudioProcessorEditor::timerCallback()
{
    // Chord analysis runs here (message thread), driven by the note state
    // published from the audio thread.
    auto chord = audioProcessor.getCurrentChord();
    const auto notes = audioProcessor.getCurrentNotes();
    chordDisplay_.setMidiActivity (audioProcessor.hasMidiActivity());

    if (chord != shownChord_ || notes != shownNotes_)
    {
        shownChord_ = chord;
        shownNotes_ = notes;
        chordDisplay_.setChord (chord);
        chordDisplay_.setNotes (notes);
        notation_.setNotes (notes);
        notation_.setChord (chord);
        keyboard_.setState (notes, chord);
    }

    history_.tick (chord != nullptr ? juce::String::fromUTF8 (chord->chordName.c_str()) : juce::String());
}
