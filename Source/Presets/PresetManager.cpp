#include "PresetManager.h"
#include "../PluginProcessor.h"

using namespace cw;

namespace
{
    using Proc = CombwarpAudioProcessor;

    struct Factory
    {
        const char* name;
        void (*apply) (Proc&);
    };

    float div (const char* name)     { return (float) rateDivNames().indexOf (name); }
    float lfoDivIdx (const char* name)  { return (float) lfoDivNames().indexOf (name); }

    void lfo (Proc& p, int l, int shape)
    {
        p.lfoShapes[(size_t) l] = LfoShape::preset (shape);
        p.lfoShapeChanged (l);
    }

    const Factory kFactory[] = {
        { "Init", [] (Proc&) {} },

        { "The Comb", [] (Proc& p) {
            p.setParam (stack, 4); p.setParam (wetGain, 1.7f); p.setParam (rate, -1.64f);
            p.setParam (delay, -0.9f); p.setParam (widthFreq, 820.0f); p.setParam (widthPinch, 0.45f);
            p.setParam (widthAmount, 8.0f);
            p.setParam (fbOn, 1); p.setParam (fbAmount, 0.0f); p.setParam (fbDelay, 3.0f);
            p.macroNames.set (0, "Stretch"); p.mods.add (srcMacro1, stretch, 0.32f);
            p.macroNames.set (1, "Feedback"); p.mods.add (srcMacro2, fbAmount, 0.85f);
            p.mods.add (srcLfo1, widthFreq, 0.18f);
        } },

        { "Inharmonic Bells", [] (Proc& p) {
            p.setParam (stretch, 946.4f); p.setParam (stack, 4); p.setParam (rate, -2.07f);
            p.setParam (delay, 2.6f); p.setParam (widthFreq, 1500.0f); p.setParam (widthPinch, 0.60f);
            p.setParam (fbOn, 1); p.setParam (fbAmount, 0.55f); p.setParam (fbDelay, 2.2f);
            p.macroNames.set (0, "Stretch"); p.mods.add (srcMacro1, stretch, 0.25f);
        } },

        { "Barber Pole Up", [] (Proc& p) {
            p.setParam (rate, 0.35f); p.setParam (widthAmount, 16.0f); p.setParam (widthPinch, 0.65f); p.setParam (stack, 2); p.setParam (widthFreq, 700.0f);
        } },

        { "Barber Pole Down", [] (Proc& p) {
            p.setParam (rate, -0.35f); p.setParam (widthAmount, 16.0f); p.setParam (widthPinch, 0.65f); p.setParam (stack, 2); p.setParam (widthFreq, 700.0f);
        } },

        { "Metal Grate", [] (Proc& p) {
            p.setParam (stretch, 364.1f); p.setParam (delay, 2.8f); p.setParam (stack, 4);
            p.setParam (fbOn, 1); p.setParam (fbAmount, 0.82f); p.setParam (fbDelay, 0.8f); p.setParam (fbPolarity, 1);
            p.setParam (fbFreq, 2500.0f); p.setParam (fbWidth, 0.55f); p.setParam (rate, 0.6f);
            p.macroNames.set (0, "Grate"); p.mods.add (srcMacro1, fbDelay, 0.3f);
        } },

        { "Scream", [] (Proc& p) {
            p.setParam (stack, 2); p.setParam (rate, -0.8f); p.setParam (delay, 1.4f);
            p.setParam (distOn, 1); p.setParam (distType, (float) dDiode); p.setParam (distDrive, 55.0f);
            p.setParam (filtOn, 1); p.setParam (filtType, (float) fScream); p.setParam (filtCutoff, 900.0f);
            p.setParam (filtRes, 0.65f); p.setParam (filtDrive, 0.45f); p.setParam (filtMorph, 0.6f);
            p.setParam (ottOn, 1); p.setParam (ottUp, 0.45f); p.setParam (ottDown, 0.6f);
            p.setParam (eqOn, 1); p.setParam (eqLoType, (float) eqCut); p.setParam (eqLoFreq, 90.0f);
            p.setParam (eqHiType, (float) eqShelf); p.setParam (eqHiFreq, 6000.0f); p.setParam (eqHiGain, -4.0f);
            p.setFxOrder ({ 0, 1, 2, 3 });
            p.macroNames.set (0, "Tone"); p.mods.add (srcMacro1, filtCutoff, 0.35f);
            p.macroNames.set (1, "Bend"); p.mods.add (srcMacro2, stretch, 0.28f);
            p.setParam (lfoParam (0, lfoSync), 1); p.setParam (lfoParam (0, lfoDiv), lfoDivIdx ("1/8"));
            lfo (p, 0, 5); p.mods.add (srcLfo1, filtCutoff, 0.25f);
        } },

        { "Tempo Sweep", [] (Proc& p) {
            p.setParam (rateSync, 1); p.setParam (rateDiv, div ("1/1")); p.setParam (stack, 3);
            p.setParam (delay, 1.0f); p.setParam (widthAmount, 8.0f);
            p.setParam (lfoParam (0, lfoSync), 1); p.setParam (lfoParam (0, lfoDiv), lfoDivIdx ("1/2"));
            p.mods.add (srcLfo1, widthFreq, 0.35f);
        } },

        { "Liquid Phaser", [] (Proc& p) {
            p.setParam (widthAmount, 4.0f); p.setParam (widthPinch, 0.75f);
            p.setParam (rate, 0.15f); p.setParam (mix, 70.0f); p.setParam (widthFreq, 600.0f);
            p.mods.add (srcLfo1, widthFreq, 0.4f);
            p.setParam (lfoParam (0, lfoRate), 0.12f);
        } },

        { "Resonant Chord", [] (Proc& p) {
            p.setParam (widthAmount, 0.0f); p.setParam (delay, 4.545f); p.setParam (rate, 0.0f);
            p.setParam (fbOn, 1); p.setParam (fbAmount, 0.9f); p.setParam (fbDelay, 4.545f);
            p.setParam (stack, 2); p.setParam (wetGain, -3.0f);
            p.macroNames.set (0, "Shift"); p.mods.add (srcMacro1, stretch, 0.2f);
        } },

        { "Shimmer Shift", [] (Proc& p) {
            p.setParam (stretch, 120.0f); p.setParam (rate, 0.05f); p.setParam (widthAmount, 2.0f);
            p.setParam (fbOn, 1); p.setParam (fbAmount, 0.7f); p.setParam (fbDelay, 35.0f);
            p.setParam (mix, 60.0f);
        } },

        { "Wobble Comb", [] (Proc& p) {
            p.setParam (stack, 3); p.setParam (delay, 1.8f); p.setParam (rate, 0.0f);
            p.setParam (lfoParam (0, lfoSync), 1); p.setParam (lfoParam (0, lfoDiv), lfoDivIdx ("1/8"));
            p.mods.add (srcLfo1, widthFreq, 0.45f); p.mods.add (srcLfo1, delay, 0.12f);
            p.setParam (ottOn, 1);
            p.macroNames.set (0, "Wobble"); p.mods.add (srcMacro1, lfoParam (0, lfoRate), 0.5f);
        } },
    };
    constexpr int kNumFactory = (int) (sizeof (kFactory) / sizeof (kFactory[0]));
}

