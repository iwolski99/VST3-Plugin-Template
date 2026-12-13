#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets/PresetManager.h"

using namespace cw;

namespace
{
    constexpr int kSubBlock = 32;
}

//==============================================================================
CombwarpAudioProcessor::CombwarpAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    auto& all = getParameters();
    jassert (all.size() == numParams);
    for (int i = 0; i < numParams; ++i)
    {
        params[(size_t) i] = dynamic_cast<juce::RangedAudioParameter*> (all[i]);
        jassert (params[(size_t) i] != nullptr && params[(size_t) i]->getParameterID() == paramID (i));
        modNorm[(size_t) i] = params[(size_t) i]->getValue();
        displayNorm[(size_t) i] = modNorm[(size_t) i];
    }

    const int defaultOrder[4] = { 1, 0, 2, 3 };
    for (int i = 0; i < 4; ++i)
        fxOrder[(size_t) i] = defaultOrder[i];

    for (int l = 0; l < kNumLfos; ++l)
    {
        lfoShapes[(size_t) l] = LfoShape::preset (0);
        lfoShapeChanged (l);
    }

    presets = std::make_unique<PresetManager> (*this);
}

CombwarpAudioProcessor::~CombwarpAudioProcessor() = default;

//==============================================================================
bool CombwarpAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void CombwarpAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate;
    currentSampleRate = sampleRate;
    maxBlock = std::max (1, samplesPerBlock);

    comb.prepare (fs, kSubBlock);
    dist.prepare (fs);
    filter.prepare (fs);
    ott.prepare (fs, kSubBlock);
    eq.prepare (fs);

    dryBuffer.setSize (2, maxBlock, false, true, true);
    wetBuffer.setSize (2, maxBlock, false, true, true);
    lowBuffer.setSize (2, maxBlock, false, true, true);
    splitDryBuffer.setSize (2, maxBlock, false, true, true);
    for (auto& ch : splitFilters) for (auto& f : ch) f.reset();
    splitFreqSet = -1.0f;
    splitR.primed = false;
    for (auto& d : dcBlock) { d.setCutoff (6.0, fs); d.reset(); }
    for (auto* r : { &wetGainR, &mixR, &outR, &bypassR }) r->primed = false;
    lfoSmoothed.fill (0.0f);
    wasPlaying = false;
}

void CombwarpAudioProcessor::releaseResources() {}

//==============================================================================
float CombwarpAudioProcessor::effective (int index) const noexcept
{
    return params[(size_t) index]->convertFrom0to1 (modNorm[(size_t) index]);
}

void CombwarpAudioProcessor::lfoShapeChanged (int lfo)
{
    lfoTables[(size_t) lfo].build (lfoShapes[(size_t) lfo]);
}

void CombwarpAudioProcessor::setFxOrder (const std::array<int, 4>& order)
{
    std::array<bool, 4> seen {};
    for (int v : order)
        if (v < 0 || v > 3 || seen[(size_t) v]) return;
        else seen[(size_t) v] = true;
    for (int i = 0; i < 4; ++i)
        fxOrder[(size_t) i] = order[(size_t) i];
}

std::array<int, 4> CombwarpAudioProcessor::getFxOrder() const
{
    return { fxOrder[0].load(), fxOrder[1].load(), fxOrder[2].load(), fxOrder[3].load() };
}

