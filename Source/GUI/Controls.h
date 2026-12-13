#pragma once

#include "Theme.h"
#include "../PluginProcessor.h"

namespace cw::ui
{
    using Proc = CombwarpAudioProcessor;

    /** Components that need refreshing from the editor's timer. */
    struct Animated
    {
        virtual ~Animated() = default;
        virtual void tick() = 0;
    };

    //==========================================================================
    /** Drop target for modulation sources + the shared right-click menu and
        mod ring drawing for anything bound to one parameter. */
    class ModTarget : public juce::DragAndDropTarget
    {
    public:
        ModTarget (Proc& p, int paramIndex) : proc (p), param (paramIndex) {}

        bool isInterestedInDragSource (const SourceDetails&) override;
        void itemDragEnter (const SourceDetails&) override { dragHover = true; asComponent().repaint(); }
        void itemDragExit (const SourceDetails&) override  { dragHover = false; asComponent().repaint(); }
        void itemDropped (const SourceDetails&) override;

        /** Right-click menu: per-source depth editing/removal, reset. */
        void showMenu();

        /** Alt-drag (or ring drag) changes the selected modulation's depth. */
        bool beginDepthDrag();
        void dragDepth (float deltaNorm);

        int selectedSlot() const;
        bool hasMods() const { return ! proc.mods.slotsForTarget (param).empty(); }

        /** Arc ring around a rotary control. */
        void drawModRing (juce::Graphics&, juce::Point<float> centre, float radius, float a0, float a1,
                          float baseNorm, float thickness = 2.5f) const;

        /** Bar under a linear control. */
        void drawModBar (juce::Graphics&, juce::Rectangle<float> bar, float baseNorm) const;

        float modulatedNorm() const { return proc.displayNorm[(size_t) param].load(); }

        Proc& proc;
        const int param;

    protected:
        virtual juce::Component& asComponent() = 0;
        bool dragHover = false;
        int preferredSlot = -1;
        float depthAtDragStart = 0.0f;
        int depthDragSlot = -1;
    };

    //==========================================================================
    class ModKnob : public juce::Slider, public ModTarget, public Animated
    {
    public:
        enum class Style { arc, big, macro };

        ModKnob (Proc&, int paramIndex, juce::String label, Style = Style::arc);

        void setLabel (const juce::String& l) { label = l; repaint(); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { hovering = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { hovering = false; repaint(); }
        void tick() override;

        juce::Rectangle<float> knobBounds() const;
        static constexpr int kLabelH = 15;

    private:
        juce::Component& asComponent() override { return *this; }
        juce::AudioProcessorValueTreeState::SliderAttachment attachment;
        juce::String label;
        Style style;
        bool bipolar = false, hovering = false, depthDragging = false;
        float lastMod = -1.0f;
        int lastVersion = -1;
    };

    //==========================================================================
    /** The little dial under an LFO tab or macro: drag it onto a control. */
    class ModSourceHandle : public juce::Component, public Animated, public juce::SettableTooltipClient
    {
    public:
        ModSourceHandle (Proc& p, int source);
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override { dragging = false; }
        void tick() override;

    private:
        Proc& proc;
        const int src;
        float last = -1.0f;
        bool dragging = false;
    };

    //==========================================================================
    /** Big monospaced value with a caption under it, dragged vertically. */
    class ValueReadout : public juce::Component, public ModTarget, public Animated, public juce::SettableTooltipClient
    {
    public:
        ValueReadout (Proc&, int paramIndex, juce::String caption, std::function<juce::String (float)> formatter);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void tick() override;

    private:
        juce::Component& asComponent() override { return *this; }
        juce::ParameterAttachment attach;
        juce::String caption;
        std::function<juce::String (float)> format;
        float dragStartNorm = 0.0f;
        bool depthDragging = false;
        float lastMod = -1.0f;
        int lastVersion = -1;
    };

    //==========================================================================
    /** Thin horizontal bar slider (Amount, Delay, Offset, Smooth, clipper). */
    class MiniSlider : public juce::Component, public ModTarget, public Animated
    {
    public:
        MiniSlider (Proc&, int paramIndex, juce::String caption = {});
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { hovering = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { hovering = false; repaint(); }
        void tick() override;

        /** Optional marker drawn on the bar (0..1), e.g. the clipper ceiling. */
        std::function<float()> marker;

    private:
        juce::Component& asComponent() override { return *this; }
        juce::Rectangle<float> barBounds() const;
        juce::ParameterAttachment attach;
        juce::String caption;
        float dragStartNorm = 0.0f;
        bool depthDragging = false, hovering = false;
        float lastMod = -1.0f;
        int lastVersion = -1;
    };

    //==========================================================================
    /** Round on/off indicator for a bool parameter. */
    class PowerDot : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        PowerDot (Proc&, int paramIndex);
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        bool isOn() const { return on; }
        std::function<void()> onChange;

    private:
        juce::ParameterAttachment attach;
        bool on = false;
    };

    /** Vertical pill switch for a bool parameter. */
    class PillSwitch : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        PillSwitch (Proc&, int paramIndex);
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        juce::ParameterAttachment attach;
        bool on = false;
    };

