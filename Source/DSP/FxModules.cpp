#include "FxModules.h"
#include "../Params/Params.h"

namespace cw::dsp
{
//==============================================================================
// Distortion
//==============================================================================
void Distortion::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& d : dc) d.setCutoff (8.0, fs);
    reset();
}

void Distortion::reset()
{
    for (auto& d : dc) d.reset();
    held.fill (0.0f);
    holdCount.fill (0.0f);
    driveR.primed = outR.primed = mixR.primed = false;
}

float Distortion::shape (int type, float x, float drive) noexcept
{
    const float g = dbToGain (drive * 36.0f);
    const float gx = g * x;
    switch (type)
    {
        case dSoftClip: return std::tanh (gx);
        case dHardClip: return std::clamp (gx, -1.0f, 1.0f);
        case dTube:
        {
            constexpr float b = 0.35f;
            const float t = std::tanh (b);
            return (std::tanh (gx + b) - t) / (1.0f - t * t) * 0.8f;
        }
        case dDiode:
        {
            const float v = gx * 1.5f - 0.4f;
            const float y = v > 0.0f ? 1.0f - std::exp (-v * 2.2f) : -0.1f * (1.0f - std::exp (v));
            return std::clamp (y * 1.15f - 0.05f, -1.0f, 1.0f);
        }
        case dFold:
        {
            float t = (gx + 1.0f) * 0.25f;
            t -= std::floor (t);
            return 1.0f - 4.0f * std::abs (t - 0.5f);
        }
        case dSineFold: return std::sin (gx * 1.5707963f);
        case dRectify:  return std::tanh (std::abs (gx)) * 2.0f - 1.0f;
        case dBitcrush:
        {
            const float q = std::pow (2.0f, 16.0f - drive * 14.5f);
            return std::round (x * q) / q;
        }
        case dDownsample:
        default: return x;
    }
}

void Distortion::process (float* const* ch, int numCh, int n) noexcept
{
    driveR.set (drive, n);
    outR.set (dbToGain (outDb), n);
    mixR.set (mix, n);
    const bool asym = type == dTube || type == dDiode || type == dRectify;
    const float holdLen = 1.0f + drive * drive * 40.0f;

    for (int i = 0; i < n; ++i)
    {
        const float d = driveR.next(), o = outR.next(), m = mixR.next();
        for (int c = 0; c < std::min (numCh, 2); ++c)
        {
            const float x = ch[c][i];
            float y;
            if (type == dDownsample)
            {
                holdCount[(size_t) c] += 1.0f;
                if (holdCount[(size_t) c] >= holdLen)
                {
                    holdCount[(size_t) c] -= holdLen;
                    held[(size_t) c] = x;
                }
                y = held[(size_t) c];
            }
            else
            {
                y = shape (type, x, d);
            }
            if (asym)
                y = dc[(size_t) c].hp (y);
            ch[c][i] = x + (y * o - x) * m;
        }
    }
}

//==============================================================================
// Filter
//==============================================================================
namespace
{
    // Vowel formants (Hz) for A E I O U
    const float kVowels[5][3] = {
        { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 }, { 325, 700, 2530 }
    };
    void vowelAt (float morph, float scale, float out[3])
    {
        const float p = std::clamp (morph, 0.0f, 1.0f) * 4.0f;
        const int a = std::min (3, (int) p);
        const float f = p - (float) a;
        for (int k = 0; k < 3; ++k)
            out[k] = (kVowels[a][k] + (kVowels[a + 1][k] - kVowels[a][k]) * f) * scale;
    }
    double resToQ (double res) { return 0.5 * std::pow (2.0, res * 5.5); }
}

void MultiFilter::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& c : chans)
        c.comb.prepare ((int) (fs / 15.0) + 8);
    reset();
}

void MultiFilter::reset()
{
    for (auto& c : chans)
    {
        c.a.reset(); c.b.reset();
        for (auto& f : c.formant) f.reset();
        c.ladder.fill (0);
        c.comb.reset();
        c.combLp = 0.0f;
        c.screamFb = 0.0f;
    }
    cutR.primed = mixR.primed = false;
}

const char* MultiFilter::thirdKnobLabel (int t)
{
    switch (t)
    {
        case fCombPlus: case fCombMinus: return "Feedback";
        case fFormant:  return "Q";
        default:        return "Res";
    }
}

