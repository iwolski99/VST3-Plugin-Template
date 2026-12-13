#pragma once

#include "Controls.h"

namespace cw::ui
{
    /** Power symbol bound to the bypass parameter (lit = processing). */
    class PowerButton : public juce::Component
    {
    public:
        explicit PowerButton (Proc&);
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        juce::ParameterAttachment attach;
        bool bypassed = false;
    };

    class GearButton : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
        std::function<void()> onClick;
    };

    /** Dice, < name >, and the ... menu. */
    class PresetBar : public juce::Component, public Animated
    {
    public:
        explicit PresetBar (Proc&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void tick() override;

    private:
        void showPresetList();
        void showMoreMenu();
        void saveAs();
        Proc& proc;
        juce::Rectangle<int> dice, prev, name, next, more;
        juce::String shownName;
    };

    /** Output peak meters with the output-gain triangle under them. */
    class OutputMeter : public juce::Component, public Animated
    {
    public:
        explicit OutputMeter (Proc&);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void tick() override;

    private:
        Proc& proc;
        std::array<float, 2> level {};
        float lastGain = -1.0f;
        juce::Rectangle<float> barArea() const { return getLocalBounds().toFloat().reduced (4.0f, 0.0f).withTrimmedBottom (9.0f); }
    };

    /** One macro: knob, editable name, and its drag handle. */
    class MacroCell : public juce::Component, public Animated
    {
    public:
        MacroCell (Proc&, int macroIndex);
        void resized() override;
        void tick() override;
        void refreshName();

    private:
        Proc& proc;
        const int index;
        ModKnob knob;
        juce::Label name;
        ModSourceHandle handle;
        int lastVersion = -1;
    };

    //==========================================================================
    class Header : public juce::Component
    {
    public:
        explicit Header (Proc&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void refresh();

        Segmented pageSwitch { { "MAIN", "FX" } };
        GearButton gear;

    private:
        Proc& proc;
        PowerButton power;
        PresetBar presets;
        OutputMeter meter;
        std::array<std::unique_ptr<MacroCell>, kNumMacros> macros;
    };
}
