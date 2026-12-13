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

    std::cout << "Sub split\n";
    {
        p->getPresets().load (0);
        p->setParam (widthAmount, 0.0f);
        p->setParam (rate, 0.0f);
        p->setParam (delay, 10.0f);          // notches at 50, 150, 250 Hz ...
        p->prepareToPlay (kFs, kBlock);      // rotation back to 0
        flush (*p);
        const float off50 = sineRms (*p, 50.0);
        p->setParam (subSplit, 1.0f);
        p->setParam (subFreq, 100.0f);
        flush (*p);
        const float on50 = sineRms (*p, 50.0), on250 = sineRms (*p, 250.0);
        check (off50 < ref * 0.1f, "without the split the comb notches 50 Hz (" + juce::String (off50 / ref, 3) + ")");
        check (on50 > ref * 0.85f, "with the split 50 Hz bypasses the comb (" + juce::String (on50 / ref, 3) + ")");
        check (on250 < ref * 0.15f, "...while 250 Hz is still combed (" + juce::String (on250 / ref, 3) + ")");
        p->setParam (delay, 0.0f);
        p->setParam (widthAmount, 8.0f);
        p->setParam (mix, 0.0f);
        flush (*p);
        check (std::abs (sineRms (*p, 100.0) - ref) < ref * 0.02f, "split bands recombine at full level at the crossover");
        p->setParam (subSplit, 0.0f);
        p->setParam (mix, 100.0f);
    }

    std::cout << "Retrigger\n";
    {
        auto phaseAfterNote = [&] (bool retrig, int noteAt)
        {
            p->getPresets().load (0);
            p->setParam (lfoParam (0, lfoSync), 1.0f);
            p->setParam (lfoParam (0, lfoDiv), (float) lfoDivNames().indexOf ("1/4"));
            p->setParam (lfoParam (0, lfoRetrig), retrig ? 1.0f : 0.0f);
            p->testTransport = CombwarpAudioProcessor::TestTransport { true, 120.0, 0.0 };
            juce::AudioBuffer<float> b (2, kBlock);
            juce::MidiBuffer none;
            for (int k = 0; k < 40; ++k)   // ~0.2 s of playback: phase is far from 0
            {
                b.clear();
                p->processBlock (b, none);
                p->testTransport->ppq += kBlock / kFs * 2.0;
            }
            juce::MidiBuffer note;
            note.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), noteAt);
            b.clear();
            p->processBlock (b, note);
            p->testTransport.reset();
            // samples elapsed since the note, as a fraction of one 1/4 cycle (0.5 s at 120 bpm)
            return std::pair<float, float> (p->lfoPhase[0].load(), (float) (kBlock - noteAt) / (float) (kFs * 0.5));
        };
        const auto on = phaseAfterNote (true, 200);
        check (std::abs (on.first - on.second) < 0.02f, "LFO restarts at the note (phase " + juce::String (on.first, 3)
                                                         + ", expected " + juce::String (on.second, 3) + ")");
        const auto off = phaseAfterNote (false, 200);
        check (std::abs (off.first - on.second) > 0.05f, "without retrigger it follows the song (phase " + juce::String (off.first, 3) + ")");

        // phaser rate retrigger: rotation restarts at the note
        p->getPresets().load (0);
        p->setParam (rate, 3.0f);
        p->setParam (rateRetrig, 1.0f);
        sineRms (*p, 200.0, 0.3);
        juce::AudioBuffer<float> b (2, kBlock);
        juce::MidiBuffer note;
        note.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 100);
        b.clear();
        p->processBlock (b, note);
        const double expected = 3.0 * (kBlock - 100) / kFs;
        check (std::abs (p->getRotationPhaseForTests() - expected) < 0.01, "phaser sweep restarts at the note");
    }

    p->releaseResources();
    std::cout << (failures == 0 ? "\nALL PASSED\n" : "\nFAILURES: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