const char* MultiFilter::fourthKnobLabel (int t)
{
    switch (t)
    {
        case fLBH12: case fLBH24:        return "Morph";
        case fLadder:                    return "";
        case fCombPlus: case fCombMinus: return "Damp";
        case fFormant:                   return "Vowel";
        case fScream:                    return "Tone";
        default:                         return "Morph";
    }
}

double MultiFilter::magnitude (int type, double f, double cutoff, double res, double morph, double sr)
{
    using C = std::complex<double>;
    const C s (0.0, f / cutoff);
    auto lbh = [&] (double q, double m)
    {
        const C den = s * s + s / q + 1.0;
        const C lp = 1.0 / den, bp = (s / q) / den, hp = (s * s) / den;
        return m < 0.5 ? lp + (bp - lp) * (m * 2.0) : bp + (hp - bp) * ((m - 0.5) * 2.0);
    };
    switch (type)
    {
        case fLBH12:  return std::abs (lbh (resToQ (res), morph));
        case fLBH24:  return std::abs (lbh (resToQ (res), morph) * lbh (0.707, morph));
        case fLadder:
        {
            const double k = res * 3.9;
            const C p = (1.0 + s);
            return std::abs ((1.0 + k) / (p * p * p * p + k)) * (1.0 / (1.0 + k * 0.4));
        }
        case fCombPlus: case fCombMinus:
        {
            const double g = (type == fCombPlus ? 1.0 : -1.0) * res * 0.97;
            const C z = std::polar (1.0, -kTwoPi * f / cutoff);
            const double damp = 1.0 / std::sqrt (1.0 + std::pow (f / (20000.0 * std::pow (0.02, morph)), 2.0));
            return (1.0 - std::abs (g) * 0.5) / std::abs (1.0 - g * damp * z);
        }
        case fFormant:
        {
            float v[3];
            vowelAt ((float) morph, (float) (cutoff / 1000.0), v);
            const double q = 3.0 + res * 15.0;
            double sum = 0;
            const double w[3] = { 1.0, 0.7, 0.45 };
            for (int k = 0; k < 3; ++k)
            {
                const C sk (0.0, f / v[k]);
                sum += w[k] * std::abs ((sk / q) / (sk * sk + sk / q + 1.0));
            }
            return sum;
        }
        case fScream:
        {
            const double q = 0.8 + res * 10.0;
            const C den = s * s + s / q + 1.0;
            const C bp = (s / q) / den, lp = 1.0 / den;
            return std::abs (bp + (lp - bp) * (1.0 - morph) * 0.5) * (1.0 + res);
        }
        default: break;
    }
    (void) sr;
    return 1.0;
}

