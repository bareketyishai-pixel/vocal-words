#include "Voice.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <algorithm>
#include <numeric>

static float lookUp (const std::vector<float>& v, double sec)
{
    if (v.empty()) return 0;
    const double x = sec / Voice::hop;
    const int i = juce::jlimit (0, (int) v.size() - 1, (int) std::floor (x));
    const int j = juce::jmin (i + 1, (int) v.size() - 1);
    const float a = v[(size_t) i], b = v[(size_t) j], f = (float) juce::jlimit (0.0, 1.0, x - i);
    if (a <= 0 || b <= 0) return f < 0.5f ? a : b;
    return a + (b - a) * f;
}
float Voice::pitchAt (double s) const { return lookUp (pitch, s); }
float Voice::slowAt (double s) const { return lookUp (slow, s); }

// ---------------------------------------------------------------- pitch

static std::vector<float> halve (const std::vector<float>& x)
{
    static const auto taps = []
    {
        std::array<float, 31> h {};
        for (int i = -15; i <= 15; ++i)
        {
            const double s = i == 0 ? 0.45 : std::sin (juce::MathConstants<double>::pi * 0.45 * i) / (juce::MathConstants<double>::pi * i);
            h[(size_t) (i + 15)] = (float) (s * (0.54 + 0.46 * std::cos (juce::MathConstants<double>::pi * i / 15.5)));
        }
        const float sum = std::accumulate (h.begin(), h.end(), 0.0f);
        for (auto& v : h) v /= sum;
        return h;
    }();
    std::vector<float> y (x.size() / 2);
    for (int i = 0; i < (int) y.size(); ++i)
    {
        float v = 0;
        for (int k = -15; k <= 15; ++k) { const int j = 2 * i + k; if (j >= 0 && j < (int) x.size()) v += x[(size_t) j] * taps[(size_t) (k + 15)]; }
        y[(size_t) i] = v;
    }
    return y;
}

