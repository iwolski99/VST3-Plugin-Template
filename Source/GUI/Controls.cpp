#include "Controls.h"

namespace cw::ui
{
namespace
{
    constexpr float kA0 = juce::MathConstants<float>::pi * 1.25f;
    constexpr float kA1 = juce::MathConstants<float>::pi * 2.75f;

    juce::Colour sourceColour (int src) { return src >= srcMacro1 ? col::macroMod : col::accent; }

    float originNorm (juce::RangedAudioParameter* p)
    {
        const auto& r = p->getNormalisableRange();
        if (r.start < 0.0f && r.end > 0.0f)
            return p->convertTo0to1 (0.0f);
        return 0.0f;
    }

    void strokeArc (juce::Graphics& g, juce::Point<float> c, float r, float from, float to, float thick, juce::Colour col)
    {
        if (std::abs (to - from) < 1.0e-4f) return;
        juce::Path p;
        p.addCentredArc (c.x, c.y, r, r, 0.0f, std::min (from, to), std::max (from, to), true);
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Point<float> onCircle (juce::Point<float> c, float r, float a)
    {
        return { c.x + r * std::sin (a), c.y - r * std::cos (a) };
    }

    void gesture (juce::RangedAudioParameter* p, float norm)
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, norm));
        p->endChangeGesture();
    }
}

//==============================================================================
// ModTarget
//==============================================================================
bool ModTarget::isInterestedInDragSource (const SourceDetails& d)
{
    return d.description.toString().startsWith ("mod:") && isModulatable (param);
}

void ModTarget::itemDropped (const SourceDetails& d)
{
    dragHover = false;
    const int src = d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue();
    const bool existed = proc.mods.find (src, param) >= 0;
    const int slot = proc.mods.add (src, param, 0.25f);
    if (slot >= 0 && ! existed)
    {
        // Start the depth so the sweep stays inside the range when possible.
        const float base = proc.param (param)->getValue();
        proc.mods.setDepth (slot, base > 0.75f ? -0.25f : 0.25f);
    }
    preferredSlot = slot;
    asComponent().repaint();
}

int ModTarget::selectedSlot() const
{
    const auto slots = proc.mods.slotsForTarget (param);
    if (slots.empty()) return -1;
    for (int s : slots)
        if (s == preferredSlot) return s;
    return slots.back();
}

bool ModTarget::beginDepthDrag()
{
    depthDragSlot = selectedSlot();
    if (depthDragSlot < 0) return false;
    depthAtDragStart = proc.mods.slots[(size_t) depthDragSlot].depth.load();
    return true;
}

void ModTarget::dragDepth (float delta)
{
    if (depthDragSlot >= 0)
        proc.mods.setDepth (depthDragSlot, depthAtDragStart + delta);
}

void ModTarget::showMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader (paramLabel (param));
    const auto slots = proc.mods.slotsForTarget (param);
    const int sel = selectedSlot();
    for (int s : slots)
    {
        const int src = proc.mods.slots[(size_t) s].source.load();
        const float d = proc.mods.slots[(size_t) s].depth.load();
        juce::PopupMenu sub;
        sub.addItem (1000 + s, "Edit with ring drag", true, s == sel);
        sub.addItem (2000 + s, "Invert depth");
        sub.addItem (3000 + s, "Remove");
        m.addSubMenu (modSourceName (src) + "   " + (d >= 0 ? "+" : "") + juce::String (juce::roundToInt (d * 100)) + "%", sub, true, nullptr, s == sel);
    }
    if (! slots.empty()) m.addSeparator();
    m.addItem (1, "Reset to default");
    m.addItem (2, "Remove all modulation", ! slots.empty());
    if (isModulatable (param))
        m.addItem (3, "Tip: drag an LFO or macro dial here", false);

    juce::Component::SafePointer<juce::Component> safe (&asComponent());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&asComponent()),
                     [this, safe] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         if (r == 1) gesture (proc.param (param), proc.param (param)->getDefaultValue());
                         else if (r == 2) for (int s : proc.mods.slotsForTarget (param)) proc.mods.remove (s);
                         else if (r >= 3000) proc.mods.remove (r - 3000);
                         else if (r >= 2000) proc.mods.setDepth (r - 2000, -proc.mods.slots[(size_t) (r - 2000)].depth.load());
                         else if (r >= 1000) preferredSlot = r - 1000;
                         safe->repaint();
                     });
}

