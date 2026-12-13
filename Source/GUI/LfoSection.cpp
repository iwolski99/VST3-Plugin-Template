#include "LfoSection.h"

namespace cw::ui
{
//==============================================================================
LfoEditor::LfoEditor (Proc& p, int l) : proc (p), lfo (l)
{
    setTooltip ("Drag points; drag the small dots to bend. Double-click: add/remove a point. Shift: snap. Right-click: shapes.");
}

juce::Point<float> LfoEditor::toScreen (float x, float y) const
{
    const auto a = area();
    return { a.getX() + x * a.getWidth(), a.getBottom() - y * a.getHeight() };
}

juce::Point<float> LfoEditor::handlePos (size_t i) const
{
    const auto& pts = proc.lfoShapes[(size_t) lfo].points;
    const auto& a = pts[i - 1];
    const auto& b = pts[i];
    const float y = a.y + (b.y - a.y) * LfoShape::warp (0.5f, b.curve);
    return toScreen ((a.x + b.x) * 0.5f, y);
}

int LfoEditor::hitPoint (juce::Point<float> pos) const
{
    const auto& pts = proc.lfoShapes[(size_t) lfo].points;
    for (int i = (int) pts.size() - 1; i >= 0; --i)
        if (toScreen (pts[(size_t) i].x, pts[(size_t) i].y).getDistanceFrom (pos) < 8.0f)
            return i;
    return -1;
}

int LfoEditor::hitHandle (juce::Point<float> pos) const
{
    const auto& pts = proc.lfoShapes[(size_t) lfo].points;
    for (size_t i = 1; i < pts.size(); ++i)
        if (std::abs (pts[i].y - pts[i - 1].y) > 1.0e-3f && pts[i].x - pts[i - 1].x > 1.0e-3f
            && handlePos (i).getDistanceFrom (pos) < 7.0f)
            return (int) i;
    return -1;
}

void LfoEditor::commit()
{
    proc.lfoShapeChanged (lfo);
    repaint();
}

void LfoEditor::paint (juce::Graphics& g)
{
    auto full = getLocalBounds().toFloat();
    g.setColour (col::well);
    g.fillRoundedRectangle (full, 6.0f);

    const auto a = area();
    // grid
    g.setColour (juce::Colour (0xff1f2328));
    for (int i = 1; i < gridX; ++i)
        g.fillRect (a.getX() + a.getWidth() * (float) i / (float) gridX, full.getY() + 1.0f, 1.0f, full.getHeight() - 2.0f);
    for (int i = 1; i < 4; ++i)
        g.fillRect (full.getX() + 1.0f, a.getY() + a.getHeight() * (float) i / 4.0f, full.getWidth() - 2.0f, 1.0f);

    const auto& shape = proc.lfoShapes[(size_t) lfo];
    juce::Path curve;
    const int steps = std::max (2, (int) a.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const float x = (float) i / (float) steps;
        const auto pt = toScreen (x, shape.evaluate (x));
        if (i == 0) curve.startNewSubPath (pt); else curve.lineTo (pt);
    }
    juce::Path fill (curve);
    fill.lineTo (a.getRight(), full.getBottom());
    fill.lineTo (a.getX(), full.getBottom());
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (col::accent.withAlpha (0.16f), 0.0f, a.getY(), col::accent.withAlpha (0.02f), 0.0f, full.getBottom(), false));
    g.fillPath (fill);
    g.setColour (col::accent);
    g.strokePath (curve, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // bend handles
    for (size_t i = 1; i < shape.points.size(); ++i)
    {
        if (std::abs (shape.points[i].y - shape.points[i - 1].y) < 1.0e-3f || shape.points[i].x - shape.points[i - 1].x < 1.0e-3f)
            continue;
        const auto h = handlePos (i);
        g.setColour ((int) i == hoverHandle || (int) i == dragHandle ? col::accent : col::accentDim);
        g.fillEllipse (h.x - 2.5f, h.y - 2.5f, 5.0f, 5.0f);
    }
    // points
    for (size_t i = 0; i < shape.points.size(); ++i)
    {
        const auto pt = toScreen (shape.points[i].x, shape.points[i].y);
        const bool hot = (int) i == hoverPoint || (int) i == dragPoint;
        g.setColour (col::well);
        g.fillEllipse (pt.x - 4.5f, pt.y - 4.5f, 9.0f, 9.0f);
        g.setColour (hot ? juce::Colours::white : col::accent);
        g.drawEllipse (pt.x - 4.5f, pt.y - 4.5f, 9.0f, 9.0f, 1.5f);
    }

    // playhead
    const float ph = proc.lfoPhase[(size_t) lfo].load();
    const float px = a.getX() + ph * a.getWidth();
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.fillRect (px - 0.75f, full.getY() + 2.0f, 1.5f, full.getHeight() - 4.0f);
    const auto vp = toScreen (ph, shape.evaluate (ph));
    g.setColour (juce::Colours::white);
    g.fillEllipse (vp.x - 2.5f, vp.y - 2.5f, 5.0f, 5.0f);

    g.setColour (col::border);
    g.drawRoundedRectangle (full.reduced (0.5f), 6.0f, 1.0f);
}

void LfoEditor::mouseMove (const juce::MouseEvent& e)
{
    const int hp = hitPoint (e.position), hh = hp < 0 ? hitHandle (e.position) : -1;
    if (hp != hoverPoint || hh != hoverHandle)
    {
        hoverPoint = hp; hoverHandle = hh;
        setMouseCursor (hp >= 0 ? juce::MouseCursor::DraggingHandCursor
                                : hh >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void LfoEditor::mouseDown (const juce::MouseEvent& e)
{
    auto& pts = proc.lfoShapes[(size_t) lfo].points;
    dragPoint = dragHandle = -1;
    if (e.mods.isPopupMenu())
    {
        const int hp = hitPoint (e.position);
        if (hp > 0 && hp < (int) pts.size() - 1)
        {
            pts.erase (pts.begin() + hp);
            commit();
        }
        else
        {
            showMenu();
        }
        return;
    }
    dragPoint = hitPoint (e.position);
    if (dragPoint < 0)
    {
        dragHandle = hitHandle (e.position);
        if (dragHandle > 0) curveAtStart = pts[(size_t) dragHandle].curve;
    }
}

void LfoEditor::mouseDrag (const juce::MouseEvent& e)
{
    auto& pts = proc.lfoShapes[(size_t) lfo].points;
    const auto a = area();
    if (dragPoint >= 0 && dragPoint < (int) pts.size())
    {
        float x = (e.position.x - a.getX()) / a.getWidth();
        float y = (a.getBottom() - e.position.y) / a.getHeight();
        if (e.mods.isShiftDown())
        {
            const float gx = (float) (gridX * 2);
            x = std::round (x * gx) / gx;
            y = std::round (y * 8.0f) / 8.0f;
        }
        auto& p = pts[(size_t) dragPoint];
        if (dragPoint == 0) x = 0.0f;
        else if (dragPoint == (int) pts.size() - 1) x = 1.0f;
        else x = juce::jlimit (pts[(size_t) dragPoint - 1].x, pts[(size_t) dragPoint + 1].x, x);
        p.x = x;
        p.y = juce::jlimit (0.0f, 1.0f, y);
        commit();
    }
    else if (dragHandle > 0 && dragHandle < (int) pts.size())
    {
        const auto& pa = pts[(size_t) dragHandle - 1];
        auto& pb = pts[(size_t) dragHandle];
        const float dy = (float) e.getDistanceFromDragStartY() / 120.0f;
        pb.curve = juce::jlimit (-1.0f, 1.0f, curveAtStart + (pb.y > pa.y ? dy : -dy));
        commit();
    }
}

void LfoEditor::mouseUp (const juce::MouseEvent&)
{
    dragPoint = dragHandle = -1;
    repaint();
}

void LfoEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto& pts = proc.lfoShapes[(size_t) lfo].points;
    const int hp = hitPoint (e.position);
    if (hp >= 0)
    {
        if (hp > 0 && hp < (int) pts.size() - 1)
            pts.erase (pts.begin() + hp);
    }
    else if (hitHandle (e.position) > 0)
    {
        pts[(size_t) hitHandle (e.position)].curve = 0.0f;
    }
    else
    {
        const auto a = area();
        const float x = juce::jlimit (0.0f, 1.0f, (e.position.x - a.getX()) / a.getWidth());
        const float y = juce::jlimit (0.0f, 1.0f, (a.getBottom() - e.position.y) / a.getHeight());
        auto it = std::upper_bound (pts.begin(), pts.end(), x, [] (float v, const LfoShape::Point& p) { return v < p.x; });
        if (it == pts.begin()) ++it;
        if (it == pts.end()) --it;
        pts.insert (it, { x, y, 0.0f });
    }
    commit();
}

void LfoEditor::showMenu()
{
    juce::PopupMenu m, grid;
    const auto names = LfoShape::presetNames();
    for (int i = 0; i < names.size(); ++i)
        m.addItem (i + 1, names[i]);
    m.addSeparator();
    m.addItem (100, "Flip vertically");
    m.addItem (101, "Reverse");
    for (int gsz : { 4, 8, 16 })
        grid.addItem (200 + gsz, juce::String (gsz), true, gridX == gsz);
    m.addSubMenu ("Grid", grid);
    juce::Component::SafePointer<LfoEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto& shape = safe->proc.lfoShapes[(size_t) safe->lfo];
        if (r >= 200) safe->gridX = r - 200;
        else if (r == 100) for (auto& p : shape.points) { p.y = 1.0f - p.y; p.curve = -p.curve; }
        else if (r == 101)
        {
            auto pts = shape.points;
            std::reverse (pts.begin(), pts.end());
            for (size_t i = 0; i < pts.size(); ++i) pts[i].x = 1.0f - pts[i].x;
            // curve belongs to the segment ending at a point: shift by one and flip
            for (size_t i = pts.size() - 1; i > 0; --i) pts[i].curve = -pts[i - 1].curve;
            pts[0].curve = 0.0f;
            shape.points = pts;
        }
        else shape = LfoShape::preset (r - 1);
        shape.sanitise();
        safe->commit();
    });
}

void LfoEditor::tick()
{
    const float ph = proc.lfoPhase[(size_t) lfo].load();
    const int v = proc.stateVersion.load();
    if (std::abs (ph - lastPhase) > 0.0005f || v != lastVersion)
    {
        lastPhase = ph;
        lastVersion = v;
        repaint();
    }
}

//==============================================================================
LfoSection::LfoSection (Proc& p) : proc (p)
{
    for (int l = 0; l < kNumLfos; ++l)
    {
        auto& pg = pages[(size_t) l];
        pg.rateBox = std::make_unique<RateBox> (p, lfoParam (l, lfoRate), lfoParam (l, lfoSync), lfoParam (l, lfoDiv), lfoParam (l, lfoRetrig));
        pg.offset = std::make_unique<MiniSlider> (p, lfoParam (l, lfoOffset), "OFFSET");
        pg.smooth = std::make_unique<MiniSlider> (p, lfoParam (l, lfoSmooth), "SMOOTH");
        pg.editor = std::make_unique<LfoEditor> (p, l);
        pg.rateBox->setTooltip ("LFO rate. Clock: Hz / tempo sync. Pill: retrigger on play / MIDI note.");
        for (juce::Component* c : std::initializer_list<juce::Component*> { pg.rateBox.get(), pg.offset.get(), pg.smooth.get(), pg.editor.get() })
            addChildComponent (c);

        handles[(size_t) l] = std::make_unique<ModSourceHandle> (p, srcLfo1 + l);
        addAndMakeVisible (*handles[(size_t) l]);
    }
    select (0);
}

void LfoSection::select (int i)
{
    selected = juce::jlimit (0, kNumLfos - 1, i);
    for (int l = 0; l < kNumLfos; ++l)
    {
        auto& pg = pages[(size_t) l];
        for (juce::Component* c : std::initializer_list<juce::Component*> { pg.rateBox.get(), pg.offset.get(), pg.smooth.get(), pg.editor.get() })
            c->setVisible (l == selected);
    }
    repaint();
}

void LfoSection::resized()
{
    for (int l = 0; l < kNumLfos; ++l)
    {
        handles[(size_t) l]->setBounds (l * 150 + 9, 19, 15, 15);
        auto& pg = pages[(size_t) l];
        pg.rateBox->setBounds (14, 70, 104, 72);
        pg.offset->setBounds (130, 66, 80, 34);
        pg.smooth->setBounds (130, 108, 80, 34);
        pg.editor->setBounds (222, 46, 366, 150);
    }
}

void LfoSection::mouseUp (const juce::MouseEvent& e)
{
    if (e.position.y < 38.0f)
        select ((int) (e.position.x / 150.0f));
}

void LfoSection::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanel (g, r, 8.0f);
    for (int l = 0; l < kNumLfos; ++l)
    {
        auto tab = juce::Rectangle<float> ((float) l * 150.0f, 0.0f, 150.0f, 38.0f);
        if (l != selected)
        {
            g.setColour (col::strip);
            g.fillRect (tab.reduced (1.0f).withTrimmedTop (l == 0 || l == 3 ? 6.0f : 0.0f));
            if (l == 0 || l == 3)
                g.fillRoundedRectangle (tab.reduced (1.0f).withHeight (14.0f), 7.0f);
            g.setColour (col::border);
            g.fillRect (tab.getX(), tab.getBottom() - 1.0f, tab.getWidth(), 1.0f);
        }
        if (l > 0)
        {
            g.setColour (col::border);
            g.fillRect (tab.getX(), 1.0f, 1.0f, 37.0f);
        }
        drawCaption (g, "LFO " + juce::String (l + 1), tab.withHeight (22.0f).toNearestInt(),
                     l == selected ? juce::Colours::white : col::textDim, 12.5f);
    }
    drawDots (g, { 14.0f, 46.0f, 196.0f, 12.0f });
}
}
