#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;

namespace
{
    String utf8 (const char* s) { return String (CharPointer_UTF8 (s)); }

    void drawScrew (Graphics& g, Point<float> c, float r, float angle)
    {
        g.setColour (Colour (0x44000000));
        g.fillEllipse (c.x - r - 0.5f, c.y - r + 1.0f, r * 2 + 1, r * 2 + 1);
        g.setGradientFill (ColourGradient (Colour (0xffe2e4e7), c.x - r * 0.4f, c.y - r * 0.6f, Colour (0xff6a6d72), c.x + r, c.y + r, true));
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
        g.setColour (Colour (0x991a1b1d));
        const auto d = Point<float> (std::cos (angle), std::sin (angle)) * (r * 0.72f);
        g.drawLine ({ c - d, c + d }, r * 0.28f);
        const auto d2 = Point<float> (-d.y, d.x);
        g.drawLine ({ c - d2, c + d2 }, r * 0.28f);
    }

    void drawLedLens (Graphics& g, Point<float> c, float r, Colour colour, float level)
    {
        if (level > 0.01f)
        {
            g.setGradientFill (ColourGradient (colour.withAlpha (0.55f * level), c.x, c.y, colour.withAlpha (0.0f), c.x + r * 3.0f, c.y, true));
            g.fillEllipse (c.x - r * 3.0f, c.y - r * 3.0f, r * 6.0f, r * 6.0f);
        }
        g.setColour (Colour (0xff1a1b1c));
        g.fillEllipse (c.x - r * 1.45f, c.y - r * 1.45f, r * 2.9f, r * 2.9f);
        const auto off = colour.darker (2.6f).withMultipliedSaturation (0.5f);
        const auto lit = off.interpolatedWith (colour.brighter (0.25f), level);
        g.setGradientFill (ColourGradient (lit.brighter (0.6f * level + 0.15f), c.x - r * 0.3f, c.y - r * 0.4f, lit, c.x + r, c.y + r, true));
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
        g.setColour (Colour (0x50ffffff));
        g.fillEllipse (c.x - r * 0.45f, c.y - r * 0.6f, r * 0.5f, r * 0.38f);
    }

    // inset well on the faceplate (segmented controls, the dynamics panel)
    void drawWell (Graphics& g, Rectangle<float> r, float corner)
    {
        g.setColour (Palette::well);
        g.fillRoundedRectangle (r, corner);
        g.setGradientFill (ColourGradient (Colour (0x26000000), r.getX(), r.getY(), Colour (0x00000000), r.getX(), r.getY() + 8.0f, false));
        g.fillRoundedRectangle (r, corner);
        g.setColour (Colour (0x40000000));
        g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
        g.setColour (Colour (0x50ffffff));
        g.drawLine (r.getX() + corner, r.getBottom() + 0.5f, r.getRight() - corner, r.getBottom() + 0.5f, 1.0f);
    }
}

//==============================================================================
// MIDI learn helpers
//==============================================================================
bool interceptLearnClick (const MouseEvent& e, LearnHost& host, const String& paramID, Component& c)
{
    if (e.mods.isPopupMenu()) { host.showControlMenu (paramID, c); return true; }
    if (host.isLearnMode())   { host.learnClicked (paramID);      return true; }
    return false;
}

void drawLearnState (Graphics& g, Rectangle<float> area, LearnHost& host, const String& paramID)
{
    if (host.isLearning (paramID))
    {
        const float a = 0.45f + 0.45f * std::sin ((float) host.pulsePhase() * 0.35f);
        g.setColour (Palette::accent.withAlpha (a));
        g.drawRoundedRectangle (area.reduced (1.0f), 8.0f, 2.0f);
    }
    else if (host.isLearnMode())
    {
        g.setColour (Palette::accent.withAlpha (0.35f));
        g.drawRoundedRectangle (area.reduced (1.0f), 8.0f, 1.0f);
    }

    if (host.isMapped (paramID))
    {
        g.setColour (Palette::accent);
        g.fillEllipse (area.getRight() - 9.0f, area.getY() + 3.0f, 6.0f, 6.0f);
    }
}

//==============================================================================
// Knob
//==============================================================================
void LearnSlider::mouseDown (const MouseEvent& e)
{
    consumed = interceptLearnClick (e, host, paramID, *this);
    if (! consumed) Slider::mouseDown (e);
}
void LearnSlider::mouseDrag (const MouseEvent& e)        { if (! consumed) Slider::mouseDrag (e); }
void LearnSlider::mouseUp (const MouseEvent& e)          { if (! consumed) Slider::mouseUp (e); consumed = false; }
void LearnSlider::mouseDoubleClick (const MouseEvent& e) { if (! host.isLearnMode()) Slider::mouseDoubleClick (e); }

Knob::Knob (AudioProcessorValueTreeState& state, LearnHost& h, const String& id, const String& n)
    : slider (h, id), host (h), paramID (id), name (n)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setPopupDisplayEnabled (false, false, nullptr);   // no floating value bubble
    slider.setRotaryParameters (ProstorLookAndFeel::startAngle, ProstorLookAndFeel::endAngle, true);
    slider.setMouseDragSensitivity (260);
    slider.setVelocityBasedMode (false);
    addAndMakeVisible (slider);

    auto* param = state.getParameter (id);
    jassert (param != nullptr);
    if (auto* c = dynamic_cast<AudioParameterChoice*> (param))
        slider.getProperties().set ("steps", c->choices.size());
    else
        slider.getProperties().set ("steps", 11);

    attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (state, id, slider);
    slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
    slider.onDragStart   = [this] { repaint(); };
    slider.onDragEnd     = [this] { repaint(); };
}

void Knob::resized()
{
    auto b = getLocalBounds();
    slider.setBounds (b.removeFromTop (84).withSizeKeepingCentre (84, 84));
}

void Knob::paint (Graphics& g)
{
    auto& lf = dynamic_cast<ProstorLookAndFeel&> (getLookAndFeel());
    auto b = getLocalBounds().toFloat();
    b.removeFromTop ((float) slider.getBottom() - 2.0f);

    // fixed positions: name and value never move, appear or disappear
    g.setColour (Palette::ink);
    g.setFont (lf.labelFont (11.5f));
    g.drawText (name, b.removeFromTop (16.0f), Justification::centred, false);

    g.setColour (slider.isMouseButtonDown() ? Palette::accent : Palette::inkDim);
    g.setFont (lf.valueFont (11.0f));
    const String text = valueText ? valueText() : slider.getTextFromValue (slider.getValue());
    g.drawText (text, b.removeFromTop (15.0f), Justification::centred, false);
}

void Knob::paintOverChildren (Graphics& g)
{
    drawLearnState (g, getLocalBounds().toFloat(), host, paramID);
}