void ModTarget::drawModRing (juce::Graphics& g, juce::Point<float> c, float r, float a0, float a1, float base, float thick) const
{
    if (dragHover)
    {
        g.setColour (col::accent.withAlpha (0.25f));
        g.drawEllipse (c.x - r - 2, c.y - r - 2, (r + 2) * 2, (r + 2) * 2, 2.0f);
    }
    const auto slots = proc.mods.slotsForTarget (param);
    if (slots.empty()) return;
    const int sel = selectedSlot();
    float rr = r;
    for (int s : slots)
    {
        const int src = proc.mods.slots[(size_t) s].source.load();
        const float d = proc.mods.slots[(size_t) s].depth.load();
        const float to = juce::jlimit (0.0f, 1.0f, base + d);
        strokeArc (g, c, rr, a0 + base * (a1 - a0), a0 + to * (a1 - a0), s == sel ? thick : thick * 0.6f,
                   sourceColour (src).withAlpha (s == sel ? 0.95f : 0.55f));
        rr += thick + 0.5f;
    }
    const float m = modulatedNorm();
    const auto pt = onCircle (c, r, a0 + m * (a1 - a0));
    g.setColour (juce::Colours::white);
    g.fillEllipse (pt.x - 2.2f, pt.y - 2.2f, 4.4f, 4.4f);
}

void ModTarget::drawModBar (juce::Graphics& g, juce::Rectangle<float> bar, float base) const
{
    if (dragHover)
    {
        g.setColour (col::accent.withAlpha (0.3f));
        g.drawRoundedRectangle (bar.expanded (2.0f), 3.0f, 1.5f);
    }
    const auto slots = proc.mods.slotsForTarget (param);
    if (slots.empty()) return;
    const int sel = selectedSlot();
    float y = bar.getBottom() + 2.0f;
    for (int s : slots)
    {
        const int src = proc.mods.slots[(size_t) s].source.load();
        const float d = proc.mods.slots[(size_t) s].depth.load();
        const float to = juce::jlimit (0.0f, 1.0f, base + d);
        const float x0 = bar.getX() + bar.getWidth() * std::min (base, to);
        const float x1 = bar.getX() + bar.getWidth() * std::max (base, to);
        g.setColour (sourceColour (src).withAlpha (s == sel ? 0.95f : 0.5f));
        g.fillRect (x0, y, std::max (1.0f, x1 - x0), 2.0f);
        y += 3.0f;
    }
    const float m = modulatedNorm();
    g.setColour (juce::Colours::white);
    g.fillRect (bar.getX() + bar.getWidth() * m - 1.0f, bar.getY(), 2.0f, bar.getHeight());
}

//==============================================================================
// ModKnob
//==============================================================================
ModKnob::ModKnob (Proc& p, int i, juce::String l, Style s)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox),
      ModTarget (p, i),
      attachment (p.getAPVTS(), paramID (i), *this),
      label (std::move (l)), style (s)
{
    setRotaryParameters (kA0, kA1, true);
    setMouseDragSensitivity (220);
    auto* rp = p.param (i);
    setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
    bipolar = originNorm (rp) > 0.0f;
    setPopupMenuEnabled (false);
}

juce::Rectangle<float> ModKnob::knobBounds() const
{
    auto r = getLocalBounds().toFloat();
    if (style != Style::macro && label.isNotEmpty())
        r.removeFromBottom ((float) kLabelH);
    const float s = std::min (r.getWidth(), r.getHeight());
    return r.withSizeKeepingCentre (s, s).reduced (style == Style::big ? 6.0f : 4.0f);
}

void ModKnob::paint (juce::Graphics& g)
{
    const auto kb = knobBounds();
    const auto c = kb.getCentre();
    const float r = kb.getWidth() * 0.5f;
    const float norm = (float) valueToProportionOfLength (getValue());
    const float origin = originNorm (proc.param (param));
    const float ang = kA0 + norm * (kA1 - kA0);
    const bool enabled = isEnabled();

    if (style == Style::big)
    {
        juce::ColourGradient grad (juce::Colour (0xff23272c), c.x, c.y - r, juce::Colour (0xff0b0c0e), c.x, c.y + r, false);
        g.setGradientFill (grad);
        g.fillEllipse (kb.reduced (r * 0.08f));
        g.setColour (juce::Colour (0xff3a3f46));
        g.drawEllipse (kb.reduced (r * 0.08f), 1.6f);
        strokeArc (g, c, r * 0.92f, kA0 + origin * (kA1 - kA0), ang, 2.5f, col::accent.withAlpha (enabled ? 0.9f : 0.3f));
        const auto p0 = onCircle (c, r * 0.45f, ang), p1 = onCircle (c, r * 0.86f, ang);
        g.setColour (juce::Colour (0xffcfe9ee));
        g.drawLine ({ p0, p1 }, 2.4f);
        drawModRing (g, c, r + 2.5f, kA0, kA1, norm);
    }
    else
    {
        const float ar = r * 0.86f;
        strokeArc (g, c, ar, kA0, kA1, 3.0f, col::track);
        const juce::Colour vc = style == Style::macro ? juce::Colour (0xff8fa0ad) : col::accent;
        strokeArc (g, c, ar, kA0 + origin * (kA1 - kA0), ang, 3.0f, enabled ? vc : vc.withAlpha (0.35f));
        const auto p0 = onCircle (c, ar * 0.25f, ang), p1 = onCircle (c, ar, ang);
        g.setColour (enabled ? juce::Colour (0xffe9f4f6) : col::textFaint);
        g.drawLine ({ p0, p1 }, 2.0f);
        drawModRing (g, c, ar + 4.0f, kA0, kA1, norm, 2.2f);
    }

    if (style != Style::macro && label.isNotEmpty())
    {
        const auto lr = getLocalBounds().removeFromBottom (kLabelH);
        const bool showValue = hovering || isMouseButtonDown();
        g.setColour (showValue ? col::accent : col::textDim);
        g.setFont (font (11.5f));
        g.drawText (showValue ? getTextFromValue (getValue()) : label, lr.expanded (12, 0), juce::Justification::centred, false);
    }
}

