#pragma once

#include "Controls.h"

namespace cw::ui
{
    class FxPage;

    /** One module row: power dot, name, drag grip, then module controls. */
    class FxRow : public juce::Component, public Animated
    {
    public:
        FxRow (Proc&, FxPage&, int moduleId, juce::String name, int powerParam);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void tick() override;

        const int moduleId;

    protected:
        virtual void layoutModule() = 0;
        virtual void tickModule() {}
        /** Area for the selector + display box. */
        static juce::Rectangle<int> boxArea() { return { 120, 8, 180, 56 }; }
        static juce::Rectangle<int> knobSlot (int i) { return { 302 + i * 50, 4, 50, 64 }; }
        static juce::Rectangle<int> mixSlot() { return { 544, 4, 50, 64 }; }
        void addKnob (std::unique_ptr<ModKnob>&, int param, const juce::String& label);
        void updateDim();

        Proc& proc;
        FxPage& page;
        juce::String name;
        PowerDot power;
        bool draggingRow = false;
    };

    class FxPage : public juce::Component, public Animated
    {
    public:
        explicit FxPage (Proc&);
        ~FxPage() override;
        void resized() override;
        void tick() override;

        void rowDragged (FxRow&, int deltaY);
        void rowDropped (FxRow&);
        void layoutRows (bool animate);

    private:
        Proc& proc;
        std::array<std::unique_ptr<FxRow>, 4> rows;   // indexed by module id
        std::array<int, 4> shownOrder { -1, -1, -1, -1 };
        int dragStartY = 0;
    };
}
