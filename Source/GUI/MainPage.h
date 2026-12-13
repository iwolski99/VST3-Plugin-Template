#pragma once

#include "Controls.h"
#include "Spectrogram.h"

namespace cw::ui
{
    /** Notch count: drag up/down, whole numbers unless Shift is held. */
    class AmountBox : public juce::Component, public Animated, public juce::SettableTooltipClient
    {
    public:
        explicit AmountBox (Proc&);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void tick() override;
        void nudge (float delta, bool fine);

    private:
        Proc& proc;
        float startAmount = 8.0f, last = -1.0f;
    };

    /** WIDTH: the disperser. X = frequency, Y = pinch, box = amount (number of notches). */
    class WidthPad : public XYPad, public juce::DragAndDropTarget
    {
    public:
        explicit WidthPad (Proc&);
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;
        void tick() override;

        bool isInterestedInDragSource (const SourceDetails&) override;
        void itemDragEnter (const SourceDetails&) override { hover = true; repaint(); }
        void itemDragExit (const SourceDetails&) override  { hover = false; repaint(); }
        void itemDropped (const SourceDetails&) override;

    protected:
        juce::Rectangle<float> padArea() const override { return getLocalBounds().toFloat().reduced (1.0f).withTrimmedRight (34.0f); }

    private:
        void drawResponse (juce::Graphics&, juce::Rectangle<float>);
        AmountBox count;
        bool hover = false;
        juce::uint32 pinchShownAt = 0;
        float lastPinch = -1.0f;
    };

    class PhaserPanel : public juce::Component
    {
    public:
        explicit PhaserPanel (Proc&);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        RateBox rateBox;
        ModKnob phaseKnob, delayKnob;
        WidthPad width;
    };

    class FeedbackPanel : public juce::Component
    {
    public:
        explicit FeedbackPanel (Proc&);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        Proc& proc;
        PowerDot fbPower, clipPower, subPower, dcPower;
        XYPad tonePad;
        MiniSlider amount, delayTime, clipDriveS, clipCeilS, subFreqS;
        PolarityButtons polarity;
    };

    /** Visualiser + readouts + the Phaser/Feedback switch and panels. */
    class MainPage : public juce::Component
    {
    public:
        explicit MainPage (Proc&);
        void paint (juce::Graphics&) override;
        void resized() override;
        Spectrogram& getSpectrogram() noexcept { return spectrogram; }
        void showSection (int i) { sectionSwitch.setSelected (i, true); }

    private:
        Proc& proc;
        Spectrogram spectrogram;
        ValueReadout stretchR, stackR, wetR, mixR;
        Segmented sectionSwitch { { "PHASER", "FEEDBACK" } };
        PhaserPanel phaser;
        FeedbackPanel feedback;
    };
}