//==============================================================================
// ParamControl and friends
//==============================================================================
ParamControl::ParamControl (AudioProcessorValueTreeState& state, LearnHost& h, const String& id)
    : param (*state.getParameter (id)), host (h), paramID (id)
{
    attachment = std::make_unique<ParameterAttachment> (param, [this] (float v) { current = v; repaint(); }, nullptr);
    attachment->sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void ParamControl::mouseDown (const MouseEvent& e)
{
    if (! interceptLearnClick (e, host, paramID, *this))
        clicked (e);
}

void ParamControl::paintOverChildren (Graphics& g)
{
    drawLearnState (g, getLocalBounds().toFloat(), host, paramID);
}

//------------------------------------------------------------------------------
Segmented::Segmented (AudioProcessorValueTreeState& s, LearnHost& h, const String& id, StringArray l)
    : ParamControl (s, h, id), labels (std::move (l)) {}

void Segmented::clicked (const MouseEvent& e)
{
    const int n = labels.size();
    set ((float) jlimit (0, n - 1, (int) ((float) e.x / (float) getWidth() * (float) n)));
}

void Segmented::paint (Graphics& g)
{
    auto& lf = dynamic_cast<ProstorLookAndFeel&> (getLookAndFeel());
    const auto b = getLocalBounds().toFloat();
    const int n = labels.size();
    const int sel = roundToInt (value());
    const float w = b.getWidth() / (float) n;

    drawWell (g, b, 6.0f);

    for (int i = 0; i < n; ++i)
    {
        auto r = Rectangle<float> (b.getX() + w * (float) i, b.getY(), w, b.getHeight());
        if (i == sel)
        {
            g.setGradientFill (ColourGradient (Palette::accent.brighter (0.12f), r.getX(), r.getY(),
                                               Palette::accent.darker (0.25f), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r.reduced (2.5f), 4.5f);
            g.setColour (Colour (0x33ffffff));
            g.drawRoundedRectangle (r.reduced (2.5f), 4.5f, 0.8f);
            g.setColour (Colours::white);
        }
        else
        {
            if (i > 0 && i - 1 != sel)
            {
                g.setColour (Palette::ink.withAlpha (0.16f));
                g.fillRect (r.getX(), r.getY() + 9.0f, 1.0f, r.getHeight() - 18.0f);
            }
            g.setColour (Palette::ink.withAlpha (0.78f));
        }
        g.setFont (lf.labelFont (10.5f));
        g.drawFittedText (labels[i].toUpperCase(), r.reduced (4.0f, 0.0f).toNearestInt(), Justification::centred, 1, 0.8f);
    }
}

//------------------------------------------------------------------------------
ToggleSwitch::ToggleSwitch (AudioProcessorValueTreeState& s, LearnHost& h, const String& id, String off, String on)
    : ParamControl (s, h, id), offLabel (std::move (off)), onLabel (std::move (on)) {}

void ToggleSwitch::clicked (const MouseEvent&) { set (value() > 0.5f ? 0.0f : 1.0f); }

void ToggleSwitch::paint (Graphics& g)
{
    auto& lf = dynamic_cast<ProstorLookAndFeel&> (getLookAndFeel());
    const auto b = getLocalBounds().toFloat();
    const bool on = value() > 0.5f;
    const auto c = b.getCentre();
    const float r = jmin (b.getHeight() * 0.5f, 17.0f);

    // labels: the active side is printed solid
    g.setFont (lf.labelFont (10.5f));
    g.setColour (on ? Palette::ink.withAlpha (0.38f) : Palette::ink);
    g.drawText (offLabel, Rectangle<float> (b.getX(), b.getY(), c.x - r * 2.1f - b.getX(), b.getHeight()), Justification::centredRight);
    g.setColour (on ? Palette::ink : Palette::ink.withAlpha (0.38f));
    g.drawText (onLabel, Rectangle<float> (c.x + r * 2.1f, b.getY(), b.getRight() - c.x - r * 2.1f, b.getHeight()), Justification::centredLeft);

    // hex nut + threaded bushing
    Path hex;
    hex.addPolygon (c, 6, r * 0.72f, 0.0f);
    g.setColour (Colour (0x55000000));
    g.fillPath (hex, AffineTransform::translation (0.0f, 1.5f));
    g.setGradientFill (ColourGradient (Colour (0xffd9dce0), c.x, c.y - r * 0.7f, Colour (0xff62666b), c.x, c.y + r * 0.7f, false));
    g.fillPath (hex);
    g.setGradientFill (ColourGradient (Colour (0xff9a9ea3), c.x, c.y - r * 0.4f, Colour (0xff43464a), c.x, c.y + r * 0.4f, false));
    g.fillEllipse (c.x - r * 0.42f, c.y - r * 0.42f, r * 0.84f, r * 0.84f);

    // bat lever pointing at the active side
    const float dir = on ? 1.0f : -1.0f;
    const Point<float> tip (c.x + dir * r * 1.25f, c.y - r * 0.12f);
    g.setColour (Colour (0x55000000));
    g.drawLine ({ c.translated (1.5f, 2.0f), tip.translated (1.5f, 2.0f) }, r * 0.26f);
    g.setGradientFill (ColourGradient (Colour (0xfff7f8fa), c.x, c.y - r * 0.2f, Colour (0xff7c8085), c.x, c.y + r * 0.2f, false));
    g.drawLine ({ c, tip }, r * 0.24f);
    g.fillEllipse (tip.x - r * 0.21f, tip.y - r * 0.21f, r * 0.42f, r * 0.42f);
}

//------------------------------------------------------------------------------
FootSwitch::FootSwitch (AudioProcessorValueTreeState& s, LearnHost& h, const String& id, String l, Colour c, bool inv, bool hold)
    : ParamControl (s, h, id), label (std::move (l)), led (c), inverted (inv), momentary (hold) {}

void FootSwitch::clicked (const MouseEvent&)
{
    pressed = true;
    downTime = Time::getMillisecondCounter();
    wasOnAtPress = value() > 0.5f;
    if (! momentary)         set (wasOnAtPress ? 0.0f : 1.0f);
    else if (! wasOnAtPress) set (1.0f);   // engage at once; mouseUp decides latch or momentary
    repaint();
}

void FootSwitch::mouseUp (const MouseEvent&)
{
    if (pressed && momentary)
    {
        const bool held = Time::getMillisecondCounter() - downTime > 350;
        if (wasOnAtPress || held) set (0.0f);   // tap on a lit switch = off; hold = momentary
    }
    pressed = false;
    repaint();
}

void FootSwitch::paint (Graphics& g)
{
    auto& lf = dynamic_cast<ProstorLookAndFeel&> (getLookAndFeel());
    const auto b = getLocalBounds().toFloat();
    const bool on = (value() > 0.5f) != inverted;

    drawLedLens (g, { b.getCentreX(), b.getY() + 22.0f }, 7.0f, led, on ? 1.0f : 0.0f);

    // stomp switch: hex nut, threaded collar, domed cap
    const Point<float> c (b.getCentreX(), b.getY() + 104.0f);
    const float r = 48.0f;
    Path hex;
    hex.addPolygon (c, 6, r, MathConstants<float>::pi / 6.0f);
    DropShadow (Colour (0x77000000), 14, { 0, 5 }).drawForPath (g, hex);
    g.setGradientFill (ColourGradient (Colour (0xffd0d3d7), c.x, c.y - r, Colour (0xff5a5e63), c.x, c.y + r, false));
    g.fillPath (hex);
    g.setColour (Colour (0x55000000));
    g.strokePath (hex, PathStrokeType (1.0f));

    const float rc = r * 0.74f;
    g.setGradientFill (ColourGradient (Colour (0xff767a7f), c.x, c.y - rc, Colour (0xff2e3033), c.x, c.y + rc, false));
    g.fillEllipse (c.x - rc, c.y - rc, rc * 2, rc * 2);
    g.setColour (Colour (0x22ffffff));
    for (float k = 0.86f; k < 0.99f; k += 0.04f)
        g.drawEllipse (c.x - rc * k, c.y - rc * k, rc * 2 * k, rc * 2 * k, 0.6f);

    const float rd = rc * (pressed ? 0.80f : 0.84f);
    ColourGradient dome (Colour (0xfff7f8fa), c.x - rd * 0.35f, c.y - rd * 0.45f, Colour (0xff6c7076), c.x + rd * 0.6f, c.y + rd * 0.9f, true);
    if (pressed) dome.multiplyOpacity (0.85f);
    g.setGradientFill (dome);
    g.fillEllipse (c.x - rd, c.y - rd, rd * 2, rd * 2);
    g.setColour (Colour (0x40000000));
    g.drawEllipse (c.x - rd, c.y - rd, rd * 2, rd * 2, 1.0f);

    g.setColour (Palette::ink);
    g.setFont (lf.brandSemi (14.0f));
    const String shown = inverted && ! on ? String ("BYPASS") : label;
    g.drawText (shown, Rectangle<float> (b.getX(), c.y + r + 10.0f, b.getWidth(), 20.0f), Justification::centred, false);
}

//------------------------------------------------------------------------------
void Led::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    drawLedLens (g, b.getCentre(), jmin (b.getWidth(), b.getHeight()) * 0.2f, colour, level);
}

void MetalButton::paintButton (Graphics& g, bool highlighted, bool down)
{
    auto& lf = dynamic_cast<ProstorLookAndFeel&> (getLookAndFeel());
    auto b = getLocalBounds().toFloat().reduced (1.0f);

    g.setColour (Colour (0x50000000));
    g.fillRoundedRectangle (b.translated (0.0f, 1.5f), 5.0f);
    const auto top = down ? Colour (0xff8a8e93) : Colour (highlighted ? 0xffd2d5d9 : 0xffc3c6ca);
    const auto bot = down ? Colour (0xff5c6064) : Colour (0xff80848a);
    g.setGradientFill (ColourGradient (top, b.getX(), b.getY(), bot, b.getX(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 5.0f);
    g.setColour (Colour (0x70ffffff));
    g.drawLine (b.getX() + 4.0f, b.getY() + 1.0f, b.getRight() - 4.0f, b.getY() + 1.0f, 1.0f);
    g.setColour (Colour (0x80000000));
    g.drawRoundedRectangle (b, 5.0f, 1.0f);

    g.setColour (isEnabled() ? Colour (0xff141516) : Colour (0x80141516));
    g.setFont (lf.labelFont (getButtonText().length() <= 1 ? 13.0f : 10.0f));
    g.drawText (getButtonText(), b, Justification::centred, false);
}

void LearnButton::paintButton (Graphics& g, bool highlighted, bool down)
{
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f - 2.0f;

    const float lvl = active ? jmax (0.35f, glow) : glow * 0.6f;
    if (lvl > 0.01f)
    {
        g.setGradientFill (ColourGradient (Palette::accent.withAlpha (0.5f * lvl), c.x, c.y, Palette::accent.withAlpha (0.0f), c.x + r * 1.5f, c.y, true));
        g.fillEllipse (c.x - r * 1.5f, c.y - r * 1.5f, r * 3.0f, r * 3.0f);
    }
    g.setColour (Colour (0xff1a1b1c));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (lvl > 0.01f ? Palette::accent.interpolatedWith (Colours::white, 0.25f * lvl) : Palette::accent.darker (2.0f));
    g.drawEllipse (c.x - r * 0.86f, c.y - r * 0.86f, r * 1.72f, r * 1.72f, r * 0.14f);

    const float rc = r * (down ? 0.62f : 0.66f);
    g.setGradientFill (ColourGradient (Colour (highlighted ? 0xfff7f8fa : 0xffe4e6e9), c.x - rc * 0.3f, c.y - rc * 0.5f,
                                       Colour (0xff60646a), c.x + rc * 0.5f, c.y + rc, true));
    g.fillEllipse (c.x - rc, c.y - rc, rc * 2, rc * 2);
    g.setColour (Colour (0x50000000));
    g.drawEllipse (c.x - rc, c.y - rc, rc * 2, rc * 2, 1.0f);
}

//==============================================================================
// Preset display
//==============================================================================
PresetBar::PresetBar (ProstorProcessor& p, ProstorLookAndFeel& l) : proc (p), lnf (l)
{
    for (auto* b : { &random, &bank, &prev, &next, &save, &saveAsButton }) addAndMakeVisible (b);
    userBank = proc.presets->isUser (proc.presets->getCurrent());
    lastSaved = proc.presets->savedCounter.load();

    prev.onClick = [this] { if (! proc.presets->stepInBank (userBank, -1)) flash ("USER BANK IS EMPTY"); };
    next.onClick = [this] { if (! proc.presets->stepInBank (userBank, +1)) flash ("USER BANK IS EMPTY"); };
    save.onClick = [this] { quickSave(); };
    saveAsButton.onClick = [this] { saveAs(); };
    random.onClick = [this] { proc.randomise(); flash ("RANDOM"); };
    bank.onClick = [this]
    {
        auto& pm = *proc.presets;
        pm.refresh();
        if (! userBank && pm.numUser() == 0) { flash ("USER BANK IS EMPTY - SAVE A PRESET"); return; }
        userBank = ! userBank;
        pm.load (userBank ? PresetManager::numFactory() : 0);
        repaint();
    };
}

void PresetBar::resized()
{
    auto b = getLocalBounds();
    random.setBounds (b.removeFromLeft (80).reduced (0, 7));
    b.removeFromLeft (10);
    bank.setBounds (b.removeFromLeft (70).reduced (0, 7));
    saveAsButton.setBounds (b.removeFromRight (80).reduced (0, 7));
    b.removeFromRight (8);
    save.setBounds (b.removeFromRight (70).reduced (0, 7));
    b.removeFromLeft (10); b.removeFromRight (10);
    prev.setBounds (b.removeFromLeft (34).reduced (0, 7));
    next.setBounds (b.removeFromRight (34).reduced (0, 7));
    b.removeFromLeft (8); b.removeFromRight (8);
    display = b.reduced (0, 3);
}

void PresetBar::flash (const String& message)
{
    flashText = message;
    flashFrames = 45;   // ~1.5 s at 30 fps
    repaint();
}

void PresetBar::tick()
{
    auto& pm = *proc.presets;
    if (pm.savedCounter.load() != lastSaved) { lastSaved = pm.savedCounter.load(); flash ("SAVED"); }
    if (pm.getCurrent() != lastPreset)
    {
        lastPreset = pm.getCurrent();
        userBank = pm.isUser (lastPreset);
        loadFlash = 12;
    }
    if (flashFrames > 0) --flashFrames;
    if (loadFlash > 0) --loadFlash;
    repaint (display.expanded (4));
}

void PresetBar::paint (Graphics& g)
{
    auto r = display.toFloat();

    // bezel + dark glass (the one dark element on the faceplate, like a hardware display)
    g.setColour (Colour (0xff0a0a0b));
    g.fillRoundedRectangle (r.expanded (3.0f), 7.0f);
    g.setGradientFill (ColourGradient (Colour (0xff8a8e93), r.getX(), r.getY() - 3.0f, Colour (0xff3a3c3f), r.getX(), r.getBottom() + 3.0f, false));
    g.drawRoundedRectangle (r.expanded (3.0f), 7.0f, 1.2f);
    g.setGradientFill (ColourGradient (Colour (0xff1a1410), r.getX(), r.getY(), Colour (0xff0d0b09), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 5.0f);

    auto& pm = *proc.presets;
    const int idx = pm.getCurrent();
    const auto amber = Colour (0xffffb36a);
    const float boost = (float) loadFlash / 12.0f;
    auto text = r.reduced (14.0f, 0.0f);

    auto glowText = [&] (const String& t, Rectangle<float> area, const Font& f, Justification j, float alpha)
    {
        g.setFont (f);
        g.setColour (amber.withAlpha (0.16f * alpha));
        for (auto o : { Point<float> (-1, 0), Point<float> (1, 0), Point<float> (0, -1), Point<float> (0, 1) })
            g.drawText (t, area.translated (o.x, o.y), j, false);
        g.setColour (amber.interpolatedWith (Colours::white, 0.35f * boost).withAlpha (alpha));
        g.drawText (t, area, j, false);
    };

    const String tag = pm.isUser (idx) ? String ("USER ") + String (idx - PresetManager::numFactory() + 1).paddedLeft ('0', 2)
                                       : String ("FACT ") + String (idx + 1).paddedLeft ('0', 2);
    glowText (tag, text.removeFromLeft (64.0f), lnf.labelFont (10.5f), Justification::centredLeft, 0.85f);

    String status = pm.isDirty() ? String ("EDITED") : String();
    if (flashFrames > 0 && (flashText == "SAVED" || flashText == "RANDOM")) status = flashText;
    glowText (status, text.removeFromRight (60.0f), lnf.labelFont (10.0f), Justification::centredRight, 0.8f);

    const bool showFlash = flashFrames > 0 && flashText != "SAVED" && flashText != "RANDOM";
    const String main = showFlash ? flashText : pm.getCurrentName().toUpperCase();
    glowText (main, text, lnf.brandSemi (main.length() > 20 ? 13.0f : 16.0f), Justification::centred, 1.0f);

    g.setColour (Colour (0x0d000000));
    for (float y = r.getY() + 1.0f; y < r.getBottom(); y += 2.0f)
        g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
    g.setGradientFill (ColourGradient (Colour (0x14ffffff), r.getX(), r.getY(), Colour (0x00ffffff), r.getX(), r.getCentreY(), false));
    g.fillRoundedRectangle (r.reduced (1.0f), 5.0f);
}

void PresetBar::mouseDown (const MouseEvent& e)
{
    if (display.contains (e.getPosition()))
        showMenu();
}

void PresetBar::showMenu()
{
    auto& pm = *proc.presets;
    pm.refresh();
    const int cur = pm.getCurrent();

    PopupMenu factory, user;
    for (int i = 0; i < PresetManager::numFactory(); ++i)
        factory.addItem (i + 1, String (i + 1).paddedLeft ('0', 2) + "   " + pm.getName (i), true, i == cur);
    if (pm.numUser() == 0)
        user.addItem (-1, "(no user presets yet)", false);
    for (int i = PresetManager::numFactory(); i < pm.numTotal(); ++i)
        user.addItem (i + 1, String (i - PresetManager::numFactory() + 1).paddedLeft ('0', 2) + "   " + pm.getName (i), true, i == cur);

    PopupMenu m;
    m.addSectionHeader ("PRESETS");
    m.addSubMenu ("Factory bank", factory, true, nullptr, cur < PresetManager::numFactory());
    m.addSubMenu ("User bank", user, true, nullptr, pm.isUser (cur));
    m.addSeparator();
    m.addItem (10001, pm.isUser (cur) ? "Save (overwrite \"" + pm.getCurrentName() + "\")" : String ("Save..."));
    m.addItem (10002, "Save As...");
    m.addItem (10005, "Rename \"" + pm.getCurrentName() + "\"...", pm.isUser (cur));
    m.addItem (10003, "Delete \"" + pm.getCurrentName() + "\"", pm.isUser (cur));
    m.addSeparator();
    m.addItem (10006, "Random sound");
    m.addItem (10004, "Open user presets folder");

    SafePointer<PresetBar> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = *safe->proc.presets;
        if (r > 0 && r <= p.numTotal()) p.load (r - 1);
        else if (r == 10001) safe->quickSave();
        else if (r == 10002) safe->saveAs();
        else if (r == 10005) safe->rename (p.getCurrent());
        else if (r == 10003) safe->confirmDelete (p.getCurrent());
        else if (r == 10006) { safe->proc.randomise(); safe->flash ("RANDOM"); }
        else if (r == 10004) PresetManager::getUserFolder().startAsProcess();
        safe->repaint();
    });
}

void PresetBar::quickSave()
{
    auto& pm = *proc.presets;
    if (pm.isUser (pm.getCurrent())) pm.saveUser (pm.getCurrentName());   // overwrite the user preset
    else saveAs();                                                       // factory: save a copy in USER
}

void PresetBar::saveAs()
{
    auto* w = new AlertWindow ("Save preset as", "Name for your preset (it goes to the USER bank):", MessageBoxIconType::NoIcon);
    w->setLookAndFeel (&lnf);
    w->addTextEditor ("name", proc.presets->isUser (proc.presets->getCurrent()) ? proc.presets->getCurrentName() : String(), {});
    w->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));

    SafePointer<PresetBar> safe (this);
    w->enterModalState (true, ModalCallbackFunction::create ([safe, w] (int result)
    {
        const auto name = w->getTextEditorContents ("name").trim();
        if (safe == nullptr || result != 1 || name.isEmpty()) return;
        auto& pm = *safe->proc.presets;

        auto doSave = [safe, name]
        {
            if (safe == nullptr) return;
            if (! safe->proc.presets->saveUser (name))
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Save preset", "The preset could not be saved.");
        };

        if (pm.userPresetExists (name) && ! (pm.isUser (pm.getCurrent()) && name == pm.getCurrentName()))
            AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Save preset",
                                          "\"" + name + "\" already exists. Overwrite it?", "Overwrite", "Cancel", nullptr,
                                          ModalCallbackFunction::create ([doSave] (int ok) { if (ok == 1) doSave(); }));
        else
            doSave();
    }), true);
}

