#include "Choir.h"
#include <algorithm>
using P = juce::MathConstants<double>;

float middleOf (const std::vector<FoundNote>& n)
{
    std::vector<std::pair<float, double>> v; double all = 0;
    for (auto& k : n) { v.push_back ({ k.centre, k.b - k.a }); all += k.b - k.a; }
    std::sort (v.begin(), v.end());
    double s = 0;
    for (auto& k : v) { s += k.second; if (s >= all / 2) return k.first; }
    return 57;
}

std::vector<Person> gather (const Wishes& w, float middle)
{
    static const float register_[] { 69, 64, 57, 50, 70 }, body[] { 2.7f, 2.0f, 0.35f, -0.7f, 4.7f };
    static const std::vector<int> casts[] {
        { soprano, tenor, alto, soprano, bass, alto, tenor, soprano, alto, bass }, { child }, { tenor, bass, tenor, bass, bass }, { soprano, alto }, { soprano, alto, tenor, bass } };
    // how big the recorded singer is, guessed from the register
    const float own = juce::jlimit (0.0f, 2.5f, (middle - 52) / 12.0f * 2.3f);
    std::vector<int> others;
    for (int p = 1; p < numParts; ++p) if (w.parts[(size_t) p]) others.push_back (p);
    std::vector<Person> all;
    const auto& cast = casts[juce::jlimit (0, numKinds - 1, w.kind)];
    const int n = juce::jlimit (1, 32, w.count);
    std::array<int, numSections> turn {};
    for (int i = 0; i < n; ++i)
    {
        Person p; p.seed = 101 + i * 7919; p.section = cast[(size_t) i % cast.size()];
        juce::Random r (p.seed); for (int k = 0; k < 4; ++k) r.nextInt();
        const int turnNow = turn[(size_t) p.section]++, cycle = (int) others.size() + 2;
        const int c = (turnNow + p.section) % cycle;
        p.part = c < 2 ? (int) unison : others[(size_t) c - 2];
        float best = 1.0e9f;
        for (int k = -2; k <= 2; ++k) if (const float d = std::abs (middle + 12.0f * (float) k - register_[p.section]); d < best) { best = d; p.octave = k; }
        int total = p.octave * 12 + (p.part == octaveUp ? 12 : p.part == octaveDown ? -12 : 0);
        while (total > 14) { total -= 12; --p.octave; }
        while (total < -14) { total += 12; ++p.octave; }
        p.formant = juce::jlimit (-5.0f, 7.5f, body[p.section] - own + (r.nextFloat() - 0.5f) * 1.7f + w.colour * 2.5f + (p.part == octaveUp ? 0.6f : p.part == octaveDown ? -0.8f : 0.0f));
        p.level = 0.85f + 0.3f * r.nextFloat();
        all.push_back (p);
    }
    // high voices in front, deep ones behind, every section spread over the whole arc
    std::vector<int> order ((size_t) n);
    for (int i = 0; i < n; ++i) order[(size_t) i] = i;
    auto row = [] (int s) { return s == child ? 0 : s; };
    std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return row (all[(size_t) a].section) < row (all[(size_t) b].section); });
    const int rows = n <= 7 ? 1 : n <= 15 ? 2 : 3;
    int at = 0;
    for (int k = 0; k < rows; ++k)
    {
        const double weight[3][3] { { 1, 0, 0 }, { 0.44, 0.56, 0 }, { 0.26, 0.33, 0.41 } };
        const int here = k == rows - 1 ? n - at : (int) std::lround (n * weight[rows - 1][k]);
        for (int j = 0; j < here; ++j, ++at)
        {
            auto& p = all[(size_t) order[(size_t) at]];
            // from the middle outwards, alternating sides, so sections mix across the stage
int jump = 1; for (int q : { 3, 5, 7, 11 }) if (here > q && here % q != 0) { jump = q; break; }
            const int slot = (j * jump + k) % juce::jmax (1, here);
            const double t = here == 1 ? 0.5 : (double) slot / (here - 1);
            const double angle = juce::jmap (t, -1.0, 1.0) * 1.22;           // from the conductor, straight ahead is 0
            const double radius = rows == 1 ? 0.72 : juce::jmap ((double) k / (rows - 1), 0.52, 1.0);
            p.x = p.home = (float) (std::sin (angle) * radius);
            p.depth = p.homeDepth = (float) juce::jlimit (0.0, 1.0, std::cos (angle) * radius);
        }
    }
    return all;
}

