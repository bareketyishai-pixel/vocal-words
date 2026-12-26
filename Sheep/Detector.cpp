#include "Detector.h"
#include <algorithm>
#include <cmath>

namespace
{
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    static Biquad pass (double rate, double hz, bool high)
    {
        hz = std::min (hz, rate * 0.47);
        const double w = 6.283185307179586 * hz / rate, c = std::cos (w), al = std::sin (w) / (2 * 0.7071), a0 = 1 + al;
        Biquad q;
        q.b0 = (high ? (1 + c) : (1 - c)) / 2 / a0; q.b1 = (high ? -(1 + c) : (1 - c)) / a0; q.b2 = q.b0;
        q.a1 = -2 * c / a0; q.a2 = (1 - al) / a0;
        return q;
    }
    double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

std::vector<float> band (const std::vector<float>& x, double rate, double lo, double hi, int hop, int win)
{
    Biquad h1 = Biquad::pass (rate, std::max (10.0, lo), true), h2 = h1, l1 = Biquad::pass (rate, hi, false), l2 = l1;
    std::vector<double> sum (x.size() + 1, 0.0);
    for (size_t i = 0; i < x.size(); ++i)
    {
        double y = x[i];
        if (lo > 0) y = h2.run (h1.run (y));
        if (hi < rate * 0.47) y = l2.run (l1.run (y));
        sum[i + 1] = sum[i] + y * y;
    }
    std::vector<float> out;
    const int n = (int) x.size();
    for (int c = 0; c < n; c += hop)
    {
        const int a = std::max (0, c - win / 2), b = std::min (n, c + win / 2);
        out.push_back ((float) (10.0 * std::log10 ((sum[(size_t) b] - sum[(size_t) a]) / std::max (1, b - a) + 1e-11)));
    }
    return out;
}

float percentile (std::vector<float> v, double p)
{
    if (v.empty()) return -80;
    const auto k = (size_t) std::min ((double) v.size() - 1, p * (double) v.size());
    std::nth_element (v.begin(), v.begin() + (long) k, v.end());
    return v[k];
}
}

Analysis analyse (const std::vector<float>& x, double rate)
{
    Analysis a;
    a.rate = rate;
    a.hop = std::max (1, (int) std::lround (rate * 0.0025));
    const int win = (int) (rate * 0.010);
    a.all   = band (x, rate, 60, 1e9, a.hop, win);
    a.high  = band (x, rate, std::min (4800.0, rate * 0.27), 1e9, a.hop, win);
    a.mid   = band (x, rate, 1000, 4000, a.hop, win);
    a.voice = band (x, rate, 100, 900, a.hop, win);
    a.low   = band (x, rate, 25, 110, a.hop, (int) (rate * 0.02));

    // How strongly the sound repeats itself (a sung note does, air does not), on a slow copy
    const int step = std::max (1, (int) std::floor (rate / 8000.0));
    const double slowRate = rate / step;
    std::vector<float> slow;
    Biquad l1 = Biquad::pass (rate, 1500, false), l2 = l1, h = Biquad::pass (rate, 70, true);
    for (size_t i = 0; i < x.size(); ++i) { const double y = l2.run (l1.run (h.run (x[i]))); if (i % (size_t) step == 0) slow.push_back ((float) y); }
    const int lagLo = (int) (slowRate / 900), lagHi = (int) (slowRate / 75), span = (int) (slowRate * 0.028);
    a.periodic.assign (a.all.size(), 0.0f);
    float last = 0;
    for (size_t f = 0; f < a.all.size(); ++f)
    {
        if (f % 3 == 0)
        {
            const int c = (int) ((double) f * a.hop / step), s = c - (span + lagHi) / 2;
            last = 0;
            if (s >= 0 && s + span + lagHi < (int) slow.size() && a.all[f] > -70)
            {
                double e0 = 1e-12;
                for (int i = 0; i < span; ++i) e0 += (double) slow[(size_t) (s + i)] * slow[(size_t) (s + i)];
                double e1 = 1e-12;
                for (int i = 0; i < span; ++i) e1 += (double) slow[(size_t) (s + lagLo + i)] * slow[(size_t) (s + lagLo + i)];
                bool dipped = false;
                for (int lag = lagLo; lag < lagHi; ++lag)
                {
                    double r = 0;
                    for (int i = 0; i < span; ++i) r += (double) slow[(size_t) (s + i)] * slow[(size_t) (s + lag + i)];
                    const float v = (float) (r / std::sqrt (e0 * e1));
                    if (v < 0.5f) dipped = true;                 // skip the hump next to zero
                    if (dipped) last = std::max (last, v);
                    const double out = slow[(size_t) (s + lag)], in = slow[(size_t) (s + lag + span)];
                    e1 = std::max (1e-12, e1 + in * in - out * out);
                }
            }
        }
        a.periodic[f] = last;
    }

    std::vector<float> sung;
    for (size_t f = 0; f < a.all.size(); ++f) if (a.periodic[f] > 0.7f && a.all[f] > -60) sung.push_back (a.all[f]);
    a.loud = sung.size() > 40 ? percentile (sung, 0.6) : percentile (a.all, 0.85);
    a.floor = std::min (a.loud - 25.0f, percentile (a.all, 0.05));
    return a;
}

