#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "Analysis.h"
#include "Style.h"

namespace wss
{
//==============================================================================
class WaveformView : public ScaledView
{
public:
    WaveformView (WaveformHistory& h, SampleScope& s) : hist (h), scope (s) { setOpaque (true); }

    void setParams (float timeSec, float zoomDb, bool lrMode, bool scopeMode_, double sr)
    {
        time = timeSec; zoom = zoomDb; lr = lrMode; scopeMode = scopeMode_; sampleRate = sr;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const int W = getWidth(), H = getHeight();
        g.fillAll (col::panel);
        if (W < 8 || H < 24) return;

        const int lanes = lr ? 2 : 1;
        const float gain = juce::Decibels::decibelsToGain (zoom);
        const float pad = juce::jlimit (8.0f, 16.0f, (float) H * 0.06f);

        for (int c = 0; c < lanes; ++c)
        {
            mn[c].assign ((size_t) W, 0.0f);
            mx[c].assign ((size_t) W, 0.0f);
        }

        float windowMs = 0.0f;
        dots = false;
        const long long rawN = (long long) std::llround ((double) time * sampleRate);
        const bool useRaw = scopeMode || rawN <= 32768;
        if (! useRaw)
        {
            const int S = juce::jlimit (1, hist.getCapacity() - 2, (int) std::lround ((double) time * hist.slicesPerSec()));
            for (int x = 0; x < W; ++x)
            {
                const auto s = hist.aggregate (x, W, S);
                if (lr) { mn[0][(size_t) x] = s.minL; mx[0][(size_t) x] = s.maxL; mn[1][(size_t) x] = s.minR; mx[1][(size_t) x] = s.maxR; }
                else    { mn[0][(size_t) x] = std::min (s.minL, s.minR); mx[0][(size_t) x] = std::max (s.maxL, s.maxR); }
            }
        }
        else
        {
            // sample-accurate view (oscilloscope, or very short scrolling windows)
            const int N = scopeMode ? juce::jlimit (64, 30000, (int) std::lround (time * 0.005 * sampleRate))
                                    : juce::jlimit (8, 32768, (int) rawN);
            windowMs = (float) (1000.0 * N / sampleRate);
            if (scopeMode) scope.getWindow (N, ! lr, sL, sR);
            else           scope.getRecent (N, sL, sR);
            rawCount = N;
            for (int c = 0; c < lanes; ++c)
                for (int x = 0; x < W; ++x)
                {
                    if (N >= W)
                    {
                        const int i0 = (int) ((long long) x * N / W);
                        const int i1 = std::min (N - 1, (int) ((long long) (x + 1) * N / W));
                        float lo = rawSample (c, i0), hi = lo;
                        for (int i = i0 + 1; i <= i1; ++i) { const float v = rawSample (c, i); lo = std::min (lo, v); hi = std::max (hi, v); }
                        mn[c][(size_t) x] = lo; mx[c][(size_t) x] = hi;
                    }
                    else
                    {
                        const float p = (float) x * (float) (N - 1) / (float) std::max (1, W - 1);
                        const int i0 = (int) p; const int i1 = std::min (N - 1, i0 + 1);
                        const float fr = p - (float) i0;
                        const float v = rawSample (c, i0) * (1.0f - fr) + rawSample (c, i1) * fr;
                        mn[c][(size_t) x] = mx[c][(size_t) x] = v;
                    }
                }
            dots = N > 1 && (long long) N * 6 <= W;
        }

        float peakAbs = 0.0f;
        for (int c = 0; c < lanes; ++c)
            for (int x = 0; x < W; ++x)
                peakAbs = std::max ({ peakAbs, std::abs (mn[c][(size_t) x]), std::abs (mx[c][(size_t) x]) });

        const float laneH = (float) H / (float) lanes;

        // vertical time grid
        for (int k = 1; k <= 3; ++k)
        {
            const float x = (float) W * (float) k / 4.0f;
            g.setColour (col::grid.brighter (0.15f));
            g.drawVerticalLine ((int) x, 0.0f, (float) H);
            const float back = (1.0f - (float) k / 4.0f);
            juce::String t = scopeMode ? "-" + juce::String (windowMs * back, 1) + " ms"
                                       : "-" + juce::String (time * back, time < 1.0f ? 3 : 1) + " s";
            drawLabel (g, t, { x + 5.0f, (float) H - 22.0f, 90.0f, 16.0f }, juce::Justification::centredLeft,
                       mf (8.5f), col::textDim);
        }

        for (int c = 0; c < lanes; ++c)
        {
            const float y0 = laneH * (float) c;
            const float cy = y0 + laneH * 0.5f;
            const float halfH = laneH * 0.5f - pad;

            if (c > 0) { g.setColour (col::border); g.drawHorizontalLine ((int) y0, 0.0f, (float) W); }

            // dB grid
            int first = std::min (0, -6 * (int) std::ceil (zoom / 6.0f));
            for (int i = 0; i < 2; ++i)
            {
                const int level = first - 6 * i;
                const float amp = juce::Decibels::decibelsToGain ((float) level) * gain;
                if (amp > 1.001f || amp < 0.02f) continue;
                for (int sgn = -1; sgn <= 1; sgn += 2)
                {
                    const float y = cy + (float) sgn * amp * halfH;
                    g.setColour (col::grid);
                    g.drawHorizontalLine ((int) y, 80.0f, (float) W);
                }
                drawLabel (g, juce::String (level) + ".0 dB", { 12.0f, cy - amp * halfH - 8.0f, 64.0f, 16.0f },
                           juce::Justification::centredLeft, mf (8.5f), col::textDim);
            }

            g.setColour (col::textDim.withAlpha (0.55f));
            g.drawHorizontalLine ((int) cy, 0.0f, (float) W);

            drawEnvelope (g, mn[c], mx[c], cy, halfH, gain);

            if (dots)
            {
                g.setColour (col::white);
                for (int i = 0; i < rawCount; ++i)
                {
                    const float xx = (float) i * (float) (W - 1) / (float) std::max (1, rawCount - 1) + 0.5f;
                    const float yy = cy - juce::jlimit (-1.05f, 1.05f, rawSample (c, i) * gain) * halfH;
                    g.fillEllipse (xx - 2.3f, yy - 2.3f, 4.6f, 4.6f);
                }
            }
        }

        // peak label
        const float pk = peakAbs > 0.0f ? juce::Decibels::gainToDecibels (peakAbs, -100.0f) : -100.0f;
        drawLabel (g, "PEAK", { (float) W - 150.0f, 6.0f, 62.0f, 16.0f }, juce::Justification::centredRight,
                   mf (8.5f, true, 0.1f), col::text);
        drawLabel (g, fmtDb (pk) + " dB", { (float) W - 86.0f, 6.0f, 78.0f, 16.0f }, juce::Justification::centredRight,
                   mf (9.0f, true), col::white);

        g.setColour (col::border);
        g.drawRect (getLocalBounds().toFloat(), 1.0f);
    }

private:
    void drawEnvelope (juce::Graphics& g, const std::vector<float>& lo, const std::vector<float>& hi,
                       float cy, float halfH, float gain)
    {
        const int W = (int) lo.size();
        auto yTop = [&] (int i) { return cy - juce::jlimit (-1.05f, 1.05f, hi[(size_t) i] * gain) * halfH - 0.45f; };
        auto yBot = [&] (int i) { return cy - juce::jlimit (-1.05f, 1.05f, lo[(size_t) i] * gain) * halfH + 0.45f; };

        juce::Path p;
        p.startNewSubPath (0.5f, yTop (0));
        for (int i = 1; i < W; ++i) p.lineTo ((float) i + 0.5f, yTop (i));
        for (int i = W - 1; i >= 0; --i) p.lineTo ((float) i + 0.5f, std::max (yBot (i), yTop (i) + 1.6f));
        p.closeSubPath();

        g.setColour (col::blue.withAlpha (0.55f));
        g.strokePath (p, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (col::white.withAlpha (0.96f));
        g.fillPath (p);
    }

    float rawSample (int lane, int i) const
    {
        return lr ? (lane == 0 ? sL[(size_t) i] : sR[(size_t) i]) : 0.5f * (sL[(size_t) i] + sR[(size_t) i]);
    }

    WaveformHistory& hist;
    SampleScope& scope;
    bool dots = false;
    int rawCount = 0;
    float time = 10.0f, zoom = 0.0f;
    bool lr = false, scopeMode = false;
    double sampleRate = 48000.0;
    std::vector<float> mn[2], mx[2], sL, sR;
};

//==============================================================================
inline juce::String noteName (double f)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (f <= 0.0) return {};
    const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
    const int n = (int) std::lround (midi);
    const int cents = (int) std::lround ((midi - n) * 100.0);
    const int oct = (int) std::floor ((double) n / 12.0) - 1;
    return juce::String (names[((n % 12) + 12) % 12]) + juce::String (oct) + " " + (cents >= 0 ? "+" : "") + juce::String (cents) + " ct";
}

inline juce::String freqText (double f)
{
    return f < 1000.0 ? juce::String (f, 1) + " Hz" : juce::String (f / 1000.0, 2) + " kHz";
}

inline float freqToX (double f, float W) { return (float) (std::log10 (f / 20.0) / 3.0) * W; }
inline double xToFreq (float x, float W)  { return 20.0 * std::pow (10.0, 3.0 * (double) x / (double) W); }

// level of the spectrum (dB) at a frequency band, with tilt compensation
inline float levelAtBand (const std::vector<float>& db, double sr, double f0, double f1, float tiltDbPerOct)
{
    const double binF = sr / (double) SpectrumEngine::N;
    const double b0 = f0 / binF, b1 = f1 / binF;
    float v;
    if (b1 - b0 < 1.0)
    {
        const double bc = 0.5 * (b0 + b1);
        const int i = juce::jlimit (0, SpectrumEngine::numBins - 2, (int) bc);
        const float fr = (float) (bc - i);
        v = db[(size_t) i] * (1.0f - fr) + db[(size_t) i + 1] * fr;
    }
    else
    {
        const int i0 = juce::jlimit (0, SpectrumEngine::numBins - 1, (int) std::ceil (b0));
        const int i1 = juce::jlimit (i0, SpectrumEngine::numBins - 1, (int) std::floor (b1));
        v = db[(size_t) i0];
        for (int i = i0 + 1; i <= i1; ++i) v = std::max (v, db[(size_t) i]);
    }
    return v + tiltDbPerOct * (float) std::log2 (std::sqrt (f0 * f1) / 1000.0);
}

class SpectrumView : public ScaledView
{
public:
    explicit SpectrumView (SpectrumEngine& e) : eng (e) { setOpaque (true); }