void ModKnob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showMenu();
        return;
    }
    const auto kb = knobBounds();
    const bool ringHit = e.position.getDistanceFrom (kb.getCentre()) > kb.getWidth() * 0.5f * 0.9f;
    if ((e.mods.isAltDown() || ringHit) && hasMods())
    {
        depthDragging = beginDepthDrag();
        if (depthDragging) { repaint(); return; }
    }
    juce::Slider::mouseDown (e);
}

void ModKnob::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (depthDragging)
    {
        dragDepth ((float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 160.0f);
        repaint();
        return;
    }
    juce::Slider::mouseDrag (e);
}

void ModKnob::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (depthDragging) { depthDragging = false; repaint(); return; }
    juce::Slider::mouseUp (e);
}

void ModKnob::tick()
{
    const int v = proc.mods.version.load();
    if (v != lastVersion) { lastVersion = v; repaint(); return; }
    if (hasMods())
    {
        const float m = modulatedNorm();
        if (std::abs (m - lastMod) > 0.002f) { lastMod = m; repaint(); }
    }
}

//==============================================================================
// ModSourceHandle
//==============================================================================
ModSourceHandle::ModSourceHandle (Proc& p, int source) : proc (p), src (source)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip ("Drag onto a control to modulate it with " + modSourceName (src));
}

void ModSourceHandle::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float s = std::min (r.getWidth(), r.getHeight()) - 2.0f;
    r = r.withSizeKeepingCentre (s, s);
    const bool assigned = ! proc.mods.slotsForSource (src).empty();
    const float v = src < srcMacro1 ? proc.lfoValue[(size_t) src].load()
                                    : proc.param (macro1 + (src - srcMacro1))->getValue();

    g.setColour (juce::Colour (0xff2a2e34));
    g.fillEllipse (r);
    juce::Path pie;
    pie.addPieSegment (r.reduced (1.5f), 0.0f, juce::MathConstants<float>::twoPi * juce::jlimit (0.0f, 1.0f, v), 0.0f);
    g.setColour (assigned ? (src >= srcMacro1 ? col::macroMod : col::accent) : juce::Colour (0xff8a949e));
    g.fillPath (pie);
    g.setColour (assigned ? col::accent.withAlpha (0.6f) : col::border);
    g.drawEllipse (r, 1.0f);
}

void ModSourceHandle::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 3) return;
    if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragging = true;
        auto img = createComponentSnapshot (getLocalBounds(), true, 2.0f);
        c->startDragging ("mod:" + juce::String (src), this, juce::ScaledImage (img, 2.0));
    }
}

void ModSourceHandle::tick()
{
    const float v = src < srcMacro1 ? proc.lfoValue[(size_t) src].load()
                                    : proc.param (macro1 + (src - srcMacro1))->getValue();
    if (std::abs (v - last) > 0.004f) { last = v; repaint(); }
}

