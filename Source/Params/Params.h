#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/*  Every automatable parameter, in creation order. The enum value equals the
    parameter's index in AudioProcessor::getParameters(), so the modulation
    matrix and the DSP can address parameters by a plain int. */
namespace cw
{
    enum P : int
    {
        bypass, outGain, macro1, macro2, macro3, macro4,

        // comb core
        stretch, stack, wetGain, mix,

        // phaser
        rate, rateSync, rateDiv, rateRetrig, phase, delay,
        widthFreq, widthPinch, widthAmount,

        // feedback + utility
        fbOn, fbAmount, fbDelay, fbPolarity, fbFreq, fbWidth,
        clipOn, clipDrive, clipCeiling, dcFilter,
        subSplit, subFreq,

        // FX: distort
        distOn, distType, distDrive, distOut, distMix,
        // FX: filter
        filtOn, filtType, filtCutoff, filtRes, filtDrive, filtMorph, filtMix,
        // FX: OTT
        ottOn, ottDrive, ottUp, ottDown, ottTime, ottStack, ottMix,
        // FX: EQ
        eqOn, eqLoType, eqLoFreq, eqLoQ, eqLoGain, eqHiType, eqHiFreq, eqHiQ, eqHiGain,

        // LFOs: kLfoParams consecutive parameters each
        lfoBase,
        numParams = lfoBase + 4 * 6
    };

    constexpr int kNumLfos      = 4;
    constexpr int kNumMacros    = 4;
    constexpr int kLfoParams    = 6;
    enum LfoParam { lfoRate, lfoSync, lfoDiv, lfoRetrig, lfoOffset, lfoSmooth };

    constexpr int lfoParam (int lfo, LfoParam p) noexcept { return lfoBase + lfo * kLfoParams + (int) p; }

    /** Parameter ID string for an index ("stretch", "lfo2_rate", ...). */
    juce::String paramID (int index);

    /** Short UI label ("Stretch", "LFO 2 Rate", ...). */
    juce::String paramLabel (int index);

    /** True for continuous parameters a modulation source may target. */
    bool isModulatable (int index);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    //== tempo divisions ======================================================
    /** Unsigned divisions used by the LFOs, in beats per cycle. */
    const juce::StringArray& lfoDivNames();
    double lfoDivBeats (int index);

    /** Signed divisions for the phaser rate (negative = sweep downwards).
        Index 0 is the slowest negative, the centre is "0" (stopped). */
    const juce::StringArray& rateDivNames();
    /** Cycles per beat, signed. */
    double rateDivCyclesPerBeat (int index);

    /** "x8", or "x7.5" for a fractional amount. */
    juce::String amountText (float amount);

    const juce::StringArray& distTypeNames();
    const juce::StringArray& filtTypeNames();
    const juce::StringArray& eqTypeNames();

    enum DistType   { dSoftClip, dHardClip, dTube, dDiode, dFold, dSineFold, dRectify, dBitcrush, dDownsample, numDistTypes };
    enum FiltType   { fLBH12, fLBH24, fLadder, fCombPlus, fCombMinus, fFormant, fScream, numFiltTypes };
    enum EqType     { eqCut, eqShelf, eqPeak, eqNotch };
}
