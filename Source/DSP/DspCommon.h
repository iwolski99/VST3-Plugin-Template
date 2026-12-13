#pragma once

#include <cmath>
#include <complex>
#include <vector>
#include <algorithm>
#include <array>

namespace cw::dsp
{
    using cfloat = std::complex<float>;
    constexpr double kPi    = 3.14159265358979323846;
    constexpr double kTwoPi = 2.0 * kPi;

    inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
    inline float gainToDb (float g) noexcept  { return g > 1.0e-9f ? 20.0f * std::log10 (g) : -180.0f; }

    /** Flushes denormals for the feedback paths. */
    inline float undenorm (float x) noexcept { return std::abs (x) < 1.0e-20f ? 0.0f : x; }

    /** Linear ramp of a control value across a sub-block. */
    struct Ramp
    {
        float current = 0.0f, target = 0.0f, step = 0.0f;
        bool primed = false;

        void set (float t, int samples) noexcept
        {
            if (! primed) { current = t; primed = true; }
            target = t;
            step = samples > 0 ? (target - current) / (float) samples : 0.0f;
            if (samples <= 0) current = target;
        }
        float next() noexcept { current += step; return current; }
        void snap() noexcept { current = target; step = 0.0f; }
    };

    /** Interpolating delay line, power-of-two sized. T is float or cfloat. */
    template <typename T>
    struct DelayLine
    {
        std::vector<T> buf;
        int mask = 0, w = 0;

        void prepare (int maxSamples)
        {
            int size = 1;
            while (size < maxSamples + 4) size <<= 1;
            buf.assign ((size_t) size, T {});
            mask = size - 1;
            w = 0;
        }
        void reset() { std::fill (buf.begin(), buf.end(), T {}); w = 0; }

        void push (T v) noexcept { buf[(size_t) w] = v; w = (w + 1) & mask; }

        /** d = 0 is the most recently pushed sample. */
        T read (float d) const noexcept
        {
            d = std::max (0.0f, std::min (d, (float) (mask - 3)));
            const int di = (int) d;
            const float f = d - (float) di;
            const int i0 = (w - 1 - di) & mask;
            const int i1 = (i0 - 1) & mask;
            if (di < 1)
                return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * f;

            // cubic Hermite through i(-1), i0, i1, i2
            const T ym = buf[(size_t) ((i0 + 1) & mask)];
            const T y0 = buf[(size_t) i0];
            const T y1 = buf[(size_t) i1];
            const T y2 = buf[(size_t) ((i1 - 1) & mask)];
            const T c1 = (y1 - ym) * 0.5f;
            const T c2 = ym - y0 * 2.5f + y1 * 2.0f - y2 * 0.5f;
            const T c3 = (y2 - ym) * 0.5f + (y0 - y1) * 1.5f;
            return ((c3 * f + c2) * f + c1) * f + y0;
        }
    };

    /** RBJ biquad, direct form II transposed, coefficients computed in-place. */
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double s1 = 0, s2 = 0;

        float process (float xin) noexcept
        {
            const double x = xin;
            const double y = b0 * x + s1;
            s1 = b1 * x - a1 * y + s2;
            s2 = b2 * x - a2 * y;
            return (float) y;
        }
        void reset() noexcept { s1 = s2 = 0; }

        enum Type { lowpass, highpass, bandpass, notch, peak, lowShelf, highShelf, allpass };

        void set (Type t, double fs, double f, double q, double gainDb = 0.0) noexcept
        {
            f = std::clamp (f, 5.0, fs * 0.49);
            q = std::max (q, 0.025);
            const double A = std::pow (10.0, gainDb / 40.0);
            const double w0 = kTwoPi * f / fs, cw = std::cos (w0), sw = std::sin (w0);
            const double alpha = sw / (2.0 * q);
            double B0 = 1, B1 = 0, B2 = 0, A0 = 1, A1 = 0, A2 = 0;
            switch (t)
            {
                case lowpass:  B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
                case highpass: B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
                case bandpass: B0 = alpha; B1 = 0; B2 = -alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
                case notch:    B0 = 1; B1 = -2 * cw; B2 = 1; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
                case allpass:  B0 = 1 - alpha; B1 = -2 * cw; B2 = 1 + alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
                case peak:     B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A; A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
                case lowShelf:
                {
                    const double sq = 2 * std::sqrt (A) * alpha;
                    B0 = A * ((A + 1) - (A - 1) * cw + sq); B1 = 2 * A * ((A - 1) - (A + 1) * cw);
                    B2 = A * ((A + 1) - (A - 1) * cw - sq); A0 = (A + 1) + (A - 1) * cw + sq;
                    A1 = -2 * ((A - 1) + (A + 1) * cw);     A2 = (A + 1) + (A - 1) * cw - sq;
                    break;
                }
                case highShelf:
                {
                    const double sq = 2 * std::sqrt (A) * alpha;
                    B0 = A * ((A + 1) + (A - 1) * cw + sq); B1 = -2 * A * ((A - 1) + (A + 1) * cw);
                    B2 = A * ((A + 1) + (A - 1) * cw - sq); A0 = (A + 1) - (A - 1) * cw + sq;
                    A1 = 2 * ((A - 1) - (A + 1) * cw);      A2 = (A + 1) - (A - 1) * cw - sq;
                    break;
                }
            }
            b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
        }

        /** |H(f)| for drawing. */
        double magnitude (double f, double fs) const noexcept
        {
            const std::complex<double> z1 = std::polar (1.0, -kTwoPi * f / fs);
            const auto z2 = z1 * z1;
            return std::abs ((b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2));
        }
    };

    /** One-pole smoother / filter. */
    struct OnePole
    {
        float a = 0.0f, z = 0.0f;
        void setCutoff (double f, double fs) noexcept { a = (float) std::exp (-kTwoPi * std::clamp (f, 1.0, fs * 0.49) / fs); }
        void setTime (double seconds, double fs) noexcept { a = seconds <= 0 ? 0.0f : (float) std::exp (-1.0 / (seconds * fs)); }
        float lp (float x) noexcept { z = x + a * (z - x); return z; }
        float hp (float x) noexcept { return x - lp (x); }
        void reset (float v = 0.0f) noexcept { z = v; }
    };

    /** Topology-preserving state variable filter (Zavalishin / Simper). */
    struct Svf
    {
        double g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
        double ic1 = 0, ic2 = 0;
        double lp = 0, bp = 0, hp = 0;

        void set (double fs, double f, double q) noexcept
        {
            f = std::clamp (f, 10.0, fs * 0.48);
            g = std::tan (kPi * f / fs);
            k = 1.0 / std::max (q, 0.05);
            a1 = 1.0 / (1.0 + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }
        void tick (double v0) noexcept
        {
            const double v3 = v0 - ic2;
            const double v1 = a1 * ic1 + a2 * v3;
            const double v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2 * v1 - ic1;
            ic2 = 2 * v2 - ic2;
            lp = v2; bp = v1; hp = v0 - k * v1 - v2;
        }
        void reset() noexcept { ic1 = ic2 = 0; lp = bp = hp = 0; }
    };
}