static void trackPitch (Voice& v, const std::vector<float>& mono)
{
    double sr = v.rate;
    std::vector<float> x = mono;
    while (sr > 40000) { x = halve (x); sr *= 0.5; }
    const int frames = juce::jmax (1, (int) (v.seconds() / Voice::hop) + 1);
    const int most = (int) (sr / 62.0), least = juce::jmax (2, (int) (sr / 1250.0)), W = (int) (0.026 * sr);
    int order = 5;
    while ((1 << order) < W + most + 2) ++order;
    ++order;
    const int size = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> A ((size_t) size * 2), B ((size_t) size * 2);
    v.pitch.assign ((size_t) frames, 0); v.level.assign ((size_t) frames, -100);

    struct Option { float midi, cost; };
    static constexpr int maxOptions = 6;
    std::vector<std::array<Option, maxOptions>> options ((size_t) frames);
    std::vector<int> count ((size_t) frames, 0);

    // loudness first, so silence can be left alone
    for (int f = 0; f < frames; ++f)
    {
        const int c = (int) (f * Voice::hop * v.rate), r = (int) (0.006 * v.rate);
        double e = 0; int n = 0;
        for (int i = juce::jmax (0, c - r); i < juce::jmin ((int) mono.size(), c + r); ++i, ++n) e += mono[(size_t) i] * mono[(size_t) i];
        v.level[(size_t) f] = (float) (10.0 * std::log10 (e / juce::jmax (1, n) + 1.0e-10));
    }
    auto sorted = v.level;
    std::nth_element (sorted.begin(), sorted.begin() + (long) (sorted.size() * 95 / 100), sorted.end());
    const float loud = sorted[sorted.size() * 95 / 100], floor = juce::jmax (-75.0f, loud - 48.0f);

    std::vector<float> d ((size_t) most + 2), cm ((size_t) most + 2);
    for (int f = 0; f < frames; ++f)
    {
        if (v.level[(size_t) f] < floor) continue;
        const int start = (int) (f * Voice::hop * sr) - (W + (int) (sr / 220)) / 2, total = W + most + 1;
        std::fill (A.begin(), A.end(), 0.0f); std::fill (B.begin(), B.end(), 0.0f);
        auto at = [&] (int i) { const int j = start + i; return j >= 0 && j < (int) x.size() ? x[(size_t) j] : 0.0f; };
        double e0 = 0;
        for (int i = 0; i < total; ++i) { const float s = at (i); A[(size_t) i] = s; if (i < W) { B[(size_t) i] = s; e0 += s * s; } }
        fft.performRealOnlyForwardTransform (A.data()); fft.performRealOnlyForwardTransform (B.data());
        for (int k = 0; k < size; ++k)
        {
            const float ar = A[(size_t) (2 * k)], ai = A[(size_t) (2 * k + 1)], br = B[(size_t) (2 * k)], bi = -B[(size_t) (2 * k + 1)];
            A[(size_t) (2 * k)] = ar * br - ai * bi; A[(size_t) (2 * k + 1)] = ar * bi + ai * br;
        }
        fft.performRealOnlyInverseTransform (A.data());
        double e = e0, run = 0;
        cm[0] = 1; d[0] = 0;
        for (int t = 1; t <= most; ++t)
        {
            const float out = at (t - 1), in = at (t + W - 1);
            e += in * in - out * out;
            d[(size_t) t] = (float) juce::jmax (0.0, e0 + e - 2.0 * A[(size_t) t]);
            run += d[(size_t) t];
            cm[(size_t) t] = (float) (d[(size_t) t] * t / juce::jmax (1.0e-12, run));
        }
        auto& o = options[(size_t) f];
        int n = 0;
        for (int t = least; t < most; ++t)
            if (cm[(size_t) t] < 0.6f && cm[(size_t) t] <= cm[(size_t) t - 1] && cm[(size_t) t] < cm[(size_t) t + 1])
            {
                const float a = cm[(size_t) t - 1], b = cm[(size_t) t], c = cm[(size_t) t + 1], den = a - 2 * b + c;
                const float off = den > 1.0e-9f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (a - c) / den) : 0.0f;
                Option p { (float) (69.0 + 12.0 * std::log2 (sr / (t + off) / 440.0)), juce::jmax (0.0f, b - 0.25f * (a - c) * off) };
                p.cost += 0.035f * (float) std::log2 ((double) t / least);        // the shortest of the matching periods
                if (n < maxOptions) o[(size_t) n++] = p;
                else { auto worst = std::max_element (o.begin(), o.end(), [] (auto& q, auto& w) { return q.cost < w.cost; }); if (p.cost < worst->cost) *worst = p; }
            }
        count[(size_t) f] = n;
    }
    // The cheapest way through all of it; the last state means "no pitch"
    const float quiet = 0.42f, change = 0.22f;
    std::vector<std::array<float, maxOptions + 1>> total ((size_t) frames);
    std::vector<std::array<signed char, maxOptions + 1>> came ((size_t) frames);
    for (int f = 0; f < frames; ++f)
        for (int s = 0; s <= maxOptions; ++s)
        {
            const bool none = s == maxOptions;
            auto& T = total[(size_t) f][(size_t) s];
            if (! none && s >= count[(size_t) f]) { T = 1.0e9f; continue; }
            const float own = none ? quiet : options[(size_t) f][(size_t) s].cost;
            if (f == 0) { T = own; came[0][(size_t) s] = -1; continue; }
            float best = 1.0e9f; int from = maxOptions;
            for (int p = 0; p <= maxOptions; ++p)
            {
                const float t = total[(size_t) f - 1][(size_t) p];
                if (t >= 1.0e9f) continue;
                float step = change;
                if (p == maxOptions && none) step = 0;
                else if (p != maxOptions && ! none) step = juce::jmin (0.9f, 0.09f * std::abs (options[(size_t) f][(size_t) s].midi - options[(size_t) f - 1][(size_t) p].midi));
                if (t + step < best) { best = t + step; from = p; }
            }
            T = best + own; came[(size_t) f][(size_t) s] = (signed char) from;
        }
    int s = (int) (std::min_element (total.back().begin(), total.back().end()) - total.back().begin());
    int clear = 0, sounding = 0;
    for (int f = frames - 1; f >= 0; --f)
    {
        if (s != maxOptions) v.pitch[(size_t) f] = options[(size_t) f][(size_t) s].midi;
        if (v.level[(size_t) f] > loud - 30) { ++sounding; if (s != maxOptions && options[(size_t) f][(size_t) s].cost < 0.25f) ++clear; }
        s = came[(size_t) f][(size_t) s];
        if (s < 0) break;
    }
    v.clarity = sounding > 0 ? (float) clear / (float) sounding : 0.0f;
    // lone specks are not notes
    for (int a = 0; a < frames;)
    {
        if (v.pitch[(size_t) a] <= 0) { ++a; continue; }
        int b = a; while (b < frames && v.pitch[(size_t) b] > 0) ++b;
        if (b - a < 6) for (int i = a; i < b; ++i) v.pitch[(size_t) i] = 0;
        a = b;
    }
    // the slow part of the melody, per unbroken stretch
    v.slow = v.pitch;
    const int reach = (int) (0.12 / Voice::hop);
    for (int f = 0; f < frames; ++f)
    {
        if (v.pitch[(size_t) f] <= 0) continue;
        float sum = v.pitch[(size_t) f], w = 1;
        for (int side = -1; side <= 1; side += 2)
            for (int k = 1; k <= reach; ++k)
            {
                const int j = f + side * k;
                if (j < 0 || j >= frames || v.pitch[(size_t) j] <= 0 || std::abs (v.pitch[(size_t) j] - v.pitch[(size_t) f]) > 1.6f) break;
                const float g = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) k / (float) (reach + 1));
                sum += g * v.pitch[(size_t) j]; w += g;
            }
        v.slow[(size_t) f] = sum / w;
    }
}

