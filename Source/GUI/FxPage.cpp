#include "FxPage.h"
#include "Spectrogram.h"
#include "../DSP/FxModules.h"

namespace cw::ui
{
namespace
{
    juce::Rectangle<int> gripArea() { return { 10, 34, 100, 30 }; }

    float realOf (Proc& p, int i, bool modulated = true)
    {
        auto* rp = p.param (i);
        return rp->convertFrom0to1 (modulated ? p.displayNorm[(size_t) i].load() : rp->getValue());
    }
    int choiceOf (Proc& p, int i) { return juce::roundToInt (p.param (i)->convertFrom0to1 (p.param (i)->getValue())); }

    void drawWell (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (col::well);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (col::border);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    }

    void drawLogGrid (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff1d2126));
        for (float f : { 100.0f, 1000.0f, 10000.0f })
            g.fillRect (r.getX() + Spectrogram::hzToX (f) * r.getWidth(), r.getY() + 1.0f, 1.0f, r.getHeight() - 2.0f);
    }

    void strokeCurve (juce::Graphics& g, juce::Rectangle<float> r, std::function<float (float)> yOfX, bool fill = true)
    {
        juce::Path p;
        const int n = (int) r.getWidth();
        for (int i = 0; i <= n; ++i)
        {
            const float x = (float) i / (float) n;
            const float y = r.getBottom() - juce::jlimit (0.0f, 1.0f, yOfX (x)) * r.getHeight();
            if (i == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + (float) i, y);
        }
        if (fill)
        {
            juce::Path f (p);
            f.lineTo (r.getRight(), r.getBottom());
            f.lineTo (r.getX(), r.getBottom());
            f.closeSubPath();
            g.setColour (col::accent.withAlpha (0.08f));
            g.fillPath (f);
        }
        g.setColour (col::accent);
        g.strokePath (p, juce::PathStrokeType (1.5f));
    }

    //==========================================================================
    class DistortRow : public FxRow
    {
    public:
        DistortRow (Proc& p, FxPage& pg) : FxRow (p, pg, 0, "DISTORT", distOn), type (p, distType)
        {
            addAndMakeVisible (type);
            addKnob (drive, cw::distDrive, "Drive");
            addKnob (out, cw::distOut, "Out");
            addKnob (mixK, cw::distMix, "Mix");
        }
        void layoutModule() override
        {
            type.setBounds (boxArea().withWidth (90));
            drive->setBounds (knobSlot (0));
            out->setBounds (knobSlot (1));
            mixK->setBounds (mixSlot());
        }
        void paint (juce::Graphics& g) override
        {
            FxRow::paint (g);
            auto r = boxArea().toFloat().withTrimmedLeft (90.0f);
            drawWell (g, r);
            r = r.reduced (3.0f);
            g.setColour (juce::Colour (0xff1d2126));
            g.fillRect (r.getCentreX(), r.getY(), 1.0f, r.getHeight());
            g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
            const int t = choiceOf (proc, cw::distType);
            const float d = realOf (proc, cw::distDrive) * 0.01f;
            if (t == cw::dDownsample)
            {
                const float step = 1.0f / (2.0f + (1.0f - d) * 14.0f);
                strokeCurve (g, r, [step] (float x) { return std::floor (x / step) * step; }, false);
            }
            else
            {
                strokeCurve (g, r, [t, d] (float x)
                {
                    return dsp::Distortion::shape (t, x * 2.0f - 1.0f, d) * 0.5f + 0.5f;
                }, false);
            }
        }
        void tickModule() override
        {
            const float sig = realOf (proc, cw::distDrive) + (float) choiceOf (proc, cw::distType) * 1000.0f;
            if (sig != last) { last = sig; repaint (boxArea()); }
        }

    private:
        ChoiceStepper type;
        std::unique_ptr<ModKnob> drive, out, mixK;
        float last = -1.0f;
    };

    //==========================================================================
    class FilterRow : public FxRow
    {
    public:
        FilterRow (Proc& p, FxPage& pg) : FxRow (p, pg, 1, "FILTER", filtOn), type (p, filtType)
        {
            addAndMakeVisible (type);
            addKnob (cutoff, cw::filtCutoff, "Cutoff");
            addKnob (res, cw::filtRes, "Res");
            addKnob (drive, cw::filtDrive, "Drive");
            addKnob (morph, cw::filtMorph, "Morph");
            addKnob (mixK, cw::filtMix, "Mix");
            type.onChange = [this] { updateLabels(); repaint(); };
            updateLabels();
        }
        void updateLabels()
        {
            const int t = type.getIndex();
            res->setLabel (dsp::MultiFilter::thirdKnobLabel (t));
            const juce::String m = dsp::MultiFilter::fourthKnobLabel (t);
            morph->setLabel (m);
            morph->setVisible (m.isNotEmpty());
        }
        void layoutModule() override
        {
            type.setBounds (boxArea().withWidth (90));
            cutoff->setBounds (knobSlot (0));
            res->setBounds (knobSlot (1));
            drive->setBounds (knobSlot (2));
            morph->setBounds (knobSlot (3));
            mixK->setBounds (mixSlot());
        }
        void paint (juce::Graphics& g) override
        {
            FxRow::paint (g);
            auto r = boxArea().toFloat().withTrimmedLeft (90.0f);
            drawWell (g, r);
            r = r.reduced (2.0f, 4.0f);
            drawLogGrid (g, r);
            const int t = choiceOf (proc, cw::filtType);
            const double fc = realOf (proc, cw::filtCutoff), rs = realOf (proc, cw::filtRes), mo = realOf (proc, cw::filtMorph);
            const double fs = proc.currentSampleRate.load();
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (r.toNearestInt());
            strokeCurve (g, r, [=] (float x)
            {
                const double mag = dsp::MultiFilter::magnitude (t, Spectrogram::xToHz (x), fc, rs, mo, fs);
                const double db = 20.0 * std::log10 (mag + 1.0e-6);
                return (float) ((db + 30.0) / 54.0);
            });
        }
        void tickModule() override
        {
            const float sig = realOf (proc, cw::filtCutoff) + realOf (proc, cw::filtRes) * 7.0f + realOf (proc, cw::filtMorph) * 13.0f
                              + (float) choiceOf (proc, cw::filtType) * 100000.0f;
            if (sig != last) { last = sig; repaint (boxArea()); }
        }

    private:
        ChoiceStepper type;
        std::unique_ptr<ModKnob> cutoff, res, drive, morph, mixK;
        float last = -1.0f;
    };

    //==========================================================================
    class OttRow : public FxRow
    {
    public:
        OttRow (Proc& p, FxPage& pg) : FxRow (p, pg, 2, "OTT", ottOn), stackBox (p, ottStack, { "x1", "x2", "x3" })
        {
            addKnob (drive, cw::ottDrive, "Drive");
            addKnob (up, cw::ottUp, "Up");
            addKnob (down, cw::ottDown, "Down");
            addKnob (time, cw::ottTime, "Time");
            addKnob (mixK, cw::ottMix, "Mix");
            addAndMakeVisible (stackBox);
        }
        void layoutModule() override
        {
            drive->setBounds (knobSlot (0));
            up->setBounds (knobSlot (1));
            down->setBounds (knobSlot (2));
            time->setBounds (knobSlot (3));
            stackBox.setBounds (knobSlot (4).withSizeKeepingCentre (36, 26).translated (-2, -8));
            mixK->setBounds (mixSlot());
        }
        void paint (juce::Graphics& g) override
        {
            FxRow::paint (g);
            auto r = boxArea().toFloat().reduced (2.0f, 4.0f);
            auto& ott = proc.getOtt();
            const float down = realOf (proc, cw::ottDown), up = realOf (proc, cw::ottUp);
            for (int b = 2; b >= 0; --b)
            {
                auto row = r.removeFromTop (r.getHeight() / (float) (b + 1)).reduced (0.0f, 3.0f);
                drawWell (g, row);
                const float lvl = juce::Decibels::gainToDecibels (ott.bandLevel[(size_t) (2 - b)].load(), -60.0f);
                const float n = juce::jlimit (0.0f, 1.0f, (lvl + 60.0f) / 60.0f);
                g.setColour (power.isOn() ? col::accent : col::accentDim.withAlpha (0.4f));
                g.fillRoundedRectangle (row.reduced (2.0f).withWidth ((row.getWidth() - 4.0f) * n), 2.0f);
                // threshold markers: upward (left) and downward (right)
                g.setColour (juce::Colour (0xffc9d2da));
                const float ux = row.getX() + row.getWidth() * (0.25f + 0.2f * up);
                const float dx = row.getX() + row.getWidth() * (0.85f - 0.2f * down);
                g.fillRect (ux, row.getY() + 1.0f, 1.0f, row.getHeight() - 2.0f);
                g.fillRect (dx, row.getY() + 1.0f, 1.5f, row.getHeight() - 2.0f);
            }
            g.setColour (col::textDim);
            g.setFont (font (11.5f));
            g.drawText ("Stack", knobSlot (4).withTrimmedTop (48).translated (-2, 0), juce::Justification::centred);
        }
        void tickModule() override
        {
            if (power.isOn()) repaint (boxArea());
        }

    private:
        ChoiceBox stackBox;
        std::unique_ptr<ModKnob> drive, up, down, time, mixK;
    };

    //==========================================================================
    class EqTypeIcons : public juce::Component
    {
    public:
        explicit EqTypeIcons (Proc& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        int band = 0;   // 0 lo, 1 hi
        void paint (juce::Graphics& g) override
        {
            const int sel = choiceOf (proc, band == 0 ? cw::eqLoType : cw::eqHiType);
            for (int i = 0; i < 4; ++i)
            {
                auto cell = cellRect (i).reduced (3.0f);
                juce::Path p;
                const float x0 = cell.getX(), x1 = cell.getRight(), y0 = cell.getY(), y1 = cell.getBottom(), xm = cell.getCentreX();
                const bool hi = band == 1;
                switch (i)
                {
                    case cw::eqCut:
                        if (hi) { p.startNewSubPath (x0, y0 + 3); p.lineTo (xm, y0 + 3); p.quadraticTo (x1 - 2, y0 + 3, x1 - 2, y1); }
                        else    { p.startNewSubPath (x0 + 2, y1); p.quadraticTo (x0 + 2, y0 + 3, xm, y0 + 3); p.lineTo (x1, y0 + 3); }
                        break;
                    case cw::eqShelf:
                        if (hi) { p.startNewSubPath (x0, y1 - 2); p.lineTo (xm - 3, y1 - 2); p.quadraticTo (xm, y1 - 2, xm, (y0 + y1) / 2); p.quadraticTo (xm, y0 + 2, xm + 3, y0 + 2); p.lineTo (x1, y0 + 2); }
                        else    { p.startNewSubPath (x0, y0 + 2); p.lineTo (xm - 3, y0 + 2); p.quadraticTo (xm, y0 + 2, xm, (y0 + y1) / 2); p.quadraticTo (xm, y1 - 2, xm + 3, y1 - 2); p.lineTo (x1, y1 - 2); }
                        break;
                    case cw::eqPeak:
                        p.startNewSubPath (x0, y1 - 2); p.quadraticTo (xm - 2, y1 - 2, xm, y0 + 1); p.quadraticTo (xm + 2, y1 - 2, x1, y1 - 2);
                        break;
                    default:
                        p.startNewSubPath (x0, y0 + 2); p.quadraticTo (xm - 2, y0 + 2, xm, y1); p.quadraticTo (xm + 2, y0 + 2, x1, y0 + 2);
                        break;
                }
                g.setColour (i == sel ? col::accent : col::textFaint);
                g.strokePath (p, juce::PathStrokeType (1.4f));
            }
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < 4; ++i)
                if (cellRect (i).contains (e.position))
                {
                    auto* p = proc.param (band == 0 ? cw::eqLoType : cw::eqHiType);
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
                    p->endChangeGesture();
                    if (onChange) onChange();
                    repaint();
                }
        }
        std::function<void()> onChange;

    private:
        juce::Rectangle<float> cellRect (int i) const
        {
            const float w = (float) getWidth() / 2.0f, h = (float) getHeight() / 2.0f;
            return { (float) (i % 2) * w, (float) (i / 2) * h, w, h };
        }
        Proc& proc;
    };

    class EqRow : public FxRow
    {
    public:
        EqRow (Proc& p, FxPage& pg) : FxRow (p, pg, 3, "EQ", eqOn), bandSwitch ({ "Hi", "Lo" }, true), icons (p)
        {
            addAndMakeVisible (bandSwitch);
            addAndMakeVisible (icons);
            addKnob (loF, cw::eqLoFreq, "Cutoff");
            addKnob (loQ, cw::eqLoQ, "Q");
            addKnob (loG, cw::eqLoGain, "Gain");
            addKnob (hiF, cw::eqHiFreq, "Cutoff");
            addKnob (hiQ, cw::eqHiQ, "Q");
            addKnob (hiG, cw::eqHiGain, "Gain");
            bandSwitch.fontSize = 11.0f;
            bandSwitch.setSelected (0, false);
            bandSwitch.onChange = [this] (int) { showBand(); };
            icons.onChange = [this] { repaint(); };
            setMouseCursor (juce::MouseCursor::NormalCursor);
            showBand();
        }
        int band() const { return bandSwitch.getSelected() == 0 ? 1 : 0; }   // top cell is "Hi"
        void showBand()
        {
            const bool hi = band() == 1;
            for (auto* k : { hiF.get(), hiQ.get(), hiG.get() }) k->setVisible (hi);
            for (auto* k : { loF.get(), loQ.get(), loG.get() }) k->setVisible (! hi);
            icons.band = band();
            icons.repaint();
            repaint();
        }
        void layoutModule() override
        {
            auto b = boxArea();
            bandSwitch.setBounds (b.removeFromLeft (28));
            icons.setBounds (knobSlot (0).withSizeKeepingCentre (40, 40).translated (-4, -4));
            loF->setBounds (knobSlot (1)); hiF->setBounds (knobSlot (1));
            loQ->setBounds (knobSlot (2)); hiQ->setBounds (knobSlot (2));
            loG->setBounds (knobSlot (3)); hiG->setBounds (knobSlot (3));
        }
        juce::Rectangle<float> graphArea() const { return boxArea().toFloat().withTrimmedLeft (30.0f); }
        void paint (juce::Graphics& g) override
        {
            FxRow::paint (g);
            auto r = graphArea();
            drawWell (g, r);
            r = r.reduced (2.0f, 4.0f);
            drawLogGrid (g, r);
            g.setColour (juce::Colour (0xff1d2126));
            g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
            const double fs = proc.currentSampleRate.load();
            dsp::Biquad lo, hi;
            dsp::TwoBandEq::Band bl { choiceOf (proc, cw::eqLoType), realOf (proc, cw::eqLoFreq), realOf (proc, cw::eqLoQ), realOf (proc, cw::eqLoGain) };
            dsp::TwoBandEq::Band bh { choiceOf (proc, cw::eqHiType), realOf (proc, cw::eqHiFreq), realOf (proc, cw::eqHiQ), realOf (proc, cw::eqHiGain) };
            dsp::TwoBandEq::design (lo, bl, false, fs);
            dsp::TwoBandEq::design (hi, bh, true, fs);
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (r.toNearestInt());
            strokeCurve (g, r, [&] (float x)
            {
                const double f = Spectrogram::xToHz (x);
                const double db = 20.0 * std::log10 (lo.magnitude (f, fs) * hi.magnitude (f, fs) + 1.0e-6);
                return (float) (0.5 + db / 60.0);
            });
            for (int b = 0; b < 2; ++b)
            {
                const auto& band = b == 0 ? bl : bh;
                const float px = r.getX() + Spectrogram::hzToX (band.freq) * r.getWidth();
                const bool gainUsed = band.type == eqShelf || band.type == eqPeak;
                const float py = r.getCentreY() - (gainUsed ? band.gainDb / 60.0f * r.getHeight() : 0.0f);
                const bool sel = b == this->band();
                g.setColour (sel ? col::accent : col::well);
                g.fillEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f);
                g.setColour (col::accent);
                g.drawEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f, 1.3f);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto r = graphArea().reduced (2.0f, 4.0f);
            if (! r.contains (e.position)) { FxRow::mouseDown (e); return; }
            // pick the nearest band handle and drag it
            dragBand = std::abs (e.position.x - (r.getX() + Spectrogram::hzToX (realOf (proc, cw::eqLoFreq, false)) * r.getWidth()))
                     < std::abs (e.position.x - (r.getX() + Spectrogram::hzToX (realOf (proc, cw::eqHiFreq, false)) * r.getWidth())) ? 0 : 1;
            bandSwitch.setSelected (dragBand == 1 ? 0 : 1);
            for (int i : bandParams()) proc.param (i)->beginChangeGesture();
            mouseDrag (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragBand < 0) { FxRow::mouseDrag (e); return; }
            const auto r = graphArea().reduced (2.0f, 4.0f);
            const float f = Spectrogram::xToHz (juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth()));
            const float gdb = juce::jlimit (-24.0f, 24.0f, (r.getCentreY() - e.position.y) / r.getHeight() * 60.0f);
            auto ps = bandParams();
            proc.param (ps[0])->setValueNotifyingHost (proc.param (ps[0])->convertTo0to1 (f));
            proc.param (ps[1])->setValueNotifyingHost (proc.param (ps[1])->convertTo0to1 (gdb));
            repaint();
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (dragBand < 0) { FxRow::mouseUp (e); return; }
            for (int i : bandParams()) proc.param (i)->endChangeGesture();
            dragBand = -1;
        }
        void tickModule() override
        {
            float sig = 0.0f;
            for (int i = cw::eqLoType; i <= cw::eqHiGain; ++i) sig += proc.displayNorm[(size_t) i].load() * (float) (i * 31 + 7);
            if (sig != last) { last = sig; repaint(); icons.repaint(); }
        }

    private:
        std::array<int, 2> bandParams() const
        {
            return dragBand == 0 ? std::array<int, 2> { cw::eqLoFreq, cw::eqLoGain } : std::array<int, 2> { cw::eqHiFreq, cw::eqHiGain };
        }
        Segmented bandSwitch;
        EqTypeIcons icons;
        std::unique_ptr<ModKnob> loF, loQ, loG, hiF, hiQ, hiG;
        int dragBand = -1;
        float last = -1.0f;
    };
}

