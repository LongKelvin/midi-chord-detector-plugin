#include "ChordDisplayComponent.h"
#include "ChordSymbol.h"
#include "Theme.h"

ChordDisplayComponent::ChordDisplayComponent()
{
    setOpaque (false);
    updateDisplayStrings();
}

ChordDisplayComponent::~ChordDisplayComponent() = default;

void ChordDisplayComponent::setMidiActivity (bool active)
{
    // Hold the LED for a few frames so short events stay visible.
    if (active)
        activityHold_ = 6;
    else if (activityHold_ > 0)
        --activityHold_;

    const bool lit = activityHold_ > 0;
    if (lit != midiActivity_)
    {
        midiActivity_ = lit;
        repaint();
    }
}

void ChordDisplayComponent::setChord (const std::shared_ptr<ChordDetection::ChordCandidate>& chord)
{
    if (chord == currentChord_)
        return;
    currentChord_ = chord;
    updateDisplayStrings();
    repaint();
}

void ChordDisplayComponent::setNotes (const std::vector<int>& notes)
{
    if (notes == notes_)
        return;
    notes_ = notes;
    updateDisplayStrings();
    repaint();
}

void ChordDisplayComponent::clearChord()
{
    currentChord_.reset();
    notes_.clear();
    updateDisplayStrings();
    repaint();
}

void ChordDisplayComponent::setDebugMode (bool show)
{
    showDebugPanel_ = show;
    repaint();
}

void ChordDisplayComponent::updateDisplayStrings()
{
    alternativesString_ = {};
    confidenceString_ = {};
    if (currentChord_ == nullptr)
    {
        if (notes_.empty())
        {
            chordNameString_ = {};
            descriptionString_ = "Play a chord";
        }
        else if (notes_.size() == 1)
        {
            chordNameString_ = Theme::noteName (notes_.front(), false, false);
            descriptionString_ = "Single note - add more notes for a chord";
        }
        else
        {
            chordNameString_ = "N.C.";
            descriptionString_ = "No chord recognised for these notes";
        }
        return;
    }

    const auto& c = *currentChord_;
    chordNameString_ = juce::String::fromUTF8 (c.chordName.c_str());

    const auto symbol = ChordSymbol::parse (chordNameString_);
    descriptionString_ = symbol.root + symbol.accidental + " " + Theme::describeType (c.chordType);
    if (symbol.bass.isNotEmpty())
        descriptionString_ << juce::String::fromUTF8 ("  \xc2\xb7  ") << symbol.bass << " in the bass";

    juce::StringArray alternatives;
    for (const auto& name : c.alternatives)
        alternatives.add (juce::String::fromUTF8 (name.c_str()));
    if (! alternatives.isEmpty())
        alternativesString_ = "or " + alternatives.joinIntoString (juce::String::fromUTF8 ("  \xc2\xb7  "));

    confidenceString_ = "score " + juce::String (c.score, 1) + "  |  confidence "
                        + juce::String (juce::roundToInt (c.confidence * 100.0f)) + "%  |  "
                        + juce::String::fromUTF8 (c.position.c_str());
}