std::vector<Found> detect (const Analysis& a, const std::vector<float>& x, const float sens[kinds])
{
    const int n = a.size(), total = (int) x.size();
    std::vector<Found> out;
    if (n < 20) return out;
    std::vector<char> taken ((size_t) n, 0);
    auto ms = [&a] (double m) { return std::max (1, (int) std::lround (m * 0.001 * a.rate / a.hop)); };
    auto add = [&] (int kind, int f0, int f1)
    {
        for (int f = std::max (0, f0); f < std::min (n, f1); ++f) taken[(size_t) f] = 1;
        out.push_back ({ kind, std::max (0, f0 * a.hop), std::min (total, f1 * a.hop) });
    };

    // --- S, Z, Sh, Ts: most of the energy is up high, and it lasts
    {
        const float k = (sens[kindS] - 0.5f) * 2.0f;
        const float tilt = 1.0f - 6.0f * k, gate = std::max (a.floor + 8.0f, a.loud - 27.0f - 9.0f * k);
        std::vector<char> on ((size_t) n, 0);
        for (int f = 0; f < n; ++f)
        {
            const auto i = (size_t) f;
            const float body = std::max (a.voice[i], a.mid[i] - 3.0f);
            on[i] = a.high[i] > gate && a.high[i] - body > tilt;
        }
        for (int f = 0; f < n;)
        {
            if (! on[(size_t) f]) { ++f; continue; }
            int e = f, gap = 0, last = f;
            for (; e < n && gap <= ms (12); ++e) { if (on[(size_t) e]) { last = e; gap = 0; } else ++gap; }
            const int b0 = f, e0 = last + 1;
            f = e0;
            if (e0 - b0 < ms (32)) continue;
            float peak = -100;
            for (int i = b0; i < e0; ++i) peak = std::max (peak, a.high[(size_t) i]);
            // Soft air with plenty of middle in it is a breath, not an S
            float lift = 0;
            for (int i = b0; i < e0; ++i) lift += (a.high[(size_t) i] - a.mid[(size_t) i]) / (float) (e0 - b0);
            if (peak < a.loud - 17.0f - 5.0f * k && lift < 9.0f) continue;
            // Short, and out of nowhere: a T, not an S
            float hush = 1000; int top = b0;
            for (int i = std::max (0, b0 - ms (16)); i <= b0; ++i) hush = std::min (hush, a.all[(size_t) i]);
            while (top < e0 && a.high[(size_t) top] < peak - 4) ++top;
            const bool sudden = e0 - b0 < ms (58) && top - b0 < ms (11) && hush < peak - 18;
            int b = b0, en = e0;   // out to where the hiss has faded
            while (b > 0 && b0 - b < ms (25) && a.high[(size_t) b - 1] > peak - 18 && a.high[(size_t) b - 1] > a.voice[(size_t) b - 1] - 8 && a.high[(size_t) b - 1] <= a.high[(size_t) b] + 1.0f) --b;
            while (en < n && en - e0 < ms (25) && a.high[(size_t) en] > peak - 18 && a.high[(size_t) en] > a.voice[(size_t) en] - 8 && a.high[(size_t) en] <= a.high[(size_t) en - 1] + 1.0f) ++en;
            add (sudden ? kindHard : kindS, b, en);
        }
    }

    // --- P, B, T, K: near silence, then a sudden jump
    {
        const float k = (sens[kindHard] - 0.5f) * 2.0f;
        const float jump = 13.0f - 6.0f * k, gate = std::max (a.floor + 10.0f, a.loud - 24.0f - 8.0f * k);
        const int back = ms (14), look = ms (8);
        for (int f = back; f + look < n; ++f)
        {
            if (taken[(size_t) f]) continue;
            auto rise = [&] (const std::vector<float>& v) { float before = 1000; for (int i = f - back; i <= f - ms (5); ++i) before = std::min (before, v[(size_t) i]); return v[(size_t) (f + look / 2)] - std::max (before, a.floor); };
            const float up = std::max (rise (a.mid), rise (a.high)), thump = rise (a.low);
            const auto c = (size_t) (f + look / 2);
            const bool burst = up > jump && std::max (a.mid[c], a.high[c]) > gate && a.periodic[(size_t) f] < 0.9f;
            const bool pop = thump > jump + 5 && a.low[c] > a.loud - 14.0f - 6.0f * k && a.low[c] > a.voice[c] - 4;
            if (! burst && ! pop) continue;
            // it must follow a closed mouth: the sound just before was weak
            float before = -100;
            for (int i = f - back; i < f - ms (5); ++i) before = std::max (before, a.mid[(size_t) i]);
            if (before > a.loud - 12) { continue; }
            int b = f;
            while (b > 0 && f - b < ms (6) && std::max (a.mid[(size_t) b - 1], a.high[(size_t) b - 1]) > gate - 8) --b;
            int e = f + look;
            const int longest = f + ms (pop ? 70 : 48);
            while (e < n && e < longest && ! taken[(size_t) e] && a.periodic[(size_t) e] < 0.8f && a.all[(size_t) e] > gate - 6) ++e;
            if (! pop && e - f < ms (17.0 - 7.0 * k)) { f = e; continue; }   // a note that simply begins
            if (b > 0 && taken[(size_t) b]) continue;
            add (kindHard, b, e);
            f = e + ms (20);
        }
    }

    // --- breaths: quiet air between the words
    {
        const float k = (sens[kindBreath] - 0.5f) * 2.0f;
        const float top = a.loud - 9.0f + 4.0f * k, bottom = std::max (a.floor + 5.0f - 2.0f * k, a.loud - 46.0f - 8.0f * k), tone = 0.55f + 0.15f * k;
        std::vector<char> on ((size_t) n, 0);
        for (int f = 0; f < n; ++f)
        {
            const auto i = (size_t) f;
            const float air = std::max (a.mid[i], a.high[i]);
            on[i] = ! taken[i] && a.all[i] < top && air > bottom && a.periodic[i] < tone && air > a.voice[i] - 9.0f - 3.0f * k;
        }
        for (int f = 0; f < n;)
        {
            if (! on[(size_t) f]) { ++f; continue; }
            int e = f, gap = 0, last = f;
            for (; e < n && gap <= ms (35) && ! taken[(size_t) e]; ++e) { if (on[(size_t) e]) { last = e; gap = 0; } else ++gap; }
            const int b0 = f, e0 = last + 1;
            f = std::max (e0, f + 1);
            const double len = (e0 - b0) * (double) a.hop / a.rate;
            if (len < 0.13 - 0.04 * k || len > 1.6) continue;
            add (kindBreath, b0, e0);
        }
    }
    std::sort (out.begin(), out.end(), [] (const Found& p, const Found& q) { return p.begin < q.begin; });
    for (size_t i = 1; i < out.size(); ++i) out[i].begin = std::max (out[i].begin, out[i - 1].end);
    out.erase (std::remove_if (out.begin(), out.end(), [&] (const Found& f) { return f.end - f.begin < (int) (0.006 * a.rate); }), out.end());
    return out;
}
