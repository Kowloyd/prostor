#include "ProstorLookAndFeel.h"
#include "BinaryData.h"

using namespace juce;

ProstorLookAndFeel::ProstorLookAndFeel()
{
    medium   = Typeface::createSystemTypefaceFor (BinaryData::InterMedium_otf,         BinaryData::InterMedium_otfSize);
    semibold = Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_otf,       BinaryData::InterSemiBold_otfSize);
    mBold    = Typeface::createSystemTypefaceFor (BinaryData::MontserratExtraBold_ttf, BinaryData::MontserratExtraBold_ttfSize);
    mRegular = Typeface::createSystemTypefaceFor (BinaryData::MontserratRegular_ttf,   BinaryData::MontserratRegular_ttfSize);
    mSemi    = Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf,  BinaryData::MontserratSemiBold_ttfSize);

    setDefaultSansSerifTypeface (medium);
    setColour (Slider::textBoxTextColourId, Palette::ink);

    // light menus and dialogs in the faceplate colours
    setColour (PopupMenu::backgroundColourId,            Palette::menuBg);
    setColour (PopupMenu::textColourId,                  Palette::ink);
    setColour (PopupMenu::headerTextColourId,            Palette::accent);
    setColour (PopupMenu::highlightedBackgroundColourId, Palette::accent);
    setColour (PopupMenu::highlightedTextColourId,       Colours::white);
    setColour (AlertWindow::backgroundColourId,          Palette::menuBg);
    setColour (AlertWindow::textColourId,                Palette::ink);
    setColour (AlertWindow::outlineColourId,             Palette::wellDark);
    setColour (TextEditor::backgroundColourId,           Colours::white.withAlpha (0.85f));
    setColour (TextEditor::textColourId,                 Palette::ink);
    setColour (TextEditor::outlineColourId,              Palette::wellDark);
    setColour (TextEditor::focusedOutlineColourId,       Palette::accent);
    setColour (TextEditor::highlightColourId,            Palette::accent.withAlpha (0.3f));
    setColour (TextButton::buttonColourId,               Palette::well);
    setColour (TextButton::textColourOffId,              Palette::ink);
    setColour (TextButton::textColourOnId,               Palette::ink);
    setColour (CaretComponent::caretColourId,            Palette::accent);
}

Font ProstorLookAndFeel::getPopupMenuFont() { return valueFont (14.0f); }

Font ProstorLookAndFeel::labelFont (float h) const    { return Font (FontOptions (semibold).withHeight (h)).withExtraKerningFactor (0.14f); }
Font ProstorLookAndFeel::valueFont (float h) const    { return Font (FontOptions (medium).withHeight (h)).withExtraKerningFactor (0.04f); }
Font ProstorLookAndFeel::brandBold (float h) const    { return Font (FontOptions (mBold).withHeight (h)); }
Font ProstorLookAndFeel::brandRegular (float h) const { return Font (FontOptions (mRegular).withHeight (h)); }
Font ProstorLookAndFeel::brandSemi (float h) const    { return Font (FontOptions (mSemi).withHeight (h)); }

//==============================================================================
void ProstorLookAndFeel::drawTicks (Graphics& g, Point<float> c, float r, int numTicks, float a0, float a1)
{
    g.setColour (Palette::ink.withAlpha (0.62f));
    for (int i = 0; i < numTicks; ++i)
    {
        const float t = numTicks > 1 ? (float) i / (float) (numTicks - 1) : 0.0f;
        const float a = a0 + t * (a1 - a0);
        const bool major = (i == 0 || i == numTicks - 1 || (numTicks > 7 && i == numTicks / 2));
        const float r0 = r * 1.14f, r1 = r * (major ? 1.30f : 1.24f);
        g.drawLine ({ c.getPointOnCircumference (r0, a), c.getPointOnCircumference (r1, a) }, major ? r * 0.06f : r * 0.045f);
    }
}

void ProstorLookAndFeel::drawKnob (Graphics& g, Point<float> c, float r, float angle)
{
    // soft contact shadow on the faceplate
    {
        Path shadow;
        shadow.addEllipse (c.x - r * 1.04f, c.y - r * 0.96f, r * 2.08f, r * 2.2f);
        DropShadow (Colour (0x70000000), (int) (r * 0.45f), { 0, (int) (r * 0.22f) }).drawForPath (g, shadow);
    }

    // skirt
    const Rectangle<float> skirt (c.x - r, c.y - r, r * 2, r * 2);
    g.setGradientFill (ColourGradient (Colour (0xff2b2d30), c.x, c.y - r, Colour (0xff0c0d0e), c.x, c.y + r, false));
    g.fillEllipse (skirt);

    // knurling (turns with the knob)
    g.setColour (Colour (0x26ffffff));
    for (int i = 0; i < 48; ++i)
    {
        const float a = MathConstants<float>::twoPi * (float) i / 48.0f + angle;
        g.drawLine ({ c.getPointOnCircumference (r * 0.84f, a), c.getPointOnCircumference (r * 0.985f, a) }, r * 0.035f);
    }
    g.setColour (Colour (0x66000000));
    g.drawEllipse (skirt.reduced (0.5f), 1.0f);

    // cap
    const float rc = r * 0.78f;
    const Rectangle<float> cap (c.x - rc, c.y - rc, rc * 2, rc * 2);
    g.setGradientFill (ColourGradient (Colour (0xff45484d), c.x - rc * 0.5f, c.y - rc * 0.7f,
                                       Colour (0xff17181a), c.x + rc * 0.6f, c.y + rc * 0.9f, true));
    g.fillEllipse (cap);

    // machined rings
    g.setColour (Colour (0x10ffffff));
    for (float k = 0.25f; k < 0.95f; k += 0.18f)
        g.drawEllipse (cap.reduced (rc * k), 0.7f);

    // top highlight
    g.setGradientFill (ColourGradient (Colour (0x30ffffff), c.x, c.y - rc, Colour (0x00ffffff), c.x, c.y, false));
    g.fillEllipse (cap.reduced (rc * 0.04f));

    // pointer
    Path ptr;
    const float w = jmax (1.6f, r * 0.085f);
    ptr.addRoundedRectangle (-w * 0.5f, -rc * 0.94f, w, rc * 0.62f, w * 0.5f);
    g.setColour (Colour (0xffefe9e0));
    g.fillPath (ptr, AffineTransform::rotation (angle).translated (c));
}

void ProstorLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                           float a0, float a1, Slider& s)
{
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f / 1.36f;
    const auto c = bounds.getCentre();

    const int steps = (int) s.getProperties().getWithDefault ("steps", 11);
    drawTicks (g, c, r, steps, a0, a1);
    drawKnob (g, c, r, a0 + pos * (a1 - a0));

    if (s.isMouseButtonDown())   // highlight only while turning (no hover effects, no pop-ups)
    {
        g.setColour (Palette::accent.withAlpha (0.7f));
        g.drawEllipse (c.x - r * 1.06f, c.y - r * 1.06f, r * 2.12f, r * 2.12f, 1.4f);
    }
}
