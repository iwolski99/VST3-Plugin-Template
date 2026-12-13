#include "MainPage.h"

namespace cw::ui
{
//==============================================================================
// AmountBox
//==============================================================================
AmountBox::AmountBox (Proc& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    setTooltip ("Amount: number of notches. Drag or scroll; hold Shift for fractional values.");
}

void AmountBox::paint (juce::Graphics& g)
{
    auto* p = proc.param (widthAmount);
    const float a = p->convertFrom0to1 (proc.displayNorm[(size_t) widthAmount].load());
    g.setColour (col::well);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setColour (col::accent);
    g.setFont (font (13.0f));
    g.drawText (amountText (a), getLocalBounds(), juce::Justification::centred, false);
}

void AmountBox::nudge (float delta, bool fine)
{
    auto* p = proc.param (widthAmount);
    float a = juce::jlimit (0.0f, 32.0f, startAmount + delta);
    if (! fine) a = std::round (a);
    p->setValueNotifyingHost (p->convertTo0to1 (a));
    repaint();
}

void AmountBox::mouseDown (const juce::MouseEvent&)
{
    auto* p = proc.param (widthAmount);
    startAmount = p->convertFrom0to1 (p->getValue());
    p->beginChangeGesture();
}

void AmountBox::mouseDrag (const juce::MouseEvent& e)
{
    const bool fine = e.mods.isShiftDown();
    nudge ((float) -e.getDistanceFromDragStartY() / (fine ? 40.0f : 8.0f), fine);
}

void AmountBox::mouseUp (const juce::MouseEvent&) { proc.param (widthAmount)->endChangeGesture(); }

void AmountBox::mouseDoubleClick (const juce::MouseEvent&)
{
    auto* p = proc.param (widthAmount);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getDefaultValue());
    p->endChangeGesture();
}

void AmountBox::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    auto* p = proc.param (widthAmount);
    startAmount = p->convertFrom0to1 (p->getValue());
    const bool fine = e.mods.isShiftDown();
    p->beginChangeGesture();
    nudge ((w.deltaY > 0 ? 1.0f : -1.0f) * (fine ? 0.1f : 1.0f), fine);
    p->endChangeGesture();
}

void AmountBox::tick()
{
    const float v = proc.displayNorm[(size_t) widthAmount].load();
    if (std::abs (v - last) > 1.0e-4f) { last = v; repaint(); }
}

//==============================================================================
// WidthPad
//==============================================================================
WidthPad::WidthPad (Proc& p)
    : XYPad (p, widthFreq, widthPinch),
      count (p)
{
    addAndMakeVisible (count);
    drawCrosshair = false;
    background = [this] (juce::Graphics& g, juce::Rectangle<float> r) { drawResponse (g, r); };
    onWheel = [this] (float dy)
    {
        auto* pp = proc.param (widthAmount);
        pp->beginChangeGesture();
        const float a = pp->convertFrom0to1 (pp->getValue()) + (dy > 0 ? 1.0f : -1.0f);
        pp->setValueNotifyingHost (pp->convertTo0to1 (juce::jlimit (0.0f, 32.0f, std::round (a))));
        pp->endChangeGesture();
        pinchShownAt = juce::Time::getMillisecondCounter();
        repaint();
    };
    setTooltip ("Disperser. Left/right: frequency.  Up/down: pinch (spread out vs. bunched into one chirp).  "
                "Wheel or the box: amount of notches (Shift = fractional).  Right-click: modulation.");
}

void WidthPad::resized()
{
    count.setBounds (getLocalBounds().removeFromRight (32).reduced (0, 1));
}