//==============================================================================
// ValueReadout
//==============================================================================
ValueReadout::ValueReadout (Proc& p, int i, juce::String cap, std::function<juce::String (float)> f)
    : ModTarget (p, i),
      attach (*p.param (i), [this] (float) { repaint(); }),
      caption (std::move (cap)), format (std::move (f))
{
    attach.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void ValueReadout::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    auto* p = proc.param (param);
    const float real = p->convertFrom0to1 (p->getValue());
    g.setColour (col::text);
    g.setFont (mono (14.5f, true));
    g.drawText (format (real), r.removeFromTop (r.getHeight() / 2 + 2), juce::Justification::centredBottom, false);

    auto capR = r.withTrimmedTop (1);
    g.setFont (font (11.5f));
    const int tw = juce::GlyphArrangement::getStringWidthInt (font (11.5f), caption);
    if (hasMods())
    {
        g.setColour (col::accent);
        g.fillRect ((float) (capR.getCentreX() - tw / 2 - 7), (float) capR.getY() + 2.0f, 1.5f, 10.0f);
    }
    g.setColour (col::textDim);
    g.drawText (caption, capR, juce::Justification::centredTop, false);

    if (hasMods() || dragHover)
        drawModBar (g, juce::Rectangle<float> ((float) getWidth() * 0.2f, (float) getHeight() - 4.0f, (float) getWidth() * 0.6f, 1.0f),
                    p->getValue());
}

void ValueReadout::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    if (e.mods.isAltDown() && hasMods()) { depthDragging = beginDepthDrag(); return; }
    dragStartNorm = proc.param (param)->getValue();
    attach.beginGesture();
}

void ValueReadout::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const float scale = e.mods.isShiftDown() ? 1200.0f : 220.0f;
    if (depthDragging) { dragDepth ((float) -e.getDistanceFromDragStartY() / 160.0f); repaint(); return; }
    auto* p = proc.param (param);
    const float n = juce::jlimit (0.0f, 1.0f, dragStartNorm - (float) e.getDistanceFromDragStartY() / scale);
    attach.setValueAsPartOfGesture (p->convertFrom0to1 (n));
}

void ValueReadout::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (depthDragging) { depthDragging = false; return; }
    attach.endGesture();
}

void ValueReadout::mouseDoubleClick (const juce::MouseEvent&)
{
    auto* p = proc.param (param);
    attach.setValueAsCompleteGesture (p->convertFrom0to1 (p->getDefaultValue()));
}

void ValueReadout::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    auto* p = proc.param (param);
    const float n = juce::jlimit (0.0f, 1.0f, p->getValue() + (w.deltaY > 0 ? 1.0f : -1.0f) * (1.0f / 100.0f));
    attach.setValueAsCompleteGesture (p->convertFrom0to1 (n));
}

void ValueReadout::tick()
{
    const int v = proc.mods.version.load();
    if (v != lastVersion) { lastVersion = v; repaint(); return; }
    if (hasMods())
    {
        const float m = modulatedNorm();
        if (std::abs (m - lastMod) > 0.002f) { lastMod = m; repaint(); }
    }
}

//==============================================================================
// MiniSlider
//==============================================================================
MiniSlider::MiniSlider (Proc& p, int i, juce::String cap)
    : ModTarget (p, i), attach (*p.param (i), [this] (float) { repaint(); }), caption (std::move (cap))
{
    attach.sendInitialUpdate();
}

juce::Rectangle<float> MiniSlider::barBounds() const
{
    auto r = getLocalBounds().toFloat();
    if (caption.isNotEmpty())
        r.removeFromBottom (16.0f);
    return r.withSizeKeepingCentre (r.getWidth() - 4.0f, 7.0f);
}

void MiniSlider::paint (juce::Graphics& g)
{
    const auto bar = barBounds();
    auto* p = proc.param (param);
    const float n = p->getValue();
    const float o = originNorm (p);
    g.setColour (juce::Colour (0xff3a3f46));
    g.fillRoundedRectangle (bar, bar.getHeight() * 0.5f);
    const float x0 = bar.getX() + bar.getWidth() * std::min (o, n);
    const float x1 = bar.getX() + bar.getWidth() * std::max (o, n);
    g.setColour (isEnabled() ? col::accent : col::accentDim.withAlpha (0.4f));
    g.fillRoundedRectangle (juce::Rectangle<float> (x0, bar.getY(), std::max (bar.getHeight(), x1 - x0), bar.getHeight()), bar.getHeight() * 0.5f);

    if (marker)
    {
        const float mx = bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, marker());
        g.setColour (juce::Colour (0xffc9d2da));
        g.fillRect (mx - 0.75f, bar.getY() - 2.0f, 1.5f, bar.getHeight() + 4.0f);
    }

    drawModBar (g, bar, n);

    if (caption.isNotEmpty())
    {
        const bool showValue = hovering || isMouseButtonDown();
        g.setColour (showValue ? col::accent : col::textDim);
        g.setFont (font (11.5f));
        g.drawText (showValue ? p->getCurrentValueAsText() : caption, getLocalBounds().removeFromBottom (16).expanded (10, 0),
                    juce::Justification::centred, false);
    }
}