//==============================================================================
void CombwarpAudioProcessor::updateModulation (int n, double bpm, bool playing, double ppq)
{
    // 1. LFOs, using last sub-block's modulated rates.
    for (int l = 0; l < kNumLfos; ++l)
    {
        const bool sync   = params[(size_t) lfoParam (l, lfoSync)]->getValue() > 0.5f;
        const bool retrig = params[(size_t) lfoParam (l, lfoRetrig)]->getValue() > 0.5f;
        const int div     = juce::roundToInt (params[(size_t) lfoParam (l, lfoDiv)]->convertFrom0to1 (params[(size_t) lfoParam (l, lfoDiv)]->getValue()));
        double& ph = lfoPhaseAcc[(size_t) l];

        if (retriggerPending && retrig)
            ph = 0.0;

        if (sync)
        {
            const double beats = lfoDivBeats (div);
            if (playing && ! retrig)
                ph = ppq / beats;
            else
                ph += (bpm / 60.0) / beats * n / fs;
        }
        else
        {
            ph += effective (lfoParam (l, lfoRate)) * n / fs;
        }
        ph -= std::floor (ph);

        const double readPhase = ph + effective (lfoParam (l, lfoOffset));
        const float raw = lfoTables[(size_t) l].lookup (readPhase);
        const float sm = effective (lfoParam (l, lfoSmooth));
        const float tau = sm * sm * 0.6f;
        float& s = lfoSmoothed[(size_t) l];
        if (tau <= 1.0e-4f) s = raw;
        else s = raw + (s - raw) * std::exp (-(float) n / (tau * (float) fs));

        sourceValues[(size_t) (srcLfo1 + l)] = s;
        lfoValue[(size_t) l] = s;
        lfoPhase[(size_t) l] = (float) (readPhase - std::floor (readPhase));
    }
    for (int m = 0; m < kNumMacros; ++m)
        sourceValues[(size_t) (srcMacro1 + m)] = params[(size_t) (macro1 + m)]->getValue();

    // 2. Base values + modulation.
    for (int i = 0; i < numParams; ++i)
        modNorm[(size_t) i] = params[(size_t) i]->getValue();

    for (auto& slot : mods.slots)
    {
        const int src = slot.source.load (std::memory_order_relaxed);
        if (src < 0 || src >= numModSources) continue;
        const int dst = slot.target.load (std::memory_order_relaxed);
        if (dst < 0 || dst >= numParams) continue;
        modNorm[(size_t) dst] += slot.depth.load (std::memory_order_relaxed) * sourceValues[(size_t) src];
    }
    for (int i = 0; i < numParams; ++i)
    {
        modNorm[(size_t) i] = juce::jlimit (0.0f, 1.0f, modNorm[(size_t) i]);
        displayNorm[(size_t) i].store (modNorm[(size_t) i], std::memory_order_relaxed);
    }
}

void CombwarpAudioProcessor::runFx (float* const* ch, int numCh, int n)
{
    auto on = [this] (int p) { return params[(size_t) p]->getValue() > 0.5f; };
    auto choice = [this] (int p) { return juce::roundToInt (params[(size_t) p]->convertFrom0to1 (params[(size_t) p]->getValue())); };

    for (int slot = 0; slot < 4; ++slot)
    {
        switch (fxOrder[(size_t) slot].load (std::memory_order_relaxed))
        {
            case 0:
                if (! on (distOn)) break;
                dist.type  = choice (distType);
                dist.drive = effective (distDrive) * 0.01f;
                dist.outDb = effective (distOut);
                dist.mix   = effective (distMix) * 0.01f;
                dist.process (ch, numCh, n);
                break;
            case 1:
                if (! on (filtOn)) break;
                filter.type   = choice (filtType);
                filter.cutoff = effective (filtCutoff);
                filter.res    = effective (filtRes);
                filter.drive  = effective (filtDrive);
                filter.morph  = effective (filtMorph);
                filter.mix    = effective (filtMix) * 0.01f;
                filter.process (ch, numCh, n);
                break;
            case 2:
                if (! on (ottOn)) break;
                ott.driveDb = effective (ottDrive);
                ott.up      = effective (ottUp);
                ott.down    = effective (ottDown);
                ott.time    = effective (ottTime);
                ott.stack   = choice (ottStack);
                ott.mix     = effective (ottMix) * 0.01f;
                ott.process (ch, numCh, n);
                break;
            case 3:
                if (! on (eqOn)) break;
                eq.lo = { choice (eqLoType), effective (eqLoFreq), effective (eqLoQ), effective (eqLoGain) };
                eq.hi = { choice (eqHiType), effective (eqHiFreq), effective (eqHiQ), effective (eqHiGain) };
                eq.process (ch, numCh, n);
                break;
            default: break;
        }
    }
}

void CombwarpAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min (2, buffer.getNumChannels());
    for (int c = numCh; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);
    if (numSamples == 0 || numCh == 0)
        return;

    if (numSamples > dryBuffer.getNumSamples())
    {
        // Host sent a bigger block than announced: grow (rare, not real-time safe but correct).
        dryBuffer.setSize (2, numSamples, false, true, true);
        wetBuffer.setSize (2, numSamples, false, true, true);
        lowBuffer.setSize (2, numSamples, false, true, true);
        splitDryBuffer.setSize (2, numSamples, false, true, true);
    }

    //== transport ===========================================================
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (testTransport)
    {
        bpm = testTransport->bpm; ppq = testTransport->ppq; playing = testTransport->playing;
    }
    else if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) ppq = *p;
            playing = pos->getIsPlaying();
        }
    }
    bpm = juce::jlimit (20.0, 999.0, bpm);

    // Note-ons retrigger at their exact sample: sub-blocks are cut at each one.
    int numNotes = 0;
    for (const auto meta : midi)
        if (meta.getMessage().isNoteOn() && numNotes < (int) notePositions.size())
            notePositions[(size_t) numNotes++] = juce::jlimit (0, numSamples - 1, meta.samplePosition);
    std::sort (notePositions.begin(), notePositions.begin() + numNotes);
    int nextNote = 0;
    if (playing && ! wasPlaying)
        retriggerPending = true;
    wasPlaying = playing;

    for (int c = 0; c < numCh; ++c)
    {
        dryBuffer.copyFrom (c, 0, buffer, c, 0, numSamples);
        wetBuffer.copyFrom (c, 0, buffer, c, 0, numSamples);
    }

    //== sub-blocks ==========================================================
    for (int start = 0, n = 0; start < numSamples; start += n)
    {
        while (nextNote < numNotes && notePositions[(size_t) nextNote] <= start)
        {
            retriggerPending = true;
            ++nextNote;
        }
        n = std::min (kSubBlock, numSamples - start);
        if (nextNote < numNotes)
            n = std::min (n, notePositions[(size_t) nextNote] - start);
        const double subPpq = ppq + (double) start / fs * bpm / 60.0;

        updateModulation (n, bpm, playing, subPpq);

        // rotation (phaser rate)
        const bool rateSyncOn = params[rateSync]->getValue() > 0.5f;
        const bool rateRetrigOn = params[rateRetrig]->getValue() > 0.5f;
        dsp::CombSettings s;
        if (rateSyncOn)
        {
            const int div = juce::roundToInt (params[rateDiv]->convertFrom0to1 (params[rateDiv]->getValue()));
            const double cpb = rateDivCyclesPerBeat (div);
            s.rotationInc = cpb * bpm / 60.0 / fs;
            if (playing && ! rateRetrigOn)
                comb.setRotationPhase (subPpq * cpb);
        }
        else
        {
            s.rotationInc = effective (rate) / fs;
        }
        if (retriggerPending && rateRetrigOn)
            comb.setRotationPhase (0.0);
        retriggerPending = false;

        s.stretchHz   = effective (stretch);
        s.phaseOffset = effective (phase) * (float) (dsp::kPi / 180.0);
        s.delayMs     = effective (delay);
        s.widthFreq   = effective (widthFreq);
        s.pinch       = effective (widthPinch);
        s.amount      = effective (widthAmount);
        s.stack       = juce::roundToInt (params[stack]->convertFrom0to1 (params[stack]->getValue()));
        s.fbOn        = params[fbOn]->getValue() > 0.5f;
        s.fbAmount    = effective (fbAmount);
        s.fbDelayMs   = effective (fbDelay);
        s.fbNegative  = params[fbPolarity]->getValue() > 0.5f;
        s.fbFreq      = effective (fbFreq);
        s.fbWidth     = effective (fbWidth);
        s.clipOn      = params[clipOn]->getValue() > 0.5f;
        s.clipDriveDb = effective (clipDrive);
        s.clipCeilDb  = effective (clipCeiling);

        float* wetPtrs[2] = { wetBuffer.getWritePointer (0, start), wetBuffer.getWritePointer (numCh > 1 ? 1 : 0, start) };

        // Sub split: lows go around the comb (and still through the FX).
        // LR4 bands sum back to an allpass: flat level, no latency.
        {
            const float sf = effective (subFreq);
            if (std::abs (sf - splitFreqSet) > 0.01f)
            {
                splitFreqSet = sf;
                for (auto& ch : splitFilters)
                {
                    ch[0].set (dsp::Biquad::lowpass, fs, sf, 0.70710678);
                    ch[1].set (dsp::Biquad::lowpass, fs, sf, 0.70710678);
                    ch[2].set (dsp::Biquad::highpass, fs, sf, 0.70710678);
                    ch[3].set (dsp::Biquad::highpass, fs, sf, 0.70710678);
                }
            }
            splitR.set (params[subSplit]->getValue() > 0.5f ? 1.0f : 0.0f, n);
            for (int i = 0; i < n; ++i)
            {
                const float sw = splitR.next();
                for (int c = 0; c < numCh; ++c)
                {
                    auto& f = splitFilters[(size_t) c];
                    const float x = wetPtrs[c][i];
                    const float lo = f[1].process (f[0].process (x));
                    const float hi = f[3].process (f[2].process (x));
                    wetPtrs[c][i] = x + (hi - x) * sw;
                    lowBuffer.setSample (c, start + i, lo * sw);
                    splitDryBuffer.setSample (c, start + i, x + (lo + hi - x) * sw);
                }
            }
        }

        comb.process (wetPtrs, numCh, n, s);

        // wet gain, DC filter, dry/wet mix
        wetGainR.set (dsp::dbToGain (effective (wetGain)), n);
        mixR.set (effective (mix) * 0.01f, n);
        const bool dc = params[dcFilter]->getValue() > 0.5f;
        float* outPtrs[2] = { buffer.getWritePointer (0, start), buffer.getWritePointer (numCh > 1 ? 1 : 0, start) };
        for (int i = 0; i < n; ++i)
        {
            const float g = wetGainR.next(), m = mixR.next();
            for (int c = 0; c < numCh; ++c)
            {
                float w = wetPtrs[c][i] * g;
                if (dc) w = dcBlock[(size_t) c].hp (w);
                w += lowBuffer.getSample (c, start + i);
                const float d = splitDryBuffer.getSample (c, start + i);
                outPtrs[c][i] = d + (w - d) * m;
            }
        }

        runFx (outPtrs, numCh, n);

        // output gain + bypass crossfade
        outR.set (dsp::dbToGain (effective (outGain)), n);
        bypassR.set (params[bypass]->getValue() > 0.5f ? 1.0f : 0.0f, n);
        for (int i = 0; i < n; ++i)
        {
            const float o = outR.next(), b = bypassR.next();
            for (int c = 0; c < numCh; ++c)
            {
                const float d = dryBuffer.getSample (c, start + i);
                float y = outPtrs[c][i] * o;
                if (! std::isfinite (y)) y = 0.0f;
                outPtrs[c][i] = y + (d - y) * b;
            }
        }
    }

    //== meters + analyser ===================================================
    for (int c = 0; c < 2; ++c)
    {
        const float pk = buffer.getMagnitude (std::min (c, numCh - 1), 0, numSamples);
        outPeak[(size_t) c] = std::max (outPeak[(size_t) c].load(), pk);
    }

    {
        const auto* l = buffer.getReadPointer (0);
        const auto* r = buffer.getReadPointer (numCh > 1 ? 1 : 0);
        int s1, n1, s2, n2;
        analyserFifo.prepareToWrite (numSamples, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) analyserBuffer[(size_t) (s1 + i)] = 0.5f * (l[i] + r[i]);
        for (int i = 0; i < n2; ++i) analyserBuffer[(size_t) (s2 + i)] = 0.5f * (l[n1 + i] + r[n1 + i]);
        analyserFifo.finishedWrite (n1 + n2);
    }
}