void WidthPad::drawResponse (juce::Graphics& g, juce::Rectangle<float> full)
{
    auto r = full;
    const double fs = proc.currentSampleRate.load();
    const float amount = proc.param (widthAmount)->convertFrom0to1 (proc.displayNorm[(size_t) widthAmount].load());
    const int n = dsp::stagesFor (amount);
    const float lastMix = n > 0 ? amount - (float) (n - 1) : 1.0f;
    const float centre = proc.param (widthFreq)->convertFrom0to1 (proc.displayNorm[(size_t) widthFreq].load());
    const float pinch  = proc.param (widthPinch)->convertFrom0to1 (proc.displayNorm[(size_t) widthPinch].load());

    // grid
    g.setColour (juce::Colour (0xff22262b));
    for (int i = 1; i < 6; ++i)
        g.fillRect (r.getX() + r.getWidth() * (float) i / 6.0f, r.getY(), 1.0f, r.getHeight());
    g.setColour (col::border);
    g.fillRect (r.getRight(), r.getY(), 1.0f, r.getHeight());

    float freqs[dsp::CombEngine::kMaxNotches];
    dsp::computeNotchFreqs (centre, pinch, amount, fs, freqs);
    const double q = dsp::pinchToQ (pinch);

    // phase response of the allpass chain, wrapped to +-pi
    juce::Path line;
    const int steps = (int) r.getWidth();
    for (int i = 0; i <= steps; ++i)
    {
        const float xn = (float) i / (float) steps;
        const double f = Spectrogram::xToHz (xn);
        double ph = 0.0;
        const double w = dsp::kTwoPi * f / fs;
        for (int k = 0; k < n; ++k)
        {
            const double w0 = dsp::kTwoPi * freqs[k] / fs;
            // analog-prototype phase of a 2nd-order allpass
            const double ratio = std::tan (w / 2) / std::tan (w0 / 2);
            ph -= 2.0 * std::atan2 (ratio / q, 1.0 - ratio * ratio) * (k == n - 1 ? lastMix : 1.0f);
        }
        ph = std::remainder (ph, dsp::kTwoPi);
        const float y = r.getCentreY() - (float) (ph / dsp::kPi) * r.getHeight() * 0.42f;
        const float x = r.getX() + xn * r.getWidth();
        if (i == 0) line.startNewSubPath (x, y);
        else
        {
            // break the line where the phase wraps
            const auto last = line.getCurrentPosition();
            if (std::abs (last.y - y) > r.getHeight() * 0.6f) line.startNewSubPath (x, y);
            else line.lineTo (x, y);
        }
    }
    juce::Path fill (line);
    g.setColour (col::accent.withAlpha (0.08f));
    g.fillRect (r.withTop (r.getCentreY()));
    g.setColour (col::accent);
    g.strokePath (line, juce::PathStrokeType (1.4f));
}

void WidthPad::paintOverChildren (juce::Graphics& g)
{
    const auto now = juce::Time::getMillisecondCounter();
    if (now - pinchShownAt < 1200)
    {
        g.setFont (mono (11.0f));
        g.setColour (col::text);
        g.drawText ("AMOUNT " + proc.param (widthAmount)->getCurrentValueAsText(),
                    getLocalBounds().withTrimmedRight (34).removeFromTop (16).reduced (4, 0),
                    juce::Justification::centredLeft);
    }
    if (hover)
    {
        g.setColour (col::accent.withAlpha (0.4f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 5.0f, 1.5f);
    }
    const bool modded = ! proc.mods.slotsForTarget (widthFreq).empty() || ! proc.mods.slotsForTarget (widthAmount).empty()
                        || ! proc.mods.slotsForTarget (widthPinch).empty();
    if (modded)
    {
        g.setColour (col::accent);
        g.fillEllipse ((float) getWidth() - 44.0f, 5.0f, 5.0f, 5.0f);
    }
}

void WidthPad::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        int targets[3] = { widthFreq, widthPinch, widthAmount };
        for (int t : targets)
        {
            m.addSectionHeader (paramLabel (t));
            for (int s : proc.mods.slotsForTarget (t))
            {
                const int src = proc.mods.slots[(size_t) s].source.load();
                const float d = proc.mods.slots[(size_t) s].depth.load();
                juce::PopupMenu sub;
                const int depths[] = { 10, 25, 50, 100 };
                for (int k = 0; k < 4; ++k)
                    sub.addItem (10000 + s * 10 + k, "Depth " + juce::String (depths[k]) + "%", true, juce::roundToInt (std::abs (d) * 100) == depths[k]);
                sub.addItem (20000 + s, "Invert");
                sub.addItem (30000 + s, "Remove");
                m.addSubMenu (modSourceName (src) + "   " + juce::String (juce::roundToInt (d * 100)) + "%", sub);
            }
        }
        m.addSeparator();
        m.addItem (1, "Reset position");
        juce::Component::SafePointer<WidthPad> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto& mods = safe->proc.mods;
            if (r >= 30000) mods.remove (r - 30000);
            else if (r >= 20000) mods.setDepth (r - 20000, -mods.slots[(size_t) (r - 20000)].depth.load());
            else if (r >= 10000)
            {
                const int slot = (r - 10000) / 10, k = (r - 10000) % 10;
                const float depths[] = { 0.1f, 0.25f, 0.5f, 1.0f };
                const float sign = mods.slots[(size_t) slot].depth.load() < 0 ? -1.0f : 1.0f;
                mods.setDepth (slot, sign * depths[k]);
            }
            else if (r == 1)
            {
                for (int t : { widthFreq, widthPinch, widthAmount })
                {
                    auto* pp = safe->proc.param (t);
                    pp->beginChangeGesture();
                    pp->setValueNotifyingHost (pp->getDefaultValue());
                    pp->endChangeGesture();
                }
            }
            safe->repaint();
        });
        return;
    }
    XYPad::mouseDown (e);
}

