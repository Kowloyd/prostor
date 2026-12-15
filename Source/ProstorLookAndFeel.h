#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** PROSTOR? palette: grey-leaning cashmere faceplate, black print, terracotta accents.
    Same family as CHESTITKA! (dark anthracite): same controls, same fonts, own colour. */
namespace Palette
{
    const juce::Colour plateTop    { 0xffd6cec4 };   // cashmere, slightly grey
    const juce::Colour plateBottom { 0xffc3b9ad };
    const juce::Colour ink         { 0xff141312 };   // all lettering
    const juce::Colour inkDim      { 0xff5e5750 };   // values, secondary text
    const juce::Colour inkFaint    { 0x3a141312 };
    const juce::Colour divider     { 0x2e141312 };   // discreet hairlines
    const juce::Colour accent      { 0xffb4583a };   // terracotta
    const juce::Colour well        { 0xffbcb2a6 };   // inset fields (segmented, boxes)
    const juce::Colour wellDark    { 0xffa99e91 };
    const juce::Colour menuBg      { 0xffe6e0d8 };
    const juce::Colour ledOn       { 0xffff4d2e };
    const juce::Colour ledInfinite { 0xffffa632 };
    const juce::Colour ledMidi     { 0xffcc6a44 };
}

//==============================================================================
class ProstorLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ProstorLookAndFeel();

    juce::Font labelFont (float height) const;     // Inter SemiBold, tracked
    juce::Font valueFont (float height) const;     // Inter Medium
    juce::Font brandBold (float height) const;     // Montserrat ExtraBold
    juce::Font brandRegular (float height) const;  // Montserrat Regular
    juce::Font brandSemi (float height) const;     // Montserrat SemiBold

    juce::Font getPopupMenuFont() override;
    juce::Font getAlertWindowTitleFont() override   { return brandSemi (17.0f); }
    juce::Font getAlertWindowMessageFont() override { return valueFont (14.0f); }
    juce::Font getAlertWindowFont() override        { return valueFont (13.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return labelFont (11.0f); }

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    static void drawKnob (juce::Graphics&, juce::Point<float> centre, float radius, float angle);
    static void drawTicks (juce::Graphics&, juce::Point<float> centre, float radius, int numTicks,
                           float startAngle, float endAngle);

    static constexpr float startAngle = juce::MathConstants<float>::pi * 1.2f;
    static constexpr float endAngle   = juce::MathConstants<float>::pi * 2.8f;

private:
    juce::Typeface::Ptr medium, semibold, mBold, mRegular, mSemi;
};
