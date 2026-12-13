#pragma once

#include "DspCommon.h"

namespace cw::dsp
{
    /** Splits a real signal into an analytic pair (I + jQ) with two chains of
        allpasses whose phase responses stay 90 degrees apart over ~15 Hz to
        just under Nyquist. */
    struct Hilbert
    {
        struct Stage
        {
            double c = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            double process (double x) noexcept
            {
                const double y = c * (x + y2) - x2;
                x2 = x1; x1 = x; y2 = y1; y1 = y;
                return y;
            }
        };
        std::array<Stage, 4> p1, p2;
        double delayed = 0;

        Hilbert();
        void reset() noexcept;
        cfloat process (float x) noexcept;
    };

    struct CombSettings
    {
        float stretchHz   = 0.0f;
        double rotationInc = 0.0;    // cycles per sample (signed), the phaser rate
        float phaseOffset = 0.0f;    // radians
        float delayMs     = 0.0f;    // > 0 delays the dry leg, < 0 the wet leg
        float widthFreq   = 1000.0f;
        float pinch       = 0.5f;    // 0 = notches spread wide, 1 = pinched into one dispersive cluster
        float amount      = 8.0f;    // number of allpass stages, fractional allowed
        int   stack       = 1;

        bool  fbOn        = false;
        float fbAmount    = 0.0f;
        float fbDelayMs   = 4.0f;
        bool  fbNegative  = false;
        float fbFreq      = 1000.0f;
        float fbWidth     = 1.0f;

        bool  clipOn      = true;
        float clipDriveDb = 0.0f;
        float clipCeilDb  = 0.0f;
    };

    /** Frequencies of the allpass stages that set the notch layout. Shared with
        the editor so the WIDTH display matches what is heard. */
    void computeNotchFreqs (float centre, float pinch, float amount, double fs, float* out) noexcept;
    double pinchToQ (float pinch) noexcept;
    /** Whole stages to run for a fractional amount (the last one is blended in). */
    inline int stagesFor (float amount) noexcept { return std::clamp ((int) std::ceil (amount - 1.0e-4f), 0, 32); }

    /** The comb/phaser core.

        The input is made analytic, frequency-shifted down by Stretch, run
        through `stack` identical stages, shifted back up and the real part
        taken. Each stage sums a delayed dry leg with an allpass-chain wet leg
        whose phase is rotated by a running angle (Rate) - a through-zero
        frequency shift that slides every notch at once without end. Because
        the whole chain sees a shifted spectrum, Stretch moves the harmonic
        notch series by a fixed number of Hz, making it inharmonic. */
    class CombEngine
    {
    public:
        static constexpr int kMaxNotches = 32;
        static constexpr int kMaxStack   = 4;
        static constexpr int kMaxChannels = 2;

        void prepare (double sampleRate, int maxBlock);
        void reset();

        /** Sets the rotation phase in cycles (retrigger / tempo sync). */
        void setRotationPhase (double cycles) noexcept { rotPhase = cycles - std::floor (cycles); }
        double getRotationPhase() const noexcept { return rotPhase; }

        /** Processes one sub-block in place (n <= maxBlock). */
        void process (float* const* channels, int numChannels, int n, const CombSettings& s) noexcept;

        double getSampleRate() const noexcept { return fs; }

    private:
        struct AllpassBank
        {
            // TDF-II states for real and imaginary legs
            std::array<double, kMaxNotches> s1r {}, s2r {}, s1i {}, s2i {};
            void reset() { s1r.fill (0); s2r.fill (0); s1i.fill (0); s2i.fill (0); }
        };

        struct Stage
        {
            AllpassBank ap;
            DelayLine<cfloat> dry, wet;
        };

        struct Channel
        {
            Hilbert hilbert;
            std::array<Stage, kMaxStack> stages;
            DelayLine<cfloat> fb;
            cfloat fbLp {}, fbHp {};
        };

        double fs = 48000.0;
        int maxBlock = 512;
        std::array<Channel, kMaxChannels> ch;

        std::array<double, kMaxNotches> c0 {}, c1 {};
        int activeNotches = 8;
        float lastStageMix = 1.0f;

        double rotPhase = 0.0, shiftPhase = 0.0;
        Ramp stretchRamp, delayRamp, fbDelayRamp, fbGainRamp, clipDriveRamp, clipCeilRamp;
        std::vector<cfloat> rot, shiftDown;
        float fbLpA = 0.0f, fbHpA = 0.0f;
    };
}