void WidthPad::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    XYPad::mouseUp (e);
}

bool WidthPad::isInterestedInDragSource (const SourceDetails& d) { return d.description.toString().startsWith ("mod:"); }

void WidthPad::itemDropped (const SourceDetails& d)
{
    hover = false;
    const int src = d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue();
    juce::PopupMenu m;
    m.addSectionHeader ("Modulate with " + modSourceName (src));
    m.addItem (widthFreq + 1, "Width frequency");
    m.addItem (widthPinch + 1, "Width pinch");
    m.addItem (widthAmount + 1, "Width amount");
    juce::Component::SafePointer<WidthPad> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, src] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        safe->proc.mods.add (src, r - 1, 0.25f);
        safe->repaint();
    });
    repaint();
}

void WidthPad::tick()
{
    XYPad::tick();
    const float p = proc.displayNorm[(size_t) widthPinch].load() + proc.displayNorm[(size_t) widthAmount].load() * 3.0f
                    + (float) proc.mods.version.load();
    if (p != lastPinch) { lastPinch = p; repaint(); }
    if (juce::Time::getMillisecondCounter() - pinchShownAt < 1400) repaint();
}

//==============================================================================
// PhaserPanel
//==============================================================================
PhaserPanel::PhaserPanel (Proc& p)
    : rateBox (p, rate, rateSync, rateDiv, rateRetrig),
      phaseKnob (p, phase, {}, ModKnob::Style::big),
      delayKnob (p, delay, {}, ModKnob::Style::big),
      width (p)
{
    addAndMakeVisible (rateBox);
    addAndMakeVisible (phaseKnob);
    addAndMakeVisible (delayKnob);
    addAndMakeVisible (width);
    rateBox.setTooltip ("Phaser rate. Negative sweeps down. Clock: Hz / tempo. Pill: retrigger on play / MIDI note.");
    phaseKnob.setTooltip ("Phase offset of the sweep");
    delayKnob.setTooltip ("Offsets the dry and wet legs in time (right: dry later, left: wet later)");
}

void PhaserPanel::resized()
{
    rateBox.setBounds (18, 38, 108, 78);
    phaseKnob.setBounds (163, 32, 84, 90);
    delayKnob.setBounds (293, 32, 84, 90);
    width.setBounds (410, 34, 180, 88);
}

void PhaserPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanel (g, r, 8.0f);
    auto strip = r.removeFromTop (26.0f);
    g.setColour (col::strip);
    g.fillRoundedRectangle (strip.reduced (1.0f), 7.0f);
    g.fillRect (strip.reduced (1.0f).withTrimmedTop (10.0f));
    g.setColour (col::border);
    g.fillRect (1.0f, strip.getBottom(), r.getWidth() - 2.0f, 1.0f);
    const char* labels[] = { "RATE", "PHASE", "DELAY", "WIDTH" };
    const int xs[] = { 0, 140, 270, 400, 600 };
    for (int i = 0; i < 4; ++i)
        drawCaption (g, labels[i], { xs[i], 0, xs[i + 1] - xs[i], 26 }, col::text, 12.0f);
}

