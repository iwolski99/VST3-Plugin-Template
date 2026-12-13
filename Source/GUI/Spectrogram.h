#pragma once

#include "Controls.h"
#include <juce_dsp/juce_dsp.h>

namespace cw::ui
{
    /** Scrolling log-frequency spectrogram ("waterfall"): newest line on top.

        Two FFT sizes are blended so bass keeps fine frequency detail while
        the top end stays sharp in time. Rendered at the display's physical
        pixel density, one image row per analysis hop. */
    class Spectrogram : public juce::Component, private juce::Timer
    {
    public:
        explicit Spectrogram (Proc&);
        ~Spectrogram() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;

        enum Palette { ice, aurora, ember, greyscale };
        void setPalette (int p);
        int getPalette() const noexcept { return palette; }
        void setSpeed (float rowsPerSecond);
        float getSpeed() const noexcept { return rowsPerSec; }

        static constexpr float kMinHz = 20.0f, kMaxHz = 20000.0f;
        static float xToHz (float xNorm) { return kMinHz * std::pow (kMaxHz / kMinHz, xNorm); }
        static float hzToX (float hz)    { return std::log (std::max (hz, kMinHz) / kMinHz) / std::log (kMaxHz / kMinHz); }

    private:
        void timerCallback() override;
        void ensureImage();
        void buildTables();
        void analyseRow();
        void buildPalette();

        struct Fft
        {
            int order = 0, size = 0;
            std::unique_ptr<juce::dsp::FFT> fft;
            std::vector<float> window, work, db;
            float norm = 1.0f;
            // per output pixel: bin range (fractional) for this FFT
            std::vector<float> binLo, binHi;
            void init (int ord);
            void run (const std::vector<float>& history, int writePos, int mask);
        };

        Proc& proc;
        Fft big, small;

        std::vector<float> history;
        int histMask = 0, histWrite = 0;
        double hopAccum = 0.0;
        double sampleRate = 48000.0;
        float rowsPerSec = 85.0f;

        juce::Image image;          // ring of rows, physical resolution
        int imageRow = 0;           // row that will be written next
        float pixelScale = 1.0f;
        std::vector<float> rowSmooth, pixelHz, pixelBlend;
        std::array<juce::PixelARGB, 256> lut;
        int palette = ice;

        float hoverX = -1.0f;
    };
}