// ---------------------------------------------------------------- vibration marks

static void placeMarks (Voice& v, const std::vector<float>& x)
{
    const int n = (int) x.size();
    const double sr = v.rate;
    const int frames = (int) v.pitch.size();
    double skew = 0;
    for (float s : x) skew += (double) s * s * s;
    const float sign = skew < 0 ? -1.0f : 1.0f;
    auto period = [&] (double at) { float p = v.pitchAt (at / sr); return p > 0 ? sr / (440.0 * std::exp2 ((p - 69.0) / 12.0)) : 0.0; };
    auto X = [&] (int i) { return i >= 0 && i < n ? x[(size_t) i] : 0.0f; };

    std::vector<Voice::Mark> voiced;
    for (int a = 0; a < frames;)
    {
        if (v.pitch[(size_t) a] <= 0) { ++a; continue; }
        int b = a; while (b < frames && v.pitch[(size_t) b] > 0) ++b;
        const double from = juce::jmax (0.0, (a - 0.5) * Voice::hop * sr), upto = juce::jmin ((double) n, (b - 0.5) * Voice::hop * sr);
        // start where it is loudest
        int bestF = a;
        for (int f = a; f < b; ++f) if (v.level[(size_t) f] > v.level[(size_t) bestF]) bestF = f;
        const double c = juce::jlimit (from, upto, bestF * Voice::hop * sr);
        const double T0 = period (c);
        int seed = (int) c;
        for (int i = (int) (c - T0 / 2); i < (int) (c + T0 / 2); ++i) if (sign * X (i) > sign * X (seed)) seed = i;
        std::vector<Voice::Mark> run { { (double) seed, true } };
        for (int dir = 1; dir >= -1; dir -= 2)
        {
            double m = seed;
            std::vector<Voice::Mark> side;
            for (;;)
            {
                double T = period (m + dir * 0.5 * (period (m) > 0 ? period (m) : T0));
                if (T <= 0) T = period (m);
                if (T <= 0) break;
                const double guess = m + dir * T;
                if (guess < from || guess >= upto) break;
                const int half = (int) (T * 0.5), span = juce::jmax (2, (int) (T * 0.14)), g0 = (int) std::lround (guess), m0 = (int) std::lround (m);
                const int step = half > 160 ? 2 : 1;
                float best = -2; int at = 0;
                std::vector<float> score ((size_t) (2 * span + 1));
                for (int k = -span; k <= span; ++k)
                {
                    double xy = 0, xx = 1.0e-9, yy = 1.0e-9;
                    for (int i = -half; i <= half; i += step) { const float p = X (m0 + i), q = X (g0 + k + i); xy += p * q; xx += p * p; yy += q * q; }
                    const float sc = (float) (xy / std::sqrt (xx * yy)) - 0.12f * (float) (std::abs (k) / (double) span);
                    score[(size_t) (k + span)] = sc;
                    if (sc > best) { best = sc; at = k; }
                }
                double fine = 0;
                if (at > -span && at < span)
                {
                    const float p = score[(size_t) (at + span - 1)], q = score[(size_t) (at + span)], r = score[(size_t) (at + span + 1)], den = p - 2 * q + r;
                    if (den < -1.0e-7f) fine = juce::jlimit (-0.5, 0.5, 0.5 * (double) (p - r) / den);
                }
                const double next = g0 + at + fine + (m - m0);
                if ((next - m) * dir < T * 0.5) break;
                side.push_back ({ next, true });
                m = next;
            }
            if (dir > 0) run.insert (run.end(), side.begin(), side.end());
            else run.insert (run.begin(), side.rbegin(), side.rend());
        }
        // Measured: cutting a little after the peak, where the energy of each vibration sits, gives the purest tone
        for (auto& m : run) m.at = juce::jlimit (1.0, (double) n - 1, m.at + 0.1 * T0);
        for (auto& m : run) if (voiced.empty() || m.at > voiced.back().at + sr / 2000) voiced.push_back (m);
        a = b;
    }
    // Everything between is covered with even steps
    const double step = 0.005 * sr;
    v.marks.clear();
    double last = 0;
    v.marks.push_back ({ 0, false });
    auto fill = [&] (double upto)
    {
        const double gap = upto - last;
        const int k = (int) (gap / step);
        for (int i = 1; i < k; ++i) v.marks.push_back ({ last + gap * i / k, false });
    };
    for (auto& m : voiced)
    {
        if (m.at < last + 2) continue;
        if (m.at - last > 0.0165 * sr || (! v.marks.empty() && ! v.marks.back().voiced)) fill (m.at);
        v.marks.push_back (m); last = m.at;
    }
    fill ((double) n);
    v.marks.push_back ({ (double) n, false });
}

