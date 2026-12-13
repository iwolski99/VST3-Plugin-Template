#include "CombEngine.h"

namespace cw::dsp
{
//==============================================================================
Hilbert::Hilbert()
{
    // Olli Niemitalo's 2x4 allpass Hilbert pair.
    const double a1[4] = { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 };
    const double a2[4] = { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 };
    for (int i = 0; i < 4; ++i)
    {
        p1[(size_t) i].c = a1[i] * a1[i];
        p2[(size_t) i].c = a2[i] * a2[i];
    }
}

void Hilbert::reset() noexcept
{
    for (auto* arr : { &p1, &p2 })
        for (auto& s : *arr)
            s.x1 = s.x2 = s.y1 = s.y2 = 0;
    delayed = 0;
}

cfloat Hilbert::process (float xin) noexcept
{
    double a = xin, b = xin;
    for (auto& s : p1) a = s.process (a);
    for (auto& s : p2) b = s.process (b);
    const double re = delayed;
    delayed = a;
    return { (float) re, (float) -b };   // sign chosen so the pair rotates with positive frequency
}

//==============================================================================
void computeNotchFreqs (float centre, float pinch, float amount, double fs, float* out) noexcept
{
    // Pinch pulls the stages together: wide = a comb of separate notches,
    // pinched = every stage on one frequency, i.e. a disperser's chirp.
    const double spreadOct = 1.6 * std::pow (1.0 - (double) std::clamp (pinch, 0.0f, 1.0f), 1.5);
    const int count = stagesFor (amount);
    const double mid = (std::max (amount, 1.0f) - 1.0) * 0.5;
    for (int k = 0; k < count; ++k)
    {
        const double f = centre * std::pow (2.0, (k - mid) * spreadOct);
        out[k] = (float) std::clamp (f, 10.0, fs * 0.47);
    }
}

double pinchToQ (float pinch) noexcept
{
    return 0.35 * std::pow (2.0, (double) pinch * 4.6);
}

//==============================================================================
void CombEngine::prepare (double sampleRate, int block)
{
    fs = sampleRate;
    maxBlock = std::max (1, block);
    const int maxDelay = (int) std::ceil (fs * 0.025) + 8;     // +-10 ms with headroom
    const int maxFb    = (int) std::ceil (fs * 0.105) + 8;     // 100 ms
    for (auto& c : ch)
    {
        for (auto& st : c.stages)
        {
            st.dry.prepare (maxDelay);
            st.wet.prepare (maxDelay);
        }
        c.fb.prepare (maxFb);
    }
    rot.assign ((size_t) maxBlock, cfloat {});
    shiftDown.assign ((size_t) maxBlock, cfloat {});
    reset();
}

void CombEngine::reset()
{
    for (auto& c : ch)
    {
        c.hilbert.reset();
        for (auto& st : c.stages)
        {
            st.ap.reset();
            st.dry.reset();
            st.wet.reset();
        }
        c.fb.reset();
        c.fbLp = c.fbHp = {};
    }
    for (auto* r : { &stretchRamp, &delayRamp, &fbDelayRamp, &fbGainRamp, &clipDriveRamp, &clipCeilRamp })
        r->primed = false;
    shiftPhase = 0.0;
    rotPhase = 0.0;
}

void CombEngine::process (float* const* channels, int numChannels, int n, const CombSettings& s) noexcept
{
    numChannels = std::min (numChannels, kMaxChannels);
    n = std::min (n, maxBlock);
    if (n <= 0)
        return;

    //== allpass coefficients for this sub-block =============================
    const float amount = std::clamp (s.amount, 0.0f, (float) kMaxNotches);
    activeNotches = stagesFor (amount);
    lastStageMix = activeNotches > 0 ? amount - (float) (activeNotches - 1) : 1.0f;
    if (activeNotches > 0)
    {
        float freqs[kMaxNotches];
        computeNotchFreqs (s.widthFreq, s.pinch, amount, fs, freqs);
        const double q = pinchToQ (s.pinch);
        for (int k = 0; k < activeNotches; ++k)
        {
            const double w0 = kTwoPi * freqs[k] / fs;
            const double alpha = std::sin (w0) / (2.0 * q);
            const double a0 = 1.0 + alpha;
            c0[(size_t) k] = (1.0 - alpha) / a0;
            c1[(size_t) k] = -2.0 * std::cos (w0) / a0;
        }
    }

    //== control ramps =======================================================
    stretchRamp.set (s.stretchHz, n);
    delayRamp.set (s.delayMs, n);
    fbDelayRamp.set (s.fbDelayMs, n);
    fbGainRamp.set (s.fbOn ? (s.fbNegative ? -1.0f : 1.0f) * 0.985f * s.fbAmount : 0.0f, n);
    clipDriveRamp.set (dbToGain (s.clipDriveDb), n);
    clipCeilRamp.set (dbToGain (s.clipCeilDb), n);

    // Feedback tone: a band between a one-pole high-pass and low-pass.
    {
        const double spanOct = 0.6 + (double) s.fbWidth * 10.0;
        const double hpF = s.fbFreq * std::pow (2.0, -spanOct * 0.5);
        const double lpF = s.fbFreq * std::pow (2.0, spanOct * 0.5);
        fbHpA = (float) std::exp (-kTwoPi * std::clamp (hpF, 2.0, fs * 0.45) / fs);
        fbLpA = lpF >= fs * 0.45 ? 0.0f : (float) std::exp (-kTwoPi * std::max (lpF, 5.0) / fs);
    }

    // Per-sample oscillators shared by both channels.
    const float rotOffset = s.phaseOffset;
    // Ramps are advanced once per sample here, values stored for the channel loop.
    constexpr int kMax = 256;
    float delays[kMax], fbDelays[kMax], fbGains[kMax], drives[kMax], ceils[kMax];
    const int nn = std::min (n, kMax);

    for (int i = 0; i < nn; ++i)
    {
        rotPhase += s.rotationInc;
        rotPhase -= std::floor (rotPhase);
        const double th = rotPhase * kTwoPi + rotOffset;
        rot[(size_t) i] = { (float) std::cos (th), (float) std::sin (th) };

        shiftPhase += stretchRamp.next() / fs;
        shiftPhase -= std::floor (shiftPhase);
        const double sh = shiftPhase * kTwoPi;
        shiftDown[(size_t) i] = { (float) std::cos (sh), (float) -std::sin (sh) };

        delays[i]   = delayRamp.next() * 0.001f * (float) fs;
        fbDelays[i] = std::max (1.0f, fbDelayRamp.next() * 0.001f * (float) fs);
        fbGains[i]  = fbGainRamp.next();
        drives[i]   = clipDriveRamp.next();
        ceils[i]    = clipCeilRamp.next();
    }

    const int stages = std::clamp (s.stack, 1, kMaxStack);
    const int N = activeNotches;
    const bool clip = s.clipOn;

    for (int c = 0; c < numChannels; ++c)
    {
        auto& C = ch[(size_t) c];
        float* data = channels[c];

        for (int i = 0; i < nn; ++i)
        {
            cfloat z = C.hilbert.process (data[i]) * shiftDown[(size_t) i];

            // feedback in
            if (fbGains[i] != 0.0f)
            {
                cfloat f = C.fb.read (fbDelays[i] - 1.0f);
                C.fbLp = f + (C.fbLp - f) * fbLpA;            // low-pass
                const cfloat lpOut = fbLpA > 0.0f ? C.fbLp : f;
                C.fbHp = lpOut + (C.fbHp - lpOut) * fbHpA;    // high-pass = x - lp
                z += (lpOut - C.fbHp) * fbGains[i];
            }

            const float dly = delays[i];
            const float dryD = dly > 0.0f ? dly : 0.0f;
            const float wetD = dly < 0.0f ? -dly : 0.0f;
            const cfloat r = rot[(size_t) i];

            for (int st = 0; st < stages; ++st)
            {
                auto& S = C.stages[(size_t) st];

                // allpass chain on both legs of the complex signal
                double re = z.real(), im = z.imag();
                auto& ap = S.ap;
                for (int k = 0; k < N; ++k)
                {
                    const double inR = re, inI = im;
                    const double a = c0[(size_t) k], b = c1[(size_t) k];
                    const double yr = a * re + ap.s1r[(size_t) k];
                    ap.s1r[(size_t) k] = b * re - b * yr + ap.s2r[(size_t) k];
                    ap.s2r[(size_t) k] = re - a * yr;
                    re = yr;

                    const double yi = a * im + ap.s1i[(size_t) k];
                    ap.s1i[(size_t) k] = b * im - b * yi + ap.s2i[(size_t) k];
                    ap.s2i[(size_t) k] = im - a * yi;
                    im = yi;

                    if (k == N - 1 && lastStageMix < 1.0f)
                    {
                        // fractional amount: fade the last stage in
                        re = inR + (re - inR) * lastStageMix;
                        im = inI + (im - inI) * lastStageMix;
                    }
                }

                S.dry.push (z);
                S.wet.push ({ (float) re, (float) im });
                const cfloat dryLeg = dryD > 0.0f ? S.dry.read (dryD) : z;
                const cfloat wetLeg = wetD > 0.0f ? S.wet.read (wetD) : cfloat ((float) re, (float) im);
                z = (dryLeg + wetLeg * r) * 0.5f;
            }

            // magnitude-domain clipper (phase preserving), plus a hard safety
            float m = std::abs (z);
            if (clip && m > 1.0e-9f)
            {
                const float ce = ceils[i];
                const float target = ce * std::tanh (m * drives[i] / ce);
                z *= target / m;
                m = target;
            }
            if (m > 8.0f)
                z *= 8.0f / m;

            if (fbGains[i] != 0.0f)
                C.fb.push (z);
            else
                C.fb.push ({});

            // back up by Stretch and take the real part
            const cfloat up = std::conj (shiftDown[(size_t) i]);
            data[i] = undenorm ((z * up).real());
        }
    }
}
}