//==============================================================================
// FeedbackPanel
//==============================================================================
FeedbackPanel::FeedbackPanel (Proc& p)
    : proc (p),
      fbPower (p, fbOn), clipPower (p, clipOn), subPower (p, subSplit), dcPower (p, dcFilter),
      tonePad (p, fbFreq, fbWidth),
      amount (p, fbAmount, "AMOUNT"), delayTime (p, fbDelay, "DELAY"),
      clipDriveS (p, clipDrive, "DRIVE"), clipCeilS (p, clipCeiling, "CEILING"), subFreqS (p, subFreq, "FREQ"),
      polarity (p, fbPolarity)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &fbPower, &clipPower, &tonePad, &amount, &delayTime,
                                                                         &clipDriveS, &clipCeilS, &polarity, &subPower,
                                                                         &dcPower, &subFreqS })
        addAndMakeVisible (c);

    tonePad.background = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        // band shape of the feedback filter
        const float f = proc.param (fbFreq)->convertFrom0to1 (proc.displayNorm[(size_t) fbFreq].load());
        const float w = proc.param (fbWidth)->convertFrom0to1 (proc.displayNorm[(size_t) fbWidth].load());
        const double span = 0.6 + w * 10.0;
        const double lo = f * std::pow (2.0, -span * 0.5), hi = f * std::pow (2.0, span * 0.5);
        juce::Path p;
        for (int i = 0; i <= (int) r.getWidth(); ++i)
        {
            const double hz = Spectrogram::xToHz ((float) i / r.getWidth());
            const double hp = (hz / lo) / std::sqrt (1.0 + (hz / lo) * (hz / lo));
            const double lp = 1.0 / std::sqrt (1.0 + (hz / hi) * (hz / hi));
            const float y = r.getBottom() - (float) (hp * lp) * r.getHeight() * 0.8f - 2.0f;
            if (i == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + (float) i, y);
        }
        juce::Path fill (p);
        fill.lineTo (r.getRight(), r.getBottom());
        fill.lineTo (r.getX(), r.getBottom());
        fill.closeSubPath();
        g.setColour (col::accent.withAlpha (0.07f));
        g.fillPath (fill);
        g.setColour (col::accentDim.withAlpha (0.6f));
        g.strokePath (p, juce::PathStrokeType (1.0f));
    };
    tonePad.setTooltip ("Feedback tone: centre (left/right) and width (up/down)");
    clipCeilS.marker = nullptr;
    clipDriveS.marker = [this]
    {
        // where the ceiling sits relative to the drive bar
        return proc.param (clipCeiling)->getValue();
    };
    polarity.setTooltip ("Feedback polarity");
    subPower.setTooltip ("Sub split: keeps everything below FREQ out of the comb (Linkwitz-Riley, no latency). The FX still process it.");
    dcPower.setTooltip ("Removes DC offset from the wet signal");
}

void FeedbackPanel::resized()
{
    fbPower.setBounds (128, 6, 14, 14);
    tonePad.setBounds (16, 36, 126, 86);
    amount.setBounds (160, 40, 106, 34);
    delayTime.setBounds (160, 82, 106, 34);
    polarity.setBounds (292, 36, 36, 62);

    clipPower.setBounds (398, 40, 14, 14);
    clipDriveS.setBounds (396, 60, 108, 28);
    clipCeilS.setBounds (396, 90, 108, 28);

    subPower.setBounds (520, 40, 14, 14);
    subFreqS.setBounds (516, 60, 72, 28);
    dcPower.setBounds (520, 102, 14, 14);
}

void FeedbackPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanel (g, r, 8.0f);
    auto strip = r.removeFromTop (26.0f);
    g.setColour (col::strip);
    g.fillRoundedRectangle (strip.reduced (1.0f), 7.0f);
    g.fillRect (strip.reduced (1.0f).withTrimmedTop (10.0f));
    g.setColour (col::border);
    g.fillRect (1.0f, strip.getBottom(), r.getWidth() - 2.0f, 1.0f);
    g.fillRect (380.0f, 1.0f, 1.0f, r.getBottom() - 1.0f);
    drawCaption (g, "FEEDBACK", { 146, 0, 120, 26 }, col::text, 12.0f, juce::Justification::centredLeft);
    drawCaption (g, "UTILITY", { 380, 0, 220, 26 }, col::text, 12.0f);

    drawCaption (g, "POLARITY", { 266, 100, 90, 16 });
    // clipper and sub-split wells
    for (auto well : { juce::Rectangle<float> (388.0f, 34.0f, 122.0f, 90.0f), juce::Rectangle<float> (512.0f, 34.0f, 82.0f, 90.0f) })
    {
        g.setColour (col::well);
        g.fillRoundedRectangle (well, 6.0f);
        g.setColour (col::border);
        g.drawRoundedRectangle (well, 6.0f, 1.0f);
    }
    g.setColour (col::border);
    g.fillRect (516.0f, 95.0f, 74.0f, 1.0f);
    drawCaption (g, "CLIPPER", { 418, 39, 90, 16 }, col::text, 12.0f, juce::Justification::centredLeft);
    drawCaption (g, "SUB", { 540, 39, 50, 16 }, col::text, 12.0f, juce::Justification::centredLeft);
    drawCaption (g, "DC", { 540, 101, 50, 16 }, col::text, 12.0f, juce::Justification::centredLeft);
}

//==============================================================================
// MainPage
//==============================================================================
MainPage::MainPage (Proc& p)
    : proc (p), spectrogram (p),
      stretchR (p, stretch, "STRETCH", [] (float v) { return juce::String (v, 1) + " Hz"; }),
      stackR (p, stack, "STACK", [] (float v) { return "x" + juce::String (juce::roundToInt (v)); }),
      wetR (p, wetGain, "WET GAIN", [] (float v) { return juce::String (v, 1) + " dB"; }),
      mixR (p, mix, "MIX", [] (float v) { return juce::String (v, 1) + "%"; }),
      phaser (p), feedback (p)
{
    addAndMakeVisible (spectrogram);
    for (auto* c : { &stretchR, &stackR, &wetR, &mixR })
        addAndMakeVisible (c);
    addAndMakeVisible (sectionSwitch);
    addAndMakeVisible (phaser);
    addChildComponent (feedback);
    sectionSwitch.fontSize = 12.0f;
    sectionSwitch.onChange = [this] (int i)
    {
        phaser.setVisible (i == 0);
        feedback.setVisible (i == 1);
    };
    stretchR.setTooltip ("Stretch: shifts the whole notch pattern by Hz, making it inharmonic");
    stackR.setTooltip ("Runs the comb 1-4 times in series");
}

void MainPage::resized()
{
    spectrogram.setBounds (2, 2, 596, 130);
    const int y = 134;
    stretchR.setBounds (0, y, 150, 40);
    stackR.setBounds (150, y, 150, 40);
    wetR.setBounds (300, y, 150, 40);
    mixR.setBounds (450, y, 150, 40);
    sectionSwitch.setBounds (220, 184, 160, 22);
    phaser.setBounds (0, 212, 600, 136);
    feedback.setBounds (0, 212, 600, 136);
}

void MainPage::paint (juce::Graphics& g)
{
    auto vis = juce::Rectangle<float> (0.0f, 0.0f, 600.0f, 178.0f);
    g.setColour (juce::Colour (0xff0c0e11));
    g.fillRoundedRectangle (vis, 9.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (vis.reduced (0.5f), 9.0f, 1.0f);
    g.setColour (col::panel);
    g.fillRect (vis.withTop (132.0f).reduced (1.0f, 0.0f).withTrimmedBottom (9.0f));
    g.fillRoundedRectangle (vis.withTop (150.0f).reduced (1.0f, 1.0f), 8.0f);
}
}