std::shared_ptr<Voice> listen (std::vector<float> left, std::vector<float> right, double rate)
{
    auto v = std::make_shared<Voice>();
    v->rate = rate;
    if (right.size() == left.size() && right != left) v->right = std::move (right);
    v->left = std::move (left);
    std::vector<float> mono = v->left;
    if (! v->right.empty())
    {
        double same = 0, a = 0;
        for (size_t i = 0; i < mono.size(); i += 3) { same += (double) v->left[i] * v->right[i]; a += v->left[i] * v->left[i] + v->right[i] * v->right[i]; }
        if (same > -0.2 * a) for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (mono[i] + v->right[i]);
    }
    trackPitch (*v, mono);
    placeMarks (*v, mono);
    return v;
}

// ---------------------------------------------------------------- notes

float centreOf (const Voice& v, double a, double b)
{
    std::vector<float> p;
    const double cut = juce::jmin (0.05, (b - a) * 0.18);
    for (double t = a + cut; t <= b - cut; t += Voice::hop) if (float q = v.pitchAt (t); q > 0) p.push_back (q);
    if (p.empty()) for (double t = a; t <= b; t += Voice::hop) if (float q = v.pitchAt (t); q > 0) p.push_back (q);
    if (p.empty()) return 60;
    // the average of the middle, so vibrato does not pull it
    std::sort (p.begin(), p.end());
    const size_t c = p.size() / 5;
    double s = 0; int n = 0;
    for (size_t i = c; i < p.size() - c; ++i) { s += p[i]; ++n; }
    return (float) (s / juce::jmax (1, n));
}

std::vector<FoundNote> findNotes (const Voice& v)
{
    std::vector<FoundNote> out;
    const int frames = (int) v.pitch.size();
    float lo = 200, hi = 0;
    for (float p : v.pitch) if (p > 0) { lo = juce::jmin (lo, p); hi = juce::jmax (hi, p); }
    if (hi <= 0) return out;
    const int per = 4, states = juce::jlimit (1, 400, (int) ((hi - lo) * per) + 3);
    const float base = lo - 0.25f, change = 13.0f;
    std::vector<float> cost ((size_t) states), next ((size_t) states);
    for (int a = 0; a < frames;)
    {
        if (v.pitch[(size_t) a] <= 0) { ++a; continue; }
        int b = a, gap = 0;
        for (int f = a; f < frames && gap <= 4; ++f) { if (v.pitch[(size_t) f] > 0) { b = f + 1; gap = 0; } else ++gap; }
        const int n = b - a;
        std::vector<short> came ((size_t) (n * states));
        std::fill (cost.begin(), cost.end(), 0.0f);
        for (int f = 0; f < n; ++f)
        {
            const int cheapest = (int) (std::min_element (cost.begin(), cost.end()) - cost.begin());
            const float p = v.pitch[(size_t) (a + f)];
            for (int s = 0; s < states; ++s)
            {
                const bool jump = cost[(size_t) cheapest] + change < cost[(size_t) s];
                const float own = p > 0 ? juce::jmin (2.5f, std::abs (p - base - (float) s / per)) : 0.0f;
                next[(size_t) s] = (jump ? cost[(size_t) cheapest] + change : cost[(size_t) s]) + own;
                came[(size_t) (f * states + s)] = (short) (jump ? cheapest : s);
            }
            cost.swap (next);
        }
        int s = (int) (std::min_element (cost.begin(), cost.end()) - cost.begin());
        std::vector<int> edges { n };
        for (int f = n - 1; f > 0; --f) { const int p = came[(size_t) (f * states + s)]; if (p != s) edges.push_back (f); s = p; }
        edges.push_back (0);
        std::reverse (edges.begin(), edges.end());
        // the same pitch sung twice: the voice dips in between
        std::vector<int> all { 0 };
        for (size_t e = 0; e + 1 < edges.size(); ++e)
        {
            const int x = edges[e], y = edges[e + 1];
            auto L = [&] (int f) { float t = 0; int k = 0; for (int i = juce::jmax (0, a + f - 2); i <= juce::jmin (frames - 1, a + f + 2); ++i, ++k) t += v.level[(size_t) i]; return t / (float) k; };
            int from = x;
            for (int f = x + 12; f < y - 12; ++f)
            {
                const float here = L (f);
                if (here > L (f - 1) || here > L (f + 1)) continue;
                float before = -200, after = -200;
                for (int i = juce::jmax (from, f - 30); i < f; ++i) before = juce::jmax (before, L (i));
                for (int i = f + 1; i < juce::jmin (y, f + 30); ++i) after = juce::jmax (after, L (i));
                if (f - from >= 12 && before - here > 7 && after - here > 7) { all.push_back (f); from = f; f += 8; }
            }
            all.push_back (y);
        }
        size_t firstHere = out.size();
        for (size_t i = 0; i + 1 < all.size(); ++i)
        {
            FoundNote note { (a + all[i]) * Voice::hop, (a + all[i + 1]) * Voice::hop, 60 };
            if (note.b - note.a < 0.055 && out.size() > firstHere) { out.back().b = note.b; continue; }      // a slide belongs to the note before it
            out.push_back (note);
        }
        while (out.size() > firstHere && out[firstHere].b - out[firstHere].a < 0.055)
        {
            if (out.size() > firstHere + 1) out[firstHere + 1].a = out[firstHere].a;
            out.erase (out.begin() + (long) firstHere);
        }
        a = b;
    }
    for (auto& n : out) n.centre = centreOf (v, n.a, n.b);
    return out;
}