float interval (const Person& p, const Wishes& w, float centre)
{
    float shift = 12.0f * (float) p.octave;
    if (p.part == octaveUp) return shift + 12;
    if (p.part == octaveDown) return shift - 12;
    const int steps = p.part == thirdUp ? 2 : p.part == thirdDown ? -2 : p.part == fifthUp ? 4 : p.part == fifthDown ? -4 : 0;
    if (steps == 0) return shift;
    Scale s = w.scale;
    if (scaleKinds[s.kind].mask == 0xfff) s.kind = 0;
    const int from = (int) std::lround (nearestInScale (s, std::round (centre)));
    int to = from;
    for (int k = 0; k < std::abs (steps); ++k) do to += steps > 0 ? 1 : -1; while (! inScale (s, to));
    return shift + (float) (to - from);
}

// ---------------------------------------------------------------- one voice

namespace
{
    /** Band-limited reading at any point; cut below 1 leaves room for speeding up. */
    struct Reader
    {
        int taps; static constexpr int phases = 256;
        std::vector<float> table;
        explicit Reader (double step)
        {
            const double cut = step > 1 ? 1 / step : 1.0;
            taps = ((int) std::ceil (20 / cut) + 7) & ~7;
            table.resize ((size_t) (taps * (phases + 1)));
            for (int p = 0; p <= phases; ++p)
            {
                double sum = 0;
                for (int t = 0; t < taps; ++t)
                {
                    const double x = t - (taps / 2 - 1) - (double) p / phases, r = x / (taps / 2);
                    const double s = std::abs (x) < 1.0e-9 ? cut : std::sin (P::pi * x * cut) / (P::pi * x);
                    const double v = std::abs (r) >= 1 ? 0 : s * (0.42 + 0.5 * std::cos (P::pi * r) + 0.08 * std::cos (P::twoPi * r));
                    table[(size_t) (p * taps + t)] = (float) v; sum += v;
                }
                for (int t = 0; t < taps; ++t) table[(size_t) (p * taps + t)] /= (float) sum;
            }
        }
        float read (const std::vector<float>& x, double at) const
        {
            const int i = (int) std::floor (at), n = (int) x.size();
            const double q = (at - i) * phases; const int p = (int) q; const float g = (float) (q - p);
            const float *a = table.data() + p * taps, *b = a + taps;
            const int s = i - (taps / 2 - 1);
            float v[8] {};
            if (s >= 0 && s + taps <= n) { const float* d = x.data() + s; for (int t = 0; t < taps; t += 8) for (int k = 0; k < 8; ++k) v[k] += d[t + k] * (a[t + k] + g * (b[t + k] - a[t + k])); }
            else for (int t = 0; t < taps; ++t) if (s + t >= 0 && s + t < n) v[0] += x[(size_t) (s + t)] * (a[t] + g * (b[t] - a[t]));
            return v[0] + v[1] + v[2] + v[3] + v[4] + v[5] + v[6] + v[7];
        }
    };
    double bell (juce::Random& r) { return (r.nextDouble() + r.nextDouble() + r.nextDouble() - 1.5) / 0.75; }      // about -2..2, mostly near 0
}

