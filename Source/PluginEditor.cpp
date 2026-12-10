#include "PluginEditor.h"

#if PROSTOR_HAS_LOGO || PROSTOR_HAS_FONT_TTF || PROSTOR_HAS_FONT_OTF || PROSTOR_HAS_FONT_BOLD_TTF || PROSTOR_HAS_FONT_BOLD_OTF
 #include "BinaryData.h"
#endif

using namespace juce;

//==============================================================================
//  Look & feel
//==============================================================================
PedalLookAndFeel::PedalLookAndFeel()
{
    setColour (PopupMenu::backgroundColourId, Palette::cashmereLight);
    setColour (PopupMenu::textColourId, Palette::ink);
    setColour (PopupMenu::headerTextColourId, Palette::ink.withAlpha (0.6f));
    setColour (PopupMenu::highlightedBackgroundColourId, Palette::ink);
    setColour (PopupMenu::highlightedTextColourId, Palette::cashmereLight);
    setColour (BubbleComponent::backgroundColourId, Palette::ink);
    setColour (BubbleComponent::outlineColourId, Palette::ink);
    setColour (TooltipWindow::backgroundColourId, Palette::ink);
    setColour (TooltipWindow::textColourId, Palette::cashmereLight);
    setColour (TextButton::textColourOffId, Palette::ink);
    setColour (TextButton::textColourOnId, Palette::ink);
}

namespace
{
    // Custom typefaces (Resources/font.* and Resources/font_bold.*), loaded once.
    struct CustomFonts
    {
        Typeface::Ptr regular, bold;
        CustomFonts()
        {
           #if PROSTOR_HAS_FONT_TTF
            regular = Typeface::createSystemTypefaceFor (BinaryData::font_ttf, BinaryData::font_ttfSize);
           #elif PROSTOR_HAS_FONT_OTF
            regular = Typeface::createSystemTypefaceFor (BinaryData::font_otf, BinaryData::font_otfSize);
           #endif
           #if PROSTOR_HAS_FONT_BOLD_TTF
            bold = Typeface::createSystemTypefaceFor (BinaryData::font_bold_ttf, BinaryData::font_bold_ttfSize);
           #elif PROSTOR_HAS_FONT_BOLD_OTF
            bold = Typeface::createSystemTypefaceFor (BinaryData::font_bold_otf, BinaryData::font_bold_otfSize);
           #endif
        }
        static CustomFonts& get() { static CustomFonts f; return f; }
    };
}

Font PedalLookAndFeel::font (float size, bool bold)
{
    auto& cf = CustomFonts::get();
    if (bold && cf.bold != nullptr)    return Font (FontOptions (cf.bold).withHeight (size));
    if (cf.regular != nullptr)
    {
        auto opts = FontOptions (cf.regular).withHeight (size);
        return Font (bold ? opts.withStyle ("Bold") : opts);
    }
    auto opts = FontOptions (size);
    if (bold) opts = opts.withStyle ("Bold");
    return Font (opts);
}

Font PedalLookAndFeel::getTextButtonFont (TextButton&, int) { return font (14.0f); }
Font PedalLookAndFeel::getSliderPopupFont (Slider&)        { return font (12.0f); }
Font PedalLookAndFeel::getPopupMenuFont()                   { return font (14.0f, false); }

int PedalLookAndFeel::getSliderThumbRadius (Slider& s)
{
    return (bool) s.getProperties()["toggle"] ? 10 : LookAndFeel_V4::getSliderThumbRadius (s);
}

void PedalLookAndFeel::drawBubble (Graphics& g, BubbleComponent&, const Point<float>&, const Rectangle<float>& body)
{
    g.setColour (Palette::ink.withAlpha (0.92f));
    g.fillRoundedRectangle (body, 4.0f);
    // text is drawn by the bubble in its text colour
}

void PedalLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (Palette::ink.withAlpha (down ? 0.25f : over ? 0.14f : 0.0f));
    g.fillRoundedRectangle (r, 5.0f);
}

void PedalLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, Slider& s)
{
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto c = bounds.getCentre();
    const float R = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const bool selector = (bool) s.getProperties()["selector"];
    const bool learning = (bool) s.getProperties()["learning"];
    const bool mapped   = (int) s.getProperties().getWithDefault ("cc", -1) >= 0;
    const float pulse   = (float) s.getProperties().getWithDefault ("pulse", 0.0f);
    const float angle   = startAngle + pos * (endAngle - startAngle);

    const float r = R * (selector ? 0.58f : 0.74f);

    // scale dots (not for the selector, which has text labels)
    if (! selector)
    {
        g.setColour (Palette::ink.withAlpha (0.75f));
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
            const float dr = (i == 0 || i == 10 || i == 5) ? 1.7f : 1.1f;
            const auto p = c.getPointOnCircumference (R * 0.93f, a);
            g.fillEllipse (p.x - dr, p.y - dr, dr * 2.0f, dr * 2.0f);
        }
    }

    // learn ring
    if (learning)
    {
        g.setColour (Palette::learn.withAlpha (0.35f + 0.55f * pulse));
        g.drawEllipse (c.x - r - 5.0f, c.y - r - 5.0f, (r + 5.0f) * 2.0f, (r + 5.0f) * 2.0f, 3.0f);
    }

    // shadow
    g.setColour (Colours::black.withAlpha (0.28f));
    g.fillEllipse (c.x - r * 1.02f, c.y - r * 0.94f, r * 2.04f, r * 2.1f);

    // skirt
    {
        ColourGradient grad (Palette::knob.brighter (0.35f), c.x - r * 0.6f, c.y - r * 0.8f,
                             Palette::knob.darker (0.6f), c.x + r * 0.6f, c.y + r * 0.9f, false);
        g.setGradientFill (grad);
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    }

    // knurling
    g.setColour (Colours::white.withAlpha (0.07f));
    const int ridges = selector ? 0 : 40;
    for (int i = 0; i < ridges; ++i)
    {
        const float a = (float) i / (float) ridges * MathConstants<float>::twoPi;
        g.drawLine (Line<float> (c.getPointOnCircumference (r * 0.86f, a), c.getPointOnCircumference (r * 0.99f, a)), 1.0f);
    }

    if (selector)
    {
        // chicken-head pointer
        Path p;
        const float len = R * 0.84f, wid = r * 0.62f;
        p.startNewSubPath (0.0f, -len);
        p.quadraticTo (wid, -len * 0.35f, wid * 0.95f, r * 0.45f);
        p.quadraticTo (0.0f, r * 0.95f, -wid * 0.95f, r * 0.45f);
        p.quadraticTo (-wid, -len * 0.35f, 0.0f, -len);
        p.closeSubPath();
        const auto tr = AffineTransform::rotation (angle).translated (c);

        g.setColour (Colours::black.withAlpha (0.3f));
        g.fillPath (p, tr.translated (0.0f, r * 0.1f));
        ColourGradient grad (Palette::knob.brighter (0.4f), c.x - r, c.y - r, Palette::knob.darker (0.5f), c.x + r, c.y + r, false);
        g.setGradientFill (grad);
        g.fillPath (p, tr);
        g.setColour (Palette::cashmereLight);
        g.drawLine (Line<float> (c.getPointOnCircumference (r * 0.15f, angle), c.getPointOnCircumference (len * 0.9f, angle)), 2.4f);
    }
    else
    {
        // cap
        const float cr = r * 0.80f;
        ColourGradient cap (Palette::knob.brighter (0.25f), c.x, c.y - cr, Palette::knob.darker (0.3f), c.x, c.y + cr, false);
        g.setGradientFill (cap);
        g.fillEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f);
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f, 1.0f);

        // pointer
        g.setColour (Palette::cashmereLight);
        Path ptr;
        ptr.addLineSegment (Line<float> (c.getPointOnCircumference (r * 0.30f, angle), c.getPointOnCircumference (r * 0.95f, angle)), 0.0f);
        g.strokePath (ptr, PathStrokeType (jmax (2.0f, r * 0.10f), PathStrokeType::curved, PathStrokeType::rounded));
    }

    if (mapped)
    {
        g.setColour (Palette::learn);
        const auto p = Point<float> (c.x + r * 0.95f, c.y - r * 0.95f);
        g.fillEllipse (p.x - 2.5f, p.y - 2.5f, 5.0f, 5.0f);
    }
}

void PedalLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                                         Slider::SliderStyle style, Slider& s)
{
    if (! (bool) s.getProperties()["toggle"])
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, 0, 0, style, s);
        return;
    }

    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const bool learning = (bool) s.getProperties()["learning"];
    const float pulse = (float) s.getProperties().getWithDefault ("pulse", 0.0f);

    // slot
    auto slot = b.withSizeKeepingCentre (b.getWidth(), 12.0f);
    g.setColour (Colours::black.withAlpha (0.18f));
    g.fillRoundedRectangle (slot.translated (0.0f, 1.0f), 6.0f);
    g.setColour (Palette::ink.withAlpha (0.85f));
    g.fillRoundedRectangle (slot, 6.0f);

    if (learning)
    {
        g.setColour (Palette::learn.withAlpha (0.35f + 0.55f * pulse));
        g.drawRoundedRectangle (slot.expanded (4.0f), 9.0f, 2.5f);
    }

    // lever (chrome ball)
    const float r = 8.5f;
    const auto c = Point<float> (sliderPos, b.getCentreY());
    g.setColour (Colours::black.withAlpha (0.3f));
    g.fillEllipse (c.x - r, c.y - r + 1.5f, r * 2.0f, r * 2.0f);
    ColourGradient chrome (Colour (0xfff4f1ec), c.x - r * 0.5f, c.y - r * 0.6f, Colour (0xff8d8780), c.x + r * 0.6f, c.y + r, true);
    g.setGradientFill (chrome);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 0.8f);

    if ((int) s.getProperties().getWithDefault ("cc", -1) >= 0)
    {
        g.setColour (Palette::learn);
        g.fillEllipse (b.getRight() - 4.0f, slot.getY() - 7.0f, 5.0f, 5.0f);
    }
}

//==============================================================================
//  MIDI learn menu
//==============================================================================
void showMidiLearnMenu (ProstorProcessor& proc, int idx, Component* target)
{
    if (idx < 0) return;
    auto& ml = proc.midiLearn;
    const int cc = ml.ccForParam (idx);
    const auto name = ml.getParameters()[idx]->getName (32);

    PopupMenu m;
    m.addSectionHeader (name + (cc >= 0 ? "  -  CC " + String (cc) : "  -  no MIDI"));
    m.addItem (1, ml.getLearningIndex() == idx ? "Waiting for controller..." : "MIDI Learn", ml.getLearningIndex() != idx);
    if (ml.getLearningIndex() >= 0) m.addItem (3, "Cancel MIDI Learn");
    m.addItem (2, "Clear MIDI assignment", cc >= 0);
    m.addSeparator();
    m.addItem (4, "Clear all MIDI assignments");

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (target),
                     [&proc, idx] (int result)
                     {
                         auto& l = proc.midiLearn;
                         if (result == 1) l.startLearning (idx);
                         if (result == 2) l.clearMapping (idx);
                         if (result == 3) l.cancelLearning();
                         if (result == 4) l.clearAll();
                     });
}

//==============================================================================
//  PedalControl
//==============================================================================
PedalControl::PedalControl (ProstorProcessor& p, const String& id)
    : proc (p), paramID (id)
{
    learnIndex = proc.midiLearn.indexOf (id);
    setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *this);
    if (auto* prm = proc.apvts.getParameter (id))
        setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
}

void PedalControl::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showMidiLearnMenu (proc, learnIndex, this); return; }
    Slider::mouseDown (e);
}

//==============================================================================
//  Footswitch
//==============================================================================
Footswitch::Footswitch (ProstorProcessor& p, const String& paramID, Kind k)
    : proc (p), kind (k),
      attachment (*p.apvts.getParameter (paramID), [this] (float v) { on = v > 0.5f; repaint(); }, nullptr)
{
    learnIndex = proc.midiLearn.indexOf (paramID);
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void Footswitch::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { ignoreUp = true; showMidiLearnMenu (proc, learnIndex, this); return; }
    ignoreUp = false;
    pressed = true;
    downTime = Time::getMillisecondCounter();
    wasOnAtPress = on;

    if (kind == Kind::Toggle)
        attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f);
    else if (! on)
        attachment.setValueAsCompleteGesture (1.0f);   // engage immediately
    repaint();
}

void Footswitch::mouseUp (const MouseEvent&)
{
    if (ignoreUp) return;
    pressed = false;
    if (kind == Kind::Infinite)
    {
        const bool held = Time::getMillisecondCounter() - downTime > 350;
        // tap = latch on/off ; hold = momentary
        if (wasOnAtPress || held) attachment.setValueAsCompleteGesture (0.0f);
    }
    repaint();
}

