/*  Renders the editor to PNGs (main + FX pages) with audio running through
    it so the spectrogram has something to show. Run under Xvfb on Linux:

        CombwarpScreenshot <output-dir> [scale]                            */

#include "../Source/PluginEditor.h"
#include "../Source/Presets/PresetManager.h"
#include <iostream>

namespace
{
    void pump (CombwarpAudioProcessor& p, double seconds, double& t)
    {
        const double fs = 48000.0;
        juce::AudioBuffer<float> b (2, 256);
        juce::MidiBuffer midi;
        const int blocks = (int) (seconds * fs / 256);
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 256; ++i)
            {
                // a bright saw chord with a slow filter-ish wobble
                float v = 0.0f;
                for (double f0 : { 110.0, 164.8, 220.0 })
                {
                    const double ph = std::fmod (t * f0, 1.0);
                    v += (float) (ph * 2.0 - 1.0) * 0.15f;
                }
                b.setSample (0, i, v);
                b.setSample (1, i, v);
                t += 1.0 / fs;
            }
            p.processBlock (b, midi);
            if (k % 4 == 0)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        }
    }

    void snap (juce::Component& ed, const juce::File& f, float scale)
    {
        auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, scale);
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::cout << "wrote " << f.getFullPathName() << "\n";
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "shots");
    const float scale = argc > 2 ? (float) std::atof (argv[2]) : 1.0f;
    out.createDirectory();

    auto proc = std::make_unique<CombwarpAudioProcessor>();
    proc->prepareToPlay (48000.0, 256);
    proc->getPresets().load (1);   // The Comb
    proc->setParam (cw::macro1, 0.4f);

    {
        std::unique_ptr<juce::AudioProcessorEditor> base (proc->createEditor());
        auto& ed = dynamic_cast<CombwarpAudioProcessorEditor&> (*base);
        ed.setSize (CombwarpAudioProcessorEditor::kBaseWidth, CombwarpAudioProcessorEditor::kBaseHeight);
        double t = 0.0;
        pump (*proc, 2.5, t);
        snap (ed, out.getChildFile ("01-main.png"), scale);

        proc->getPresets().load (2);
        pump (*proc, 2.5, t);
        snap (ed, out.getChildFile ("02-main-bells.png"), scale);

        proc->getPresets().load (6);   // Scream: FX on
        ed.showPage (1);
        pump (*proc, 1.0, t);
        snap (ed, out.getChildFile ("03-fx.png"), scale);

        proc->getPresets().load (5);
        ed.showPage (0);
        pump (*proc, 0.5, t);
        snap (ed, out.getChildFile ("04-main-metal.png"), scale);
        ed.getMainPage().showSection (1);
        proc->setParam (cw::subSplit, 1.0f);
        pump (*proc, 0.3, t);
        snap (ed, out.getChildFile ("04b-feedback.png"), scale);
        ed.getMainPage().showSection (0);

        // resize while audio runs: the spectrogram must keep drawing
        ed.setSize (juce::roundToInt (CombwarpAudioProcessorEditor::kBaseWidth * 0.78f),
                    juce::roundToInt (CombwarpAudioProcessorEditor::kBaseHeight * 0.78f));
        proc->setParam (cw::subSplit, 1.0f);
        pump (*proc, 2.0, t);
        snap (ed, out.getChildFile ("05-resized-78.png"), 1.0f);
        ed.setSize (CombwarpAudioProcessorEditor::kBaseWidth / 2, CombwarpAudioProcessorEditor::kBaseHeight / 2);
        pump (*proc, 1.0, t);
        ed.setSize (CombwarpAudioProcessorEditor::kBaseWidth, CombwarpAudioProcessorEditor::kBaseHeight);
        pump (*proc, 0.4, t);
        snap (ed, out.getChildFile ("06-resized-back.png"), 1.0f);
    }
    proc->releaseResources();
    return 0;
}