void PresetBar::rename (int index)
{
    auto& pm = *proc.presets;
    if (! pm.isUser (index)) return;
    auto* w = new AlertWindow ("Rename preset", "New name:", MessageBoxIconType::NoIcon);
    w->setLookAndFeel (&lnf);
    w->addTextEditor ("name", pm.getName (index), {});
    w->addButton ("Rename", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));

    SafePointer<PresetBar> safe (this);
    w->enterModalState (true, ModalCallbackFunction::create ([safe, w, index] (int result)
    {
        const auto name = w->getTextEditorContents ("name").trim();
        if (safe == nullptr || result != 1 || name.isEmpty()) return;
        if (safe->proc.presets->renameUser (index, name)) safe->flash ("RENAMED");
        else AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Rename preset",
                                               "A preset called \"" + name + "\" already exists, or the file could not be renamed.");
    }), true);
}

void PresetBar::confirmDelete (int index)
{
    auto& pm = *proc.presets;
    if (! pm.isUser (index)) return;
    SafePointer<PresetBar> safe (this);
    AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Delete preset",
                                  "Delete \"" + pm.getName (index) + "\"?", "Delete", "Cancel", nullptr,
                                  ModalCallbackFunction::create ([safe, index] (int ok)
                                  {
                                      if (safe != nullptr && ok == 1 && safe->proc.presets->deleteUser (index))
                                          safe->flash ("DELETED");
                                  }));
}