void Footswitch::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (2.0f);
    const auto c = b.getCentre();
    const float R = jmin (b.getWidth(), b.getHeight()) * 0.5f;

    // hex nut
    Path hex;
    hex.addPolygon (c, 6, R * 0.98f, MathConstants<float>::pi / 6.0f);
    g.setColour (Colours::black.withAlpha (0.25f));
    g.fillPath (hex, AffineTransform::translation (0.0f, 2.0f));
    ColourGradient nut (Colour (0xffe7e3dd), c.x - R, c.y - R, Colour (0xff8b857d), c.x + R, c.y + R, false);
    g.setGradientFill (nut);
    g.fillPath (hex);
    g.setColour (Colours::black.withAlpha (0.25f));
    g.strokePath (hex, PathStrokeType (0.8f));

    // dome
    const float r = R * (pressed ? 0.56f : 0.6f);
    const float dy = pressed ? 1.5f : 0.0f;
    ColourGradient dome (Colour (0xfffbfaf7), c.x - r * 0.4f, c.y - r * 0.5f + dy, Colour (0xff7d776f), c.x + r * 0.5f, c.y + r + dy, true);
    g.setGradientFill (dome);
    g.fillEllipse (c.x - r, c.y - r + dy, r * 2.0f, r * 2.0f);
    g.setColour (Colours::black.withAlpha (0.4f));
    g.drawEllipse (c.x - r, c.y - r + dy, r * 2.0f, r * 2.0f, 1.0f);
}

//==============================================================================
//  PedalPanel
//==============================================================================
PedalPanel::PedalPanel (ProstorProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    for (auto [id, label] : { std::pair<String, String> { IDs::blend, "BLEND" }, { IDs::pre, "PRE" }, { IDs::decay, "DECAY" },
                              { IDs::hi, "HI" }, { IDs::lo, "LO" }, { IDs::mod, "MOD" } })
        bigKnobs.push_back ({ std::unique_ptr<PedalControl> (addKnob (id, label, false)), label });

    for (auto [id, label] : { std::pair<String, String> { IDs::bal, "BAL" }, { IDs::dtime, "DELAY" }, { IDs::fdbk, "FDBK" },
                              { IDs::rate, "RATE" }, { IDs::thresh, "THRESH" }, { IDs::recov, "RECOV" } })
        smallKnobs.push_back ({ std::unique_ptr<PedalControl> (addKnob (id, label, true)), label });

    modeSel.reset (new PedalControl (proc, IDs::mode));
    modeSel->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    modeSel->setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    modeSel->getProperties().set ("selector", true);
    modeSel->setMouseDragSensitivity (180);
    addAndMakeVisible (*modeSel);

    auto makeToggle = [this] (std::unique_ptr<PedalControl>& t, const String& id)
    {
        t.reset (new PedalControl (proc, id));
        t->setSliderStyle (Slider::LinearHorizontal);
        t->getProperties().set ("toggle", true);
        t->setSliderSnapsToMousePosition (true);
        t->setMouseCursor (MouseCursor::PointingHandCursor);
        addAndMakeVisible (*t);
    };
    makeToggle (dynSw, IDs::dyn);
    makeToggle (infTypeSw, IDs::inftype);
    makeToggle (trailsSw, IDs::trails);

    bypassFs = std::make_unique<Footswitch> (proc, IDs::bypass, Footswitch::Kind::Toggle);
    infiniteFs = std::make_unique<Footswitch> (proc, IDs::infinite, Footswitch::Kind::Infinite);
    addAndMakeVisible (*bypassFs);
    addAndMakeVisible (*infiniteFs);

    for (auto* b : { &prevBtn, &nextBtn })
    {
        addAndMakeVisible (*b);
        b->setMouseCursor (MouseCursor::PointingHandCursor);
    }
    prevBtn.onClick = [this] { const int n = proc.getNumPrograms(); proc.setCurrentProgram ((proc.getCurrentProgram() + n - 1) % n); refresh(); };
    nextBtn.onClick = [this] { const int n = proc.getNumPrograms(); proc.setCurrentProgram ((proc.getCurrentProgram() + 1) % n); refresh(); };

   #if PROSTOR_HAS_LOGO
    logo = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
   #endif

    setSize (W, H);
}

PedalPanel::~PedalPanel() { setLookAndFeel (nullptr); }

