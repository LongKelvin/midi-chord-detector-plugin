#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

/** Helpers for the setup panels (Sources / Sound drawers), built on Theme. */
namespace PanelStyle {

inline const juce::Colour background  = Theme::surface;
inline const juce::Colour border      = Theme::line;
inline const juce::Colour control     = Theme::raised;
inline const juce::Colour accent      = Theme::brass;
inline const juce::Colour text        = Theme::ink;
inline const juce::Colour dimText     = Theme::muted;
inline const juce::Colour warning     = Theme::alert;

/** Card with an eyebrow title in its top-left corner. */
inline void paintPanel (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title)
{
    Theme::fillCard (g, bounds.toFloat(), 12.0f);
    if (title.isNotEmpty())
        Theme::drawEyebrow (g, title, bounds.reduced (16, 0).withHeight (30));
}

/** Small section heading inside a panel. */
inline void drawSection (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& heading)
{
    g.setColour (Theme::ink);
    g.setFont (Theme::sans (14.0f, true));
    g.drawText (heading, area, juce::Justification::centredLeft, true);
}

inline void styleLabel (juce::Label& label, const juce::String& textValue)
{
    label.setText (textValue, juce::dontSendNotification);
    label.setFont (Theme::sans (13.0f));
    label.setColour (juce::Label::textColourId, Theme::muted);
    label.setJustificationType (juce::Justification::centredLeft);
}

inline void styleCombo (juce::ComboBox& box)
{
    box.setColour (juce::ComboBox::backgroundColourId, Theme::raised);
    box.setColour (juce::ComboBox::outlineColourId, Theme::line);
    box.setColour (juce::ComboBox::textColourId, Theme::ink);
    box.setColour (juce::ComboBox::arrowColourId, Theme::brass);
}

/** `active` = highlighted (brass) state, whether or not the button toggles. */
inline void styleButton (juce::TextButton& button, bool active)
{
    const auto on = Theme::brass.withAlpha (0.22f).overlaidWith (Theme::raised.withAlpha (0.0f));
    button.setColour (juce::TextButton::buttonColourId, active ? on : Theme::raised);
    button.setColour (juce::TextButton::buttonOnColourId, on);
    button.setColour (juce::TextButton::textColourOffId, active ? Theme::brass : Theme::ink);
    button.setColour (juce::TextButton::textColourOnId, Theme::brass);
}

inline void styleSlider (juce::Slider& slider)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
    slider.setColour (juce::Slider::trackColourId, Theme::brass);
    slider.setColour (juce::Slider::textBoxTextColourId, Theme::ink);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
}

} // namespace PanelStyle