void ChordDisplayComponent::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    Theme::fillCard (g, bounds, 14.0f);

    auto inner = bounds.reduced (22.0f, 16.0f);

    // Header row: eyebrow + MIDI LED
    auto header = inner.removeFromTop (18.0f);
    Theme::drawEyebrow (g, "Chord", header.toNearestInt());
    {
        auto led = header.removeFromRight (70.0f);
        g.setColour (midiActivity_ ? Theme::live : Theme::faint);
        g.fillEllipse (led.getX(), led.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour (midiActivity_ ? Theme::ink : Theme::faint);
        g.setFont (Theme::sans (11.0f, true));
        g.drawText ("MIDI IN", led.withTrimmedLeft (14.0f), juce::Justification::centredLeft);
    }

    // Bottom: note chips
    const float chipsH = juce::jlimit (40.0f, 64.0f, inner.getHeight() * 0.2f);
    auto chipsArea = inner.removeFromBottom (chipsH);
    if (showDebugPanel_ && confidenceString_.isNotEmpty())
    {
        g.setColour (Theme::faint);
        g.setFont (Theme::sans (11.0f));
        g.drawText (confidenceString_, inner.removeFromBottom (16.0f), juce::Justification::centred);
    }

    if (alternativesString_.isNotEmpty())
    {
        g.setColour (Theme::faint);
        g.setFont (Theme::sans (13.0f));
        g.drawText (alternativesString_, inner.removeFromBottom (20.0f), juce::Justification::centred, true);
    }

    // Description line
    auto descArea = inner.removeFromBottom (30.0f);
    const bool hasChord = currentChord_ != nullptr;
    g.setColour (hasChord ? Theme::muted : Theme::faint);
    g.setFont (Theme::sans (juce::jlimit (14.0f, 19.0f, getHeight() * 0.04f)));
    g.drawText (descriptionString_, descArea, juce::Justification::centred, true);

    // The chord symbol
    if (chordNameString_.isNotEmpty())
    {
        const auto parts = ChordSymbol::parse (chordNameString_);
        const float size = ChordSymbol::fitSize (parts, inner.getWidth() * 0.92f, inner.getHeight() * 0.72f);
        const float baseline = inner.getCentreY() + size * 0.34f;
        const auto rootColour = hasChord ? Theme::ink : Theme::faint;
        ChordSymbol::draw (g, parts, inner, baseline, size, rootColour,
                           hasChord ? Theme::fnRoot : Theme::faint, hasChord ? Theme::muted : Theme::faint);
    }
    else
    {
        // Empty state: a quiet invitation, drawn as an empty lead-sheet slot
        auto slot = inner.withSizeKeepingCentre (juce::jmin (220.0f, inner.getWidth() * 0.5f), 2.0f)
                         .withY (inner.getCentreY() + 18.0f);
        g.setColour (Theme::line);
        g.fillRect (slot);
    }

    paintChips (g, chipsArea);
}

void ChordDisplayComponent::paintChips (juce::Graphics& g, juce::Rectangle<float> area)
{
    if (notes_.empty())
        return;

    const auto roles = Theme::rolesFor (notes_, currentChord_);
    const bool flats = Theme::prefersFlats (currentChord_);
    const float gap = 8.0f;
    const float chipW = juce::jlimit (44.0f, 74.0f, (area.getWidth() - gap * (float) (roles.size() - 1)) / (float) roles.size());
    const float totalW = chipW * (float) roles.size() + gap * (float) (roles.size() - 1);
    float x = area.getCentreX() - totalW * 0.5f;
    const float h = area.getHeight();

    for (const auto& r : roles)
    {
        auto chip = juce::Rectangle<float> (x, area.getY(), chipW, h);
        const auto col = Theme::colourOf (r.fn);
        g.setColour (col.withAlpha (0.14f));
        g.fillRoundedRectangle (chip, 9.0f);
        g.setColour (col.withAlpha (0.8f));
        g.drawRoundedRectangle (chip.reduced (0.5f), 9.0f, 1.2f);

        auto top = chip.withHeight (h * 0.56f);
        g.setColour (Theme::ink);
        g.setFont (Theme::sans (juce::jmin (17.0f, h * 0.34f), true));
        g.drawText (Theme::noteName (r.note, flats, true), top.translated (0.0f, 3.0f), juce::Justification::centred);

        g.setColour (col);
        g.setFont (Theme::sans (juce::jmin (14.0f, h * 0.27f), true));
        g.drawText (r.interval.isNotEmpty() ? r.interval : juce::String::fromUTF8 ("\xc2\xb7"),
                    chip.withTrimmedTop (h * 0.54f).withTrimmedBottom (3.0f), juce::Justification::centred);
        x += chipW + gap;
    }
}

void ChordDisplayComponent::resized() {}