PedalControl* PedalPanel::addKnob (const String& id, const String&, bool small)
{
    auto* k = new PedalControl (proc, id);
    k->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k->setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    k->setMouseDragSensitivity (small ? 200 : 260);
    k->setPopupDisplayEnabled (true, true, this);
    k->setVelocityBasedMode (false);
    k->setColour (Slider::textBoxTextColourId, Palette::cashmereLight);
    addAndMakeVisible (k);
    return k;
}

void PedalPanel::resized()
{
    // big knobs: 2 rows x 3
    const int bigSize = 104;
    const int xs[3] = { 95, 230, 365 };
    for (int i = 0; i < 6; ++i)
    {
        const int cx = xs[i % 3], cy = i < 3 ? 132 : 258;
        bigKnobs[(size_t) i].control->setBounds (cx - bigSize / 2, cy - bigSize / 2, bigSize, bigSize);
    }

    // shift row
    const int smallSize = 58;
    for (int i = 0; i < 6; ++i)
    {
        const int cx = 55 + i * 70, cy = 384;
        smallKnobs[(size_t) i].control->setBounds (cx - smallSize / 2, cy - smallSize / 2, smallSize, smallSize);
    }

    modeSel->setBounds (230 - 60, 518 - 60, 120, 120);

    dynSw->setBounds (40, 494, 76, 24);
    trailsSw->setBounds (56, 562, 44, 24);
    infTypeSw->setBounds (352, 494, 66, 24);

    bypassFs->setBounds (105 - 34, 672 - 34, 68, 68);
    infiniteFs->setBounds (355 - 34, 672 - 34, 68, 68);

    presetArea = { 92.0f, 24.0f, 276.0f, 32.0f };
    prevBtn.setBounds (96, 26, 28, 28);
    nextBtn.setBounds (336, 26, 28, 28);

    for (auto* c : getChildren())
        c->setTopLeftPosition (c->getX(), c->getY() + kTop);
}

juce::Rectangle<float> PedalPanel::modeLabelArea (int i) const
{
    const float start = MathConstants<float>::pi * 1.25f, end = MathConstants<float>::pi * 2.75f;
    const float a = start + (float) i / 7.0f * (end - start);
    const auto c = Point<float> (230.0f, 518.0f);
    const auto p = c.getPointOnCircumference (58.0f, a);
    const float s = std::sin (a);
    const float tw = 74.0f, th = 14.0f;
    if (s < -0.3f) return { p.x - tw, p.y - th * 0.5f, tw, th };
    if (s >  0.3f) return { p.x, p.y - th * 0.5f, tw, th };
    return { p.x - tw * 0.5f, p.y - th * 0.8f, tw, th };
}

void PedalPanel::mouseDown (const MouseEvent& ev)
{
    const auto e = ev.withNewPosition (ev.position.translated (0.0f, (float) -kTop));
    for (int i = 0; i < 8; ++i)
        if (modeLabelArea (i).contains (e.position))
        {
            if (auto* prm = proc.apvts.getParameter (IDs::mode))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
                prm->endChangeGesture();
            }
            return;
        }

    if (presetArea.contains (e.position) && ! e.mods.isPopupMenu())
    {
        PopupMenu m;
        for (int i = 0; i < proc.getNumPrograms(); ++i)
            m.addItem (i + 1, String (i + 1).paddedLeft ('0', 2) + "  " + proc.getProgramName (i), true, i == proc.getCurrentProgram());
        m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (presetArea.translated (0.0f, (float) kTop).toNearestInt())),
                         [this] (int r) { if (r > 0) { proc.setCurrentProgram (r - 1); refresh(); } });
    }
}

void PedalPanel::drawScrew (Graphics& g, Point<float> c) const
{
    const float r = 6.0f;
    ColourGradient grad (Colour (0xfff0ece6), c.x - r, c.y - r, Colour (0xff8f8880), c.x + r, c.y + r, false);
    g.setGradientFill (grad);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 0.7f);
    g.drawLine (c.x - r * 0.6f, c.y - r * 0.6f, c.x + r * 0.6f, c.y + r * 0.6f, 1.4f);
}

