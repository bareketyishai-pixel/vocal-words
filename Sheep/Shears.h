// Sheep Shears - (c) Bareket Studio - AGPLv3
#pragma once
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include "Detector.h"

using Clip = std::shared_ptr<const std::vector<float>>;

struct BandFilter
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    static BandFilter bell (double rate, double hz, double dB, double q = 1.1)
    {
        hz = std::min (hz, rate * 0.45);
        const double A = std::pow (10.0, dB / 40.0), w = 6.283185307179586 * hz / rate, al = std::sin (w) / (2 * q), a0 = 1 + al / A;
        BandFilter f;
        f.b0 = (float) ((1 + al * A) / a0); f.b1 = (float) (-2 * std::cos (w) / a0); f.b2 = (float) ((1 - al * A) / a0);
        f.a1 = f.b1; f.a2 = (float) ((1 - al / A) / a0);
        return f;
    }
};

/** What to do with one sheep. Times are song positions in quarter notes. */
struct Piece
{
    double start = 0, end = 0;
    float gain = 1;
    float fadeIn = 0.006f, fadeOut = 0.006f;       // seconds
    std::vector<float> curve;                      // extra gain along the piece
    float curveStep = 0.0025f;
    std::vector<BandFilter> eq;
    Clip clip;                                     // replaces the sound when set
    double clipRate = 44100, clipLead = 0;         // seconds of clip before `start`
};

using Plan = std::vector<Piece>;

class Shears
{
public:
    void prepare (double r) { rate = r; reset(); }
    void reset() { current = -1; clear(); }

    /** removed = true gives only what was taken away. */
    void process (float* L, float* R, int n, const Plan& plan, double ppq, double bpm, bool playing, bool removed)
    {
        const double beat = 60.0 / bpm, step = 1.0 / beat / rate;
        int k = 0;
        if (playing)
        {
            k = (int) (std::lower_bound (plan.begin(), plan.end(), ppq, [beat] (const Piece& p, double q) { return p.end + p.fadeOut / beat <= q; }) - plan.begin());
        }
        for (int i = 0; i < n; ++i)
        {
            const float l = L[i], r = R[i];
            float ol = l, orr = r;
            if (playing)
            {
                const double pos = ppq + i * step;
                while (k < (int) plan.size() && pos >= plan[(size_t) k].end + plan[(size_t) k].fadeOut / beat) ++k;
                if (k < (int) plan.size() && pos >= plan[(size_t) k].start - plan[(size_t) k].fadeIn / beat)
                {
                    const Piece& p = plan[(size_t) k];
                    if (k != current) { current = k; clear(); }
                    const double t = (pos - p.start) * beat, left = (p.end - pos) * beat;
                    float w = 1;
                    if (t < 0) w = shape ((float) (1.0 + t / p.fadeIn));
                    else if (left < 0) w = shape ((float) (1.0 + left / p.fadeOut));
                    float a = l, b = r;
                    if (p.clip != nullptr)
                    {
                        const double c = (t + p.clipLead) * p.clipRate;
                        const int j = (int) c;
                        if (c >= 0 && j + 1 < (int) p.clip->size()) { const float f = (float) (c - j); a = b = (*p.clip)[(size_t) j] * (1 - f) + (*p.clip)[(size_t) j + 1] * f; }
                        else a = b = 0;
                    }
                    for (size_t q = 0; q < p.eq.size() && q < 4; ++q)
                    {
                        const auto& f = p.eq[q];
                        a = tick (f, a, z[0][q]); b = tick (f, b, z[1][q]);
                    }
                    float g = p.gain;
                    if (! p.curve.empty())
                    {
                        const float c = std::max (0.0f, (float) t / p.curveStep);
                        const size_t j = std::min ((size_t) c, p.curve.size() - 1), j2 = std::min (j + 1, p.curve.size() - 1);
                        g *= p.curve[j] + (p.curve[j2] - p.curve[j]) * std::min (1.0f, c - (float) j);
                    }
                    ol = l + (a * g - l) * w;
                    orr = r + (b * g - r) * w;
                }
            }
            L[i] = removed ? l - ol : ol;
            R[i] = removed ? r - orr : orr;
        }
    }

private:
    static float shape (float x) { x = std::min (1.0f, std::max (0.0f, x)); return x * x * (3 - 2 * x); }
    struct State { float a = 0, b = 0; };
    static float tick (const BandFilter& f, float x, State& s) { const float y = f.b0 * x + s.a; s.a = f.b1 * x - f.a1 * y + s.b; s.b = f.b2 * x - f.a2 * y; return y; }
    void clear() { for (auto& c : z) for (auto& s : c) s = {}; }
    double rate = 44100;
    int current = -1;
    State z[2][4];
};

/** Makes a noisy sound longer or shorter without changing its colour. */
inline std::vector<float> stretchNoise (const std::vector<float>& x, int wanted, double rate)
{
    const int n = (int) x.size();
    if (n < 2 || wanted < 2) return std::vector<float> ((size_t) std::max (0, wanted), 0.0f);
    if (std::abs (n - wanted) < 3) { auto y = x; y.resize ((size_t) wanted, 0.0f); return y; }
    const int win = std::max (32, std::min ((int) (rate * 0.014), std::min (n, wanted))), hop = win / 2;
    std::vector<float> y ((size_t) wanted, 0.0f), sum ((size_t) wanted, 1.0e-4f);
    unsigned seed = 12345;
    for (int o = -hop; o < wanted; o += hop)
    {
        seed = seed * 1103515245u + 12345u;
        const int jitter = (int) ((seed >> 16) % (unsigned) std::max (1, hop / 3)) - hop / 6;
        const double part = wanted > win ? (double) std::max (0, o) / (wanted - hop) : 0.0;
        const int from = std::min (std::max (0, (int) (part * (n - win)) + jitter), std::max (0, n - win));
        for (int i = 0; i < win; ++i)
        {
            const int at = o + i;
            if (at < 0 || at >= wanted || from + i >= n) continue;
            const float w = 0.5f - 0.5f * (float) std::cos (6.283185307 * (i + 0.5) / win);
            y[(size_t) at] += x[(size_t) (from + i)] * w;
            sum[(size_t) at] += w;
        }
    }
    for (size_t i = 0; i < y.size(); ++i) y[i] /= std::max (0.35f, sum[i]);
    return y;
}

/** Moves the colour of a noisy sound up or down; the length stays. */
inline std::vector<float> shiftNoise (const std::vector<float>& x, float semitones, int wanted, double rate)
{
    const double r = std::pow (2.0, semitones / 12.0);
    const auto longer = stretchNoise (x, std::max (2, (int) std::lround (wanted * r)), rate);
    std::vector<float> y ((size_t) wanted, 0.0f);
    for (int i = 0; i < wanted; ++i)
    {
        const double c = i * r;
        const int j = (int) c;
        auto at = [&] (int k) { return longer[(size_t) std::min (std::max (0, k), (int) longer.size() - 1)]; };
        const float f = (float) (c - j), a = at (j - 1), b = at (j), d = at (j + 1), e = at (j + 2);
        y[(size_t) i] = b + 0.5f * f * (d - a + f * (2 * a - 5 * b + 4 * d - e + f * (3 * (b - d) + e - a)));
    }
    return y;
}