void MiniSlider::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    if (e.mods.isAltDown() && hasMods()) { depthDragging = beginDepthDrag(); return; }
    attach.beginGesture();
    const auto bar = barBounds();
    auto* p = proc.param (param);
    dragStartNorm = juce::jlimit (0.0f, 1.0f, (e.position.x - bar.getX()) / bar.getWidth());
    attach.setValueAsPartOfGesture (p->convertFrom0to1 (dragStartNorm));
}

void MiniSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const auto bar = barBounds();
    if (depthDragging) { dragDepth ((float) e.getDistanceFromDragStartX() / bar.getWidth()); repaint(); return; }
    const float scale = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const float n = juce::jlimit (0.0f, 1.0f, dragStartNorm + scale * (float) e.getDistanceFromDragStartX() / bar.getWidth());
    attach.setValueAsPartOfGesture (proc.param (param)->convertFrom0to1 (n));
}

void MiniSlider::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (depthDragging) { depthDragging = false; return; }
    attach.endGesture();
}

void MiniSlider::mouseDoubleClick (const juce::MouseEvent&)
{
    auto* p = proc.param (param);
    attach.setValueAsCompleteGesture (p->convertFrom0to1 (p->getDefaultValue()));
}

void MiniSlider::tick()
{
    const int v = proc.mods.version.load();
    if (v != lastVersion) { lastVersion = v; repaint(); return; }
    if (hasMods())
    {
        const float m = modulatedNorm();
        if (std::abs (m - lastMod) > 0.002f) { lastMod = m; repaint(); }
    }
}

//==============================================================================
// Toggles
//==============================================================================
PowerDot::PowerDot (Proc& p, int i)
    : attach (*p.param (i), [this] (float v) { on = v > 0.5f; repaint(); if (onChange) onChange(); })
{
    attach.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PowerDot::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float s = std::min (r.getWidth(), r.getHeight()) - 2.0f;
    r = r.withSizeKeepingCentre (s, s);
    if (on)
    {
        g.setColour (col::accent.withAlpha (0.18f));
        g.fillEllipse (r.expanded (2.0f));
        g.setColour (col::accent);
        g.fillEllipse (r);
    }
    else
    {
        g.setColour (juce::Colour (0xff2b2f35));
        g.fillEllipse (r);
        g.setColour (juce::Colour (0xff3d424a));
        g.drawEllipse (r.reduced (0.5f), 1.0f);
    }
}

void PowerDot::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()))
        attach.setValueAsCompleteGesture (on ? 0.0f : 1.0f);
}

PillSwitch::PillSwitch (Proc& p, int i) : attach (*p.param (i), [this] (float v) { on = v > 0.5f; repaint(); })
{
    attach.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PillSwitch::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().withSizeKeepingCentre (18.0f, std::min ((float) getHeight(), 36.0f));
    g.setColour (on ? col::accentDim : juce::Colour (0xff2b2f35));
    g.fillRoundedRectangle (r, 9.0f);
    auto knob = juce::Rectangle<float> (r.getX() + 2.0f, on ? r.getY() + 2.0f : r.getBottom() - 16.0f, 14.0f, 14.0f);
    g.setColour (on ? juce::Colours::white : juce::Colour (0xff6b727b));
    g.fillEllipse (knob);
}

void PillSwitch::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()))
        attach.setValueAsCompleteGesture (on ? 0.0f : 1.0f);
}

PolarityButtons::PolarityButtons (Proc& p, int i) : attach (*p.param (i), [this] (float v) { negative = v > 0.5f; repaint(); })
{
    attach.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PolarityButtons::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (col::well);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    auto top = r.removeFromTop (r.getHeight() * 0.5f);
    g.drawHorizontalLine ((int) top.getBottom(), r.getX(), r.getRight());
    g.setFont (font (15.0f, true));
    g.setColour (! negative ? col::accent : col::textFaint);
    g.drawText ("+", top, juce::Justification::centred);
    g.setColour (negative ? col::accent : col::textFaint);
    g.drawText (juce::String::fromUTF8 ("\xe2\x80\x93"), r, juce::Justification::centred);
}

void PolarityButtons::mouseUp (const juce::MouseEvent& e)
{
    attach.setValueAsCompleteGesture (e.position.y > (float) getHeight() * 0.5f ? 1.0f : 0.0f);
}