// ---------------------------------------------------------------- singing it again

double TimeMap::walk (double x, bool back) const
{
    if (points.empty()) return x;
    auto in = [&] (size_t i) { return back ? points[i].second : points[i].first; };
    auto out = [&] (size_t i) { return back ? points[i].first : points[i].second; };
    if (points.size() == 1 || x <= in (0)) return x - in (0) + out (0);
    const size_t last = points.size() - 1;
    if (x >= in (last)) return x - in (last) + out (last);
    size_t a = 0, b = last;
    while (b - a > 1) { const size_t m = (a + b) / 2; if (in (m) <= x) a = m; else b = m; }
    return out (a) + (x - in (a)) * (out (b) - out (a)) / juce::jmax (1.0e-9, in (b) - in (a));
}

namespace
{
    // Interpolation good enough to leave no trace
    struct Sinc
    {
        static constexpr int taps = 24, phases = 512;
        std::vector<float> table;
        Sinc() : table ((size_t) (taps * (phases + 1)))
        {
            for (int p = 0; p <= phases; ++p)
            {
                double sum = 0;
                for (int t = 0; t < taps; ++t)
                {
                    const double x = t - (taps / 2 - 1) - (double) p / phases, r = x / (taps / 2);
                    const double s = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
                    const double w = std::abs (r) >= 1 ? 0 : 0.42 + 0.5 * std::cos (juce::MathConstants<double>::pi * r) + 0.08 * std::cos (2 * juce::MathConstants<double>::pi * r);
                    table[(size_t) (p * taps + t)] = (float) (s * w); sum += s * w;
                }
                for (int t = 0; t < taps; ++t) table[(size_t) (p * taps + t)] /= (float) sum;
            }
        }
        float read (const std::vector<float>& x, double at) const
        {
            const int i = (int) std::floor (at), n = (int) x.size();
            const double f = at - i;
            if (f < 1.0e-6) return i >= 0 && i < n ? x[(size_t) i] : 0.0f;
            const double q = f * phases; const int p = (int) q; const float g = (float) (q - p);
            const float* a = table.data() + p * taps; const float* b = a + taps;
            const int s = i - (taps / 2 - 1);
            float v = 0;
            if (s >= 0 && s + taps <= n) { const float* d = x.data() + s; for (int t = 0; t < taps; ++t) v += d[t] * (a[t] + g * (b[t] - a[t])); }
            else for (int t = 0; t < taps; ++t) if (s + t >= 0 && s + t < n) v += x[(size_t) (s + t)] * (a[t] + g * (b[t] - a[t]));
            return v;
        }
        // for reading faster than the recording: everything above the new limit is taken out first
        float readSlow (const std::vector<float>& x, double at, double step) const
        {
            if (step <= 1.0005) return read (x, at);
            const int half = (int) std::ceil (taps / 2 * step), i = (int) std::floor (at), n = (int) x.size();
            double v = 0, w = 0;
            for (int k = i - half + 1; k <= i + half; ++k)
            {
                const double y = (k - at) / step, r = y / (taps / 2);
                if (std::abs (r) >= 1) continue;
                const double pos = y + (taps / 2 - 1);
                const int t = (int) std::ceil (pos); const double ph = t - pos;      // table is laid out by (tap, phase)
                const float c = t < taps ? table[(size_t) ((int) (ph * phases) * taps + t)] : 0.0f;
                w += c; if (k >= 0 && k < n) v += c * x[(size_t) k];
            }
            return (float) (v / (std::abs (w) > 1.0e-6 ? w : 1.0));
        }
    };
    const Sinc& sinc() { static const Sinc s; return s; }
}

