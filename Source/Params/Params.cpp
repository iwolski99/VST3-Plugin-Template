#include "Params.h"

namespace cw
{
namespace
{
    struct Info { const char* id; const char* label; };

    const Info kInfo[lfoBase] = {
        { "bypass", "Bypass" }, { "outGain", "Output" },
        { "macro1", "Macro 1" }, { "macro2", "Macro 2" }, { "macro3", "Macro 3" }, { "macro4", "Macro 4" },
        { "stretch", "Stretch" }, { "stack", "Stack" }, { "wetGain", "Wet Gain" }, { "mix", "Mix" },
        { "rate", "Rate" }, { "rateSync", "Rate Sync" }, { "rateDiv", "Rate Division" }, { "rateRetrig", "Retrigger" },
        { "phase", "Phase" }, { "delay", "Delay" },
        { "widthFreq", "Width Freq" }, { "widthPinch", "Width Pinch" }, { "widthAmount", "Width Amount" },
        { "fbOn", "Feedback On" }, { "fbAmount", "FB Amount" }, { "fbDelay", "FB Delay" }, { "fbPolarity", "FB Polarity" },
        { "fbFreq", "FB Tone" }, { "fbWidth", "FB Width" },
        { "clipOn", "Clipper" }, { "clipDrive", "Clip Drive" }, { "clipCeiling", "Clip Ceiling" }, { "dcFilter", "DC Filter" },
        { "subSplit", "Sub Split" }, { "subFreq", "Sub Split Freq" },
        { "distOn", "Distort On" }, { "distType", "Distort Type" }, { "distDrive", "Dist Drive" }, { "distOut", "Dist Out" }, { "distMix", "Dist Mix" },
        { "filtOn", "Filter On" }, { "filtType", "Filter Type" }, { "filtCutoff", "Flt Cutoff" }, { "filtRes", "Flt Res" },
        { "filtDrive", "Flt Drive" }, { "filtMorph", "Flt Morph" }, { "filtMix", "Flt Mix" },
        { "ottOn", "OTT On" }, { "ottDrive", "OTT Drive" }, { "ottUp", "OTT Up" }, { "ottDown", "OTT Down" },
        { "ottTime", "OTT Time" }, { "ottStack", "OTT Stack" }, { "ottMix", "OTT Mix" },
        { "eqOn", "EQ On" }, { "eqLoType", "EQ Lo Type" }, { "eqLoFreq", "EQ Lo Freq" }, { "eqLoQ", "EQ Lo Q" }, { "eqLoGain", "EQ Lo Gain" },
        { "eqHiType", "EQ Hi Type" }, { "eqHiFreq", "EQ Hi Freq" }, { "eqHiQ", "EQ Hi Q" }, { "eqHiGain", "EQ Hi Gain" },
    };

    const char* kLfoSuffix[kLfoParams]  = { "rate", "sync", "div", "retrig", "offset", "smooth" };
    const char* kLfoLabel[kLfoParams]   = { "Rate", "Sync", "Division", "Retrig", "Offset", "Smooth" };

    juce::NormalisableRange<float> logRange (float lo, float hi)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (std::sqrt (lo * hi));
        return r;
    }

    juce::NormalisableRange<float> symRange (float lo, float hi, float skew)
    {
        return juce::NormalisableRange<float> (lo, hi, 0.0f, skew, true);
    }

    juce::String hzText (float v, int)
    {
        if (std::abs (v) >= 1000.0f)
            return juce::String (v / 1000.0f, 2) + " kHz";
        return juce::String (v, 1) + " Hz";
    }

    juce::String dbText (float v, int)  { return juce::String (v, 1) + " dB"; }
    juce::String pctText (float v, int) { return juce::String (v, 1) + "%"; }
    juce::String msText (float v, int)  { return juce::String (v, 2) + " ms"; }
    juce::String unitText (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }

    struct Div { const char* name; double beats; };
    const Div kDivs[] = {
        { "1/32", 0.125 }, { "1/16T", 1.0 / 6.0 }, { "1/16", 0.25 }, { "1/16D", 0.375 },
        { "1/8T", 1.0 / 3.0 }, { "1/8", 0.5 }, { "1/8D", 0.75 }, { "1/4T", 2.0 / 3.0 },
        { "1/4", 1.0 }, { "1/4D", 1.5 }, { "1/2", 2.0 }, { "1/1", 4.0 }, { "2/1", 8.0 },
        { "4/1", 16.0 }, { "8/1", 32.0 }
    };
    constexpr int kNumDivs = (int) (sizeof (kDivs) / sizeof (kDivs[0]));
}

