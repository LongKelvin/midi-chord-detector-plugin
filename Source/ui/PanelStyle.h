#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Shared colours/helpers for the control panels (matches the editor's dark workstation theme). */
namespace PanelStyle {

inline const juce::Colour background  { 0xff121317 };
inline const juce::Colour border      { 0xff252833 };
inline const juce::Colour control     { 0xff1e2129 };
inline const juce::Colour controlOn   { 0xff162a33 };
inline const juce::Colour accent      { 0xff00d4ff };
inline const juce::Colour text        { 0xffabafbc };
inline const juce::Colour dimText     { 0xff5c6273 };
inline const juce::Colour warning     { 0xffffa94d };

inline void paintPanel (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title)
{
    g.setColour (background);
    g.fillRect (bounds);
    g.setColour (border);
    g.drawRect (bounds, 1);
    g.setColour (text);
    g.setFont (juce::Font (juce::FontOptions().withHeight (11.0f)).boldened());
    g.drawText (title, bounds.withWidth (120).withTrimmedLeft (12), juce::Justification::centredLeft);
}

inline void styleLabel (juce::Label& label, const juce::String& textValue)
{
    label.setText (textValue, juce::dontSendNotification);
    label.setFont (juce::Font (juce::FontOptions().withHeight (10.5f)).boldened());
    label.setColour (juce::Label::textColourId, dimText);
    label.setJustificationType (juce::Justification::centredRight);
}

inline void styleCombo (juce::ComboBox& box)
{
    box.setColour (juce::ComboBox::backgroundColourId, control);
    box.setColour (juce::ComboBox::outlineColourId, border);
    box.setColour (juce::ComboBox::textColourId, juce::Colours::white);
    box.setColour (juce::ComboBox::arrowColourId, accent);
}

inline void styleButton (juce::TextButton& button, bool active)
{
    button.setColour (juce::TextButton::buttonColourId, active ? controlOn : control);
    button.setColour (juce::TextButton::buttonOnColourId, controlOn);
    button.setColour (juce::TextButton::textColourOffId, active ? accent : text);
    button.setColour (juce::TextButton::textColourOnId, accent);
    button.setColour (juce::ComboBox::outlineColourId, active ? accent : border);
}

inline void styleSlider (juce::Slider& slider)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
    slider.setColour (juce::Slider::trackColourId, accent.withAlpha (0.7f));
    slider.setColour (juce::Slider::backgroundColourId, control);
    slider.setColour (juce::Slider::thumbColourId, accent);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    slider.setColour (juce::Slider::textBoxOutlineColourId, border);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, control);
}

} // namespace PanelStyle
