#pragma once

#include "Controls.h"

namespace cw::ui
{
    /** Point-and-curve editor for one LFO shape, with a live playhead. */
    class LfoEditor : public juce::Component, public Animated, public juce::SettableTooltipClient
    {
    public:
        LfoEditor (Proc&, int lfoIndex);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void tick() override;

        int gridX = 8;

    private:
        juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (6.0f, 8.0f); }
        juce::Point<float> toScreen (float x, float y) const;
        juce::Point<float> handlePos (size_t segEnd) const;
        int hitPoint (juce::Point<float>) const;
        int hitHandle (juce::Point<float>) const;
        void commit();
        void showMenu();

        Proc& proc;
        const int lfo;
        int dragPoint = -1, dragHandle = -1, hoverPoint = -1, hoverHandle = -1;
        float curveAtStart = 0.0f;
        float lastPhase = -1.0f;
        int lastVersion = -1;
    };

    /** LFO 1-4 tabs (each with its drag dial) over rate / offset / smooth and the editor. */
    class LfoSection : public juce::Component
    {
    public:
        explicit LfoSection (Proc&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseUp (const juce::MouseEvent&) override;
        void select (int i);

    private:
        Proc& proc;
        int selected = 0;
        struct Page
        {
            std::unique_ptr<RateBox> rateBox;
            std::unique_ptr<MiniSlider> offset, smooth;
            std::unique_ptr<LfoEditor> editor;
        };
        std::array<Page, kNumLfos> pages;
        std::array<std::unique_ptr<ModSourceHandle>, kNumLfos> handles;
    };
}
