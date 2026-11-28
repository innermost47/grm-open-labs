// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace grm
{

    struct Theme
    {
        juce::Colour windowBg = juce::Colour(18, 20, 24);
        juce::Colour columnBg = juce::Colour(24, 27, 32);
        juce::Colour headerBg = juce::Colour(32, 36, 44);
        juce::Colour headerText = juce::Colour(240, 240, 245);
        juce::Colour headerBorder = juce::Colour(60, 65, 75);

        juce::Colour accent = juce::Colour(0, 160, 255);
        juce::Colour knobTrack = juce::Colour(40, 44, 52);
        juce::Colour labelText = juce::Colour(190, 195, 205);

        juce::Colour pianoWhiteKeys = juce::Colour(245, 245, 248);
        juce::Colour pianoBlackKeys = juce::Colour(25, 27, 30);
        juce::Colour pianoKeyDown = juce::Colour(0, 160, 255);
    };

    class CustomLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        Theme theme;

        CustomLookAndFeel(const Theme &t = Theme()) : theme(t)
        {
            setColour(juce::ResizableWindow::backgroundColourId, theme.windowBg);
            setColour(juce::ComboBox::backgroundColourId, theme.headerBg);
            setColour(juce::ComboBox::textColourId, theme.labelText);
            setColour(juce::ComboBox::outlineColourId, theme.headerBorder);
            setColour(juce::PopupMenu::backgroundColourId, theme.headerBg);
            setColour(juce::PopupMenu::textColourId, theme.labelText);
            setColour(juce::ToggleButton::textColourId, theme.labelText);
            setColour(juce::ToggleButton::tickColourId, theme.accent);
        }

        void drawRotarySlider(juce::Graphics &g, int x, int y, int width, int height,
                              float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                              juce::Slider &slider) override
        {
            auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(4.0f);
            auto radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) / 2.0f;
            auto toAngle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
            auto lineW = 3.2f;
            auto arcRadius = radius - lineW * 0.5f;

            juce::Point<float> centre(bounds.getCentreX(), bounds.getCentreY());

            juce::Path backgroundArc;
            backgroundArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                                        rotaryStartAngle, rotaryEndAngle, true);
            g.setColour(theme.knobTrack);
            g.strokePath(backgroundArc, juce::PathStrokeType(lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (slider.isEnabled())
            {
                juce::Path valueArc;
                valueArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                                       rotaryStartAngle, toAngle, true);
                g.setColour(theme.accent);
                g.strokePath(valueArc, juce::PathStrokeType(lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            auto thumbRadius = 2.8f;
            float angleOffset = 1.57079632679f;
            juce::Point<float> thumbPoint(centre.x + (arcRadius - 5.0f) * std::cos(toAngle - angleOffset),
                                          centre.y + (arcRadius - 5.0f) * std::sin(toAngle - angleOffset));
            g.setColour(theme.headerText);
            g.fillEllipse(thumbPoint.x - thumbRadius, thumbPoint.y - thumbRadius, thumbRadius * 2.0f, thumbRadius * 2.0f);
        }
    };

} // namespace grm

#if __has_include("custom_theme.hpp")
#include "custom_theme.hpp"
#else
namespace instrument
{
    inline grm::Theme get_instrument_theme()
    {
        return grm::Theme();
    }
}
#endif