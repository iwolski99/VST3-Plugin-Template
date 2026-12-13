#include "Spectrogram.h"

namespace cw::ui
{
//==============================================================================
void Spectrogram::Fft::init (int ord)
{
    order = ord;
    size = 1 << ord;
    fft = std::make_unique<juce::dsp::FFT> (ord);
    window.resize ((size_t) size);
    // 4-term Blackman-Harris: low side lobes keep the dark gaps between comb lines dark.
    double sum = 0.0;
    for (int i = 0; i < size; ++i)
    {
        const double t = juce::MathConstants<double>::twoPi * i / (size - 1);
        window[(size_t) i] = (float) (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t));
        sum += window[(size_t) i];
    }
    norm = (float) (2.0 / sum);
    work.assign ((size_t) size * 2, 0.0f);
    db.assign ((size_t) size / 2 + 1, -120.0f);
}

void Spectrogram::Fft::run (const std::vector<float>& hist, int writePos, int mask)
{
    for (int i = 0; i < size; ++i)
        work[(size_t) i] = hist[(size_t) ((writePos - size + i) & mask)] * window[(size_t) i];
    std::fill (work.begin() + size, work.end(), 0.0f);
    fft->performFrequencyOnlyForwardTransform (work.data(), true);
    for (int b = 0; b <= size / 2; ++b)
        db[(size_t) b] = 20.0f * std::log10 (work[(size_t) b] * norm + 1.0e-9f);
}

//==============================================================================
Spectrogram::Spectrogram (Proc& p) : proc (p)
{
    big.init (13);    // 8192
    small.init (12);  // 4096
    history.assign (1 << 15, 0.0f);
    histMask = (int) history.size() - 1;
    buildPalette();
    setOpaque (false);
    startTimerHz (60);
}

Spectrogram::~Spectrogram() { stopTimer(); }

void Spectrogram::setPalette (int p)
{
    palette = juce::jlimit (0, 3, p);
    buildPalette();
}

void Spectrogram::setSpeed (float r) { rowsPerSec = juce::jlimit (20.0f, 240.0f, r); }

void Spectrogram::buildPalette()
{
    struct Stop { float pos; juce::uint32 c; };
    std::vector<Stop> stops;
    switch (palette)
    {
        case aurora: stops = { { 0.0f, 0xff07080c }, { 0.3f, 0xff1d0f45 }, { 0.55f, 0xff5b2bd6 }, { 0.75f, 0xff2fb8c9 }, { 0.9f, 0xff9cf5d8 }, { 1.0f, 0xffffffff } }; break;
        case ember:  stops = { { 0.0f, 0xff08070a }, { 0.3f, 0xff3a0b16 }, { 0.55f, 0xffb3261e }, { 0.75f, 0xfff07a1a }, { 0.9f, 0xffffd36b }, { 1.0f, 0xffffffff } }; break;
        case greyscale: stops = { { 0.0f, 0xff07080a }, { 0.5f, 0xff4b525b }, { 1.0f, 0xffffffff } }; break;
        case ice:
        default:     stops = { { 0.0f, 0xff06080d }, { 0.22f, 0xff0a1846 }, { 0.48f, 0xff1d3fd0 }, { 0.68f, 0xff3d7df2 }, { 0.84f, 0xff6ee2f0 }, { 1.0f, 0xfff4feff } }; break;
    }
    for (int i = 0; i < 256; ++i)
    {
        const float t = (float) i / 255.0f;
        size_t k = 1;
        while (k < stops.size() - 1 && stops[k].pos < t) ++k;
        const auto& a = stops[k - 1];
        const auto& b = stops[k];
        const float f = juce::jlimit (0.0f, 1.0f, (t - a.pos) / std::max (1.0e-4f, b.pos - a.pos));
        const auto c = juce::Colour (a.c).interpolatedWith (juce::Colour (b.c), f);
        lut[(size_t) i] = c.getPixelARGB();
    }
}

void Spectrogram::resized()
{
    ensureImage();
}

void Spectrogram::ensureImage()
{
    const int w = std::max (8, juce::roundToInt ((float) getWidth() * pixelScale));
    const int h = std::max (8, juce::roundToInt ((float) getHeight() * pixelScale));
    if (image.isValid() && image.getWidth() == w && image.getHeight() == h)
        return;
    juce::Image fresh (juce::Image::ARGB, w, h, true);
    if (image.isValid())
    {
        // carry the visible history over (unrolled so the newest row is at the top)
        juce::Graphics g (fresh);
        const int oh = image.getHeight(), newest = (imageRow + 1) % oh, first = oh - newest;
        const float rowH = (float) h / (float) oh;
        g.drawImage (image, 0, 0, w, juce::roundToInt (rowH * (float) first), 0, newest, image.getWidth(), first);
        if (newest > 0)
            g.drawImage (image, 0, juce::roundToInt (rowH * (float) first), w, h - juce::roundToInt (rowH * (float) first),
                         0, 0, image.getWidth(), newest);
    }
    image = fresh;
    imageRow = h - 1;   // next row written goes at the bottom of the ring, i.e. "above" row 0
    rowSmooth.assign ((size_t) w, -120.0f);
    buildTables();
}

