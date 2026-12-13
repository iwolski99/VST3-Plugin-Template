#pragma once

#include "PluginProcessor.h"
#include "GUI/CwLookAndFeel.h"
#include "GUI/Header.h"
#include "GUI/MainPage.h"
#include "GUI/FxPage.h"
#include "GUI/LfoSection.h"

//==============================================================================
class CombwarpAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     public juce::DragAndDropContainer,
                                     private juce::Timer
{
public:
    static constexpr int kBaseWidth  = 620;
    static constexpr int kBaseHeight = 742;
    static constexpr float kDefaultScale = 0.78f;   // opens ~22% smaller than the base layout

    explicit CombwarpAudioProcessorEditor (CombwarpAudioProcessor&);
    ~CombwarpAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void showPage (int page);   // 0 main, 1 fx
    void setUiScale (float scale);

    // for the screenshot tool
    cw::ui::LfoSection& getLfoSection() noexcept { return lfo; }
    cw::ui::MainPage& getMainPage() noexcept { return mainPage; }

private:
    void timerCallback() override;
    void tickTree (juce::Component&);
    void showSettings();
    juce::PropertiesFile& settings();

    CombwarpAudioProcessor& proc;
    cw::ui::CwLookAndFeel lnf;

    struct Content : public juce::Component
    {
        void paint (juce::Graphics&) override;
    } content;

    cw::ui::Header header;
    cw::ui::MainPage mainPage;
    cw::ui::FxPage fxPage;
    cw::ui::LfoSection lfo;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::PropertiesFile> props;
    int lastStateVersion = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CombwarpAudioProcessorEditor)
};