void PedalPanel::drawLed (Graphics& g, Point<float> c, Colour col, bool on) const
{
    const float r = 5.0f;
    if (on)
    {
        g.setGradientFill (ColourGradient (col.withAlpha (0.55f), c.x, c.y, col.withAlpha (0.0f), c.x + r * 4.0f, c.y, true));
        g.fillEllipse (c.x - r * 4.0f, c.y - r * 4.0f, r * 8.0f, r * 8.0f);
    }
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - r - 1.5f, c.y - r - 1.5f, (r + 1.5f) * 2.0f, (r + 1.5f) * 2.0f);
    ColourGradient lens (on ? col.brighter (0.6f) : col.darker (2.2f), c.x - r * 0.3f, c.y - r * 0.4f,
                         on ? col : col.darker (3.0f), c.x + r, c.y + r, true);
    g.setGradientFill (lens);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
}

void PedalPanel::paint (Graphics& g)
{
    using L = PedalLookAndFeel;
    const auto enclosure = Rectangle<float> (10.0f, 8.0f, (float) W - 20.0f, (float) H - 18.0f);

    // shadow + body
    {
        Path body; body.addRoundedRectangle (enclosure, 30.0f);
        DropShadow (Colours::black.withAlpha (0.55f), 18, { 0, 6 }).drawForPath (g, body);
        g.setGradientFill (ColourGradient (Palette::cashmereLight, 0.0f, enclosure.getY(),
                                           Palette::cashmere.darker (0.06f), 0.0f, enclosure.getBottom(), false));
        g.fillPath (body);

        // soft powder-coat speckle (deterministic)
        Random rnd (1234);
        for (int i = 0; i < 2600; ++i)
        {
            const float x = enclosure.getX() + rnd.nextFloat() * enclosure.getWidth();
            const float y = enclosure.getY() + rnd.nextFloat() * enclosure.getHeight();
            if (! body.contains (x, y)) continue;
            g.setColour ((rnd.nextBool() ? Colours::white : Colours::black).withAlpha (0.035f));
            g.fillRect (x, y, 1.2f, 1.2f);
        }

        g.setColour (Colours::white.withAlpha (0.45f));
        g.drawRoundedRectangle (enclosure.reduced (1.5f), 29.0f, 1.4f);
        g.setColour (Palette::cashmereDark.darker (0.5f).withAlpha (0.6f));
        g.drawRoundedRectangle (enclosure, 30.0f, 1.2f);
    }

    for (auto p : { Point<float> (34, 32), Point<float> (W - 34.0f, 32), Point<float> (34, H - 34.0f), Point<float> (W - 34.0f, H - 34.0f) })
        drawScrew (g, p);

    // title
    {
        g.setColour (Palette::ink);
        auto f = L::font (38.0f);
        f.setExtraKerningFactor (0.10f);
        g.setFont (f);
        g.drawText ("PROSTOR?", Rectangle<float> (40, 20, W - 80.0f, 44), Justification::centred);
        auto sub = L::font (9.0f);
        sub.setExtraKerningFactor (0.30f);
        g.setFont (sub);
        g.setColour (Palette::ink.withAlpha (0.75f));
        g.drawText ("REVERB + DELAY", Rectangle<float> (60, 62, W - 120.0f, 12), Justification::centred);
    }

    g.setOrigin (0, kTop);

    // preset window
    {
        g.setColour (Palette::cashmereDark.withAlpha (0.35f));
        g.fillRoundedRectangle (presetArea, 8.0f);
        g.setColour (Palette::ink.withAlpha (0.35f));
        g.drawRoundedRectangle (presetArea, 8.0f, 1.0f);

        const int learning = proc.midiLearn.getLearningIndex();
        auto text = presetArea.reduced (34.0f, 0.0f);
        if (learning >= 0)
        {
            g.setColour (Palette::learn.darker (0.35f));
            g.setFont (L::font (11.5f));
            g.drawText ("MIDI LEARN: " + proc.midiLearn.getParameters()[learning]->getName (20).toUpperCase(),
                        text, Justification::centred);
        }
        else
        {
            g.setColour (Palette::ink);
            g.setFont (L::font (13.0f));
            const int pr = proc.getCurrentProgram();
            g.drawText (String (pr + 1).paddedLeft ('0', 2) + "   " + proc.getProgramName (pr).toUpperCase(), text, Justification::centred);
        }
    }

    // knob labels
    g.setColour (Palette::ink);
    for (auto& k : bigKnobs)
    {
        g.setFont (L::font (14.0f));
        auto b = k.control->getBounds().toFloat().translated (0.0f, (float) -kTop);
        g.drawText (k.label, Rectangle<float> (b.getX() - 10, b.getBottom() - 6, b.getWidth() + 20, 18), Justification::centred);
    }

    // shift divider
    {
        g.setColour (Palette::ink.withAlpha (0.55f));
        g.drawLine (36.0f, 330.0f, 192.0f, 330.0f, 1.0f);
        g.drawLine (268.0f, 330.0f, W - 36.0f, 330.0f, 1.0f);
        g.setColour (Palette::ink);
        g.setFont (L::font (11.0f));
        g.drawText ("SHIFT", Rectangle<float> (192, 322, 76, 16), Justification::centred);
    }

    for (auto& k : smallKnobs)
    {
        g.setFont (L::font (10.5f));
        auto b = k.control->getBounds().toFloat().translated (0.0f, (float) -kTop);
        g.drawText (k.label, Rectangle<float> (b.getX() - 8, b.getBottom() - 4, b.getWidth() + 16, 14), Justification::centred);
    }

    // mode labels
    {
        const int mode = (int) proc.apvts.getRawParameterValue (IDs::mode)->load();
        static const char* names[] = { "ROOM", "HALL", "CATHEDRAL", "GATED", "REVERSE", "PLATE", "SPRING", "GRAIN" };
        const float start = MathConstants<float>::pi * 1.25f, end = MathConstants<float>::pi * 2.75f;
        for (int i = 0; i < 8; ++i)
        {
            auto r = modeLabelArea (i);
            const float s = std::sin (start + (float) i / 7.0f * (end - start));
            const auto just = s < -0.3f ? Justification::centredRight : s > 0.3f ? Justification::centredLeft : Justification::centred;
            g.setColour (Palette::ink.withAlpha (i == mode ? 1.0f : 0.5f));
            g.setFont (L::font (i == mode ? 11.0f : 10.0f, i == mode));
            g.drawText (names[i], r, just);
        }
        g.setColour (Palette::ink);
        g.setFont (L::font (10.5f));
        g.drawText ("MODE", Rectangle<float> (200, 590, 60, 14), Justification::centred);
    }

    // toggle labels
    auto toggleLabels = [&g] (Slider& s, StringArray words, const String& title)
    {
        auto b = s.getBounds().toFloat().translated (0.0f, (float) -PedalPanel::kTop);
        const int n = words.size();
        const float r = 10.0f;
        g.setFont (L::font (9.0f));
        const int cur = roundToInt (s.getValue());
        for (int i = 0; i < n; ++i)
        {
            const float x = b.getX() + r + (float) i * (b.getWidth() - 2.0f * r) / (float) (n - 1);
            g.setColour (Palette::ink.withAlpha (i == cur ? 1.0f : 0.5f));
            g.drawText (words[i], Rectangle<float> (x - 26, b.getY() - 13, 52, 12), Justification::centred);
        }
        g.setColour (Palette::ink);
        g.setFont (L::font (10.5f));
        g.drawText (title, Rectangle<float> (b.getCentreX() - 50, b.getBottom() + 2, 100, 14), Justification::centred);
    };
    toggleLabels (*dynSw, { "DUCK", "OFF", "EXP" }, "DYNAMICS");
    toggleLabels (*trailsSw, { "OFF", "ON" }, "TRAILS");
    toggleLabels (*infTypeSw, { "FREEZE", "SUST" }, "INF TYPE");

    // MIDI activity LED (right column)
    drawLed (g, { 385.0f, 572.0f }, Palette::ledAmber, midiLedOn);
    g.setColour (Palette::ink);
    g.setFont (L::font (10.5f));
    g.drawText ("MIDI", Rectangle<float> (335, 565, 40, 14), Justification::centredRight);

    // footswitch LEDs and labels
    drawLed (g, { 105.0f, 616.0f }, Palette::ledRed, ! bypassFs->isOn());
    drawLed (g, { 355.0f, 616.0f }, Palette::ledAmber, infiniteFs->isOn());
    g.setColour (Palette::ink);
    g.setFont (L::font (11.0f));
    g.drawText ("ON / OFF", Rectangle<float> (55, 708, 100, 14), Justification::centred);
    g.drawText ("INFINITE", Rectangle<float> (305, 708, 100, 14), Justification::centred);
    g.setFont (L::font (8.5f, false));
    g.setColour (Palette::ink.withAlpha (0.65f));
    g.drawText ("tap = latch  /  hold = momentary", Rectangle<float> (285, 722, 140, 12), Justification::centred);

    // logo (transparent) + fiftyONE³
    {
        const auto area = Rectangle<float> (230.0f - 62.0f, 676.0f - 44.0f, 124.0f, 88.0f);
        if (logo.isValid())
            g.drawImage (logo, area, RectanglePlacement::centred | RectanglePlacement::onlyReduceInSize);

        g.setColour (Palette::ink);
        const auto main = L::font (30.0f);
        const auto sup  = L::font (17.0f);
        const String word ("fiftyONE");
        const float w1 = GlyphArrangement::getStringWidth (main, word);
        const float w2 = GlyphArrangement::getStringWidth (sup, "3");
        const float x0 = 230.0f - (w1 + w2 + 2.0f) * 0.5f;
        const float baseY = 772.0f;
        g.setFont (main);
        g.drawSingleLineText (word, roundToInt (x0), roundToInt (baseY));
        // the "cube" 3 in bronze
        g.setFont (sup);
        const float sx = x0 + w1 + 2.0f, sy = baseY - 13.0f;
        g.setGradientFill (ColourGradient (Palette::bronzeLight, sx, sy - 14.0f, Palette::bronzeDark, sx + w2, sy + 2.0f, false));
        g.drawSingleLineText ("3", roundToInt (sx), roundToInt (sy));
    }
}

