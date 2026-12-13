#include "Header.h"
#include "../Presets/PresetManager.h"

namespace cw::ui
{
//==============================================================================
PowerButton::PowerButton (Proc& p)
    : attach (*p.param (bypass), [this] (float v) { bypassed = v > 0.5f; repaint(); })
{
    attach.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PowerButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    const auto c = r.getCentre();
    const float rad = std::min (r.getWidth(), r.getHeight()) * 0.42f;
    juce::Path arc;
    arc.addCentredArc (c.x, c.y + 1.0f, rad, rad, 0.0f, 0.7f, juce::MathConstants<float>::twoPi - 0.7f, true);
    const auto colr = bypassed ? col::textFaint : juce::Colour (0xffb9c2cb);
    g.setColour (colr);
    g.strokePath (arc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine (c.x, c.y - rad - 1.0f, c.x, c.y + 1.0f, 2.2f);
    if (! bypassed)
    {
        g.setColour (col::accent);
        g.fillEllipse (c.x + rad * 0.55f, r.getY() - 3.0f, 4.5f, 4.5f);
    }
}

void PowerButton::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()))
        attach.setValueAsCompleteGesture (bypassed ? 0.0f : 1.0f);
}

//==============================================================================
void GearButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    const auto c = r.getCentre();
    const float ro = std::min (r.getWidth(), r.getHeight()) * 0.48f, ri = ro * 0.72f;
    juce::Path gear;
    constexpr int teeth = 8;
    for (int i = 0; i < teeth * 4; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / (teeth * 4);
        const float rr = (i % 4 == 1 || i % 4 == 2) ? ro : ri;
        const juce::Point<float> p (c.x + rr * std::sin (a), c.y - rr * std::cos (a));
        if (i == 0) gear.startNewSubPath (p); else gear.lineTo (p);
    }
    gear.closeSubPath();
    gear.addEllipse (c.x - ro * 0.32f, c.y - ro * 0.32f, ro * 0.64f, ro * 0.64f);
    gear.setUsingNonZeroWinding (false);
    g.setColour (isMouseOver() ? col::text : juce::Colour (0xffb9c2cb));
    g.fillPath (gear);
}

//==============================================================================
PresetBar::PresetBar (Proc& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PresetBar::resized()
{
    auto r = getLocalBounds();
    dice = r.removeFromLeft (22);
    prev = r.removeFromLeft (22);
    more = r.removeFromRight (18);
    next = r.removeFromRight (22);
    name = r;
}

void PresetBar::paint (juce::Graphics& g)
{
    const auto mouse = getMouseXYRelative();
    const bool over = isMouseOver();
    auto hl = [&] (juce::Rectangle<int> a) { return over && a.contains (mouse) ? col::accent : col::textDim; };

    // dice
    auto d = dice.toFloat().withSizeKeepingCentre (13.0f, 13.0f);
    g.setColour (hl (dice));
    g.drawRoundedRectangle (d, 2.5f, 1.2f);
    g.fillEllipse (d.getX() + 2.8f, d.getY() + 2.8f, 2.4f, 2.4f);
    g.fillEllipse (d.getCentreX() - 1.2f, d.getCentreY() - 1.2f, 2.4f, 2.4f);
    g.fillEllipse (d.getRight() - 5.2f, d.getBottom() - 5.2f, 2.4f, 2.4f);

    g.setFont (font (14.0f));
    g.setColour (hl (prev));
    g.drawText ("<", prev, juce::Justification::centred);
    g.setColour (hl (next));
    g.drawText (">", next, juce::Justification::centred);
    g.setColour (over && name.contains (mouse) ? juce::Colours::white : col::text);
    g.setFont (font (15.0f));
    g.drawText (shownName.isEmpty() ? juce::String ("PRESETS") : shownName, name, juce::Justification::centred, true);

    g.setColour (hl (more));
    const auto mc = more.toFloat().getCentre();
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (mc.x - 1.2f, mc.y + (float) i * 4.5f - 1.2f, 2.4f, 2.4f);
}

void PresetBar::mouseUp (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    auto& pm = proc.getPresets();
    if (dice.contains (p))      pm.random();
    else if (prev.contains (p)) pm.previous();
    else if (next.contains (p)) pm.next();
    else if (name.contains (p)) showPresetList();
    else if (more.contains (p)) showMoreMenu();
    tick();
}

void PresetBar::showPresetList()
{
    auto& pm = proc.getPresets();
    pm.rescan();
    juce::PopupMenu m, user;
    m.addSectionHeader ("Factory");
    for (int i = 0; i < pm.size(); ++i)
    {
        if (pm.isFactory (i)) m.addItem (i + 1, pm.nameAt (i), true, pm.nameAt (i) == proc.presetName);
        else user.addItem (i + 1, pm.nameAt (i), true, pm.nameAt (i) == proc.presetName);
    }
    if (user.getNumItems() > 0)
    {
        m.addSeparator();
        m.addSectionHeader ("User");
        for (juce::PopupMenu::MenuItemIterator it (user); it.next();)
            m.addItem (it.getItem());
    }
    juce::Component::SafePointer<PresetBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                     [safe] (int r) { if (safe != nullptr && r > 0) { safe->proc.getPresets().load (r - 1); safe->tick(); } });
}