void MultiFilter::process (float* const* ch, int numCh, int n) noexcept
{
    cutR.set (cutoff, n);
    mixR.set (mix, n);
    const double q = resToQ (res);
    const float dg = 1.0f + drive * 8.0f;
    const bool driven = drive > 0.001f && type != fLadder && type != fScream;

    for (int i = 0; i < n; ++i)
    {
        const float fc = cutR.next(), m = mixR.next();
        const bool update = (i & 3) == 0;   // coefficients every 4 samples

        for (int c = 0; c < std::min (numCh, 2); ++c)
        {
            auto& S = chans[(size_t) c];
            const float dry = ch[c][i];
            float x = driven ? std::tanh (dry * dg) / std::sqrt (dg) * 1.4f : dry;
            double y = x;

            switch (type)
            {
                case fLBH12:
                case fLBH24:
                {
                    if (update) { S.a.set (fs, fc, q); S.b.set (fs, fc, 0.707); }
                    auto blend = [&] (const Svf& f)
                    {
                        const double bp = f.bp * f.k;
                        return morph < 0.5f ? f.lp + (bp - f.lp) * (morph * 2.0)
                                            : bp + (f.hp - bp) * ((morph - 0.5) * 2.0);
                    };
                    S.a.tick (x);
                    y = blend (S.a);
                    if (type == fLBH24) { S.b.tick (y); y = blend (S.b); }
                    break;
                }
                case fLadder:
                {
                    const double g = std::tan (kPi * std::clamp ((double) fc, 10.0, fs * 0.45) / fs);
                    const double G = g / (1.0 + g);
                    const double k = res * 3.9;
                    const double ldrive = 1.0 + drive * 6.0;
                    double u = std::tanh ((x - k * S.ladder[3] * 0.98) * ldrive) / std::sqrt (ldrive);
                    for (int st = 0; st < 4; ++st)
                    {
                        // one-pole TPT stage; ladder[] holds the integrator states
                        const double v = (u - S.ladder[(size_t) st]) * G;
                        const double out = v + S.ladder[(size_t) st];
                        S.ladder[(size_t) st] = out + v;
                        u = out;
                    }
                    // keep the stored feedback tap as the stage output, not the state
                    y = u * (1.0 + k * 0.5);
                    break;
                }
                case fCombPlus:
                case fCombMinus:
                {
                    const float g = (type == fCombPlus ? 1.0f : -1.0f) * res * 0.97f;
                    const float d = std::clamp ((float) fs / fc, 2.0f, (float) (S.comb.mask - 4));
                    const float tap = S.comb.read (d - 1.0f);
                    const float dampA = std::exp (-(float) kTwoPi * 20000.0f * std::pow (0.02f, morph) / (float) fs);
                    S.combLp = tap + (S.combLp - tap) * dampA;
                    const float out = x + g * S.combLp;
                    S.comb.push (undenorm (std::tanh (out)));
                    y = out * (1.0f - std::abs (g) * 0.5f);
                    break;
                }
                case fFormant:
                {
                    float v[3];
                    if (update)
                    {
                        vowelAt (morph, fc / 1000.0f, v);
                        const double fq = 3.0 + res * 15.0;
                        for (int k = 0; k < 3; ++k) S.formant[(size_t) k].set (fs, v[k], fq);
                    }
                    const double w[3] = { 1.0, 0.7, 0.45 };
                    y = 0;
                    for (int k = 0; k < 3; ++k)
                    {
                        auto& f = S.formant[(size_t) k];
                        f.tick (x);
                        y += w[k] * f.bp * f.k;
                    }
                    y *= 1.6;
                    break;
                }
                case fScream:
                {
                    const double sq = 0.8 + res * 10.0;
                    if (update) S.a.set (fs, fc, sq);
                    const float sdrive = 1.0f + drive * 10.0f;
                    const double in = std::tanh ((x + S.screamFb * res * 0.7f) * sdrive);
                    S.a.tick (in);
                    const double bp = S.a.bp * S.a.k;
                    S.screamFb = (float) std::tanh (bp * 1.5);
                    y = (bp + (S.a.lp - bp) * (1.0 - morph) * 0.5) * (1.0 + res) / std::sqrt (sdrive) * 1.2;
                    break;
                }
                default: break;
            }

            ch[c][i] = dry + ((float) y - dry) * m;
        }
    }
}

//==============================================================================
// OTT
//==============================================================================
void Ott::prepare (double sampleRate, int)
{
    fs = sampleRate;
    for (auto& c : splits)
    {
        const double f[2] = { 120.0, 2500.0 };
        for (int x = 0; x < 2; ++x)
            for (int k = 0; k < 2; ++k)
            {
                c[(size_t) x].lp[(size_t) k].set (Biquad::lowpass, fs, f[x], 0.70710678);
                c[(size_t) x].hp[(size_t) k].set (Biquad::highpass, fs, f[x], 0.70710678);
            }
    }
    for (auto& a : lowAllpass)
        a.set (Biquad::allpass, fs, 2500.0, 0.70710678);
    reset();
}

void Ott::reset()
{
    for (auto& c : splits)
        for (auto& s : c)
            for (int k = 0; k < 2; ++k) { s.lp[(size_t) k].reset(); s.hp[(size_t) k].reset(); }
    for (auto& a : lowAllpass) a.reset();
    for (auto& e : env) e.fill (0.0f);
    mixR.primed = false;
    for (int b = 0; b < 3; ++b) { bandLevel[(size_t) b] = 0.0f; bandGainDb[(size_t) b] = 0.0f; }
}