void PedalPanel::refresh()
{
    bool needsRepaint = false;
    const int learning = proc.midiLearn.getLearningIndex();
    const float pulse = 0.5f + 0.5f * std::sin ((float) Time::getMillisecondCounter() * 0.008f);

    auto update = [&] (PedalControl& c)
    {
        auto& props = c.getProperties();
        const bool isLearning = learning == c.learnIndex;
        const int cc = proc.midiLearn.ccForParam (c.learnIndex);
        if ((bool) props["learning"] != isLearning || (int) props.getWithDefault ("cc", -1) != cc || isLearning)
        {
            props.set ("learning", isLearning);
            props.set ("cc", cc);
            props.set ("pulse", pulse);
            c.repaint();
        }
    };
    for (auto& k : bigKnobs)   update (*k.control);
    for (auto& k : smallKnobs) update (*k.control);
    for (auto* c : { modeSel.get(), dynSw.get(), infTypeSw.get(), trailsSw.get() }) update (*c);

    if (learning != lastLearning || learning >= 0) { lastLearning = learning; needsRepaint = true; }
    if (proc.getCurrentProgram() != lastProgram)  { lastProgram = proc.getCurrentProgram(); needsRepaint = true; }

    const bool midiNow = proc.midiLearn.consumeActivity();
    if (midiNow) midiLedHold = 4;
    const bool ledOn = midiLedHold > 0;
    if (midiLedHold > 0) --midiLedHold;
    if (ledOn != midiLedOn) { midiLedOn = ledOn; needsRepaint = true; }

    // LEDs / toggle captions follow parameters (cheap enough at 30 Hz)
    const auto stateKey = String ((int) bypassFs->isOn()) + String ((int) infiniteFs->isOn())
                        + String (proc.apvts.getRawParameterValue (IDs::mode)->load())
                        + String (proc.apvts.getRawParameterValue (IDs::dyn)->load())
                        + String (proc.apvts.getRawParameterValue (IDs::inftype)->load())
                        + String (proc.apvts.getRawParameterValue (IDs::trails)->load());
    if (stateKey != lastStateKey) { lastStateKey = stateKey; needsRepaint = true; }

    if (needsRepaint) repaint();
}

//==============================================================================
//  Editor
//==============================================================================
ProstorEditor::ProstorEditor (ProstorProcessor& p)
    : AudioProcessorEditor (&p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (PedalPanel::W * 7 / 10, PedalPanel::H * 7 / 10, PedalPanel::W * 2, PedalPanel::H * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) PedalPanel::W / (double) PedalPanel::H);
    setSize (PedalPanel::W, PedalPanel::H);
    startTimerHz (30);
}

ProstorEditor::~ProstorEditor() { stopTimer(); }

void ProstorEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff24211f));
}

void ProstorEditor::resized()
{
    const float scale = (float) getWidth() / (float) PedalPanel::W;
    panel.setBounds (0, 0, PedalPanel::W, PedalPanel::H);
    panel.setTransform (AffineTransform::scale (scale));
}

void ProstorEditor::timerCallback() { panel.refresh(); }