Rendered sing (const Voice& v, const std::vector<Shape>& notes, const TimeMap& map, double outStart, int length, double outRate)
{
    Rendered r;
    r.left.assign ((size_t) length, 0.0f);
    const bool stereo = ! v.right.empty();
    if (stereo) r.right.assign ((size_t) length, 0.0f);
    if (v.marks.size() < 3 || length <= 0) return r;
    const auto& M = v.marks;
    const double sr = v.rate, conv = sr / outRate;            // recording samples per output sample
    const auto& S = sinc();

    auto noteAt = [&] (double sec) -> int
    {
        auto it = std::upper_bound (notes.begin(), notes.end(), sec, [] (double t, const Shape& s) { return t < s.a; });
        const int i = (int) (it - notes.begin()) - 1;
        return i >= 0 && sec < notes[(size_t) i].b ? i : -1;
    };
    auto change = [&] (int i, double sec) -> float           // semitones, inside note i
    {
        const auto& s = notes[(size_t) i];
        const float p = v.pitchAt (sec), q = v.slowAt (sec);
        if (p <= 0) return s.shift;
        const float drift = juce::jlimit (-3.0f, 3.0f, q - s.centre), vib = p - q;
        // the first and last moments keep their natural slide
        const float ease = (float) juce::jlimit (0.0, 1.0, juce::jmin (sec - s.a, s.b - sec) / 0.035);
        return s.shift + ease * ((s.drift - 1) * drift + (s.vibrato - 1) * vib);
    };
    auto bend = [&] (double sec) -> float
    {
        const int i = noteAt (sec);
        if (i < 0) return 0;
        float c = change (i, sec);
        const auto& s = notes[(size_t) i];
        const double w = juce::jmin (0.03, (s.b - s.a) * 0.3);   // notes that touch melt into each other
        auto melt = [&] (int j, double d)
        {
            const double x = juce::jlimit (0.0, 1.0, d / w), k = 0.5 + 0.5 * x * x * (3 - 2 * x);
            c = (float) (k * c + (1 - k) * notes[(size_t) j].shift);
        };
        if (i > 0 && s.a - notes[(size_t) i - 1].b < 0.012 && sec - s.a < w) melt (i - 1, sec - s.a);
        else if (i + 1 < (int) notes.size() && notes[(size_t) i + 1].a - s.b < 0.012 && s.b - sec < w) melt (i + 1, s.b - sec);
        return c;
    };
    auto nearestNote = [&] (double sec) -> const Shape*
    {
        const int i = noteAt (sec);
        return i >= 0 ? &notes[(size_t) i] : nullptr;
    };
    auto nearestMark = [&] (double at)
    {
        auto it = std::lower_bound (M.begin(), M.end(), at, [] (const Voice::Mark& m, double t) { return m.at < t; });
        int i = (int) (it - M.begin());
        if (i >= (int) M.size()) i = (int) M.size() - 1;
        if (i > 0 && at - M[(size_t) i - 1].at < M[(size_t) i].at - at) --i;
        return juce::jlimit (1, (int) M.size() - 2, i);
    };

    const double lead = 0.03;
    int i = nearestMark (map.from (outStart - lead) * sr);
    double t = map.to (M[(size_t) i].at / sr);                 // seconds, output
    const double stop = outStart + length / outRate + lead;
    int guard = 0;
    while (t < stop && ++guard < 50000000)
    {
        const auto& m = M[(size_t) i];
        const double before = m.at - M[(size_t) i - 1].at, after = M[(size_t) i + 1].at - m.at;   // samples of the recording
        const double src = m.at / sr;
        const float st = m.voiced ? bend (src) : 0.0f;
        const double squeeze = std::exp2 (-st / 12.0);
        const Shape* note = nearestNote (src);
        const double form = m.voiced && note != nullptr ? std::exp2 (note->formant / 12.0) : 1.0;
        const double step = conv * form;
        const bool exact = std::abs (step - 1.0) < 1.0e-9;
        const float amp = (float) (std::sqrt (squeeze) * std::sqrt (form));
        const double centre = (t - outStart) * outRate;
        const int x0 = juce::jmax (0, (int) std::ceil (centre - before / step)), x1 = juce::jmin (length - 1, (int) std::floor (centre + after / step));
        const double off = m.at - centre * step;
        for (int x = x0; x <= x1; ++x)
        {
            double at = off + x * step;
            if (exact) { const double whole = std::round (at); if (std::abs (at - whole) < 2.0e-5) at = whole; }
            const double d = at - m.at, ph = d < 0 ? d / before : d / after;
            const float w = amp * (float) (0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * juce::jlimit (-1.0, 1.0, ph)));
            if (w <= 0) continue;
            r.left[(size_t) x] += w * S.readSlow (v.left, at, step);
            if (stereo) r.right[(size_t) x] += w * S.readSlow (v.right, at, step);
        }
        t += after * squeeze / sr;
        if (after <= 0) break;
        const double u = map.from (t) * sr;
        int next = i + 1;
        if (next >= (int) M.size() - 1) break;
        // breaths and consonants stay in one piece as long as possible
        if (! (! m.voiced && ! M[(size_t) next].voiced && std::abs (M[(size_t) next].at - u) < 0.009 * sr))
            if (std::abs (M[(size_t) next].at - u) > 1.0e-3) next = nearestMark (u);
        i = next;
    }
    // loudness of every note, with soft edges
    bool gains = false;
    for (auto& s : notes) if (std::abs (s.gain - 1) > 1.0e-4f) gains = true;
    if (gains)
    {
        const float speed = (float) (1.0 - std::exp (-1.0 / (0.004 * outRate)));
        auto want = [&] (double out) { const auto* s = nearestNote (map.from (out)); return s != nullptr ? s->gain : 1.0f; };
        float g = want (outStart), h = g;
        for (int x = 0; x < length; ++x)
        {
            g += speed * (want (outStart + x / outRate + 0.006) - g); h += speed * (g - h);
            r.left[(size_t) x] *= h; if (stereo) r.right[(size_t) x] *= h;
        }
    }
    return r;
}

