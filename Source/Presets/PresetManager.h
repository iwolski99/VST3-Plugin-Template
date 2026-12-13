#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class CombwarpAudioProcessor;

/** Factory presets (built in code) followed by the user's saved presets. */
class PresetManager
{
public:
    explicit PresetManager (CombwarpAudioProcessor&);

    static juce::File userFolder();
    static constexpr const char* kExtension = ".cwpreset";

    void rescan();
    int size() const noexcept;
    juce::String nameAt (int index) const;
    bool isFactory (int index) const noexcept;

    /** Index of the preset currently loaded, or -1 when it was edited/unknown. */
    int currentIndex() const noexcept { return current; }

    void load (int index);
    void next()   { step (1); }
    void previous() { step (-1); }
    void random();

    bool saveUser (const juce::String& name);
    juce::String getCurrentName() const;

private:
    void step (int delta);

    CombwarpAudioProcessor& proc;
    juce::Array<juce::File> userFiles;
    int current = 0;
    juce::Random rng;
};