    /** Stacked + / - buttons for a bool parameter (true = negative). */
    class PolarityButtons : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        PolarityButtons (Proc&, int paramIndex);
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        juce::ParameterAttachment attach;
        bool negative = false;
    };

    //==========================================================================
    /** Two (or more) option pill: MAIN|FX, PHASER|FEEDBACK, Hi|Lo. */
    class Segmented : public juce::Component
    {
    public:
        Segmented (juce::StringArray options, bool vertical = false);
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void setSelected (int i, bool notify = true);
        int getSelected() const { return selected; }
        std::function<void (int)> onChange;
        float fontSize = 12.5f;

    private:
        juce::StringArray options;
        bool vertical;
        int selected = 0;
    };

    //==========================================================================
    /** Choice parameter shown as a drop-down with < > steppers under it. */
    class ChoiceStepper : public juce::Component
    {
    public:
        ChoiceStepper (Proc&, int paramIndex);
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        int getIndex() const { return index; }
        std::function<void()> onChange;

    private:
        void step (int d);
        juce::ParameterAttachment attach;
        juce::StringArray names;
        int index = 0;
    };

    /** Small box that shows a choice/int parameter ("x8", "x1") and pops a menu. */
    class ChoiceBox : public juce::Component
    {
    public:
        ChoiceBox (Proc&, int paramIndex, juce::StringArray displayNames = {});
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool drawBox = true;
        float fontSize = 13.0f;

    private:
        juce::ParameterAttachment attach;
        juce::StringArray names;
        int index = 0;
        int numChoices = 1;
        float start = 0.0f;
    };

    //==========================================================================
    /** Rate display used by the phaser and the LFOs: Hz/tempo toggle,
        retrigger toggle, and a draggable value. */
    class RateBox : public juce::Component, public ModTarget, public Animated, public juce::SettableTooltipClient
    {
    public:
        RateBox (Proc&, int hzParam, int syncParam, int divParam, int retrigParam);
        ~RateBox() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void tick() override;

    private:
        juce::Component& asComponent() override { return *this; }
        bool synced() const;
        bool retrig() const;
        juce::Rectangle<int> syncIcon, retrigIcon, valueArea;
        const int syncP, divP, retrigP;
        float dragStart = 0.0f;
        int dragMode = 0;   // 0 none, 1 value, 2 depth
        float lastShown = -999.0f;
        int lastVersion = -1;
    };

    //==========================================================================
    /** Generic XY pad over two parameters; `background` paints the graph. */
    class XYPad : public juce::Component, public Animated, public juce::SettableTooltipClient
    {
    public:
        XYPad (Proc&, int xParam, int yParam);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void tick() override;

        std::function<void (juce::Graphics&, juce::Rectangle<float>)> background;
        std::function<void (float wheelDelta)> onWheel;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            if (onWheel) onWheel (w.deltaY);
        }
        bool drawCrosshair = true;

    protected:
        virtual juce::Rectangle<float> padArea() const { return getLocalBounds().toFloat().reduced (1.0f); }
        Proc& proc;
        const int xP, yP;
        float lastX = -1, lastY = -1;
        int lastVersion = -1;
    };
}