void Spectrogram::buildTables()
{
    if (! image.isValid()) return;
    const int w = image.getWidth();
    pixelHz.resize ((size_t) w);
    pixelBlend.resize ((size_t) w);
    for (auto* f : { &big, &small })
    {
        f->binLo.resize ((size_t) w);
        f->binHi.resize ((size_t) w);
    }
    for (int x = 0; x < w; ++x)
    {
        const float f0 = xToHz ((float) x / (float) w);
        const float f1 = xToHz ((float) (x + 1) / (float) w);
        pixelHz[(size_t) x] = std::sqrt (f0 * f1);
        // weight of the big FFT: all of it below 250 Hz, none above 1.2 kHz
        const float lx = std::log2 (pixelHz[(size_t) x] / 250.0f) / std::log2 (1200.0f / 250.0f);
        pixelBlend[(size_t) x] = 1.0f - juce::jlimit (0.0f, 1.0f, lx);
        for (auto* f : { &big, &small })
        {
            f->binLo[(size_t) x] = (float) (f0 / sampleRate * f->size);
            f->binHi[(size_t) x] = (float) (f1 / sampleRate * f->size);
        }
    }
}

void Spectrogram::timerCallback()
{
    const double sr = proc.currentSampleRate.load();
    if (std::abs (sr - sampleRate) > 1.0)
    {
        sampleRate = sr;
        buildTables();
    }

    // drain the FIFO into the history ring
    auto& fifo = proc.analyserFifo;
    int ready = fifo.getNumReady();
    const int hop = std::max (16, (int) (sampleRate / rowsPerSec));
    int rowsThisTick = 0;
    constexpr int kMaxRowsPerTick = 12;

    while (ready > 0)
    {
        const int chunk = std::min (ready, hop);
        int s1, n1, s2, n2;
        fifo.prepareToRead (chunk, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) { history[(size_t) histWrite] = proc.analyserBuffer[(size_t) (s1 + i)]; histWrite = (histWrite + 1) & histMask; }
        for (int i = 0; i < n2; ++i) { history[(size_t) histWrite] = proc.analyserBuffer[(size_t) (s2 + i)]; histWrite = (histWrite + 1) & histMask; }
        fifo.finishedRead (n1 + n2);
        ready -= chunk;
        hopAccum += chunk;

        while (hopAccum >= hop)
        {
            hopAccum -= hop;
            if (rowsThisTick < kMaxRowsPerTick)
            {
                analyseRow();
                ++rowsThisTick;
            }
        }
    }
    if (rowsThisTick > 0)
        repaint();
}

void Spectrogram::analyseRow()
{
    if (! image.isValid()) return;
    big.run (history, histWrite, histMask);
    small.run (history, histWrite, histMask);

    const int w = image.getWidth();
    auto sample = [] (const Fft& f, float lo, float hi) -> float
    {
        const int maxBin = f.size / 2;
        if (hi - lo >= 1.0f)
        {
            // several bins under this pixel: keep the loudest so thin lines survive
            const int b0 = juce::jlimit (0, maxBin, (int) std::floor (lo));
            const int b1 = juce::jlimit (0, maxBin, (int) std::ceil (hi));
            float m = -200.0f;
            for (int b = b0; b <= b1; ++b) m = std::max (m, f.db[(size_t) b]);
            return m;
        }
        // finer than a bin: cubic interpolation of the dB curve
        const float c = (lo + hi) * 0.5f;
        const int i = juce::jlimit (1, maxBin - 2, (int) std::floor (c));
        const float t = c - (float) i;
        const float y0 = f.db[(size_t) (i - 1)], y1 = f.db[(size_t) i], y2 = f.db[(size_t) (i + 1)], y3 = f.db[(size_t) (i + 2)];
        const float a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
        const float b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float cc = -0.5f * y0 + 0.5f * y2;
        return ((a * t + b) * t + cc) * t + y1;
    };

    const int row = imageRow;
    juce::Image::BitmapData bd (image, 0, row, w, 1, juce::Image::BitmapData::writeOnly);
    constexpr float floorDb = -100.0f, topDb = -6.0f;

    for (int x = 0; x < w; ++x)
    {
        const float wb = pixelBlend[(size_t) x];
        float v = -200.0f;
        if (wb > 0.0f && wb < 1.0f)
            v = wb * sample (big, big.binLo[(size_t) x], big.binHi[(size_t) x])
                + (1.0f - wb) * sample (small, small.binLo[(size_t) x], small.binHi[(size_t) x]);
        else if (wb >= 1.0f)
            v = sample (big, big.binLo[(size_t) x], big.binHi[(size_t) x]);
        else
            v = sample (small, small.binLo[(size_t) x], small.binHi[(size_t) x]);

        // +3 dB/octave tilt around 1 kHz, so pink-ish material reads flat
        v += 3.0f * std::log2 (pixelHz[(size_t) x] / 1000.0f);

        // fast attack, short decay: steadier image without smearing motion
        float& s = rowSmooth[(size_t) x];
        s = v > s ? v : s + (v - s) * 0.55f;

        float t = (s - floorDb) / (topDb - floorDb);
        t = juce::jlimit (0.0f, 1.0f, t);
        t = std::pow (t, 1.35f);
        const auto px = lut[(size_t) juce::jlimit (0, 255, (int) (t * 255.0f))];
        bd.setPixelColour (x, 0, juce::Colour (px).withAlpha (std::min (1.0f, t * 3.0f)));
    }

    imageRow = (imageRow - 1 + image.getHeight()) % image.getHeight();
}