//==============================================================================
// FxRow
//==============================================================================
FxRow::FxRow (Proc& p, FxPage& pg, int id, juce::String n, int powerParam)
    : moduleId (id), proc (p), page (pg), name (std::move (n)), power (p, powerParam)
{
    addAndMakeVisible (power);
    power.onChange = [this] { updateDim(); repaint(); };
}

void FxRow::addKnob (std::unique_ptr<ModKnob>& k, int param, const juce::String& label)
{
    k = std::make_unique<ModKnob> (proc, param, label);
    addAndMakeVisible (*k);
}

void FxRow::updateDim()
{
    const float a = power.isOn() ? 1.0f : 0.45f;
    for (auto* c : getChildren())
        if (c != &power) c->setAlpha (a);
}

void FxRow::resized()
{
    power.setBounds (12, 12, 15, 15);
    layoutModule();
    updateDim();
}

void FxRow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanel (g, r, 8.0f, draggingRow ? col::panelHi : col::panel);
    g.setColour (power.isOn() ? col::text : col::textDim);
    g.setFont (font (12.5f));
    g.drawText (name, 34, 10, 80, 18, juce::Justification::centredLeft);
    drawDots (g, gripArea().toFloat().reduced (2.0f, 6.0f), draggingRow ? col::accentDim : col::track);
}