//==============================================================================
// Main panel
//==============================================================================
MainPanel::MainPanel (ProstorProcessor& p, ProstorLookAndFeel& l)
    : proc (p), lnf (l),
      blend    (p.apvts, *this, IDs::blend,    "BLEND"),
      pre      (p.apvts, *this, IDs::pre,      "PRE-DELAY"),
      decay    (p.apvts, *this, IDs::decay,    "DECAY"),
      hi       (p.apvts, *this, IDs::hi,       "HI"),
      lo       (p.apvts, *this, IDs::lo,       "LO"),
      mod      (p.apvts, *this, IDs::mod,      "MOD"),
      rate     (p.apvts, *this, IDs::rate,     "RATE"),
      bal      (p.apvts, *this, IDs::bal,      "BALANCE"),
      dtime    (p.apvts, *this, IDs::dtime,    "TIME"),
      division (p.apvts, *this, IDs::division, "TIME"),
      fdbk     (p.apvts, *this, IDs::fdbk,     "FEEDBACK"),
      loCut    (p.apvts, *this, IDs::loCut,    "LO CUT"),
      hiCut    (p.apvts, *this, IDs::hiCut,    "HI CUT"),
      thresh   (p.apvts, *this, IDs::thresh,   "THRESHOLD"),
      recov    (p.apvts, *this, IDs::recov,    "RECOVERY"),
      mode     (p.apvts, *this, IDs::mode, Choices::modes()),
      dyn      (p.apvts, *this, IDs::dyn, StringArray { "Duck", "Off", "Expand" }),
      stereo   (p.apvts, *this, IDs::stereo,  "MONO", "STEREO"),
      sync     (p.apvts, *this, IDs::sync,    "FREE", "SYNC"),
      infType  (p.apvts, *this, IDs::inftype, "FREEZE", "SUSTAIN"),
      trails   (p.apvts, *this, IDs::trails,  "CUT", "TRAILS"),
      infiniteSwitch (p.apvts, *this, IDs::infinite, "INFINITE", Palette::ledInfinite, false, true),
      onSwitch       (p.apvts, *this, IDs::bypass, "ON", Palette::ledOn, true),
      presetBar (p, l)
{
    for (Component* c : std::initializer_list<Component*> { &blend, &pre, &decay, &hi, &lo, &mod, &rate, &bal, &dtime,
                                                           &division, &fdbk, &loCut, &hiCut, &thresh, &recov, &mode, &dyn,
                                                           &stereo, &sync, &infType, &trails, &infiniteSwitch, &onSwitch,
                                                           &presetBar, &midiInLed, &midiOutLed, &learnButton,
                                                           &midiButton, &zoomButton })
        addAndMakeVisible (c);

    // synced delay: show the note value and the resulting time
    division.valueText = [this]
    {
        auto* d = proc.apvts.getParameter (IDs::division);
        return (d != nullptr ? d->getCurrentValueAsText() : String()) + utf8 ("  \xc2\xb7  ")
             + String (roundToInt (proc.delayMsNow.load())) + " ms";
    };

    midiButton.onClick  = [this] { showMidiMenu(); };
    learnButton.onClick = [this] { setLearnMode (! learnMode); };
    zoomButton.onClick  = [this] { showZoomMenu(); };

    logo = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);

    // fine powder-coat texture, generated once
    texture = Image (Image::ARGB, baseW, baseH, true);
    {
        Random rnd (0x51A7);
        Image::BitmapData bd (texture, Image::BitmapData::writeOnly);
        for (int y = 0; y < baseH; ++y)
            for (int x = 0; x < baseW; ++x)
            {
                const auto v = (uint8) rnd.nextInt (256);
                bd.setPixelColour (x, y, Colour (v, v, v, (uint8) 10));
            }
    }

    setSize (baseW, baseH);
    tick();
}