void PresetBar::showMoreMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Save preset as...");
    m.addItem (2, "Initialise");
    m.addSeparator();
    m.addItem (3, "Open preset folder");
    m.addItem (4, "Rescan presets");
    juce::Component::SafePointer<PresetBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                     [safe] (int r)
                     {
                         if (safe == nullptr) return;
                         auto& pm = safe->proc.getPresets();
                         switch (r)
                         {
                             case 1: safe->saveAs(); break;
                             case 2: pm.load (0); break;
                             case 3: PresetManager::userFolder().createDirectory(); PresetManager::userFolder().startAsProcess(); break;
                             case 4: pm.rescan(); break;
                             default: break;
                         }
                         safe->tick();
                     });
}

void PresetBar::saveAs()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name your preset:", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.presetName == "Init" ? juce::String ("My Preset") : proc.presetName);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<PresetBar> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
    {
        if (safe != nullptr && r == 1)
        {
            safe->proc.getPresets().saveUser (w->getTextEditorContents ("name"));
            safe->tick();
        }
    }), true);
}

void PresetBar::tick()
{
    if (proc.presetName != shownName)
    {
        shownName = proc.presetName;
        repaint();
    }
}

//==============================================================================
OutputMeter::OutputMeter (Proc& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

void OutputMeter::paint (juce::Graphics& g)
{
    const auto bars = barArea();
    const float h = 4.5f;
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (bars.getX(), bars.getCentreY() - h - 1.5f + (float) c * (h + 3.0f), bars.getWidth(), h);
        g.setColour (juce::Colour (0xff2f343a));
        g.fillRoundedRectangle (bar, 2.0f);
        const float db = juce::Decibels::gainToDecibels (level[(size_t) c], -60.0f);
        const float n = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
        g.setColour (db > 0.0f ? juce::Colour (0xffff6b6b) : col::accent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * n), 2.0f);
    }
    // 0 dB tick and the output gain triangle
    const float zero = bars.getX() + bars.getWidth() * (60.0f / 66.0f);
    g.setColour (col::textFaint);
    g.fillRect (zero, bars.getCentreY() - 7.0f, 1.0f, 14.0f);

    const float gn = proc.param (outGain)->getValue();
    const float tx = bars.getX() + bars.getWidth() * gn;
    juce::Path tri;
    const float ty = (float) getHeight() - 8.0f;
    tri.addTriangle (tx - 4.0f, ty + 6.0f, tx + 4.0f, ty + 6.0f, tx, ty);
    g.setColour (juce::Colour (0xffc9d2da));
    g.fillPath (tri);
}

void OutputMeter::mouseDown (const juce::MouseEvent& e)
{
    proc.param (outGain)->beginChangeGesture();
    mouseDrag (e);
}

void OutputMeter::mouseDrag (const juce::MouseEvent& e)
{
    const auto bars = barArea();
    proc.param (outGain)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (e.position.x - bars.getX()) / bars.getWidth()));
    repaint();
}

void OutputMeter::mouseUp (const juce::MouseEvent&) { proc.param (outGain)->endChangeGesture(); }

void OutputMeter::mouseDoubleClick (const juce::MouseEvent&)
{
    auto* p = proc.param (outGain);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getDefaultValue());
    p->endChangeGesture();
}

void OutputMeter::tick()
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float pk = proc.outPeak[(size_t) c].exchange (0.0f);
        const float nl = std::max (pk, level[(size_t) c] * 0.86f);
        if (std::abs (nl - level[(size_t) c]) > 1.0e-4f) changed = true;
        level[(size_t) c] = nl;
    }
    const float gn = proc.param (outGain)->getValue();
    if (gn != lastGain) { lastGain = gn; changed = true; }
    if (changed) repaint();
}

