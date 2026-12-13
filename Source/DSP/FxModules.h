#pragma once

#include "DspCommon.h"
#include <atomic>

namespace cw::dsp
{
    //==========================================================================
    struct Distortion
    {
        int type = 0;
        float drive = 0.3f;     // 0..1
        float outDb = 0.0f;
        float mix = 1.0f;

        void prepare (double fs);
        void reset();
        void process (float* const* ch, int numCh, int n) noexcept;

        /** Static transfer curve used by the display (x in -1..1). */
        static float shape (int type, float x, float drive) noexcept;

    private:
        double fs = 48000.0;
        std::array<OnePole, 2> dc;
        std::array<float, 2> held {};
        std::array<float, 2> holdCount {};
        Ramp driveR, outR, mixR;
    };

    //==========================================================================
    struct MultiFilter
    {
        int type = 0;
        float cutoff = 1000.0f, res = 0.3f, drive = 0.0f, morph = 0.0f, mix = 1.0f;

        void prepare (double fs);
        void reset();
        void process (float* const* ch, int numCh, int n) noexcept;

        /** Magnitude response for the display. */
        static double magnitude (int type, double f, double cutoff, double res, double morph, double fs);

        /** Label for the third knob, which depends on the type. */
        static const char* thirdKnobLabel (int type);
        static const char* fourthKnobLabel (int type);

    private:
        double fs = 48000.0;
        struct Ch
        {
            Svf a, b;
            std::array<Svf, 3> formant;
            std::array<double, 4> ladder {};
            DelayLine<float> comb;
            float combLp = 0.0f;
            float screamFb = 0.0f;
        };
        std::array<Ch, 2> chans;
        Ramp cutR, mixR;
    };

    //==========================================================================
    /** Three-band upward/downward compressor in the style of the classic
        "over the top" multiband preset. */
    struct Ott
    {
        float driveDb = 0.0f, up = 0.5f, down = 0.5f, time = 0.5f, mix = 1.0f;
        int stack = 1;

        void prepare (double fs, int maxBlock);
        void reset();
        void process (float* const* ch, int numCh, int n) noexcept;

        /** Band levels (0..1, post-compression) and gain change in dB for the meters. */
        std::array<std::atomic<float>, 3> bandLevel {}, bandGainDb {};

    private:
        struct Split
        {
            // 4th-order Linkwitz-Riley built from two Butterworth biquads.
            std::array<Biquad, 2> lp, hp;
        };
        double fs = 48000.0;
        std::array<std::array<Split, 2>, 2> splits;   // [channel][crossover]
        std::array<Biquad, 2> lowAllpass;   // keeps the low band in phase with the upper split
        std::array<std::array<float, 3>, 3> env {};   // [stack][band]
        Ramp mixR;
    };

    //==========================================================================
    struct TwoBandEq
    {
        struct Band { int type = 1; float freq = 200.0f, q = 0.707f, gainDb = 0.0f; };
        Band lo, hi { 1, 5000.0f, 0.707f, 0.0f };

        void prepare (double fs);
        void reset();
        void process (float* const* ch, int numCh, int n) noexcept;

        static void design (Biquad& bq, const Band& b, bool isHigh, double fs);

    private:
        double fs = 48000.0;
        std::array<std::array<Biquad, 2>, 2> filters;   // [band][channel]
    };
}