void MainPanel::resized()
{
    // ---- header
    presetBar.setBounds (150, 98, 800, 46);
    learnButton.setBounds (44, 28, 54, 54);
    midiInLed.setBounds  (108, 58, 20, 20);
    midiOutLed.setBounds (160, 58, 20, 20);
    midiButton.setBounds (936, 30, 122, 28);
    zoomButton.setBounds (936, 64, 122, 28);

    // ---- mode
    mode.setBounds (40, 190, 1020, 36);

    // ---- knob sections: REVERB (3) | DAMPING (2) | MODULATION (2) | DELAY (3) | FILTER (2)
    const float x0 = 40.0f, col = 1020.0f / 12.0f, top = 252.0f, h = 196.0f;
    revSec    = { x0,                   top, col * 3.0f, h };
    dampSec   = { revSec.getRight(),    top, col * 2.0f, h };
    modSec    = { dampSec.getRight(),   top, col * 2.0f, h };
    delaySec  = { modSec.getRight(),    top, col * 3.0f, h };
    filterSec = { delaySec.getRight(),  top, col * 2.0f, h };

    auto placeKnob = [&] (Knob& k, const Rectangle<float>& sec, int i)
    {
        k.setBounds (Rectangle<float> (sec.getX() + col * (float) i, top + 20.0f, col, 118.0f).toNearestInt());
    };
    placeKnob (blend, revSec, 0);   placeKnob (pre, revSec, 1);    placeKnob (decay, revSec, 2);
    placeKnob (hi, dampSec, 0);     placeKnob (lo, dampSec, 1);
    placeKnob (mod, modSec, 0);     placeKnob (rate, modSec, 1);
    placeKnob (bal, delaySec, 0);   placeKnob (dtime, delaySec, 1); placeKnob (division, delaySec, 1);
    placeKnob (fdbk, delaySec, 2);
    placeKnob (loCut, filterSec, 0); placeKnob (hiCut, filterSec, 1);

    auto selector = [&] (const Rectangle<float>& sec, float width)
    {
        return Rectangle<float> (sec.getCentreX() - width * 0.5f, top + 152.0f, width, 32.0f).toNearestInt();
    };
    stereo.setBounds (selector (revSec, 200.0f));
    sync.setBounds   (selector (delaySec, 200.0f));

    // ---- bottom: footswitches, dynamics, logo
    infiniteSwitch.setBounds (70, 478, 150, 180);
    infType.setBounds (30, 668, 230, 32);
    onSwitch.setBounds (880, 478, 150, 180);
    trails.setBounds (840, 668, 230, 32);

    dynSec = { 300.0f, 486.0f, 500.0f, 132.0f };
    dyn.setBounds (318, 540, 240, 34);
    thresh.setBounds (590, 494, 92, 118);
    recov.setBounds  (688, 494, 92, 118);
}