// ---------------------------------------------------------------- scales

const ScaleKind scaleKinds[] = {
    { "major", 0b101010110101 }, { "minor", 0b010110101101 }, { "harmonic minor", 0b100110101101 },
    { "dorian", 0b011010101101 }, { "mixolydian", 0b011010110101 }, { "ahava raba", 0b010110110011 }, { "chromatic", 0b111111111111 } };
const int numScaleKinds = 7;

float nearestInScale (const Scale& s, float midi)
{
    float best = midi, d = 100;
    for (int m = (int) std::floor (midi) - 3; m <= (int) std::ceil (midi) + 3; ++m)
        if (inScale (s, m) && std::abs ((float) m - midi) < d) { d = std::abs ((float) m - midi); best = (float) m; }
    return best;
}

static KeyGuess guess (std::array<double, 12> h)
{
    static const double major[] { 5.0, 2.0, 3.5, 2.0, 4.5, 4.0, 2.0, 4.5, 2.0, 3.5, 1.5, 4.0 }, minor[] { 5.0, 2.0, 3.5, 4.5, 2.0, 4.0, 2.0, 4.5, 3.5, 2.0, 2.8, 2.8 };
    auto match = [&] (const double* p, int root)
    {
        double mp = 0, mh = 0, a = 0, b = 1.0e-12, c = 1.0e-12;
        for (int i = 0; i < 12; ++i) { mp += p[i] / 12; mh += h[(size_t) i] / 12; }
        for (int i = 0; i < 12; ++i) { const double x = p[i] - mp, y = h[(size_t) ((i + root) % 12)] - mh; a += x * y; b += x * x; c += y * y; }
        return a / std::sqrt (b * c);
    };
    struct One { double s; int root, kind; };
    std::vector<One> all;
    for (int r = 0; r < 12; ++r) { all.push_back ({ match (major, r), r, 0 }); all.push_back ({ match (minor, r), r, 1 }); }
    std::sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.s > b.s; });
    KeyGuess g;
    auto finish = [&] (const One& o)
    {
        Scale s { o.root, o.kind };
        auto H = [&] (int d) { return h[(size_t) ((o.root + d) % 12)] + 1.0e-9; };
        const double all12 = std::accumulate (h.begin(), h.end(), 0.0);
        if (o.kind == 1) { if (H (11) > 2.5 * H (10) && H (11) > 0.03 * all12) s.kind = 2; else if (H (9) > 2.5 * H (8) && H (9) > 0.03 * all12) s.kind = 3; }
        else { if (H (10) > 2.5 * H (11) && H (1) > 2.5 * H (2) && H (8) > H (9)) s.kind = 5; else if (H (10) > 2.5 * H (11) && H (10) > 0.03 * all12) s.kind = 4; }
        return s;
    };
    g.best = finish (all[0]); g.second = finish (all[1]);
    g.sure = (float) juce::jlimit (0.0, 1.0, all[0].s);
    return g;
}