//==============================================================================
void CombwarpAudioProcessor::setParam (int index, float value)
{
    auto* p = params[(size_t) index];
    p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void CombwarpAudioProcessor::resetToInit()
{
    for (int i = 0; i < numParams; ++i)
        params[(size_t) i]->setValueNotifyingHost (params[(size_t) i]->getDefaultValue());
    mods.clear();
    for (int l = 0; l < kNumLfos; ++l)
    {
        lfoShapes[(size_t) l] = LfoShape::preset (0);
        lfoShapeChanged (l);
    }
    macroNames = { "Macro 1", "Macro 2", "Macro 3", "Macro 4" };
    setFxOrder ({ 1, 0, 2, 3 });
    presetName = "Init";
    ++stateVersion;
}

juce::ValueTree CombwarpAudioProcessor::captureState() const
{
    auto state = const_cast<juce::AudioProcessorValueTreeState&> (apvts).copyState();
    state.removeChild (state.getChildWithName ("Extra"), nullptr);

    juce::ValueTree extra ("Extra");
    auto order = getFxOrder();
    extra.setProperty ("fxOrder", juce::String (order[0]) + "," + juce::String (order[1]) + "," + juce::String (order[2]) + "," + juce::String (order[3]), nullptr);
    extra.setProperty ("macroNames", macroNames.joinIntoString ("|"), nullptr);
    extra.setProperty ("preset", presetName, nullptr);

    for (int l = 0; l < kNumLfos; ++l)
    {
        juce::ValueTree t ("Lfo");
        t.setProperty ("index", l, nullptr);
        t.setProperty ("shape", lfoShapes[(size_t) l].toString(), nullptr);
        extra.appendChild (t, nullptr);
    }
    for (auto& slot : mods.slots)
    {
        const int src = slot.source.load(), dst = slot.target.load();
        if (src < 0 || dst < 0) continue;
        juce::ValueTree m ("Mod");
        m.setProperty ("source", src, nullptr);
        m.setProperty ("target", paramID (dst), nullptr);
        m.setProperty ("depth", slot.depth.load(), nullptr);
        extra.appendChild (m, nullptr);
    }
    state.appendChild (extra, nullptr);
    return state;
}

void CombwarpAudioProcessor::restoreState (const juce::ValueTree& tree)
{
    if (! tree.hasType (apvts.state.getType()))
        return;

    auto copy = tree.createCopy();
    auto extra = copy.getChildWithName ("Extra");
    copy.removeChild (extra, nullptr);

    // Parameters missing from an older state fall back to their defaults.
    for (int i = 0; i < numParams; ++i)
        params[(size_t) i]->setValueNotifyingHost (params[(size_t) i]->getDefaultValue());
    apvts.replaceState (copy);
    for (int i = 0; i < numParams; ++i)
        params[(size_t) i]->sendValueChangedMessageToListeners (params[(size_t) i]->getValue());

    mods.clear();
    for (int l = 0; l < kNumLfos; ++l)
        lfoShapes[(size_t) l] = LfoShape::preset (0);
    macroNames = { "Macro 1", "Macro 2", "Macro 3", "Macro 4" };

    if (extra.isValid())
    {
        auto order = juce::StringArray::fromTokens (extra.getProperty ("fxOrder").toString(), ",", "");
        if (order.size() == 4)
            setFxOrder ({ order[0].getIntValue(), order[1].getIntValue(), order[2].getIntValue(), order[3].getIntValue() });

        auto names = juce::StringArray::fromTokens (extra.getProperty ("macroNames").toString(), "|", "");
        for (int m = 0; m < juce::jmin (4, names.size()); ++m)
            if (names[m].isNotEmpty()) macroNames.set (m, names[m]);

        presetName = extra.getProperty ("preset", "Init").toString();

        for (auto child : extra)
        {
            if (child.hasType ("Lfo"))
            {
                const int l = child.getProperty ("index");
                if (l >= 0 && l < kNumLfos)
                    lfoShapes[(size_t) l] = LfoShape::fromString (child.getProperty ("shape").toString());
            }
            else if (child.hasType ("Mod"))
            {
                const int src = child.getProperty ("source");
                const auto id = child.getProperty ("target").toString();
                for (int i = 0; i < numParams; ++i)
                    if (paramID (i) == id && isModulatable (i))
                        mods.add (src, i, (float) child.getProperty ("depth"));
            }
        }
    }
    for (int l = 0; l < kNumLfos; ++l)
        lfoShapeChanged (l);
    ++stateVersion;
}

void CombwarpAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = captureState().createXml())
        copyXmlToBinary (*xml, destData);
}

void CombwarpAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        restoreState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* CombwarpAudioProcessor::createEditor()
{
    return new CombwarpAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CombwarpAudioProcessor();
}