void MainPanel::drawSectionTitle (Graphics& g, Rectangle<float> sec, const String& title)
{
    g.setColour (Palette::ink);
    g.setFont (lnf.labelFont (10.5f));
    g.drawText (title, Rectangle<float> (sec.getX(), sec.getY() - 8.0f, sec.getWidth(), 16.0f), Justification::centred);
}

String MainPanel::modCaption() const
{
    switch ((int) proc.apvts.getRawParameterValue (IDs::mode)->load())
    {
        case prostor::Reverse: return "MOD = ADDED REVERB WASH";
        case prostor::Spring:  return "MOD = TREMOLO  /  RATE = SPEED";
        case prostor::Grain:   return "MOD = GRAIN CLOUD  /  RATE = DRIFT";
        case prostor::Gated:   return "DECAY = GATE TIME";
        default:               return "TAIL CHORUS  /  DRIFT";
    }
}

void MainPanel::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();

    // ---- faceplate
    g.setGradientFill (ColourGradient (Palette::plateTop, 0, 0, Palette::plateBottom, 0, b.getBottom(), false));
    g.fillRect (b);
    g.drawImageAt (texture, 0, 0);
    g.setGradientFill (ColourGradient (Colour (0x22ffffff), 0, 0, Colour (0x00ffffff), b.getCentreX(), b.getCentreY(), false));
    g.fillRect (b);
    g.setColour (Colour (0x60ffffff));
    g.drawRoundedRectangle (b.reduced (6.5f), 14.0f, 1.0f);
    g.setColour (Colour (0x30000000));
    g.drawRoundedRectangle (b.reduced (7.5f), 14.0f, 1.0f);
    drawScrew (g, { 24.0f, 24.0f }, 6.0f, 0.3f);
    drawScrew (g, { b.getRight() - 24.0f, 24.0f }, 6.0f, 1.1f);
    drawScrew (g, { 24.0f, b.getBottom() - 24.0f }, 6.0f, 0.7f);
    drawScrew (g, { b.getRight() - 24.0f, b.getBottom() - 24.0f }, 6.0f, 1.4f);

    // ---- title (Montserrat ExtraBold, black, tight) + subtitle (Regular)
    g.setColour (Palette::ink);
    g.setFont (lnf.brandBold (46.0f).withExtraKerningFactor (-0.015f));
    g.drawText ("PROSTOR?", Rectangle<float> (0.0f, 16.0f, b.getWidth(), 54.0f), Justification::centred, false);
    g.setFont (lnf.brandRegular (14.5f).withExtraKerningFactor (0.04f));
    g.drawText ("Reverb + Delay", Rectangle<float> (0.0f, 68.0f, b.getWidth(), 22.0f), Justification::centred, false);

    // ---- header side labels
    g.setColour (Palette::ink);
    g.setFont (lnf.labelFont (10.5f));
    g.drawText ("MIDI LEARN", Rectangle<float> (108.0f, 32.0f, 120.0f, 16.0f), Justification::centredLeft);
    g.setColour (Palette::inkDim);
    g.setFont (lnf.labelFont (9.0f));
    g.drawText ("IN",  Rectangle<float> (128.0f, 61.0f, 30.0f, 14.0f), Justification::centredLeft);
    g.drawText ("OUT", Rectangle<float> (180.0f, 61.0f, 30.0f, 14.0f), Justification::centredLeft);

    // ---- dividers: hairlines with a short terracotta mark in the middle
    auto hLine = [&] (float y)
    {
        g.setColour (Palette::divider);
        g.fillRect (40.0f, y, b.getWidth() - 80.0f, 1.0f);
        g.setColour (Palette::accent.withAlpha (0.9f));
        g.fillRect (b.getCentreX() - 22.0f, y - 0.5f, 44.0f, 2.0f);
    };
    hLine (162.0f);
    hLine (466.0f);

    g.setColour (Palette::ink);
    g.setFont (lnf.labelFont (10.5f));
    g.drawText ("MODE", Rectangle<float> (40.0f, 172.0f, 200.0f, 14.0f), Justification::centredLeft);

    for (auto* sec : { &dampSec, &modSec, &delaySec, &filterSec })
    {
        g.setColour (Palette::divider);
        g.fillRect (sec->getX(), sec->getY() + 2.0f, 1.0f, sec->getHeight() - 10.0f);
        g.setColour (Palette::accent.withAlpha (0.55f));
        g.fillRect (sec->getX() - 0.5f, sec->getY() + 2.0f, 2.0f, 14.0f);
    }
    drawSectionTitle (g, revSec,    "REVERB");
    drawSectionTitle (g, dampSec,   "DAMPING");
    drawSectionTitle (g, modSec,    "MODULATION");
    drawSectionTitle (g, delaySec,  "DELAY");
    drawSectionTitle (g, filterSec, "FILTER");

    g.setColour (Palette::inkDim);
    g.setFont (lnf.labelFont (9.0f));
    g.drawText ("IN THE TAIL", Rectangle<float> (dampSec.getX(), dampSec.getY() + 152.0f, dampSec.getWidth(), 32.0f), Justification::centred);
    g.drawFittedText (modCaption(), Rectangle<float> (modSec.getX() + 6.0f, modSec.getY() + 152.0f, modSec.getWidth() - 12.0f, 32.0f).toNearestInt(),
                      Justification::centred, 2, 0.8f);
    g.drawText ("ON THE WET SIGNAL", Rectangle<float> (filterSec.getX(), filterSec.getY() + 152.0f, filterSec.getWidth(), 32.0f), Justification::centred);

    // ---- dynamics panel
    drawWell (g, dynSec, 9.0f);
    g.setColour (Palette::ink);
    g.setFont (lnf.labelFont (10.5f));
    g.drawText ("DYNAMICS", Rectangle<float> (318.0f, 500.0f, 240.0f, 16.0f), Justification::centredLeft);
    g.setColour (Palette::inkDim);
    g.setFont (lnf.labelFont (8.5f));
    g.drawText ("DUCK: TAIL STEPS BACK WHILE YOU PLAY", Rectangle<float> (318.0f, 580.0f, 260.0f, 12.0f), Justification::centredLeft);
    g.drawText ("EXPAND: TAIL GROWS WITH YOUR DYNAMICS", Rectangle<float> (318.0f, 594.0f, 260.0f, 12.0f), Justification::centredLeft);

    // ---- logo (black, transparent) + developer name, bottom centre
    const float cx = b.getCentreX();
    const float baseline = 712.0f;
    if (logo.isValid())
    {
        const float lh = 66.0f, lw = lh * (float) logo.getWidth() / (float) logo.getHeight();
        Graphics::ScopedSaveState ss (g);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (1.0f);
        g.drawImage (logo, Rectangle<float> (cx - lw * 0.5f, baseline - 20.0f - lh, lw, lh), RectanglePlacement::centred);
    }
    {
        const auto fR = lnf.brandRegular (15.0f), fB = lnf.brandBold (15.0f), fC = lnf.brandBold (9.5f);
        const float wa = GlyphArrangement::getStringWidth (fR, "fifty");
        const float wb = GlyphArrangement::getStringWidth (fB, "ONE");
        const float wc = GlyphArrangement::getStringWidth (fC, "3");
        float x = cx - (wa + wb + 1.5f + wc) * 0.5f;
        g.setColour (Palette::ink);
        g.setFont (fR); g.drawSingleLineText ("fifty", roundToInt (x), roundToInt (baseline)); x += wa;
        g.setFont (fB); g.drawSingleLineText ("ONE", roundToInt (x), roundToInt (baseline)); x += wb + 1.5f;
        g.setColour (Colour (0xffa8743a));   // the "cube": bronze
        g.setFont (fC); g.drawSingleLineText ("3", roundToInt (x), roundToInt (baseline - 6.5f));
    }

    g.setColour (Palette::ink.withAlpha (0.55f));
    g.setFont (lnf.labelFont (8.5f));
    g.drawText (learnMode ? String ("MIDI LEARN: CLICK A CONTROL, THEN MOVE A KNOB OR PRESS A BUTTON ON YOUR CONTROLLER")
                          : utf8 ("RIGHT-CLICK ANY CONTROL FOR MIDI LEARN   \xc2\xb7   DOUBLE-CLICK A KNOB FOR ITS DEFAULT"),
                Rectangle<float> (0.0f, 734.0f, b.getWidth(), 12.0f), Justification::centred);
    g.drawText ("v" JucePlugin_VersionString, Rectangle<float> (b.getRight() - 150.0f, 734.0f, 106.0f, 12.0f), Justification::centredRight);
}