std::vector<float> perform (const Voice& v, const std::vector<FoundNote>& notes, const Person& me, const Wishes& w, const std::atomic<bool>* stop)
{
    const double sr = v.rate;
    const int length = (int) v.left.size() + (int) (tail * sr);
    std::vector<float> out ((size_t) length, 0.0f);
    if (v.marks.size() < 3) return out;
    juce::Random r (me.seed); for (int k = 0; k < 8; ++k) r.nextInt();
    const double loose = 1.15 - w.together;
    const bool kid = me.section == child, leader = me.seed % 5 == 1;

    // this person's habits
    const double vibRate = (kid ? 5.6 : 5.0) + 0.55 * bell (r) * 0.6;
    const double vibDepth = (kid ? 0.05 : w.kind == gospel ? 0.24 : w.kind == chamber ? 0.17 : 0.15) * (0.7 + 0.6 * r.nextDouble());
    const double sour = 0.055 * loose * (kid ? 1.6 : 1.0) * bell (r), late = 0.020 * loose * bell (r) + 0.006 * loose;
    const double phase = r.nextDouble() * P::twoPi;
    double wander[3], wph[3]; for (int k = 0; k < 3; ++k) { wander[k] = 0.25 + 0.75 * r.nextDouble() * (k + 1); wph[k] = r.nextDouble() * P::twoPi; }

    struct Sung { double a, b, shift, centre, scoop; };
    std::vector<Sung> s;
    TimeMap map; map.points.push_back ({ 0, 0 });
    auto put = [&] (double from, double to) { auto& z = map.points.back(); if (from > z.first + 1.0e-4) map.points.push_back ({ from, juce::jmax (to, z.second + (from - z.first) * 0.35) }); };
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        const float aim = n.centre + 0.8f * (std::round (n.centre) - n.centre);         // a choir agrees on the pitch
        s.push_back ({ n.a, n.b, aim - n.centre + interval (me, w, n.centre) + sour + 0.03 * loose * bell (r), n.centre, r.nextFloat() < 0.35f ? -0.45 * r.nextDouble() * juce::jmin (1.0, loose + 0.3) : 0.0 });
        const double d = late + 0.012 * loose * bell (r);
        put (n.a, n.a + d);
        if (i + 1 == notes.size() || notes[i + 1].a - n.b > 0.03) put (n.b, n.b + late + 0.02 * loose * bell (r));
        if (i + 1 == notes.size() || notes[i + 1].a - n.b > 0.6) put (n.b + 0.25, n.b + 0.25);
        if (i + 1 < notes.size() && notes[i + 1].a - n.b > 0.6) put (notes[i + 1].a - 0.25, notes[i + 1].a - 0.25);
    }
    put (v.seconds() + 0.2, v.seconds() + 0.2);

    auto bend = [&] (double sec) -> double
    {
        auto it = std::upper_bound (s.begin(), s.end(), sec, [] (double t, const Sung& n) { return t < n.a; });
        const int i = (int) (it - s.begin()) - 1;
        if (i < 0) return s.empty() ? 12.0 * me.octave : s.front().shift;
        const auto& n = s[(size_t) i];
        if (sec >= n.b) return i + 1 < (int) s.size() && s[(size_t) i + 1].a - sec < sec - n.b ? s[(size_t) i + 1].shift : n.shift;
        const double p = v.pitchAt (sec), q = v.slowAt (sec), in = sec - n.a, left = n.b - sec, ease = juce::jlimit (0.0, 1.0, juce::jmin (in, left) / 0.04);
        double c = n.shift;
        if (p > 0) c += ease * (-0.55 * juce::jlimit (-2.0, 2.0, q - n.centre) - 0.8 * (p - q));       // the soloist's own vibrato would give the trick away
        const double grow = juce::jlimit (0.0, 1.0, (in - 0.18) / 0.35) * juce::jlimit (0.0, 1.0, left / 0.08);
        c += vibDepth * grow * std::sin (P::twoPi * vibRate * sec + phase + 0.6 * std::sin (sec * 1.3 + phase));
        double drift = 0; for (int k = 0; k < 3; ++k) drift += std::sin (P::twoPi * wander[k] * sec + wph[k]) / 3;
        c += 0.075 * loose * drift + n.scoop * std::exp (-in / 0.05);
        const double m = juce::jmin (0.035, (n.b - n.a) * 0.3);
        auto melt = [&] (const Sung& o, double d) { const double x = d / m, k = 0.5 + 0.5 * x * x * (3 - 2 * x); c = k * c + (1 - k) * (o.shift + c - n.shift); };
        if (i > 0 && n.a - s[(size_t) i - 1].b < 0.012 && in < m) melt (s[(size_t) i - 1], in);
        else if (i + 1 < (int) s.size() && s[(size_t) i + 1].a - n.b < 0.012 && left < m) melt (s[(size_t) i + 1], left);
        return c;
    };

    // another throat: the recording read at another speed, the pitch is put back by the grains
    const double step = std::exp2 (me.formant / 12.0);
    std::vector<float> x;
    {
        const Reader fast (step);
        const bool wide = ! v.right.empty();
        x.resize ((size_t) (v.left.size() / step) + 1);
        for (size_t i = 0; i < x.size(); ++i)
        {
            if ((i & 65535) == 0 && stop != nullptr && *stop) return out;
            x[i] = wide ? 0.5f * (fast.read (v.left, i * step) + fast.read (v.right, i * step)) : fast.read (v.left, i * step);
        }
    }
    static const Reader fine (1.0);
    const auto& M = v.marks;
    const float air = leader ? 0.9f : 0.42f;                 // twenty people do not all hiss the same S
    auto nearestMark = [&] (double at)
    {
        auto it = std::lower_bound (M.begin(), M.end(), at, [] (const Voice::Mark& m, double t) { return m.at < t; });
        int i = (int) std::min<std::ptrdiff_t> (it - M.begin(), (std::ptrdiff_t) M.size() - 1);
        if (i > 0 && at - M[(size_t) i - 1].at < M[(size_t) i].at - at) --i;
        return juce::jlimit (1, (int) M.size() - 2, i);
    };
    int i = 1, guard = 0;
    double t = map.to (M[1].at / sr);
    while (t * sr < length && ++guard < 50000000)
    {
        if ((guard & 1023) == 0 && stop != nullptr && *stop) return out;
        const auto& m = M[(size_t) i];
        const double before = (m.at - M[(size_t) i - 1].at) / step, after = (M[(size_t) i + 1].at - m.at) / step, src = m.at / sr;
        const double squeeze = m.voiced ? std::exp2 (-bend (src) / 12.0) : 1.0;
        const float amp = (m.voiced ? (float) std::sqrt (squeeze * step) : air);
        const double centre = t * sr, base = m.at / step - centre;
        const int x0 = juce::jmax (0, (int) std::ceil (centre - before)), x1 = juce::jmin (length - 1, (int) std::floor (centre + after));
        for (int k = x0; k <= x1; ++k)
        {
            const double d = k - centre;
            const float win = amp * (float) (0.5 + 0.5 * std::cos (P::pi * (d < 0 ? d / before : d / after)));
            out[(size_t) k] += win * fine.read (x, base + k);
        }
        t += (M[(size_t) i + 1].at - m.at) * squeeze / sr;
        const double u = map.from (t) * sr;
        int next = i + 1;
        if (next >= (int) M.size() - 1) break;
        if (! (! m.voiced && ! M[(size_t) next].voiced && std::abs (M[(size_t) next].at - u) < 0.009 * sr)) next = nearestMark (u);
        i = next;
    }
    // the shape of this mouth, and a phase of its own so that voices add up like people, not like copies
    juce::IIRFilter f;
    auto run = [&] (juce::IIRCoefficients c) { f.setCoefficients (c); f.reset(); f.processSamples (out.data(), length); };
    run (juce::IIRCoefficients::makeHighShelf (sr, 3200, 0.6, juce::Decibels::decibelsToGain ((float) (1.6 * bell (r)) + (w.kind == gospel ? 1.5f : kid ? 0.5f : -0.5f))));
    run (juce::IIRCoefficients::makePeakFilter (sr, 500 + 700 * r.nextDouble(), 1.2, juce::Decibels::decibelsToGain ((float) (2.2 * bell (r)))));
    run (juce::IIRCoefficients::makePeakFilter (sr, 1500 + 1600 * r.nextDouble(), 1.6, juce::Decibels::decibelsToGain ((float) (2.4 * bell (r)))));
    for (int k = 0; k < 5; ++k) run (juce::IIRCoefficients::makeAllPass (sr, 180 * std::pow (24.0, r.nextDouble()), 0.6 + r.nextDouble()));
    run (juce::IIRCoefficients::makeHighPass (sr, me.section == bass ? 60 : 95));
    for (auto& k : out) if (! std::isfinite (k)) k = 0;
    return out;
}

