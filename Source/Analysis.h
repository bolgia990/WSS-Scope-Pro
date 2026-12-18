#pragma once

#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace wss
{
//==============================================================================
struct Slice { float minL = 0, maxL = 0, minR = 0, maxR = 0; };

// Min/max history of the audio: one slice every 32 samples (sample-rate independent resolution).
class WaveformHistory
{
public:
    static constexpr int samplesPerSlice = 32;

    WaveformHistory() { prepare (48000.0); }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        cap = (int) std::ceil (61.0 * sampleRate / samplesPerSlice);
        slices.assign ((size_t) cap, Slice {});
        head = 0;
        count = 0;
    }

    int getCapacity() const noexcept { return cap; }
    double slicesPerSec() const noexcept { return sr / (double) samplesPerSlice; }

    void push (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            auto& s = slices[(size_t) head];
            if (count == 0) { s.minL = s.maxL = l[i]; s.minR = s.maxR = r[i]; }
            else
            {
                s.minL = std::min (s.minL, l[i]); s.maxL = std::max (s.maxL, l[i]);
                s.minR = std::min (s.minR, r[i]); s.maxR = std::max (s.maxR, r[i]);
            }
            if (++count >= samplesPerSlice)
            {
                const auto prev = slices[(size_t) head];
                head = (head + 1) % cap;
                slices[(size_t) head] = prev;
                count = 0;
            }
        }
    }

    const Slice& at (int age) const noexcept
    {
        return slices[(size_t) (((head - age) % cap + cap) % cap)];
    }

    // pixel column x of W, for a window of S slices (0 = oldest)
    Slice aggregate (int x, int W, int S) const noexcept
    {
        const int a0 = (int) ((long long) S * (W - 1 - x) / W);
        int a1 = (int) (((long long) S * (W - x) + W - 1) / W) - 1;
        a1 = std::min (std::max (a1, a0), cap - 1);
        Slice out = at (a0);
        for (int a = a0 + 1; a <= a1; ++a)
        {
            const auto& s = at (a);
            out.minL = std::min (out.minL, s.minL); out.maxL = std::max (out.maxL, s.maxL);
            out.minR = std::min (out.minR, s.minR); out.maxR = std::max (out.maxR, s.maxR);
        }
        return out;
    }

private:
    std::vector<Slice> slices;
    int head = 0, count = 0, cap = 1;
    double sr = 48000.0;
};

//==============================================================================
// Raw recent samples for the triggered oscilloscope mode.
class SampleScope
{
public:
    static constexpr int size = 65536;
    static constexpr int mask = size - 1;

    SampleScope() : l ((size_t) size, 0.0f), r ((size_t) size, 0.0f) {}

    void push (const float* a, const float* b, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            l[(size_t) pos] = a[i];
            r[(size_t) pos] = b[i];
            pos = (pos + 1) & mask;
        }
    }

    // the most recent N samples, no trigger (used for very short scrolling windows)
    void getRecent (int N, std::vector<float>& outL, std::vector<float>& outR) const
    {
        N = std::min (N, size - 2);
        outL.resize ((size_t) N);
        outR.resize ((size_t) N);
        const int start = (pos - N) & mask;
        for (int j = 0; j < N; ++j)
        {
            const int idx = (start + j) & mask;
            outL[(size_t) j] = l[(size_t) idx];
            outR[(size_t) j] = r[(size_t) idx];
        }
    }

    void getWindow (int N, bool mono, std::vector<float>& outL, std::vector<float>& outR) const
    {
        N = std::min (N, size / 2 - 2);
        outL.resize ((size_t) N);
        outR.resize ((size_t) N);
        const int end = pos;
        int start = (end - N) & mask;

        auto trig = [&] (int i) { return mono ? 0.5f * (l[(size_t) i] + r[(size_t) i]) : l[(size_t) i]; };
        for (int k = N; k < 2 * N; ++k)
        {
            const int i = (end - k) & mask;
            const int im = (i - 1) & mask;
            if (trig (im) < 0.0f && trig (i) >= 0.0f) { start = i; break; }
        }
        for (int j = 0; j < N; ++j)
        {
            const int idx = (start + j) & mask;
            outL[(size_t) j] = l[(size_t) idx];
            outR[(size_t) j] = r[(size_t) idx];
        }
    }

private:
    std::vector<float> l, r;
    int pos = 0;
};

//==============================================================================
// FFT spectrum with peak-per-bin scaling (full-scale sine = 0 dB), smoothing and max-hold.
class SpectrumEngine
{
public:
    static constexpr int order = 13;
    static constexpr int N = 1 << order;
    static constexpr int numBins = N / 2 + 1;

    SpectrumEngine()
        : fft (order), window ((size_t) N), work ((size_t) N * 2),
          ringL ((size_t) N, 0.0f), ringR ((size_t) N, 0.0f)
    {
        for (int i = 0; i < N; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);
        for (int c = 0; c < 2; ++c)
        {
            db[c].assign ((size_t) numBins, -120.0f);
            hold[c].assign ((size_t) numBins, -120.0f);
        }
    }

    void prepare (double sr) { sampleRate = sr; }
    double getSampleRate() const noexcept { return sampleRate; }

    void push (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            ringL[(size_t) pos] = l[i];
            ringR[(size_t) pos] = r[i];
            pos = (pos + 1) & (N - 1);
        }
    }

    void update (bool lr)
    {
        analyse (0, lr);
        if (lr) analyse (1, lr);
    }

    std::vector<float> db[2], hold[2];

private:
    void analyse (int c, bool lr)
    {
        for (int i = 0; i < N; ++i)
        {
            const int idx = (pos + i) & (N - 1);
            const float s = lr ? (c == 0 ? ringL[(size_t) idx] : ringR[(size_t) idx])
                               : 0.5f * (ringL[(size_t) idx] + ringR[(size_t) idx]);
            work[(size_t) i] = s * window[(size_t) i];
        }
        std::fill (work.begin() + N, work.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);

        const float norm = 4.0f / (float) N;
        for (int k = 0; k < numBins; ++k)
        {
            const float d = juce::Decibels::gainToDecibels (work[(size_t) k] * norm, -120.0f);
            float& cur = db[c][(size_t) k];
            cur += (d - cur) * (d > cur ? 0.7f : 0.12f);
            float& h = hold[c][(size_t) k];
            h = std::max (cur, h - 0.06f);
        }
    }

    juce::dsp::FFT fft;
    std::vector<float> window, work, ringL, ringR;
    int pos = 0;
    double sampleRate = 48000.0;
};
} // namespace wss
