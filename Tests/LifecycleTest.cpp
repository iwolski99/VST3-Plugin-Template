/*  Constructs, runs and destroys the processor and its editor the way a host
    does, in a few orders, so teardown bugs show up here rather than in a DAW.
    Needs a display (run under Xvfb on Linux). */

#include "../Source/PluginEditor.h"
#include <iostream>

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const bool display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr;
    for (int round = 0; round < 4; ++round)
    {
        auto proc = std::make_unique<CombwarpAudioProcessor>();
        proc->prepareToPlay (44100.0, 512);
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        b.clear();
        proc->processBlock (b, midi);
        if (display)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
            proc->processBlock (b, midi);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
            if (round % 2 == 0) { ed.reset(); proc->processBlock (b, midi); }
            else { proc->releaseResources(); ed.reset(); }
        }
        proc.reset();
    }
    std::cout << "lifecycle ok\n";
    return 0;
}