//==============================================================================
// Segmented
//==============================================================================
Segmented::Segmented (juce::StringArray o, bool v) : options (std::move (o)), vertical (v)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Segmented::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (0xff1e2125));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    const int n = options.size();
    for (int i = 0; i < n; ++i)
    {
        auto cell = vertical ? juce::Rectangle<float> (r.getX(), r.getY() + r.getHeight() * i / n, r.getWidth(), r.getHeight() / n)
                             : juce::Rectangle<float> (r.getX() + r.getWidth() * i / n, r.getY(), r.getWidth() / n, r.getHeight());
        if (i == selected)
        {
            g.setColour (juce::Colour (0xff272b31));
            g.fillRoundedRectangle (cell.reduced (1.5f), 5.0f);
        }
        if (i > 0)
        {
            g.setColour (col::border);
            if (vertical) g.drawHorizontalLine ((int) cell.getY(), cell.getX() + 3, cell.getRight() - 3);
            else          g.drawVerticalLine ((int) cell.getX(), cell.getY() + 3, cell.getBottom() - 3);
        }
        g.setColour (i == selected ? col::accent : col::textFaint);
        g.setFont (font (fontSize));
        g.drawText (options[i], cell, juce::Justification::centred, false);
    }
}

void Segmented::mouseUp (const juce::MouseEvent& e)
{
    const int n = options.size();
    if (n == 0) return;
    const int i = vertical ? (int) (e.position.y / (float) getHeight() * n) : (int) (e.position.x / (float) getWidth() * n);
    setSelected (juce::jlimit (0, n - 1, i));
}

void Segmented::setSelected (int i, bool notify)
{
    if (i == selected) return;
    selected = i;
    repaint();
    if (notify && onChange) onChange (i);
}

//==============================================================================
// ChoiceStepper / ChoiceBox
//==============================================================================
namespace
{
    int choiceCount (juce::RangedAudioParameter* p)
    {
        const auto& r = p->getNormalisableRange();
        return juce::roundToInt (r.end - r.start) + 1;
    }
    int choiceIndex (juce::RangedAudioParameter* p, float real)
    {
        return juce::roundToInt (real - p->getNormalisableRange().start);
    }
}

ChoiceStepper::ChoiceStepper (Proc& p, int i)
    : attach (*p.param (i), [this, &p, i] (float v) { index = choiceIndex (p.param (i), v); repaint(); if (onChange) onChange(); })
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.param (i)))
        names = c->choices;
    attach.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ChoiceStepper::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::well);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    auto top = r.removeFromTop (r.getHeight() * 0.5f);
    g.drawHorizontalLine ((int) top.getBottom(), r.getX(), r.getRight());
    g.drawVerticalLine ((int) r.getCentreX(), r.getY(), r.getBottom());

    const auto mouse = getMouseXYRelative().toFloat();
    const bool over = isMouseOver();
    g.setColour (col::text);
    g.setFont (font (12.0f));
    g.drawText (names[index], top.reduced (7.0f, 0.0f), juce::Justification::centredLeft, true);
    juce::Path chev;
    const float cx = top.getRight() - 11.0f, cy = top.getCentreY();
    chev.startNewSubPath (cx - 4, cy - 2); chev.lineTo (cx, cy + 2); chev.lineTo (cx + 4, cy - 2);
    g.setColour (col::textDim);
    g.strokePath (chev, juce::PathStrokeType (1.2f));

    auto left = r.withWidth (r.getWidth() * 0.5f), right = left.withX (r.getCentreX());
    g.setColour (over && left.contains (mouse) ? col::accent : col::textDim);
    g.drawText ("<", left, juce::Justification::centred);
    g.setColour (over && right.contains (mouse) ? col::accent : col::textDim);
    g.drawText (">", right, juce::Justification::centred);
}

void ChoiceStepper::step (int d)
{
    const int n = names.size();
    if (n == 0) return;
    attach.setValueAsCompleteGesture ((float) (((index + d) % n + n) % n));
}

void ChoiceStepper::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    if (e.position.y < (float) getHeight() * 0.5f)
    {
        juce::PopupMenu m;
        for (int i = 0; i < names.size(); ++i)
            m.addItem (i + 1, names[i], true, i == index);
        juce::Component::SafePointer<ChoiceStepper> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                         [safe] (int r) { if (safe != nullptr && r > 0) safe->attach.setValueAsCompleteGesture ((float) (r - 1)); });
    }
    else
    {
        step (e.position.x < (float) getWidth() * 0.5f ? -1 : 1);
    }
}

ChoiceBox::ChoiceBox (Proc& p, int i, juce::StringArray display)
    : attach (*p.param (i), [this, &p, i] (float v) { index = choiceIndex (p.param (i), v); repaint(); })
{
    auto* rp = p.param (i);
    numChoices = choiceCount (rp);
    start = rp->getNormalisableRange().start;
    names = display;
    if (names.isEmpty())
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (rp)) names = c->choices;
        else for (int k = 0; k < numChoices; ++k) names.add (juce::String ((int) rp->getNormalisableRange().start + k));
    }
    attach.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ChoiceBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    if (drawBox)
    {
        g.setColour (col::well);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (col::border);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }
    g.setColour (col::accent);
    g.setFont (font (fontSize));
    g.drawText (names[index], r, juce::Justification::centred, false);
}