void FxRow::mouseDown (const juce::MouseEvent& e)
{
    draggingRow = gripArea().contains (e.getPosition());
    if (draggingRow) { toFront (false); repaint(); }
}

void FxRow::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingRow)
        page.rowDragged (*this, e.getDistanceFromDragStartY());
}

void FxRow::mouseUp (const juce::MouseEvent&)
{
    if (draggingRow)
    {
        draggingRow = false;
        page.rowDropped (*this);
        repaint();
    }
}

void FxRow::tick()
{
    tickModule();
}

//==============================================================================
// FxPage
//==============================================================================
FxPage::FxPage (Proc& p) : proc (p)
{
    rows[0] = std::make_unique<DistortRow> (p, *this);
    rows[1] = std::make_unique<FilterRow> (p, *this);
    rows[2] = std::make_unique<OttRow> (p, *this);
    rows[3] = std::make_unique<EqRow> (p, *this);
    for (auto& r : rows)
    {
        addAndMakeVisible (*r);
        r->setMouseCursor (juce::MouseCursor::NormalCursor);
    }
}

FxPage::~FxPage() = default;

void FxPage::resized() { layoutRows (false); }

void FxPage::layoutRows (bool animate)
{
    shownOrder = proc.getFxOrder();
    for (int slot = 0; slot < 4; ++slot)
    {
        auto& row = *rows[(size_t) shownOrder[(size_t) slot]];
        const juce::Rectangle<int> b (0, slot * 88, 600, 80);
        if (animate) juce::Desktop::getInstance().getAnimator().animateComponent (&row, b, 1.0f, 120, false, 1.0, 0.0);
        else row.setBounds (b);
    }
}

void FxPage::rowDragged (FxRow& row, int dy)
{
    int slot = 0;
    for (int s = 0; s < 4; ++s) if (shownOrder[(size_t) s] == row.moduleId) slot = s;
    row.setTopLeftPosition (0, juce::jlimit (-10, 3 * 88 + 10, slot * 88 + dy));
}

void FxPage::rowDropped (FxRow& row)
{
    auto order = proc.getFxOrder();
    const int target = juce::jlimit (0, 3, (row.getY() + 40) / 88);
    std::vector<int> v (order.begin(), order.end());
    v.erase (std::find (v.begin(), v.end(), row.moduleId));
    v.insert (v.begin() + target, row.moduleId);
    proc.setFxOrder ({ v[0], v[1], v[2], v[3] });
    layoutRows (true);
}

void FxPage::tick()
{
    if (proc.getFxOrder() != shownOrder)
        layoutRows (false);
}
}