//==============================================================================
MacroCell::MacroCell (Proc& p, int i)
    : proc (p), index (i),
      knob (p, macro1 + i, {}, ModKnob::Style::macro),
      handle (p, srcMacro1 + i)
{
    addAndMakeVisible (knob);
    addAndMakeVisible (name);
    addAndMakeVisible (handle);
    name.setFont (font (12.5f));
    name.setJustificationType (juce::Justification::centredLeft);
    name.setEditable (false, true, false);
    name.setTooltip ("Double-click to rename");
    name.setColour (juce::Label::textWhenEditingColourId, col::text);
    name.onTextChange = [this]
    {
        auto t = name.getText().trim();
        if (t.isEmpty()) t = "Macro " + juce::String (index + 1);
        proc.macroNames.set (index, t.substring (0, 16));
        refreshName();
    };
    refreshName();
}

void MacroCell::resized()
{
    auto r = getLocalBounds();
    knob.setBounds (r.removeFromLeft (46).withSizeKeepingCentre (46, 46));
    r.removeFromLeft (4);
    name.setBounds (r.removeFromTop (r.getHeight() / 2).withTrimmedTop (4));
    handle.setBounds (r.getX() + 3, r.getY() + 2, 15, 15);
}

void MacroCell::refreshName()
{
    name.setText (proc.macroNames[index], juce::dontSendNotification);
    const bool assigned = ! proc.mods.slotsForSource (srcMacro1 + index).empty();
    name.setColour (juce::Label::textColourId, assigned ? col::accent : col::textDim);
}

void MacroCell::tick()
{
    const int v = proc.mods.version.load() + proc.stateVersion.load() * 7919;
    if (v != lastVersion) { lastVersion = v; refreshName(); }
}

//==============================================================================
Header::Header (Proc& p) : proc (p), power (p), presets (p), meter (p)
{
    addAndMakeVisible (power);
    addAndMakeVisible (gear);
    addAndMakeVisible (pageSwitch);
    addAndMakeVisible (presets);
    addAndMakeVisible (meter);
    for (int m = 0; m < kNumMacros; ++m)
    {
        macros[(size_t) m] = std::make_unique<MacroCell> (p, m);
        addAndMakeVisible (*macros[(size_t) m]);
    }
    pageSwitch.fontSize = 12.0f;
}

void Header::refresh()
{
    for (auto& m : macros) m->refreshName();
    presets.tick();
}

void Header::resized()
{
    power.setBounds (10, 8, 30, 30);
    gear.setBounds (44, 9, 28, 28);
    pageSwitch.setBounds (12, 50, 112, 24);
    presets.setBounds (190, 50, 220, 24);
    meter.setBounds (466, 48, 124, 26);
    for (int m = 0; m < kNumMacros; ++m)
        macros[(size_t) m]->setBounds (12 + m * 147, 88, 140, 52);
}

void Header::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanel (g, r, 10.0f, juce::Colour (0xff1a1d21));
    g.setColour (col::border);
    g.fillRect (1.0f, 82.0f, r.getWidth() - 2.0f, 1.0f);

    // Title: outlined glyph path with a cyan glow
    {
        juce::GlyphArrangement ga;
        auto f = font (30.0f, true).withExtraKerningFactor (0.06f);
        ga.addLineOfText (f, "COMBWARP", 0.0f, 0.0f);
        juce::Path text;
        ga.createPath (text);
        const auto tb = text.getBounds();
        text.applyTransform (juce::AffineTransform::translation (r.getCentreX() - tb.getCentreX(), 25.0f - tb.getCentreY()));
        juce::DropShadow (col::accent.withAlpha (0.55f), 12, {}).drawForPath (g, text);
        juce::ColourGradient grad (juce::Colour (0xffbff6fb), 0.0f, 12.0f, juce::Colour (0xff57cfe0), 0.0f, 38.0f, false);
        g.setGradientFill (grad);
        g.fillPath (text);
    }

    // Emblem: a ring crossed by comb teeth
    {
        const juce::Point<float> c (r.getRight() - 30.0f, 24.0f);
        g.setColour (juce::Colour (0xffb9c2cb));
        g.drawEllipse (c.x - 11.0f, c.y - 11.0f, 22.0f, 22.0f, 1.6f);
        for (int i = -2; i <= 2; ++i)
        {
            const float x = c.x + (float) i * 4.0f;
            const float hgt = 7.0f - (float) std::abs (i) * 1.5f;
            g.fillRoundedRectangle (x - 0.9f, c.y - hgt, 1.8f, hgt * 2.0f, 0.9f);
        }
    }
}
}
