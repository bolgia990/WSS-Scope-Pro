#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>

namespace wss
{
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    inline double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void clear() noexcept { z1 = z2 = 0.0; }
};

//==============================================================================
// ITU-R BS.1770 / EBU R128 loudness: momentary (400 ms), short-term (3 s), integrated (gated).
class LoudnessMeter
{
public:
    std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f }, integrated { -100.0f };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const double pi = juce::MathConstants<double>::pi;

        Biquad shelf, hp;
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / sr);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (pi * f0 / sr);
            const double a0 = 1.0 + K / Q + K * K;
            hp.b0 = 1.0; hp.b1 = -2.0; hp.b2 = 1.0;
            hp.a1 = 2.0 * (K * K - 1.0) / a0;
            hp.a2 = (1.0 - K / Q + K * K) / a0;
        }
        for (int c = 0; c < 2; ++c) { stage1[(size_t) c] = shelf; stage2[(size_t) c] = hp; }

        subLen = std::max (1, (int) std::lround (sr * 0.1));
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c) { stage1[(size_t) c].clear(); stage2[(size_t) c].clear(); }
        acc = 0.0; cnt = 0; ringPos = 0; filled = 0;
        ring.fill (0.0);
        counts.fill (0);
        sums.fill (0.0);
        momentary = shortTerm = integrated = -100.0f;
    }

    void process (const float* l, const float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const double zl = stage2[0].process (stage1[0].process ((double) l[i]));
            const double zr = stage2[1].process (stage1[1].process ((double) r[i]));
            acc += zl * zl + zr * zr;

            if (++cnt >= subLen)
            {
                endSubBlock (acc / (double) subLen);
                acc = 0.0;
                cnt = 0;
            }
        }
    }

private:
    static constexpr int numBins = 1200; // -70 .. +50 LUFS in 0.1 LU steps

    static float toLufs (double e) noexcept
    {
        return e > 1.0e-10 ? (float) (-0.691 + 10.0 * std::log10 (e)) : -100.0f;
    }

    double meanLast (int k) const noexcept
    {
        const int m = std::min (k, filled);
        if (m <= 0) return 0.0;
        double s = 0.0;
        for (int j = 0; j < m; ++j)
            s += ring[(size_t) ((ringPos - 1 - j + 60) % 30)];
        return s / (double) m;
    }

    void endSubBlock (double e) noexcept
    {
        ring[(size_t) ringPos] = e;
        ringPos = (ringPos + 1) % 30;
        filled = std::min (filled + 1, 30);

        momentary = toLufs (meanLast (4));
        shortTerm = toLufs (meanLast (30));

        if (filled >= 4)
        {
            const double eb = meanLast (4);
            const float lb = toLufs (eb);
            if (lb > -70.0f)
            {
                const int idx = juce::jlimit (0, numBins - 1, (int) std::floor ((lb + 70.0f) / 0.1f));
                counts[(size_t) idx]++;
                sums[(size_t) idx] += eb;
                updateIntegrated();
            }
        }
    }

    void updateIntegrated() noexcept
    {
        double total = 0.0; double n = 0.0;
        for (int i = 0; i < numBins; ++i) { total += sums[(size_t) i]; n += (double) counts[(size_t) i]; }
        if (n <= 0.0) return;

        const double gammaR = -0.691 + 10.0 * std::log10 (total / n) - 10.0;
        const int start = std::max (0, (int) std::ceil ((gammaR + 70.0) / 0.1));
        double t2 = 0.0; double n2 = 0.0;
        for (int i = start; i < numBins; ++i) { t2 += sums[(size_t) i]; n2 += (double) counts[(size_t) i]; }
        if (n2 > 0.0)
            integrated = toLufs (t2 / n2);
    }

    double sr = 48000.0;
    std::array<Biquad, 2> stage1, stage2;
    int subLen = 4800, cnt = 0, ringPos = 0, filled = 0;
    double acc = 0.0;
    std::array<double, 30> ring {};
    std::array<unsigned int, numBins> counts {};
    std::array<double, numBins> sums {};
};

//==============================================================================
// 4x oversampled true-peak detector (BS.1770 Annex 2 style polyphase FIR).
class TruePeakDetector
{
public:
    void prepare()
    {
        const double pi = juce::MathConstants<double>::pi;
        constexpr int taps = 48;
        for (int k = 0; k < taps; ++k)
        {
            const double t = (double) k - (taps - 1) * 0.5;
            const double x = pi * t / 4.0;
            const double s = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (x) / x;
            const double w = 0.42 - 0.5 * std::cos (2.0 * pi * k / (taps - 1)) + 0.08 * std::cos (4.0 * pi * k / (taps - 1));
            coeff[(size_t) (k % 4)][(size_t) (k / 4)] = (float) (s * w);
        }
        reset();
    }

    void reset() { hist.fill (0.0f); }

    // returns the maximum absolute value of the oversampled signal
    float process (const float* x, int n) noexcept
    {
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            std::memmove (hist.data() + 1, hist.data(), sizeof (float) * 11);
            hist[0] = x[i];
            peak = std::max (peak, std::abs (x[i]));
            for (int p = 0; p < 4; ++p)
            {
                float y = 0.0f;
                for (int k = 0; k < 12; ++k)
                    y += coeff[(size_t) p][(size_t) k] * hist[(size_t) k];
                peak = std::max (peak, std::abs (y));
            }
        }
        return peak;
    }

private:
    std::array<std::array<float, 12>, 4> coeff {};
    std::array<float, 12> hist {};
};
} // namespace wss