void ChoiceBox::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    juce::PopupMenu m;
    for (int i = 0; i < numChoices; ++i)
        m.addItem (i + 1, names[i], true, i == index);
    juce::Component::SafePointer<ChoiceBox> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                     [safe] (int r)
                     {
                         if (safe == nullptr || r <= 0) return;
                         safe->attach.setValueAsCompleteGesture ((float) (r - 1) + safe->start);
                     });
}

void ChoiceBox::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const int next = juce::jlimit (0, numChoices - 1, index + (w.deltaY > 0 ? 1 : -1));
    attach.setValueAsCompleteGesture ((float) next + start);
}

//==============================================================================
// RateBox
//==============================================================================
RateBox::RateBox (Proc& p, int hz, int sync, int div, int retrigParam)
    : ModTarget (p, hz), syncP (sync), divP (div), retrigP (retrigParam)
{
}

RateBox::~RateBox() = default;

bool RateBox::synced() const { return proc.param (syncP)->getValue() > 0.5f; }
bool RateBox::retrig() const { return proc.param (retrigP)->getValue() > 0.5f; }

void RateBox::resized()
{
    auto r = getLocalBounds();
    auto icons = r.removeFromLeft (28);
    syncIcon = icons.removeFromTop (icons.getHeight() / 2);
    retrigIcon = icons;
    valueArea = r;
}

void RateBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (0xff1e2125));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    g.drawVerticalLine (syncIcon.getRight(), r.getY() + 1, r.getBottom() - 1);
    g.setColour (col::well);
    g.fillRoundedRectangle (valueArea.toFloat().reduced (1.5f), 4.0f);

    // Hz (pie clock) or tempo (note) icon
    const auto sc = syncIcon.toFloat().getCentre();
    g.setColour (col::accent);
    if (! synced())
    {
        juce::Path pie;
        pie.addPieSegment (juce::Rectangle<float> (14, 14).withCentre (sc), 0.0f, juce::MathConstants<float>::pi * 1.5f, 0.0f);
        g.fillPath (pie);
    }
    else
    {
        g.fillEllipse (sc.x - 5.0f, sc.y + 1.0f, 7.0f, 5.5f);
        g.fillRect (sc.x + 0.8f, sc.y - 7.0f, 1.6f, 10.5f);
    }
    // retrigger pill
    const auto rc = retrigIcon.toFloat().getCentre();
    auto pill = juce::Rectangle<float> (14.0f, 8.0f).withCentre (rc);
    if (retrig()) { g.setColour (col::accent); g.fillRoundedRectangle (pill, 4.0f); }
    else          { g.setColour (col::accent); g.drawRoundedRectangle (pill, 4.0f, 1.6f); }

    // value
    auto va = valueArea.toFloat();
    juce::String text;
    if (synced())
    {
        auto* d = proc.param (divP);
        text = d->getCurrentValueAsText();
    }
    else
    {
        auto* hz = proc.param (param);
        text = juce::String (hz->convertFrom0to1 (hz->getValue()), 2);
    }
    g.setColour (col::accent);
    g.setFont (mono (15.0f, true));
    g.drawText (text, va.withTrimmedBottom (va.getHeight() * 0.38f), juce::Justification::centredBottom, false);
    g.setColour (col::textDim);
    g.setFont (font (11.0f));
    g.drawText (synced() ? "TEMPO" : "HERTZ", va.withTrimmedTop (va.getHeight() * 0.64f), juce::Justification::centredTop, false);

    if (hasMods() && ! synced())
    {
        g.setColour (col::accent);
        g.fillRect (va.getX() + 6.0f, va.getY() + va.getHeight() * 0.28f, 1.5f, 11.0f);
    }
    if (dragHover)
    {
        g.setColour (col::accent.withAlpha (0.4f));
        g.drawRoundedRectangle (va.reduced (1.0f), 4.0f, 1.5f);
    }
}

