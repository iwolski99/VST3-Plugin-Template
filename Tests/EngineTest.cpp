/*  DSP and state checks for Combwarp. Build with -DCOMBWARP_BUILD_TESTS=ON,
    then run CombwarpEngineTest. Exits non-zero on the first failure. */

#include "../Source/PluginProcessor.h"
#include "../Source/Presets/PresetManager.h"
#include <iostream>

using namespace cw;

namespace
{
    int failures = 0;
    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    constexpr double kFs = 48000.0;
    constexpr int kBlock = 256;

    /** Feeds a sine through the processor and returns output RMS over the last half. */
    float sineRms (CombwarpAudioProcessor& p, double hz, double seconds = 1.0)
    {
        juce::AudioBuffer<float> b (2, kBlock);
        juce::MidiBuffer midi;
        const int total = (int) (kFs * seconds);
        double sum = 0.0;
        int count = 0;
        for (int start = 0; start < total; start += kBlock)
        {
            for (int i = 0; i < kBlock; ++i)
            {
                const float v = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (start + i) / kFs);
                b.setSample (0, i, v);
                b.setSample (1, i, v);
            }
            p.processBlock (b, midi);
            if (start > total / 2)
                for (int i = 0; i < kBlock; ++i) { sum += b.getSample (0, i) * b.getSample (0, i); ++count; }
        }
        return (float) std::sqrt (sum / std::max (1, count));
    }

    void flush (CombwarpAudioProcessor& p)
    {
        // let parameter ramps settle
        sineRms (p, 100.0, 0.1);
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    auto p = std::make_unique<CombwarpAudioProcessor>();
    p->prepareToPlay (kFs, kBlock);
    const float ref = 0.5f / std::sqrt (2.0f);

    std::cout << "Comb geometry\n";
    {
        p->getPresets().load (0);
        p->setParam (widthAmount, 0.0f);   // x0: pure delay comb
        p->setParam (rate, 0.0f);
        p->setParam (delay, 1.0f);         // 1 ms on the dry leg -> notches at 500, 1500 Hz...
        flush (*p);
        const float at500 = sineRms (*p, 500.0), at1000 = sineRms (*p, 1000.0);
        check (at500 < ref * 0.05f, "1 ms delay cancels 500 Hz (" + juce::String (at500 / ref, 3) + ")");
        check (at1000 > ref * 0.9f, "1 ms delay passes 1 kHz (" + juce::String (at1000 / ref, 3) + ")");

        p->setParam (stretch, 100.0f);
        flush (*p);
        const float s600 = sineRms (*p, 600.0), s500 = sineRms (*p, 500.0);
        check (s600 < ref * 0.08f, "Stretch +100 Hz moves the notch to 600 Hz (" + juce::String (s600 / ref, 3) + ")");
        check (s500 > ref * 0.25f, "...and 500 Hz is no longer notched (" + juce::String (s500 / ref, 3) + ")");

        p->setParam (stretch, 0.0f);
        p->setParam (phase, 180.0f);
        flush (*p);
        const float ph500 = sineRms (*p, 500.0), ph1000 = sineRms (*p, 1000.0);
        check (ph500 > ref * 0.9f && ph1000 < ref * 0.05f, "Phase 180 swaps peaks and notches");
    }

    std::cout << "Mix / bypass\n";
    {
        p->getPresets().load (2);
        p->setParam (mix, 0.0f);
        flush (*p);
        const float dry = sineRms (*p, 440.0);
        check (std::abs (dry - ref) < 0.002f, "Mix 0% is the dry signal");
        p->setParam (mix, 100.0f);
        p->setParam (bypass, 1.0f);
        flush (*p);
        check (std::abs (sineRms (*p, 440.0) - ref) < 0.002f, "Bypass passes the input");
        p->setParam (bypass, 0.0f);
    }

    std::cout << "Every preset, playing, with noise\n";
    {
        juce::Random rng (7);
        juce::AudioBuffer<float> b (2, kBlock);
        juce::MidiBuffer midi;
        for (int i = 0; i < p->getPresets().size(); ++i)
        {
            p->getPresets().load (i);
            // turn every FX module on as a stress test
            for (int on : { distOn, filtOn, ottOn, eqOn }) p->setParam (on, 1.0f);
            p->testTransport = CombwarpAudioProcessor::TestTransport { true, 140.0, 0.0 };
            float peak = 0.0f;
            bool finite = true;
            for (int blk = 0; blk < (int) (kFs * 1.5 / kBlock); ++blk)
            {
                for (int c = 0; c < 2; ++c)
                    for (int s = 0; s < kBlock; ++s)
                        b.setSample (c, s, (rng.nextFloat() * 2.0f - 1.0f) * 0.4f);
                p->processBlock (b, midi);
                p->testTransport->ppq += kBlock / kFs * 140.0 / 60.0;
                for (int c = 0; c < 2; ++c)
                    for (int s = 0; s < kBlock; ++s)
                    {
                        const float v = b.getSample (c, s);
                        finite = finite && std::isfinite (v);
                        peak = std::max (peak, std::abs (v));
                    }
            }
            p->testTransport.reset();
            check (finite && peak < 8.0f, p->getPresets().nameAt (i) + " stays finite (peak " + juce::String (peak, 2) + ")");
        }
    }

    std::cout << "State round trip\n";
    {
        p->getPresets().load (6);
        p->setParam (widthFreq, 1234.0f);
        p->lfoShapes[1] = LfoShape::preset (4);
        p->lfoShapeChanged (1);
        const auto saved = p->captureState();
        const int modsBefore = (int) p->mods.slotsForTarget (filtCutoff).size();

        p->getPresets().load (0);
        juce::MemoryBlock mb;
        {
            auto other = std::make_unique<CombwarpAudioProcessor>();
            other->restoreState (saved);
            other->getStateInformation (mb);
        }
        p->setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (p->param (widthFreq)->convertFrom0to1 (p->param (widthFreq)->getValue()) - 1234.0f) < 1.0f, "parameter restored");
        check ((int) p->mods.slotsForTarget (filtCutoff).size() == modsBefore && modsBefore > 0, "modulation restored");
        check (p->lfoShapes[1].points.size() == LfoShape::preset (4).points.size(), "LFO shape restored");
        check (p->macroNames[0] == "Tone", "macro names restored");
        check (p->getFxOrder()[0] == 0, "FX order restored");
    }

    std::cout << "Modulation\n";
    {
        p->getPresets().load (0);
        p->setParam (lfoParam (0, lfoRate), 5.0f);
        p->mods.add (srcLfo1, widthFreq, 0.5f);
        sineRms (*p, 200.0, 0.5);
        const float a = p->displayNorm[widthFreq].load();
        sineRms (*p, 200.0, 0.05);
        const float b2 = p->displayNorm[widthFreq].load();
        check (std::abs (a - b2) > 1.0e-3f, "LFO moves its target");
    }

    p->releaseResources();
    std::cout << (failures == 0 ? "\nALL PASSED\n" : "\nFAILURES: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