Place2 standing (const Person& p)
{
    const double a = (juce::jlimit (-1.0f, 1.0f, p.x) * 0.9 + 1) * P::pi / 4;
    const float near01 = 1 - 0.45f * p.depth, g = p.level * near01, send = p.level * (0.55f + 0.45f * p.depth);
    // the room hears everyone, a little less to one side
    const double b = (p.x * 0.45 + 1) * P::pi / 4;
    return { g * (float) std::cos (a), g * (float) std::sin (a), send * (float) std::cos (b), send * (float) std::sin (b) };
}

// ---------------------------------------------------------------- the room

double Space::decay (int t) { return t == 0 ? 0.7 : t == 1 ? 2.2 : 4.6; }

void Space::prepare (double rate) { sr = rate; const int t = type < 0 ? 1 : type; type = -1; set (t); }

void Space::set (int t)
{
    if (t == type) return;
    type = t;
    const double size = t == 0 ? 0.42 : t == 1 ? 1.0 : 1.55, rt = decay (t);
    static const double ms[] { 29.7, 33.1, 37.1, 41.1, 43.7, 47.9, 53.3, 58.1, 61.3, 67.9, 71.3, 73.1, 79.9, 83.3, 89.1, 97.3 };
    for (int i = 0; i < lines; ++i)
    {
        auto& l = line[(size_t) i];
        l.length = juce::jmax (16, (int) (ms[i] * 0.001 * size * sr));
        l.d.assign ((size_t) l.length + 64, 0.0f); l.at = 0; l.low = 0;
        l.fb = (float) std::pow (10.0, -3.0 * (l.length / sr) / rt);
        l.ph = i * 1.7; l.speed = P::twoPi * (0.13 + 0.031 * i) / sr;
    }
    static const double ap[2][4] { { 4.77, 3.59, 12.73, 9.31 }, { 5.11, 3.37, 13.21, 8.83 } };
    for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) { smear[(size_t) c][(size_t) k].d.assign ((size_t) juce::jmax (8.0, ap[c][k] * 0.001 * (0.6 + 0.4 * size) * sr), 0.0f); smear[(size_t) c][(size_t) k].at = 0; }
    const double first = t == 0 ? 4 : t == 1 ? 14 : 24, spread = t == 0 ? 22 : t == 1 ? 55 : 95;
    juce::Random r (17 + t);
    for (int c = 0; c < 2; ++c)
    {
        early[(size_t) c].assign ((size_t) (0.16 * sr) + 8, 0.0f);
        for (int k = 0; k < 9; ++k) { const double q = (k + 0.7 * r.nextDouble()) / 9; taps[(size_t) c][(size_t) k] = { (int) ((first + spread * q) * 0.001 * sr), (float) ((r.nextBool() ? 1 : -1) * 0.42 * std::pow (1 - 0.8 * q, 1.2)) }; }
    }
    pre = (int) ((t == 0 ? 6 : t == 1 ? 22 : 38) * 0.001 * sr);
    damp = (float) std::exp (-P::twoPi * (t == 0 ? 7500.0 : t == 1 ? 5600.0 : 4300.0) / sr);
    earlyGain = t == 0 ? 0.9f : t == 1 ? 0.6f : 0.4f;
    earlyAt = 0; hp = hx = {};
}