void RateBox::mouseDown (const juce::MouseEvent& e)
{
    dragMode = 0;
    if (e.mods.isPopupMenu())
    {
        if (! synced()) showMenu();
        return;
    }
    const auto pos = e.getPosition();
    if (syncIcon.contains (pos)) { gesture (proc.param (syncP), synced() ? 0.0f : 1.0f); repaint(); return; }
    if (retrigIcon.contains (pos)) { gesture (proc.param (retrigP), retrig() ? 0.0f : 1.0f); repaint(); return; }

    if (e.mods.isAltDown() && hasMods() && ! synced())
    {
        dragMode = beginDepthDrag() ? 2 : 0;
        return;
    }
    dragMode = 1;
    auto* p = proc.param (synced() ? divP : param);
    dragStart = p->getValue();
    p->beginChangeGesture();
}

void RateBox::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMode == 2) { dragDepth ((float) -e.getDistanceFromDragStartY() / 160.0f); repaint(); return; }
    if (dragMode != 1) return;
    auto* p = proc.param (synced() ? divP : param);
    float n;
    if (synced())
    {
        const int count = choiceCount (p);
        const float stepN = 1.0f / (float) (count - 1);
        n = dragStart + stepN * (float) (int) (-e.getDistanceFromDragStartY() / 10);
    }
    else
    {
        n = dragStart - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 1500.0f : 300.0f);
    }
    p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, n));
    repaint();
}

void RateBox::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == 1)
        proc.param (synced() ? divP : param)->endChangeGesture();
    dragMode = 0;
}

void RateBox::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! valueArea.contains (e.getPosition())) return;
    auto* p = proc.param (synced() ? divP : param);
    gesture (p, p->getDefaultValue());
    repaint();
}

void RateBox::tick()
{
    const float sig = proc.param (param)->getValue() + proc.param (syncP)->getValue() * 3.0f
                      + proc.param (divP)->getValue() * 7.0f + proc.param (retrigP)->getValue() * 13.0f;
    const int v = proc.mods.version.load();
    if (std::abs (sig - lastShown) > 1.0e-5f || v != lastVersion)
    {
        lastShown = sig;
        lastVersion = v;
        repaint();
    }
}

//==============================================================================
// XYPad
//==============================================================================
XYPad::XYPad (Proc& p, int x, int y) : proc (p), xP (x), yP (y)
{
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

void XYPad::paint (juce::Graphics& g)
{
    auto r = padArea();
    g.setColour (col::well);
    g.fillRoundedRectangle (r, 5.0f);
    if (background)
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (r.toNearestInt());
        background (g, r);
    }
    const float xn = proc.displayNorm[(size_t) xP].load(), yn = proc.displayNorm[(size_t) yP].load();
    const float bx = proc.param (xP)->getValue(), by = proc.param (yP)->getValue();
    const juce::Point<float> pt (r.getX() + r.getWidth() * bx, r.getBottom() - r.getHeight() * by);
    const juce::Point<float> mpt (r.getX() + r.getWidth() * xn, r.getBottom() - r.getHeight() * yn);

    if (drawCrosshair)
    {
        g.setColour (juce::Colour (0xff2e3238));
        g.drawVerticalLine ((int) r.getCentreX(), r.getY(), r.getBottom());
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());
    }
    if (mpt.getDistanceFrom (pt) > 1.0f)
    {
        g.setColour (col::accent.withAlpha (0.5f));
        g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre (mpt));
    }
    g.setColour (juce::Colour (0xff1d4a52));
    g.fillEllipse (juce::Rectangle<float> (20, 20).withCentre (pt));
    g.setColour (col::accentDim);
    g.drawEllipse (juce::Rectangle<float> (20, 20).withCentre (pt), 1.5f);
    g.setColour (col::accent);
    g.drawEllipse (juce::Rectangle<float> (9, 9).withCentre (pt), 1.6f);
    g.setColour (col::border);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
}

void XYPad::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    proc.param (xP)->beginChangeGesture();
    proc.param (yP)->beginChangeGesture();
    mouseDrag (e);
}

void XYPad::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const auto r = padArea();
    proc.param (xP)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth()));
    proc.param (yP)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight()));
    repaint();
}

void XYPad::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    proc.param (xP)->endChangeGesture();
    proc.param (yP)->endChangeGesture();
}

void XYPad::mouseDoubleClick (const juce::MouseEvent&)
{
    gesture (proc.param (xP), proc.param (xP)->getDefaultValue());
    gesture (proc.param (yP), proc.param (yP)->getDefaultValue());
    repaint();
}

void XYPad::tick()
{
    const float x = proc.displayNorm[(size_t) xP].load() + proc.param (xP)->getValue();
    const float y = proc.displayNorm[(size_t) yP].load() + proc.param (yP)->getValue();
    const int v = proc.stateVersion.load();
    if (std::abs (x - lastX) > 0.001f || std::abs (y - lastY) > 0.001f || v != lastVersion)
    {
        lastX = x; lastY = y; lastVersion = v;
        repaint();
    }
}
}