void MainPanel::tick()
{
    auto& s = proc.apvts;
    const bool syncOn = s.getRawParameterValue (IDs::sync)->load() > 0.5f;
    if (dtime.isVisible() == syncOn || division.isVisible() != syncOn)
    {
        dtime.setVisible (! syncOn);
        division.setVisible (syncOn);
    }
    if (syncOn) division.repaint();   // ms read-out follows the host tempo

    const int m = (int) s.getRawParameterValue (IDs::mode)->load();
    if (m != lastMode) { lastMode = m; repaint (modSec.toNearestInt().expanded (2)); }

    const auto in = proc.midi.inCount.load(), out = proc.midi.outCount.load();
    midiInLed.setLevel (in != lastIn ? 1.0f : midiInLed.getLevel() * 0.7f);
    midiOutLed.setLevel (out != lastOut ? 1.0f : midiOutLed.getLevel() * 0.7f);
    lastIn = in; lastOut = out;

    presetBar.tick();

    const auto zoomText = "SIZE " + String (roundToInt (proc.zoom.load() * 100.0f)) + "%";
    if (zoomButton.getButtonText() != zoomText) zoomButton.setButtonText (zoomText);

    // learn feedback: pulse the waiting control; flash the LEARN ring when an assignment lands
    const int learnNow = proc.midi.learnIndex.load();
    const bool assigned = lastLearn >= 0 && learnNow < 0;
    if (learnNow >= 0 || learnNow != lastLearn || learnMode)
    {
        ++pulse;
        for (auto* c : getChildren())
            if (dynamic_cast<Knob*> (c) != nullptr || dynamic_cast<ParamControl*> (c) != nullptr)
                c->repaint();
    }
    if (learnNow != lastLearn) repaint (0, 728, baseW, 20);
    lastLearn = learnNow;
    const float glow = learnNow >= 0 ? 0.55f + 0.45f * std::sin ((float) pulse * 0.35f)
                                     : (assigned ? 1.0f : learnButton.glow * 0.85f);
    if (std::abs (glow - learnButton.glow) > 0.005f) { learnButton.glow = glow; learnButton.repaint(); }
}

