#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>
#include "Params/Params.h"
#include "DSP/CombEngine.h"
#include "DSP/FxModules.h"
#include "DSP/Modulation.h"

class PresetManager;

//==============================================================================
class CombwarpAudioProcessor : public juce::AudioProcessor
{
public:
    CombwarpAudioProcessor();
    ~CombwarpAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Combwarp"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //== shared with the editor ==============================================
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    juce::RangedAudioParameter* param (int index) const noexcept { return params[(size_t) index]; }

    cw::ModMatrix mods;

    /** Effective (modulated) normalised value of each parameter, for drawing. */
    std::array<std::atomic<float>, cw::numParams> displayNorm {};

    /** LFO output 0..1 and playhead phase 0..1, for drawing. */
    std::array<std::atomic<float>, cw::kNumLfos> lfoValue {}, lfoPhase {};

    /** LFO curves. Edit on the message thread, then call lfoShapeChanged(). */
    std::array<cw::LfoShape, cw::kNumLfos> lfoShapes;
    void lfoShapeChanged (int lfo);

    /** Module order on the FX page (values are 0 distort, 1 filter, 2 OTT, 3 EQ). */
    std::array<std::atomic<int>, 4> fxOrder;
    void setFxOrder (const std::array<int, 4>& order);
    std::array<int, 4> getFxOrder() const;

    juce::StringArray macroNames { "Macro 1", "Macro 2", "Macro 3", "Macro 4" };
    juce::String presetName { "Init" };

    /** Bumped whenever presets / state replace everything, so the editor refreshes. */
    std::atomic<int> stateVersion { 0 };

    PresetManager& getPresets() noexcept { return *presets; }

    /** Output peak per channel since the editor last read it. */
    std::array<std::atomic<float>, 2> outPeak {};

    cw::dsp::Ott& getOtt() noexcept { return ott; }

    //== analyser tap ========================================================
    static constexpr int kFifoSize = 1 << 16;
    juce::AbstractFifo analyserFifo { kFifoSize };
    std::vector<float> analyserBuffer = std::vector<float> ((size_t) kFifoSize);
    std::atomic<double> currentSampleRate { 48000.0 };

    //== state helpers =======================================================
    /** Everything (parameters + modulation + LFO curves + names) as a tree. */
    juce::ValueTree captureState() const;
    void restoreState (const juce::ValueTree&);
    /** Parameters to defaults, modulation cleared, sine LFOs. */
    void resetToInit();

    /** Sets a parameter from its real-world value (message thread). */
    void setParam (int index, float value);

    /** Used by tests: drives the processor with a host-like transport. */
    struct TestTransport { bool playing = false; double bpm = 120.0; double ppq = 0.0; };
    std::optional<TestTransport> testTransport;
    double getRotationPhaseForTests() const noexcept { return comb.getRotationPhase(); }

private:
    float effective (int index) const noexcept;   // de-normalised, modulated
    float effectiveNorm (int index) const noexcept { return modNorm[(size_t) index]; }
    void updateModulation (int numSamples, double bpm, bool playing, double ppq);
    void runFx (float* const* ch, int numCh, int n);

    juce::AudioProcessorValueTreeState apvts;
    std::array<juce::RangedAudioParameter*, cw::numParams> params {};
    std::array<float, cw::numParams> modNorm {};

    std::array<cw::LfoTable, cw::kNumLfos> lfoTables;
    std::array<double, cw::kNumLfos> lfoPhaseAcc {};
    std::array<float, cw::kNumLfos> lfoSmoothed {};
    std::array<float, cw::numModSources> sourceValues {};

    cw::dsp::CombEngine comb;
    cw::dsp::Distortion dist;
    cw::dsp::MultiFilter filter;
    cw::dsp::Ott ott;
    cw::dsp::TwoBandEq eq;

    juce::AudioBuffer<float> dryBuffer, wetBuffer, lowBuffer, splitDryBuffer;

    // Linkwitz-Riley 4th-order sub split: [channel][lp1, lp2, hp1, hp2]
    std::array<std::array<cw::dsp::Biquad, 4>, 2> splitFilters;
    float splitFreqSet = -1.0f;
    cw::dsp::Ramp splitR;
    std::array<int, 128> notePositions {};
    std::array<cw::dsp::OnePole, 2> dcBlock;
    cw::dsp::Ramp wetGainR, mixR, outR, bypassR;

    bool wasPlaying = false;
    bool retriggerPending = false;
    double fs = 48000.0;
    int maxBlock = 512;

    std::unique_ptr<PresetManager> presets;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CombwarpAudioProcessor)
};
