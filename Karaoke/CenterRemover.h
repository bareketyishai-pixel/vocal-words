// Karaoke Maker - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>

/** Instant karaoke: turns down what sounds the same in both ears, in the range of the voice, and leaves bass and sides alone. */
class CenterRemover
{
public:
    static constexpr int order = 12, size = 1 << order, hop = size / 4;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int i = 0; i < size; ++i) window[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) size));
        for (auto* v : { &inL, &inR, &outL, &outR }) v->assign ((size_t) size, 0.0f);
        a.assign ((size_t) size * 2, 0.0f); b.assign ((size_t) size * 2, 0.0f);
        keep.assign ((size_t) size / 2 + 1, 1.0f);
        pos = 0; count = 0;
    }

    /** amount 0..1. With 0 the sound comes out exactly as it went in, only later by `size` samples. */
    void process (float* L, float* R, int n, float amount)
    {
        for (int i = 0; i < n; ++i)
        {
            const auto p = (size_t) pos;
            inL[p] = L[i]; inR[p] = R[i];
            L[i] = outL[p]; R[i] = outR[p];
            outL[p] = outR[p] = 0;
            pos = (pos + 1) & (size - 1);
            if (++count == hop) { count = 0; frame (amount); }
        }
    }

private:
    void frame (float amount)
    {
        for (int i = 0; i < size; ++i)
        {
            const auto p = (size_t) ((pos + i) & (size - 1));
            a[(size_t) i] = inL[p] * window[(size_t) i];
            b[(size_t) i] = inR[p] * window[(size_t) i];
        }
        std::fill (a.begin() + size, a.end(), 0.0f);
        std::fill (b.begin() + size, b.end(), 0.0f);
        fft.performRealOnlyForwardTransform (a.data(), true);
        fft.performRealOnlyForwardTransform (b.data(), true);
        const float hz = (float) sr / (float) size;
        for (int k = 0; k <= size / 2; ++k)
        {
            float &lr = a[(size_t) k * 2], &li = a[(size_t) k * 2 + 1], &rr = b[(size_t) k * 2], &ri = b[(size_t) k * 2 + 1];
            const float f = hz * (float) k;
            const float band = juce::jlimit (0.0f, 1.0f, (f - 130.0f) / 90.0f) * juce::jlimit (0.0f, 1.0f, (13000.0f - f) / 3000.0f);
            const float power = lr * lr + li * li + rr * rr + ri * ri;
            const float same = power > 1.0e-12f ? 2.0f * (lr * rr + li * ri) / power : 0.0f;   // 1 = exactly in the middle
            const float centre = juce::jlimit (0.0f, 1.0f, (same - 0.55f) / 0.4f);
            const float target = 1.0f - amount * band * centre * centre * (3.0f - 2.0f * centre);
            auto& g = keep[(size_t) k];
            g += (target - g) * (target < g ? 0.8f : 0.45f);   // smooth in time: fewer watery artefacts
            // what is shared goes, what differs stays
            const float mr = 0.5f * (lr + rr), mi = 0.5f * (li + ri), cut = 1.0f - g;
            lr -= mr * cut; li -= mi * cut; rr -= mr * cut; ri -= mi * cut;
        }
        fft.performRealOnlyInverseTransform (a.data());
        fft.performRealOnlyInverseTransform (b.data());
        for (int i = 0; i < size; ++i)
        {
            const auto p = (size_t) ((pos + i) & (size - 1));
            outL[p] += a[(size_t) i] * window[(size_t) i] * 0.5f;
            outR[p] += b[(size_t) i] * window[(size_t) i] * 0.5f;
        }
    }

    juce::dsp::FFT fft { order };
    std::array<float, size> window {};
    std::vector<float> inL, inR, outL, outR, a, b, keep;
    double sr = 44100;
    int pos = 0, count = 0;
};
