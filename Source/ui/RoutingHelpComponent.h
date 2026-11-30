#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"
#include <functional>

/**
 * RoutingHelpComponent — "How to connect" overlay: how to get MIDI from the
 * DAW (and from other tracks) into the plugin, written for musicians.
 */
class RoutingHelpComponent : public juce::Component
{
public:
    RoutingHelpComponent()
    {
        closeButton_.setButtonText ("Got it");
        closeButton_.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (closeButton_);
    }

    std::function<void()> onClose;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Theme::stage.withAlpha (0.82f));
        auto card = cardBounds().toFloat();
        Theme::fillCard (g, card, 16.0f);

        auto r = card.reduced (32.0f, 26.0f);
        g.setColour (Theme::ink);
        g.setFont (Theme::serif (26.0f, true));
        g.drawText ("Getting MIDI into Chord Detector", r.removeFromTop (36.0f), juce::Justification::centredLeft);
        r.removeFromTop (6.0f);

        const float colGap = 32.0f;
        const float colW = (r.getWidth() - colGap * 2.0f) / 3.0f;
        auto c1 = r.removeFromLeft (colW); r.removeFromLeft (colGap);
        auto c2 = r.removeFromLeft (colW); r.removeFromLeft (colGap);
        auto c3 = r;

        section (g, c1, "Play live",
                 "Load MIDI Chord Detector as an instrument (an Instrument track, or the VST Instruments rack with a MIDI track routed to it).\n\n"
                 "Record-enable that track and play. Choose DAW track above.\n\n"
                 "To hear your piano and see chords at the same time, record-enable both tracks - Cubase sends your keyboard to every record-enabled track.");

        section (g, c2, "Follow another track",
                 "A plugin can't look inside other tracks, so send that track's MIDI here.\n\n"
                 "Cubase Pro / Artist: on the piano's MIDI track, open MIDI Sends in the Inspector and choose MIDI Chord Detector.\n\n"
                 "Any Cubase: set the piano MIDI track's output to MIDI Chord Detector. Add a MIDI track with input \"MIDI Chord Detector\" and output your piano instrument, and switch on its monitor. Chord Detector passes MIDI straight through.");

        section (g, c3, "Without the DAW",
                 "Choose Keyboard above, then open Sources and pick your MIDI keyboard. This works even when no track is record-enabled.\n\n"
                 "Or choose MIDI file and open a .mid file in Sources.\n\n"
                 "The light next to each source flashes when MIDI arrives. If DAW track never flashes, the DAW isn't sending MIDI to this instrument yet.");
    }

    void resized() override
    {
        auto card = cardBounds();
        closeButton_.setBounds (card.getRight() - 32 - 110, card.getBottom() - 26 - 34, 110, 34);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! cardBounds().contains (e.getPosition()) && onClose)
            onClose();
    }

private:
    juce::Rectangle<int> cardBounds() const
    {
        return getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth() - 48, 1080), juce::jmin (getHeight() - 48, 440));
    }

    static void section (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title, const juce::String& body)
    {
        g.setColour (Theme::brass);
        g.setFont (Theme::sans (15.0f, true));
        g.drawText (title, area.removeFromTop (26.0f), juce::Justification::centredLeft);

        juce::AttributedString text;
        text.append (body, Theme::sans (14.0f), Theme::ink.withAlpha (0.88f));
        text.setLineSpacing (3.0f);
        juce::TextLayout layout;
        layout.createLayout (text, area.getWidth());
        layout.draw (g, area.withHeight (juce::jmin (area.getHeight() - 40.0f, layout.getHeight())));
    }

    juce::TextButton closeButton_;
};