//------------------------------------------------------------------------------
void MainPanel::setLearnMode (bool shouldLearn)
{
    learnMode = shouldLearn;
    learnButton.active = learnMode;
    learnButton.repaint();
    if (! learnMode) proc.midi.learnIndex = -1;
    repaint();
}

void MainPanel::learnClicked (const String& paramID)
{
    const int i = proc.learnIndexOf (paramID);
    proc.midi.learnIndex = (proc.midi.learnIndex.load() == i) ? -1 : i;
}

bool MainPanel::isLearning (const String& paramID) const
{
    const int i = proc.learnIndexOf (paramID);
    return i >= 0 && proc.midi.learnIndex.load() == i;
}

bool MainPanel::isMapped (const String& paramID) const
{
    const int i = proc.learnIndexOf (paramID);
    return i >= 0 && proc.midi.map[(size_t) i].load() >= 0;
}

void MainPanel::showControlMenu (const String& paramID, Component& source)
{
    const int i = proc.learnIndexOf (paramID);
    if (i < 0) return;
    auto* param = proc.apvts.getParameter (paramID);
    const int mapped = proc.midi.map[(size_t) i].load();

    PopupMenu m;
    m.addSectionHeader (param != nullptr ? param->getName (40).toUpperCase() : paramID);
    m.addItem (1, isLearning (paramID) ? "Cancel MIDI Learn" : "MIDI Learn");
    m.addItem (2, mapped >= 0 ? "Forget MIDI  (" + MidiControl::describe (mapped) + ")" : String ("Forget MIDI"), mapped >= 0);
    m.addSeparator();
    m.addItem (3, "Reset to default", param != nullptr);

    SafePointer<MainPanel> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&source), [safe, i, paramID] (int r)
    {
        if (safe == nullptr) return;
        auto& midi = safe->proc.midi;
        if (r == 1) midi.learnIndex = (midi.learnIndex.load() == i) ? -1 : i;
        if (r == 2) midi.clear (i);
        if (r == 3)
            if (auto* p = safe->proc.apvts.getParameter (paramID))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getDefaultValue());
                p->endChangeGesture();
            }
        safe->repaint();
    });
}

void MainPanel::showMidiMenu()
{
    auto& midi = proc.midi;
    PopupMenu m;
    m.addItem (1, "MIDI Learn mode", true, learnMode);
    m.addSeparator();
    m.addItem (2, "MIDI Thru (pass input to MIDI out)", true, midi.thru.load());
    m.addItem (3, "Send CC when a learned control moves", true, midi.sendFeedback.load());
    m.addItem (4, "Program Change selects preset", true, midi.receiveProgram.load());
    m.addItem (5, "Send Program Change on preset load", true, midi.sendProgram.load());

    PopupMenu ch;
    ch.addItem (100, "Omni (all channels)", true, midi.programChannel.load() == 0);
    for (int c = 1; c <= 16; ++c)
        ch.addItem (100 + c, "Channel " + String (c), true, midi.programChannel.load() == c);
    m.addSubMenu ("Program Change channel", ch);

    PopupMenu assigned;
    bool any = false;
    for (int i = 0; i < ProstorProcessor::learnableIDs().size(); ++i)
        if (const int a = midi.map[(size_t) i].load(); a >= 0)
        {
            auto* p = proc.apvts.getParameter (ProstorProcessor::learnableIDs()[i]);
            assigned.addItem (200 + i, (p != nullptr ? p->getName (30) : String()) + "   " + MidiControl::describe (a), false);
            any = true;
        }
    if (! any) assigned.addItem (199, "(none)", false);
    m.addSubMenu ("Assignments", assigned);
    m.addSeparator();
    m.addItem (6, "Clear all MIDI assignments", any);

    SafePointer<MainPanel> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&midiButton), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& md = safe->proc.midi;
        switch (r)
        {
            case 1: safe->setLearnMode (! safe->learnMode); break;
            case 2: md.thru = ! md.thru.load(); break;
            case 3: md.sendFeedback = ! md.sendFeedback.load(); break;
            case 4: md.receiveProgram = ! md.receiveProgram.load(); break;
            case 5: md.sendProgram = ! md.sendProgram.load(); break;
            case 6: md.clearAll(); break;
            default: if (r >= 100 && r <= 116) md.programChannel = r - 100; break;
        }
        md.mapChanged = true;   // persist the options too
        safe->repaint();
    });
}

void MainPanel::showZoomMenu()
{
    PopupMenu m;
    const int current = roundToInt (proc.zoom.load() * 100.0f);
    for (int z : { 50, 75, 100, 125, 150 })
        m.addItem (z, String (z) + " %", true, z == current);

    SafePointer<MainPanel> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&zoomButton), [safe] (int r)
    {
        if (safe != nullptr && r > 0 && safe->onZoom)
            safe->onZoom ((float) r / 100.0f);
    });
}

//==============================================================================
// Editor
//==============================================================================
ProstorEditor::ProstorEditor (ProstorProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p, lnf)
{
    const float startZoom = proc.zoom.load();   // read before the size limits resize the window
    setLookAndFeel (&lnf);
    addAndMakeVisible (panel);
    panel.onZoom = [this] (float z) { applyZoom (z); };

    setResizable (true, true);
    setResizeLimits (MainPanel::baseW / 2, MainPanel::baseH / 2, MainPanel::baseW * 3 / 2, MainPanel::baseH * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) MainPanel::baseW / (double) MainPanel::baseH);
    applyZoom (startZoom);
    startTimerHz (30);
}

ProstorEditor::~ProstorEditor()
{
    stopTimer();
    proc.saveGlobalSettings();   // remember the last window size for new instances
    setLookAndFeel (nullptr);
}

void ProstorEditor::applyZoom (float z)
{
    z = jlimit (0.5f, 1.5f, z);
    proc.setZoom (z);
    setSize (roundToInt ((float) MainPanel::baseW * z), roundToInt ((float) MainPanel::baseH * z));
}

void ProstorEditor::paint (Graphics& g)
{
    g.fillAll (Palette::plateBottom);
}

void ProstorEditor::resized()
{
    // every element lives on one fixed 1100 x 760 panel that is scaled as a whole,
    // so proportions, hit areas and text stay exactly in step at any zoom
    const float scale = (float) getWidth() / (float) MainPanel::baseW;
    if (scale >= 0.49f) proc.zoom = jlimit (0.5f, 1.5f, scale);   // ignore transient sizes during construction
    panel.setTransform (AffineTransform::scale (scale));
    panel.setBounds (0, 0, MainPanel::baseW, MainPanel::baseH);
}