juce::String paramID (int index)
{
    if (index < lfoBase)
        return kInfo[index].id;
    const int l = (index - lfoBase) / kLfoParams, k = (index - lfoBase) % kLfoParams;
    return "lfo" + juce::String (l + 1) + "_" + kLfoSuffix[k];
}

juce::String paramLabel (int index)
{
    if (index < lfoBase)
        return kInfo[index].label;
    const int l = (index - lfoBase) / kLfoParams, k = (index - lfoBase) % kLfoParams;
    return "LFO " + juce::String (l + 1) + " " + kLfoLabel[k];
}

bool isModulatable (int i)
{
    switch (i)
    {
        case outGain: case stretch: case wetGain: case mix: case rate: case phase: case delay:
        case widthFreq: case widthPinch: case widthAmount:
        case fbAmount: case fbDelay: case fbFreq: case fbWidth: case clipDrive: case clipCeiling:
        case distDrive: case distOut: case distMix:
        case filtCutoff: case filtRes: case filtDrive: case filtMorph: case filtMix:
        case ottDrive: case ottUp: case ottDown: case ottTime: case ottMix:
        case eqLoFreq: case eqLoQ: case eqLoGain: case eqHiFreq: case eqHiQ: case eqHiGain:
            return true;
        default: break;
    }
    if (i >= lfoBase && i < numParams)
    {
        const int k = (i - lfoBase) % kLfoParams;
        return k == lfoRate || k == lfoOffset || k == lfoSmooth;
    }
    return false;
}

const juce::StringArray& lfoDivNames()
{
    static const juce::StringArray names = [] {
        juce::StringArray s;
        for (auto& d : kDivs) s.add (d.name);
        return s;
    }();
    return names;
}

double lfoDivBeats (int i) { return kDivs[juce::jlimit (0, kNumDivs - 1, i)].beats; }

// Signed list: -8/1 ... -1/32, 0, 1/32 ... 8/1
const juce::StringArray& rateDivNames()
{
    static const juce::StringArray names = [] {
        juce::StringArray s;
        for (int i = kNumDivs - 1; i >= 0; --i) s.add (juce::String ("-") + kDivs[i].name);
        s.add ("0");
        for (auto& d : kDivs) s.add (d.name);
        return s;
    }();
    return names;
}

double rateDivCyclesPerBeat (int i)
{
    const int c = i - kNumDivs;
    if (c == 0) return 0.0;
    const double beats = kDivs[std::abs (c) - 1].beats;
    return (c < 0 ? -1.0 : 1.0) / beats;
}

juce::String amountText (float a)
{
    const float r = std::round (a);
    return "x" + (std::abs (a - r) < 0.05f ? juce::String ((int) r) : juce::String (a, 1));
}

const juce::StringArray& distTypeNames()
{
    static const juce::StringArray n { "Soft Clip", "Hard Clip", "Tube", "Diode", "Fold", "Sine Fold", "Rectify", "Bitcrush", "Downsample" };
    return n;
}

const juce::StringArray& filtTypeNames()
{
    static const juce::StringArray n { "L/B/H 12", "L/B/H 24", "Ladder", "Comb +", "Comb -", "Formant", "Scream" };
    return n;
}