void Space::clear() { const int t = type; type = -1; set (juce::jmax (0, t)); }

void Space::add (const float* inL, const float* inR, float* outL, float* outR, int n, float gain)
{
    const int E = (int) early[0].size();
    const float cut = (float) std::exp (-P::twoPi * 140.0 / sr);
    for (int i = 0; i < n; ++i)
    {
        float in[2] { inL[i], inR[i] }, e[2] {}, d[2];
        for (size_t c = 0; c < 2; ++c)
        {
            hp[c] = cut * (hp[c] + in[c] - hx[c]); hx[c] = in[c];             // no mud in the tail
            early[c][(size_t) earlyAt] = hp[c];
        }
        for (size_t c = 0; c < 2; ++c)
        {
            for (auto& [at, g] : taps[c]) e[c] += g * early[(at & 1) ? 1 - c : c][(size_t) ((earlyAt - at + E) % E)];
            d[c] = early[c][(size_t) ((earlyAt - pre + E) % E)];
            for (auto& p : smear[c]) d[c] = p.go (d[c], 0.62f);
        }
        earlyAt = (earlyAt + 1) % E;
        float o[lines], sum = 0, wet[2] {};
        for (int k = 0; k < lines; ++k)
        {
            auto& l = line[(size_t) k];
            l.ph += l.speed; if (l.ph > P::twoPi) l.ph -= P::twoPi;
            const double back = l.length - 8 + 6.0 * std::sin (l.ph);
            const int size = (int) l.d.size(), whole = (int) back; const float f = (float) (back - whole);
            const float a = l.d[(size_t) ((l.at - whole + size) % size)], b = l.d[(size_t) ((l.at - whole - 1 + size) % size)];
            l.low = (a + f * (b - a)) * (1 - damp) + l.low * damp;
            o[k] = l.low * l.fb; sum += o[k];
            wet[k & 1] += (k & 2) ? -o[k] : o[k];
        }
        sum *= 2.0f / lines;
        for (int k = 0; k < lines; ++k) { auto& l = line[(size_t) k]; l.d[(size_t) l.at] = o[k] - sum + ((k & 4) ? -0.35f : 0.35f) * d[k & 1]; l.at = (l.at + 1) % (int) l.d.size(); }
        outL[i] += gain * (0.55f * wet[0] + earlyGain * e[0]);
        outR[i] += gain * (0.55f * wet[1] + earlyGain * e[1]);
    }
}