    void setParams (bool lrMode, float tilt_) { lr = lrMode; tilt = tilt_; repaint(); }

    void setHoverX (float x) { hoverX = x; repaint(); }
    void mouseMove (const juce::MouseEvent& e) override { hoverX = e.position.x; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override { hoverX = e.position.x; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hoverX = -1.0f; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        g.fillAll (col::panel);
        if (W < 40 || H < 60) return;

        const float yTop = 2.0f, yBot = H - 23.0f;
        auto yOf = [&] (float db) { return yTop + juce::jlimit (0.0f, 1.0f, -db / 80.0f) * (yBot - yTop); };

        // vertical frequency grid
        for (int dec = 10; dec <= 10000; dec *= 10)
            for (int m = 1; m <= 9; ++m)
            {
                const double f = (double) dec * m;
                if (f < 20.0 || f > 20000.0) continue;
                const bool strong = (m == 1 && dec >= 100);
                g.setColour (strong ? col::gridStrong : col::grid);
                g.drawVerticalLine ((int) freqToX (f, W), yTop, yBot);
            }
        // horizontal dB grid
        for (int d = -12; d >= -72; d -= 12)
        {
            g.setColour (col::grid);
            g.drawHorizontalLine ((int) yOf ((float) d), 0.0f, W);
            drawLabel (g, juce::String (d), { W - 46.0f, yOf ((float) d) - 8.0f, 40.0f, 16.0f },
                       juce::Justification::centredRight, mf (8.5f), col::textDim);
        }
        // frequency labels
        static const std::pair<double, const char*> labels[] = { { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" },
                                                                 { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" } };
        for (auto& l : labels)
            drawLabel (g, l.second, { freqToX (l.first, W) - 24.0f, H - 19.0f, 48.0f, 16.0f },
                       juce::Justification::centred, mf (8.5f), col::textDim);

        const int cols = (int) W;
        const double sr = eng.getSampleRate();
        const int chans = lr ? 2 : 1;
        const juce::Colour lineCols[2] = { lr ? juce::Colour (0xff8fd0ff) : col::white, juce::Colour (0xffffb27a) };

        for (int c = 0; c < chans; ++c)
        {
            juce::Path line, holdLine;
            for (int x = 0; x < cols; ++x)
            {
                const double f0 = xToFreq ((float) x, W), f1 = xToFreq ((float) x + 1.0f, W);
                const float v = levelAtBand (eng.db[c], sr, f0, f1, tilt);
                const float h = levelAtBand (eng.hold[c], sr, f0, f1, tilt);
                const float px = (float) x + 0.5f;
                if (x == 0) { line.startNewSubPath (px, yOf (v)); holdLine.startNewSubPath (px, yOf (h)); }
                else        { line.lineTo (px, yOf (v)); holdLine.lineTo (px, yOf (h)); }
            }

            g.setColour (juce::Colours::white.withAlpha (0.28f));
            g.strokePath (holdLine, juce::PathStrokeType (1.0f));

            juce::Path fill (line);
            fill.lineTo (W, yBot);
            fill.lineTo (0.0f, yBot);
            fill.closeSubPath();
            if (lr)
                g.setColour (lineCols[c].withAlpha (0.14f));
            else
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2f5a82).withAlpha (0.85f), 0.0f, yTop,
                                                         juce::Colour (0xff0f1a26).withAlpha (0.9f), 0.0f, yBot, false));
            g.fillPath (fill);

            g.setColour (lineCols[c]);
            g.strokePath (line, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // title / tilt
        drawLabel (g, "SPECTRUM", { W - 130.0f, 6.0f, 122.0f, 16.0f }, juce::Justification::centredRight,
                   mf (8.5f, true, 0.12f), col::white);
        drawLabel (g, "TILT +" + juce::String (tilt, 1) + " dB/OCT", { W - 160.0f, 22.0f, 152.0f, 14.0f },
                   juce::Justification::centredRight, mf (7.0f, false, 0.08f), col::textDim);

        // hover read-out: frequency, note and level under the mouse
        if (hoverX >= 0.0f && hoverX <= W)
        {
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.drawVerticalLine ((int) hoverX, yTop, yBot);

            const double f = xToFreq (hoverX, W);
            const float px = std::floor (hoverX);
            const double b0 = xToFreq (px, W), b1 = xToFreq (px + 1.0f, W);
            juce::String level;
            if (! lr)
                level = fmtDb (levelAtBand (eng.db[0], sr, b0, b1, tilt)) + " dB";
            else
                level = "L " + fmtDb (levelAtBand (eng.db[0], sr, b0, b1, tilt)) + "   R " + fmtDb (levelAtBand (eng.db[1], sr, b0, b1, tilt));

            const float k = std::max (1.0f, us);
            const float bw = (lr ? 150.0f : 98.0f) * k, bh = 50.0f * k, lineH = bh / 3.0f;
            float bx = hoverX + 7.0f;
            if (bx + bw > W - 4.0f) bx = hoverX - 7.0f - bw;
            const juce::Rectangle<float> box (bx, yBot - bh - 6.0f, bw, bh);
            g.setColour (juce::Colour (0xf0101319));
            g.fillRect (box);
            g.setColour (col::border);
            g.drawRect (box, 1.0f);
            auto line = [&] (int i) { return juce::Rectangle<float> (box.getX() + 7.0f, box.getY() + lineH * (float) i + 1.0f, bw - 14.0f, lineH); };
            drawLabel (g, freqText (f), line (0), juce::Justification::centredLeft, mf (8.5f, true), col::white);
            drawLabel (g, noteName (f), line (1), juce::Justification::centredLeft, mf (8.5f, true), col::blue);
            drawLabel (g, level, line (2), juce::Justification::centredLeft, mf (8.5f, true), col::green);
        }

        g.setColour (col::border);
        g.drawRect (getLocalBounds().toFloat(), 1.0f);
    }

private:
    SpectrumEngine& eng;
    bool lr = false;
    float tilt = 4.5f;
    float hoverX = -1.0f;
};

//==============================================================================
class SpectrogramView : public ScaledView
{
public:
    static constexpr int imgW = 2400, imgH = 768;

    explicit SpectrogramView (SpectrumEngine& e)
        : eng (e), img (juce::Image::ARGB, imgW, imgH, true)
    {
        setOpaque (true);
        for (int i = 0; i < 256; ++i)
        {
            const float t = (float) i / 255.0f;
            lut[i] = ramp (t);
        }
        juce::Graphics g (img);
        g.fillAll (lut[0]);
    }

    void advance (float tilt, double dt, float timeSec, bool lr)
    {
        colAcc += dt * (double) imgW / (double) std::max (1.0f, timeSec);
        int n = (int) colAcc;
        colAcc -= n;
        n = std::min (n, 60);
        for (int i = 0; i < n; ++i) writeColumn (tilt, lr);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        g.fillAll (col::panel);
        const auto area = getLocalBounds().reduced (1);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

        const int oldPart = imgW - wpos;
        const int dw = (int) std::lround ((float) area.getWidth() * (float) oldPart / (float) imgW);
        g.drawImage (img, area.getX(), area.getY(), dw, area.getHeight(), wpos, 0, oldPart, imgH);
        if (wpos > 0)
            g.drawImage (img, area.getX() + dw, area.getY(), area.getWidth() - dw, area.getHeight(), 0, 0, wpos, imgH);

        static const std::pair<double, const char*> labels[] = { { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" },
                                                                 { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" } };
        for (auto& l : labels)
        {
            const float y = H - freqToX (l.first, H);
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.drawHorizontalLine ((int) y, 0.0f, W);
            drawLabel (g, l.second, { 6.0f, y - 8.0f, 40.0f, 16.0f }, juce::Justification::centredLeft,
                       mf (8.5f), col::text);
        }
        drawLabel (g, "SPECTRO", { W - 130.0f, 6.0f, 122.0f, 16.0f }, juce::Justification::centredRight,
                   mf (8.5f, true, 0.12f), col::white);
        g.setColour (col::border);
        g.drawRect (getLocalBounds().toFloat(), 1.0f);
    }

    void prepare (double) { rowsDirty = true; }

private:
    static juce::Colour ramp (float t)
    {
        struct Stop { float p; juce::uint8 r, g, b; };
        static const Stop s[] = { { 0.00f, 12, 14, 19 }, { 0.30f, 24, 48, 82 }, { 0.55f, 46, 112, 190 },
                                  { 0.80f, 140, 205, 255 }, { 1.00f, 255, 255, 255 } };
        for (int i = 1; i < 5; ++i)
            if (t <= s[i].p)
            {
                const float k = (t - s[i - 1].p) / (s[i].p - s[i - 1].p);
                auto mix = [k] (juce::uint8 a, juce::uint8 b) { return (juce::uint8) juce::roundToInt ((float) a + k * ((float) b - (float) a)); };
                return juce::Colour (mix (s[i - 1].r, s[i].r), mix (s[i - 1].g, s[i].g), mix (s[i - 1].b, s[i].b));
            }
        return juce::Colours::white;
    }

    void writeColumn (float tilt, bool lr)
    {
        const double sr = eng.getSampleRate();
        juce::Image::BitmapData bd (img, wpos, 0, 1, imgH, juce::Image::BitmapData::writeOnly);
        for (int r = 0; r < imgH; ++r)
        {
            const double fHi = 20.0 * std::pow (1000.0, 1.0 - (double) r / imgH);
            const double fLo = 20.0 * std::pow (1000.0, 1.0 - (double) (r + 1) / imgH);
            float v = levelAtBand (eng.db[0], sr, fLo, fHi, tilt);
            if (lr) v = std::max (v, levelAtBand (eng.db[1], sr, fLo, fHi, tilt));
            const float t = juce::jlimit (0.0f, 1.0f, (v + 78.0f) / 56.0f);
            bd.setPixelColour (0, r, lut[(int) (t * 255.0f)]);
        }
        wpos = (wpos + 1) % imgW;
    }

    SpectrumEngine& eng;
    juce::Image img;
    juce::Colour lut[256];
    int wpos = 0;
    double colAcc = 0.0;
    bool rowsDirty = true;
};

//==============================================================================
class StereoView : public ScaledView
{
public:
    std::function<void()> onToggleAuto;

    StereoView() = default;

    void setAutoScale (bool a) { autoScale = a; repaint(); }

    void setPixelScale (float s)
    {
        if (! juce::approximatelyEqual (s, pixelScale)) { pixelScale = s; resized(); }
    }

    void resized() override
    {
        trail = juce::Image (juce::Image::ARGB, std::max (1, (int) std::ceil ((float) getWidth() * pixelScale)),
                             std::max (1, (int) std::ceil ((float) getHeight() * pixelScale)), true);
    }

    void addSamples (const float* l, const float* r, int n)
    {
        if (trail.isNull() || n <= 0) return;
        trail.multiplyAllAlphas (0.72f);

        const float R = radius();
        const float cx = (float) getWidth() * 0.5f, cy = (float) getHeight() * 0.5f;
        const int stride = std::max (1, n / 1500);

        float maxR = 0.0f;
        for (int i = 0; i < n; i += stride)
        {
            const float m = 0.5f * (l[i] + r[i]), s = 0.5f * (r[i] - l[i]);
            maxR = std::max (maxR, std::sqrt (m * m + s * s));
        }
        smoothMax = maxR > smoothMax ? maxR : smoothMax * 0.995f;
        smoothMax = std::max (smoothMax, 0.02f);
        const float scale = autoScale ? std::min (0.92f / smoothMax, 40.0f) : 1.0f;

        juce::Path p;
        bool first = true;
        for (int i = 0; i < n; i += stride)
        {
            const float m = 0.5f * (l[i] + r[i]), s = 0.5f * (r[i] - l[i]);
            const float px = cx + s * scale * R, py = cy - m * scale * R;
            if (first) { p.startNewSubPath (px, py); first = false; } else p.lineTo (px, py);
        }
        juce::Graphics gi (trail);
        gi.addTransform (juce::AffineTransform::scale (pixelScale));
        gi.setColour (col::blue.withAlpha (0.42f));
        gi.strokePath (p, juce::PathStrokeType (1.1f));
        gi.setColour (juce::Colour (0xffd6eaff).withAlpha (0.30f));
        gi.strokePath (p, juce::PathStrokeType (0.6f));
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (autoRect().contains (e.position) && onToggleAuto) onToggleAuto();
    }

    void paint (juce::Graphics& g) override
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        drawPanel (g, getLocalBounds().toFloat());
        const float R = radius();
        const float cx = W * 0.5f, cy = H * 0.5f;

        g.setColour (col::grid.brighter (0.25f));
        g.drawLine (cx, cy - R, cx, cy + R);
        g.drawLine (cx - R, cy, cx + R, cy);
        const float d = R * 0.7071f;
        g.drawLine (cx - d, cy - d, cx + d, cy + d);
        g.drawLine (cx - d, cy + d, cx + d, cy - d);
        g.drawEllipse (cx - R * 0.5f, cy - R * 0.5f, R, R, 1.0f);
        g.setColour (col::gridStrong.brighter (0.5f));
        g.drawEllipse (cx - R, cy - R, 2 * R, 2 * R, 1.0f);

        const auto f = mf (8.5f, true);
        drawLabel (g, "M", { cx - 10.0f, cy - R - 14.0f, 20.0f, 16.0f }, juce::Justification::centred, f, col::text);
        drawLabel (g, "L", { cx - (R + 9.0f) * 0.7071f - 10.0f, cy - (R + 9.0f) * 0.7071f - 8.0f, 20.0f, 16.0f }, juce::Justification::centred, f, col::text);
        drawLabel (g, "R", { cx + (R + 9.0f) * 0.7071f - 10.0f, cy - (R + 9.0f) * 0.7071f - 8.0f, 20.0f, 16.0f }, juce::Justification::centred, f, col::text);
        drawLabel (g, "S", { cx + R - 10.0f, cy + 2.0f, 20.0f, 16.0f }, juce::Justification::centred, f, col::text);

        if (! trail.isNull()) g.drawImage (trail, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);

        drawLabel (g, "STEREO", { 8.0f, 6.0f, 110.0f, 16.0f }, juce::Justification::centredLeft,
                   mf (8.5f, true, 0.12f), col::white);
        drawLabel (g, "AUTO SCALE", autoRect(), juce::Justification::centredRight, mf (7.0f, false, 0.08f),
                   autoScale ? col::text : col::textDim);
        g.setColour (col::border);
        g.drawRect (getLocalBounds().toFloat(), 1.0f);
    }

private:
    float radius() const { return std::min ((float) getWidth(), (float) getHeight()) * 0.5f * 0.89f; }
    juce::Rectangle<float> autoRect() const { return { (float) getWidth() - 104.0f, (float) getHeight() - 22.0f, 98.0f, 16.0f }; }

    juce::Image trail;
    float pixelScale = 1.0f;
    bool autoScale = true;
    float smoothMax = 0.5f;
};

//==============================================================================
class CorrelationView : public ScaledView
{
public:
    void set (float c, float widthPct, float bal) { corr = c; width = widthPct; balance = bal; repaint(); }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, getLocalBounds().toFloat());
        const float s = std::min ((float) getWidth() / 382.0f, (float) getHeight() / 58.0f);
        const float ox = ((float) getWidth() - 382.0f * s) * 0.5f, oy = ((float) getHeight() - 58.0f * s) * 0.5f;
        auto Rc = [&] (float x, float y, float w, float h) { return juce::Rectangle<float> (ox + x * s, oy + y * s, w * s, h * s); };

        const juce::Colour vc = corr >= 0.5f ? col::green : (corr >= 0.0f ? col::amber : col::red);
        drawLabel (g, "CORRELATION", Rc (6, 1, 150, 16), juce::Justification::centredLeft, mf (8.0f, true, 0.12f), col::text);
        drawLabel (g, (corr >= 0.0f ? "+" : "") + juce::String (corr, 2), Rc (260, 0, 116, 18), juce::Justification::centredRight, mf (9.5f, true), vc);

        const float x0 = 6.0f, x1 = 376.0f, y = 20.0f, h = 5.0f, xc = (x0 + x1) * 0.5f;
        g.setColour (juce::Colour (0xff171a20));
        g.fillRect (Rc (x0, y, x1 - x0, h));
        const float xv = xc + corr * (x1 - x0) * 0.5f;
        g.setColour (vc.withAlpha (0.9f));
        g.fillRect (Rc (std::min (xc, xv), y, std::abs (xv - xc), h));
        g.setColour (col::gridStrong);
        g.fillRect (Rc (xc - 0.5f, y - 2.0f, 1.0f, h + 4.0f));
        g.fillRect (Rc (x0 + (x1 - x0) * 0.25f - 0.5f, y, 1.0f, h));
        g.fillRect (Rc (x0 + (x1 - x0) * 0.75f - 0.5f, y, 1.0f, h));
        g.setColour (col::white);
        g.fillRect (Rc (xv - 1.5f, y - 2.0f, 3.0f, h + 4.0f));

        const auto sf = mf (7.0f);
        drawLabel (g, "-1", Rc (x0 - 2.0f, 26.0f, 24, 14), juce::Justification::centredLeft, sf, col::textDim);
        drawLabel (g, "0", Rc (xc - 12.0f, 26.0f, 24, 14), juce::Justification::centred, sf, col::textDim);
        drawLabel (g, "+1", Rc (x1 - 22.0f, 26.0f, 24, 14), juce::Justification::centredRight, sf, col::textDim);

        drawLabel (g, "WIDTH", Rc (6, 41, 56, 16), juce::Justification::centredLeft, mf (8.0f, true, 0.12f), col::text);
        drawLabel (g, juce::String (juce::roundToInt (width)) + " %", Rc (62, 41, 60, 16), juce::Justification::centredLeft, mf (9.0f, true), col::white);

        juce::String bt = std::abs (balance) < 0.015f ? juce::String ("C")
                                                       : juce::String (balance < 0 ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (balance) * 100.0f));
        drawLabel (g, "BAL", Rc (270, 41, 52, 16), juce::Justification::centredRight, mf (8.0f, true, 0.12f), col::text);
        drawLabel (g, bt, Rc (326, 41, 50, 16), juce::Justification::centredRight, mf (9.0f, true), col::white);
    }

private:
    float corr = 0.0f, width = 0.0f, balance = 0.0f;
};

//==============================================================================
class MetersView : public ScaledView
{
public:
    struct Raw
    {
        float blockPeakL, blockPeakR;          // linear, max since last read
        float peakMaxL, peakMaxR, truePeakMax; // linear, since reset
        float rmsL, rmsR;                      // linear
        float lufsM, lufsS, lufsI;             // LUFS
    };

    std::function<void()> onReset;

    void update (const Raw& r, float dt)
    {
        auto db = [] (float lin) { return lin > 1.0e-5f ? juce::Decibels::gainToDecibels (lin) : -100.0f; };
        const float pk[2] = { db (r.blockPeakL), db (r.blockPeakR) };
        for (int c = 0; c < 2; ++c)
        {
            barDb[c] = pk[c] > barDb[c] ? pk[c] : std::max (pk[c], barDb[c] - 24.0f * dt);
            if (pk[c] >= recentDb[c]) { recentDb[c] = pk[c]; holdT[c] = 1.2f; }
            else if (holdT[c] > 0.0f) holdT[c] -= dt;
            else recentDb[c] = std::max (barDb[c], recentDb[c] - 14.0f * dt);
            recentDb[c] = std::max (recentDb[c], barDb[c]);
        }
        raw = r;
        peakMaxDb[0] = db (r.peakMaxL); peakMaxDb[1] = db (r.peakMaxR); tpDb = db (r.truePeakMax);
        rmsDb[0] = db (r.rmsL); rmsDb[1] = db (r.rmsR);
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (toRef (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { setHover ({ -100, -100 }); }
    void mouseDown (const juce::MouseEvent& e) override { if (resetRect.contains (toRef (e.position)) && onReset) onReset(); }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, getLocalBounds().toFloat());
        const float s = scaleFactor();
        const float ox = ((float) getWidth() - 382.0f * s) * 0.5f, oy = ((float) getHeight() - 262.0f * s) * 0.5f;
        auto Rc = [&] (float x, float y, float w, float h) { return juce::Rectangle<float> (ox + x * s, oy + y * s, w * s, h * s); };
        auto yOf = [] (float db) { return 30.0f + (-juce::jlimit (-60.0f, 2.5f, db)) * 3.55f; };

        const auto tf = mf (8.0f, true, 0.12f);
        drawLabel (g, "PEAK", Rc (16, 3, 62, 16), juce::Justification::centred, tf, col::text);
        drawLabel (g, "RMS", Rc (72, 3, 52, 16), juce::Justification::centred, tf, col::text);
        drawLabel (g, "LUFS", Rc (116, 3, 54, 16), juce::Justification::centred, tf, col::text);

        static const int ticks[] = { 0, -6, -12, -18, -24, -36, -48, -60 };
        for (int t : ticks)
            drawLabel (g, juce::String (t), Rc (0, yOf ((float) t) - 8.0f, 30, 16), juce::Justification::centredRight,
                       mf (7.5f), col::textDim);

        auto barBg = [&] (float x, float w)
        {
            g.setColour (juce::Colour (0xff060709));
            g.fillRect (Rc (x, 20.0f, w, 223.0f));
        };
        const float bw = 12.5f, bBottom = 243.0f;
        const float px[2] = { 33.0f, 48.0f }, rx[2] = { 84.0f, 100.0f };

        for (int c = 0; c < 2; ++c)
        {
            barBg (px[c], bw);
            const float yb = yOf (barDb[c]);
            g.setColour (juce::Colour (0xffc9ccd3));
            g.fillRect (Rc (px[c], yb, bw, bBottom - yb));
            if (recentDb[c] > barDb[c] + 0.4f)
            {
                const float yr = yOf (recentDb[c]);
                g.setColour (col::amber);
                g.fillRect (Rc (px[c], yr, bw, std::max (1.0f, yb - yr)));
            }
            if (peakMaxDb[c] > -99.0f)
            {
                g.setColour (col::white);
                g.fillRect (Rc (px[c], yOf (peakMaxDb[c]) - 1.0f, bw, 2.0f));
            }

            barBg (rx[c], bw);
            const float yr = yOf (rmsDb[c]);
            g.setColour (juce::Colour (0xff4a9be0));
            g.fillRect (Rc (rx[c], yr, bw, bBottom - yr));
        }
        barBg (136.0f, 14.0f);
        if (raw.lufsM > -99.0f)
        {
            const float ym = yOf (raw.lufsM);
            g.setColour (col::green);
            g.fillRect (Rc (136.0f, ym, 14.0f, bBottom - ym));
        }
        if (raw.lufsI > -99.0f)
        {
            g.setColour (col::white);
            g.fillRect (Rc (135.0f, yOf (raw.lufsI) - 1.0f, 16.0f, 2.0f));
        }

        const auto lf = mf (8.0f, true);
        drawLabel (g, "L", Rc (px[0] - 3.0f, 244.0f, bw + 6.0f, 16), juce::Justification::centred, lf, col::text);
        drawLabel (g, "R", Rc (px[1] - 3.0f, 244.0f, bw + 6.0f, 16), juce::Justification::centred, lf, col::text);
        drawLabel (g, "L", Rc (rx[0] - 3.0f, 244.0f, bw + 6.0f, 16), juce::Justification::centred, lf, col::text);
        drawLabel (g, "R", Rc (rx[1] - 3.0f, 244.0f, bw + 6.0f, 16), juce::Justification::centred, lf, col::text);
        drawLabel (g, "M", Rc (133.0f, 244.0f, 20, 16), juce::Justification::centred, lf, col::text);

        // numeric read-outs
        const float lx = 166.0f;
        const float rowY[6] = { 31.0f, 61.0f, 91.0f, 120.0f, 150.0f, 180.0f };
        const char* names[6] = { "PEAK MAX", "TRUE PEAK", "RMS", "LUFS M", "LUFS S", "LUFS I" };
        for (int i = 0; i < 6; ++i)
            drawLabel (g, names[i], Rc (lx, rowY[i] - 9.0f, 100, 18), juce::Justification::centredLeft, mf (8.0f, true, 0.12f), col::text);

        const auto vf = mf (10.5f, true);
        auto two = [&] (int row, const juce::String& a, const juce::String& b, juce::Colour c)
        {
            drawLabel (g, a, Rc (258, rowY[row] - 10.0f, 56, 20), juce::Justification::centredRight, vf, c);
            drawLabel (g, b, Rc (318, rowY[row] - 10.0f, 58, 20), juce::Justification::centredRight, vf, c);
        };
        two (0, fmtDb (peakMaxDb[0]), fmtDb (peakMaxDb[1]), col::white);
        drawLabel (g, fmtDb (tpDb) + " dBTP", Rc (250, rowY[1] - 10.0f, 126, 20), juce::Justification::centredRight, vf,
                   tpDb >= -1.0f ? col::red : col::white);
        two (2, fmtDb (rmsDb[0]), fmtDb (rmsDb[1]), col::blue.brighter (0.1f));
        drawLabel (g, fmtDb (raw.lufsM), Rc (250, rowY[3] - 10.0f, 126, 20), juce::Justification::centredRight, vf, col::green);
        drawLabel (g, fmtDb (raw.lufsS), Rc (250, rowY[4] - 10.0f, 126, 20), juce::Justification::centredRight, vf, col::green);
        drawLabel (g, fmtDb (raw.lufsI), Rc (250, rowY[5] - 11.0f, 126, 22), juce::Justification::centredRight, mf (12.5f, true), col::white);

        g.setColour (resetHover ? juce::Colour (0xff1a1d24) : juce::Colour (0xff12141a));
        g.fillRoundedRectangle (Rc (resetRect.getX(), resetRect.getY(), resetRect.getWidth(), resetRect.getHeight()), 1.5f);
        g.setColour (resetHover ? col::gridStrong.brighter (0.5f) : col::border);
        g.drawRoundedRectangle (Rc (resetRect.getX(), resetRect.getY(), resetRect.getWidth(), resetRect.getHeight()).reduced (0.5f), 1.5f, 1.0f);
        drawLabel (g, "RESET", Rc (resetRect.getX(), resetRect.getY(), resetRect.getWidth(), resetRect.getHeight()),
                   juce::Justification::centred, mf (8.0f, true, 0.12f), resetHover ? col::white : col::text);
    }

private:
    float scaleFactor() const { return std::min ((float) getWidth() / 382.0f, (float) getHeight() / 262.0f); }

    juce::Point<float> toRef (juce::Point<float> p) const
    {
        const float s = scaleFactor();
        return { (p.x - ((float) getWidth() - 382.0f * s) * 0.5f) / s, (p.y - ((float) getHeight() - 262.0f * s) * 0.5f) / s };
    }

    void setHover (juce::Point<float> p)
    {
        const bool h = resetRect.contains (p);
        if (h != resetHover) { resetHover = h; repaint(); }
    }

    Raw raw { 0, 0, 0, 0, 0, 0, 0, -100, -100, -100 };
    float barDb[2] = { -100, -100 }, recentDb[2] = { -100, -100 }, holdT[2] = { 0, 0 };
    float peakMaxDb[2] = { -100, -100 }, rmsDb[2] = { -100, -100 }, tpDb = -100;
    const juce::Rectangle<float> resetRect { 171.0f, 228.0f, 204.0f, 26.0f };
    bool resetHover = false;
};
} // namespace wss