KeyGuess keyFromNotes (const std::vector<FoundNote>& notes)
{
    std::array<double, 12> h {};
    // the singer's own tuning first
    double sx = 0, sy = 0;
    for (auto& n : notes) { const double a = 2 * juce::MathConstants<double>::pi * n.centre, w = juce::jmin (1.5, n.b - n.a); sx += w * std::cos (a); sy += w * std::sin (a); }
    const double tuning = std::atan2 (sy, sx) / (2 * juce::MathConstants<double>::pi);
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const double w = juce::jmin (1.5, notes[i].b - notes[i].a) * (i + 1 == notes.size() ? 2.0 : 1.0);   // melodies tend to land at home
        h[(size_t) ((((int) std::lround (notes[i].centre - tuning)) % 12 + 12) % 12)] += w;
    }
    auto g = guess (h);
    g.tuning = (float) tuning;
    return g;
}

KeyGuess keyFromSound (const std::vector<float>& mono, double rate)
{
    std::vector<float> x = mono;
    while (rate > 20000) { x = halve (x); rate *= 0.5; }
    const int order = 12, size = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) size * 2), win ((size_t) size);
    for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2 * juce::MathConstants<float>::pi * (float) i / (float) size);
    struct Peak { float midi, power; };
    std::vector<std::vector<Peak>> frames;
    const int hop = juce::jmax (size / 2, (int) (x.size() / 4000));
    double tx = 0, ty = 0;
    for (int s = 0; s + size <= (int) x.size(); s += hop)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < size; ++i) buf[(size_t) i] = x[(size_t) (s + i)] * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (buf.data());
        std::vector<Peak> peaks;
        float top = 0;
        const int k0 = juce::jmax (2, (int) (60.0 * size / rate)), k1 = juce::jmin (size / 2 - 2, (int) (2100.0 * size / rate));
        for (int k = k0; k < k1; ++k) top = juce::jmax (top, buf[(size_t) k]);
        if (top < 0.05f) continue;
        for (int k = k0; k < k1; ++k)
        {
            const float b = buf[(size_t) k], a = buf[(size_t) k - 1], c = buf[(size_t) k + 1];
            if (b < a || b <= c || b < top * 0.02f) continue;
            const float la = std::log (a + 1.0e-9f), lb = std::log (b), lc = std::log (c + 1.0e-9f), den = la - 2 * lb + lc;
            const double kk = k + (den < 0 ? 0.5 * (la - lc) / den : 0.0);
            peaks.push_back ({ (float) (69 + 12 * std::log2 (kk * rate / size / 440.0)), std::sqrt (b / top) });
            const double ang = 2 * juce::MathConstants<double>::pi * peaks.back().midi;
            if (kk * rate / size > 200) { tx += peaks.back().power * std::cos (ang); ty += peaks.back().power * std::sin (ang); }
        }
        frames.push_back (std::move (peaks));
    }
    const double tuning = std::atan2 (ty, tx) / (2 * juce::MathConstants<double>::pi);
    std::array<double, 12> h {};
    for (auto& f : frames)
    {
        std::array<double, 12> c {};
        for (auto& p : f)
        {
            // the 3rd, 5th and 6th overtone of a deeper note would count as another note
            bool overtone = false;
            for (auto& q : f) for (double o : { 19.02, 27.86, 31.02 }) if (q.power > p.power * 0.9f && std::abs (p.midi - q.midi - o) < 0.4) overtone = true;
            const double m = p.midi - tuning, near12 = std::round (m), w = std::exp (-8.0 * (m - near12) * (m - near12));
            c[(size_t) (((int) near12 % 12 + 12) % 12)] += p.power * w * (overtone ? 0.3 : 1.0);
        }
        const double most = *std::max_element (c.begin(), c.end());
        if (most > 0) for (int i = 0; i < 12; ++i) h[(size_t) i] += c[(size_t) i] / most;
    }
    if (frames.empty()) return {};
    auto g = guess (h);
    g.tuning = (float) tuning;
    // A minor scale and its major sister share the same notes; the bass at the beginning and the end tells which one is home
    std::array<double, 12> home {};
    const int n = (int) frames.size(), edge = juce::jmax (1, juce::jmin (n / 6, (int) (2.0 * rate / hop)));
    for (int i = 0; i < n; ++i)
        for (auto& p : frames[(size_t) i])
            if (p.power > 0.45f) { home[(size_t) ((((int) std::lround (p.midi - tuning)) % 12 + 12) % 12)] += 1.0 / n + (i < edge ? 1.2 / edge : 0.0) + (i >= n - edge ? 1.5 / edge : 0.0); break; }
    auto small3 = [] (const Scale& s) { return s.kind == 1 || s.kind == 2 || s.kind == 3; };
    const Scale sister { (g.best.root + (small3 (g.best) ? 3 : 9)) % 12, small3 (g.best) ? 0 : 1 };
    if (home[(size_t) sister.root] > home[(size_t) g.best.root] + 0.3) { g.second = g.best; g.best = sister; }
    else g.second = sister;
    return g;
}