void Ott::process (float* const* ch, int numCh, int n) noexcept
{
    numCh = std::min (numCh, 2);
    mixR.set (mix, n);
    const float inGain = dbToGain (driveDb);
    const float tscale = std::pow (10.0f, (time - 0.5f) * 2.0f);
    const float attackS[3]  = { 0.0048f, 0.0135f, 0.0135f };
    const float releaseS[3] = { 0.282f, 0.132f, 0.132f };
    const float downTh[3] = { -40.8f, -35.5f, -35.5f };
    const float upTh[3]   = { -41.8f, -40.0f, -40.0f };
    const float makeup[3] = { 10.3f, 5.7f, 10.3f };
    const float downRatio = 1.0f + down * 65.0f;
    const float upRatio   = 1.0f + up * 3.17f;
    const int st = std::clamp (stack, 1, 3);

    float aCoef[3], rCoef[3];
    for (int b = 0; b < 3; ++b)
    {
        aCoef[b] = std::exp (-1.0f / (attackS[b] * tscale * (float) fs));
        rCoef[b] = std::exp (-1.0f / (releaseS[b] * tscale * (float) fs));
    }

    float peak[3] = { 0, 0, 0 }, gsum[3] = { 0, 0, 0 };

    for (int i = 0; i < n; ++i)
    {
        float band[3][2] = {};
        float dry[2] = { 0, 0 };
        for (int c = 0; c < numCh; ++c)
        {
            dry[c] = ch[c][i];
            const float x = dry[c] * inGain;
            auto& sp = splits[(size_t) c];
            float lo = x, rest = x;
            for (int k = 0; k < 2; ++k) { lo = sp[0].lp[(size_t) k].process (lo); rest = sp[0].hp[(size_t) k].process (rest); }
            float mid = rest, hi = rest;
            for (int k = 0; k < 2; ++k) { mid = sp[1].lp[(size_t) k].process (mid); hi = sp[1].hp[(size_t) k].process (hi); }
            lo = lowAllpass[(size_t) c].process (lo);
            band[0][c] = lo; band[1][c] = mid; band[2][c] = hi;
        }

        for (int b = 0; b < 3; ++b)
        {
            for (int s = 0; s < st; ++s)
            {
                float lvl = 0.0f;
                for (int c = 0; c < numCh; ++c) lvl = std::max (lvl, std::abs (band[b][c]));
                float& e = env[(size_t) s][(size_t) b];
                e = lvl > e ? lvl + (e - lvl) * aCoef[b] : lvl + (e - lvl) * rCoef[b];
                const float db = gainToDb (e + 1.0e-7f);
                float gdb = 0.0f;
                if (db > downTh[b])
                    gdb -= (db - downTh[b]) * (1.0f - 1.0f / downRatio);
                else if (db < upTh[b] && db > -90.0f)
                    gdb += std::min (30.0f, (upTh[b] - db) * (1.0f - 1.0f / upRatio));
                gdb += makeup[b] * std::max (up, down) * (s == 0 ? 1.0f : 0.3f);
                const float g = dbToGain (gdb);
                for (int c = 0; c < numCh; ++c) band[b][c] *= g;
                if (s == 0) gsum[b] += gdb;
            }
            for (int c = 0; c < numCh; ++c) peak[b] = std::max (peak[b], std::abs (band[b][c]));
        }

        const float m = mixR.next();
        for (int c = 0; c < numCh; ++c)
        {
            const float wet = band[0][c] + band[1][c] + band[2][c];
            ch[c][i] = dry[c] + (wet - dry[c]) * m;
        }
    }

    for (int b = 0; b < 3; ++b)
    {
        bandLevel[(size_t) b] = std::max (peak[b], bandLevel[(size_t) b].load() * 0.9f);
        bandGainDb[(size_t) b] = n > 0 ? gsum[b] / (float) n : 0.0f;
    }
}

//==============================================================================
// EQ
//==============================================================================
void TwoBandEq::prepare (double sampleRate)
{
    fs = sampleRate;
    reset();
}

void TwoBandEq::reset()
{
    for (auto& b : filters)
        for (auto& f : b) f.reset();
}

void TwoBandEq::design (Biquad& bq, const Band& b, bool isHigh, double sr)
{
    switch (b.type)
    {
        case eqCut:   bq.set (isHigh ? Biquad::lowpass : Biquad::highpass, sr, b.freq, b.q); break;
        case eqShelf: bq.set (isHigh ? Biquad::highShelf : Biquad::lowShelf, sr, b.freq, std::clamp (b.q, 0.3f, 2.0f), b.gainDb); break;
        case eqPeak:  bq.set (Biquad::peak, sr, b.freq, b.q, b.gainDb); break;
        case eqNotch: default: bq.set (Biquad::notch, sr, b.freq, b.q); break;
    }
}

void TwoBandEq::process (float* const* ch, int numCh, int n) noexcept
{
    numCh = std::min (numCh, 2);
    for (int c = 0; c < numCh; ++c)
    {
        design (filters[0][(size_t) c], lo, false, fs);
        design (filters[1][(size_t) c], hi, true, fs);
        for (int i = 0; i < n; ++i)
        {
            float x = ch[c][i];
            x = filters[0][(size_t) c].process (x);
            x = filters[1][(size_t) c].process (x);
            ch[c][i] = x;
        }
    }
}
}