//==============================================================================
PresetManager::PresetManager (CombwarpAudioProcessor& p) : proc (p)
{
    rescan();
}

juce::File PresetManager::userFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Combwarp").getChildFile ("Presets");
}

void PresetManager::rescan()
{
    userFiles.clear();
    auto dir = userFolder();
    if (dir.isDirectory())
    {
        userFiles = dir.findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExtension);
        userFiles.sort();
    }
}

int PresetManager::size() const noexcept { return kNumFactory + userFiles.size(); }
bool PresetManager::isFactory (int i) const noexcept { return i >= 0 && i < kNumFactory; }

juce::String PresetManager::nameAt (int i) const
{
    if (isFactory (i)) return kFactory[i].name;
    if (i - kNumFactory < userFiles.size()) return userFiles[i - kNumFactory].getFileNameWithoutExtension();
    return {};
}

void PresetManager::load (int index)
{
    if (index < 0 || index >= size())
        return;
    if (isFactory (index))
    {
        proc.resetToInit();
        kFactory[index].apply (proc);
        proc.presetName = kFactory[index].name;
    }
    else
    {
        auto f = userFiles[index - kNumFactory];
        if (auto xml = juce::parseXML (f))
            proc.restoreState (juce::ValueTree::fromXml (*xml));
        proc.presetName = f.getFileNameWithoutExtension();
    }
    current = index;
    ++proc.stateVersion;
}

void PresetManager::step (int delta)
{
    const int n = size();
    if (n == 0) return;
    int i = current;
    if (i < 0)
        for (int k = 0; k < n; ++k)
            if (nameAt (k) == proc.presetName) { i = k; break; }
    load (((std::max (i, 0) + delta) % n + n) % n);
}

void PresetManager::random()
{
    const int n = size();
    if (n < 2) return;
    int i = current;
    while (i == current) i = rng.nextInt (n);
    load (i);
}

bool PresetManager::saveUser (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty())
        return false;
    auto dir = userFolder();
    dir.createDirectory();
    proc.presetName = name;
    auto file = dir.getChildFile (name + kExtension);
    auto xml = proc.captureState().createXml();
    if (xml == nullptr || ! xml->writeTo (file))
        return false;
    rescan();
    for (int i = 0; i < size(); ++i)
        if (! isFactory (i) && nameAt (i) == name) current = i;
    ++proc.stateVersion;
    return true;
}

juce::String PresetManager::getCurrentName() const { return proc.presetName; }
