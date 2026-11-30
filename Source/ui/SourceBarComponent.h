#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"
#include "../PluginProcessor.h"
#include <array>
#include <functional>

/**
 * SourceBarComponent — "Listening to:" selector in the editor header.
 *
 * One segment per MIDI source (DAW track, keyboard, MIDI file, all), each with
 * an activity light that flashes when that source delivers MIDI — whether or
 * not it is selected — so routing problems are visible immediately. Below,
 * one plain-language line says what is (or isn't) arriving and what to do.
 */
class SourceBarComponent : public juce::Component,
                           private juce::Timer
{
public:
    explicit SourceBarComponent (MidiChordDetectorAudioProcessor& p) : processor_ (p)
    {
        param_ = p.getParameters().getParameter (MidiChordDetectorAudioProcessor::kParamDetectSource);
        helpButton_.setButtonText ("How to connect");
        helpButton_.setTooltip ("Step-by-step routing for Cubase and other DAWs");
        helpButton_.onClick = [this] { if (onHelp) onHelp(); };
        addAndMakeVisible (helpButton_);
        for (size_t i = 0; i < counts_.size(); ++i)
            counts_[i] = processor_.getSourceEventCount (static_cast<Midi::Source> (i));
        startTimerHz (20);
    }

    std::function<void()> onHelp;
    std::function<void()> onOpenSources;

    void paint (juce::Graphics& g) override
    {
        const int selected = selectedChoice();
        g.setColour (Theme::faint);
        g.setFont (Theme::sans (12.0f, true));
        g.drawText ("LISTENING TO", labelArea_, juce::Justification::centredLeft);

        // Segmented control
        auto seg = segArea_.toFloat();
        g.setColour (Theme::raised);
        g.fillRoundedRectangle (seg, 9.0f);
        for (int i = 0; i < kSegments; ++i)
        {
            auto r = segmentBounds (i).toFloat();
            const bool on = kChoiceForSegment[i] == selected;
            if (on)
            {
                g.setColour (Theme::brass);
                g.fillRoundedRectangle (r.reduced (3.0f), 7.0f);
            }
            else if (i == hover_)
            {
                g.setColour (Theme::ink.withAlpha (0.06f));
                g.fillRoundedRectangle (r.reduced (3.0f), 7.0f);
            }

            const bool lit = isLit (i);
            auto led = juce::Rectangle<float> (r.getX() + 14.0f, r.getCentreY() - 4.0f, 8.0f, 8.0f);
            g.setColour (lit ? Theme::live : (on ? Theme::stage.withAlpha (0.35f) : Theme::faint.withAlpha (0.7f)));
            g.fillEllipse (led);
            if (lit)
            {
                g.setColour (Theme::live.withAlpha (0.3f));
                g.fillEllipse (led.expanded (3.0f));
            }
            g.setColour (on ? Theme::stage : Theme::ink);
            g.setFont (Theme::sans (14.0f, true));
            g.drawText (kNames[i], r.withTrimmedLeft (28.0f).withTrimmedRight (8.0f), juce::Justification::centredLeft);
        }

        // Status line
        g.setColour (statusWarn_ ? Theme::alert : Theme::muted);
        g.setFont (Theme::sans (13.0f));
        g.drawText (status_, statusArea_, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (38);
        const bool compact = getWidth() < 640;
        labelArea_ = compact ? juce::Rectangle<int>() : top.removeFromLeft (104);
        helpButton_.setButtonText (compact ? "?" : "How to connect");
        helpButton_.setBounds (top.removeFromRight (compact ? 34 : 130).reduced (0, 4));
        top.removeFromRight (12);
        segArea_ = top.withWidth (juce::jmin (top.getWidth(), 520));
        statusArea_ = r.withTrimmedLeft (labelArea_.getWidth()).withTrimmedTop (2);
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (segmentAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override  { setHover (-1); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = segmentAt (e.getPosition());
        if (i >= 0 && param_ != nullptr)
        {
            param_->beginChangeGesture();
            param_->setValueNotifyingHost (param_->convertTo0to1 ((float) kChoiceForSegment[i]));
            param_->endChangeGesture();
            refreshStatus();
            repaint();
        }
        else if (statusArea_.contains (e.getPosition()) && statusClickOpensSources_ && onOpenSources)
            onOpenSources();
    }

private:
    static constexpr int kSegments = 4;
    // Segment order on screen → DetectSource choice index (Host=0, File=1, Device=2, All=3)
    static constexpr int kChoiceForSegment[kSegments] = { 0, 2, 1, 3 };
    // Segment → Midi::Source index for its activity light (-1 = any)
    static constexpr int kSourceForSegment[kSegments] = { 0, 2, 1, -1 };
    inline static const char* kNames[kSegments] = { "DAW track", "Keyboard", "MIDI file", "All" };

    int selectedChoice() const
    {
        return param_ != nullptr ? juce::roundToInt (param_->convertFrom0to1 (param_->getValue())) : 3;
    }

    juce::Rectangle<int> segmentBounds (int i) const
    {
        const int w = segArea_.getWidth() / kSegments;
        return { segArea_.getX() + i * w, segArea_.getY(), w, segArea_.getHeight() };
    }

    int segmentAt (juce::Point<int> p) const
    {
        for (int i = 0; i < kSegments; ++i)
            if (segmentBounds (i).contains (p)) return i;
        return -1;
    }

    void setHover (int i) { if (i != hover_) { hover_ = i; repaint (segArea_); } }

    bool isLit (int segment) const
    {
        const auto now = juce::Time::getMillisecondCounter();
        auto litFor = [&] (size_t s) { return now - lastActivity_[s] < 350u && seen_[s]; };
        const int src = kSourceForSegment[segment];
        if (src >= 0) return litFor ((size_t) src);
        return litFor (0) || litFor (1) || litFor (2);
    }

    void timerCallback() override
    {
        const auto now = juce::Time::getMillisecondCounter();
        bool changed = false;
        for (size_t i = 0; i < counts_.size(); ++i)
        {
            const auto c = processor_.getSourceEventCount (static_cast<Midi::Source> (i));
            if (c != counts_[i])
            {
                counts_[i] = c;
                lastActivity_[i] = now;
                seen_[i] = true;
                changed = true;
            }
        }
        const int sel = selectedChoice();
        bool anyLit = false;
        for (int s = 0; s < kSegments; ++s) anyLit = anyLit || isLit (s);
        if (changed || anyLit != wasLit_ || sel != lastSelected_ || ++statusTicks_ >= 10)
        {
            wasLit_ = anyLit;
            lastSelected_ = sel;
            statusTicks_ = 0;
            refreshStatus();
            repaint();
        }
    }

    void refreshStatus()
    {
        using P = MidiChordDetectorAudioProcessor;
        juce::String s;
        bool warn = false, opensSources = false;
        const auto track = processor_.getHostTrackName();
        const auto device = processor_.getMidiDeviceName();
        const auto* file = processor_.getLoadedFile();

        switch (selectedChoice())
        {
            case P::DetectHost:
                if (seen_[0])
                    s = track.isNotEmpty() ? "Reading MIDI that the DAW sends to this instrument (track \"" + track + "\")"
                                           : "Reading MIDI that the DAW sends to this instrument";
                else
                {
                    s = "No MIDI from the DAW yet. Route a MIDI track to this instrument and record-enable or play it - see How to connect";
                    warn = true;
                }
                break;
            case P::DetectDevice:
                if (device.isEmpty()) { s = "No keyboard chosen - click here to pick one in Sources"; warn = true; opensSources = true; }
                else s = "Reading your keyboard \"" + device + "\" directly";
                break;
            case P::DetectFile:
                if (file == nullptr) { s = "No MIDI file - click here to open one, or drop a .mid file on the window"; warn = true; opensSources = true; }
                else s = "Reading \"" + file->name + "\"" + (processor_.getFilePlayer().isPlaying() ? " - playing" : " - press Play in Sources");
                break;
            default:
            {
                juce::StringArray parts;
                parts.add (seen_[0] ? "DAW" + (track.isNotEmpty() ? " (\"" + track + "\")" : juce::String()) : "DAW (nothing yet)");
                if (device.isNotEmpty()) parts.add ("keyboard \"" + device + "\"");
                if (file != nullptr) parts.add ("file \"" + file->name + "\"");
                s = "Reading everything: " + parts.joinIntoString (", ");
                break;
            }
        }
        status_ = s;
        statusWarn_ = warn;
        statusClickOpensSources_ = opensSources;
        setMouseCursor (juce::MouseCursor::NormalCursor);
    }

    MidiChordDetectorAudioProcessor& processor_;
    juce::RangedAudioParameter* param_ = nullptr;
    juce::TextButton helpButton_;
    juce::Rectangle<int> labelArea_, segArea_, statusArea_;
    std::array<uint32_t, 3> counts_ {};
    std::array<juce::uint32, 3> lastActivity_ {};
    std::array<bool, 3> seen_ {};
    juce::String status_;
    bool statusWarn_ = false, statusClickOpensSources_ = false, wasLit_ = false;
    int hover_ = -1, lastSelected_ = -1, statusTicks_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SourceBarComponent)
};