void Spectrogram::paint (juce::Graphics& g)
{
    // Render at the real on-screen pixel density. Compare the CLAMPED value:
    // comparing the raw one made every paint rebuild (and blank) the image
    // whenever the editor was scaled below 100%.
    const float wanted = juce::jlimit (0.5f, 4.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    if (std::abs (wanted - pixelScale) > 0.05f)
    {
        pixelScale = wanted;
        ensureImage();
    }

    auto r = getLocalBounds().toFloat();
    if (image.isValid())
    {
        // newest row is imageRow + 1; draw from there downwards, wrapping
        const int h = image.getHeight();
        const int newest = (imageRow + 1) % h;
        const int firstPart = h - newest;
        const float rowH = r.getHeight() / (float) h;
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (image, r.getX(), r.getY(), r.getWidth(), rowH * (float) firstPart,
                     0, newest, image.getWidth(), firstPart);
        if (newest > 0)
            g.drawImage (image, r.getX(), r.getY() + rowH * (float) firstPart, r.getWidth(), rowH * (float) newest,
                         0, 0, image.getWidth(), newest);
    }

    // fade the oldest lines into the panel
    juce::ColourGradient fade (col::panel.withAlpha (0.0f), 0.0f, r.getY() + r.getHeight() * 0.55f,
                               col::panel, 0.0f, r.getBottom(), false);
    g.setGradientFill (fade);
    g.fillRect (r.withTrimmedTop (r.getHeight() * 0.55f));

    // Stretch marker: the frequency the notch pattern is mirrored around.
    const float st = std::abs (proc.param (stretch)->convertFrom0to1 (proc.displayNorm[(size_t) stretch].load()));
    const float mx = r.getX() + std::max (2.0f, hzToX (st) * r.getWidth());
    g.setColour (juce::Colours::white.withAlpha (0.75f));
    g.fillRect (mx - 0.75f, r.getY(), 1.5f, r.getHeight() * 0.8f);

    if (proc.param (subSplit)->getValue() > 0.5f)
    {
        const float sx = r.getX() + hzToX (proc.param (subFreq)->convertFrom0to1 (proc.param (subFreq)->getValue())) * r.getWidth();
        g.setColour (juce::Colour (0xffffc46b).withAlpha (0.12f));
        g.fillRect (r.withRight (sx));
        g.setColour (juce::Colour (0xffffc46b).withAlpha (0.7f));
        for (float y = r.getY(); y < r.getBottom(); y += 6.0f)
            g.fillRect (sx - 0.5f, y, 1.0f, 3.0f);
    }

    if (hoverX >= 0.0f)
    {
        const float hz = xToHz (hoverX / r.getWidth());
        g.setColour (col::accent.withAlpha (0.35f));
        g.fillRect (hoverX - 0.5f, r.getY(), 1.0f, r.getHeight());
        const auto txt = hz >= 1000.0f ? juce::String (hz / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
        g.setFont (mono (11.0f));
        auto tb = juce::Rectangle<float> (hoverX + 6.0f, r.getY() + 4.0f, 62.0f, 15.0f);
        if (tb.getRight() > r.getRight()) tb.setX (hoverX - 68.0f);
        g.setColour (col::well.withAlpha (0.8f));
        g.fillRoundedRectangle (tb, 3.0f);
        g.setColour (col::text);
        g.drawText (txt, tb, juce::Justification::centred);
    }
}

void Spectrogram::mouseMove (const juce::MouseEvent& e) { hoverX = e.position.x; repaint(); }
void Spectrogram::mouseExit (const juce::MouseEvent&)   { hoverX = -1.0f; repaint(); }
}