const juce::StringArray& eqTypeNames()
{
    static const juce::StringArray n { "Cut", "Shelf", "Peak", "Notch" };
    return n;
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto fl = [&] (int i, NormalisableRange<float> r, float def, std::function<String (float, int)> txt = {})
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { paramID (i), 1 }, paramLabel (i), r, def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (txt)));
    };
    auto bo = [&] (int i, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramID (i), 1 }, paramLabel (i), def));
    };
    auto ch = [&] (int i, const StringArray& names, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { paramID (i), 1 }, paramLabel (i), names, def));
    };
    auto in = [&] (int i, int lo, int hi, int def)
    {
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { paramID (i), 1 }, paramLabel (i), lo, hi, def));
    };
    const NormalisableRange<float> unit (0.0f, 1.0f);

    bo (bypass, false);
    fl (outGain, { -24.0f, 12.0f }, 0.0f, dbText);
    for (int m = 0; m < kNumMacros; ++m)
        fl (macro1 + m, unit, 0.0f, unitText);

    fl (stretch, symRange (-5000.0f, 5000.0f, 0.3f), 0.0f, hzText);
    in (stack, 1, 4, 1);
    fl (wetGain, { -24.0f, 24.0f }, 0.0f, dbText);
    fl (mix, { 0.0f, 100.0f }, 100.0f, pctText);

    fl (rate, symRange (-20.0f, 20.0f, 0.35f), 0.25f, [] (float v, int) { return String (v, 2) + " Hz"; });
    bo (rateSync, false);
    ch (rateDiv, rateDivNames(), rateDivNames().indexOf ("1/1"));
    bo (rateRetrig, false);
    fl (phase, { -180.0f, 180.0f }, 0.0f, [] (float v, int) { return String (v, 1) + String::fromUTF8 ("\xc2\xb0"); });
    fl (delay, symRange (-10.0f, 10.0f, 0.5f), 0.0f, msText);
    fl (widthFreq, logRange (20.0f, 20000.0f), 1000.0f, hzText);
    fl (widthPinch, unit, 0.5f, unitText);
    {
        NormalisableRange<float> r (0.0f, 32.0f);
        r.setSkewForCentre (8.0f);
        fl (widthAmount, r, 8.0f, [] (float v, int) { return amountText (v); });
    }

    bo (fbOn, false);
    fl (fbAmount, unit, 0.5f, unitText);
    fl (fbDelay, logRange (0.05f, 100.0f), 4.0f, msText);
    bo (fbPolarity, false);
    fl (fbFreq, logRange (20.0f, 20000.0f), 1000.0f, hzText);
    fl (fbWidth, unit, 1.0f, unitText);
    bo (clipOn, true);
    fl (clipDrive, { 0.0f, 24.0f }, 6.0f, dbText);
    fl (clipCeiling, { -24.0f, 0.0f }, -6.0f, dbText);
    bo (dcFilter, true);
    bo (subSplit, false);
    fl (subFreq, logRange (30.0f, 400.0f), 100.0f, hzText);

    bo (distOn, false);
    ch (distType, distTypeNames(), 0);
    fl (distDrive, { 0.0f, 100.0f }, 30.0f, pctText);
    fl (distOut, { -24.0f, 12.0f }, 0.0f, dbText);
    fl (distMix, { 0.0f, 100.0f }, 100.0f, pctText);

    bo (filtOn, false);
    ch (filtType, filtTypeNames(), 0);
    fl (filtCutoff, logRange (20.0f, 20000.0f), 1200.0f, hzText);
    fl (filtRes, unit, 0.3f, unitText);
    fl (filtDrive, unit, 0.0f, unitText);
    fl (filtMorph, unit, 0.0f, unitText);
    fl (filtMix, { 0.0f, 100.0f }, 100.0f, pctText);

    bo (ottOn, false);
    fl (ottDrive, { -12.0f, 24.0f }, 0.0f, dbText);
    fl (ottUp, unit, 0.5f, unitText);
    fl (ottDown, unit, 0.5f, unitText);
    fl (ottTime, unit, 0.5f, unitText);
    in (ottStack, 1, 3, 1);
    fl (ottMix, { 0.0f, 100.0f }, 100.0f, pctText);

    bo (eqOn, false);
    ch (eqLoType, eqTypeNames(), eqShelf);
    fl (eqLoFreq, logRange (20.0f, 20000.0f), 200.0f, hzText);
    fl (eqLoQ, logRange (0.1f, 10.0f), 0.707f, [] (float v, int) { return String (v, 2); });
    fl (eqLoGain, { -24.0f, 24.0f }, 0.0f, dbText);
    ch (eqHiType, eqTypeNames(), eqShelf);
    fl (eqHiFreq, logRange (20.0f, 20000.0f), 5000.0f, hzText);
    fl (eqHiQ, logRange (0.1f, 10.0f), 0.707f, [] (float v, int) { return String (v, 2); });
    fl (eqHiGain, { -24.0f, 24.0f }, 0.0f, dbText);

    for (int l = 0; l < kNumLfos; ++l)
    {
        fl (lfoParam (l, lfoRate), logRange (0.01f, 40.0f), 0.25f, [] (float v, int) { return String (v, 2) + " Hz"; });
        bo (lfoParam (l, lfoSync), false);
        ch (lfoParam (l, lfoDiv), lfoDivNames(), lfoDivNames().indexOf ("1/4"));
        bo (lfoParam (l, lfoRetrig), false);
        fl (lfoParam (l, lfoOffset), unit, 0.0f, unitText);
        fl (lfoParam (l, lfoSmooth), unit, 0.0f, unitText);
    }

    return layout;
}
}
