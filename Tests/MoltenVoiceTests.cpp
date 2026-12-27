#include "Voice.h"
#include "Singer.h"
#include <juce_dsp/juce_dsp.h>
#include <iostream>
#include <iomanip>
static int failed = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl; if (! ok) ++failed; }

/** Average spectrum in dB at the partials of a steady note, and how much is left between them. */
static std::vector<double> partials (const std::vector<float>& x, double sr, double from, double hz, int count, double* noise)
{
    const int N = 1 << 14; juce::dsp::FFT fft (14); std::vector<float> b ((size_t) N * 2, 0.0f);
    for (int i = 0; i < N; ++i) { const double w = 2 * juce::MathConstants<double>::pi * i / N; b[(size_t) i] = x[(size_t) (from * sr) + (size_t) i] * (float) (0.35875 - 0.48829 * std::cos (w) + 0.14128 * std::cos (2 * w) - 0.01168 * std::cos (3 * w)); }
    fft.performFrequencyOnlyForwardTransform (b.data());
    std::vector<double> r; double tone = 0, rest = 0;
    for (int k = 40; k < (int) (8000 * N / sr); ++k)
    {
        const double h = k * sr / N / hz, d = std::abs (h - std::round (h)) * hz * N / sr;
        (d < 7 ? tone : rest) += b[(size_t) k] * b[(size_t) k];
    }
    for (int h = 1; h <= count; ++h) { double e = 0; const int c = (int) std::lround (h * hz * N / sr); for (int k = c - 5; k <= c + 5; ++k) e += b[(size_t) k] * b[(size_t) k]; r.push_back (10 * std::log10 (e + 1e-12)); }
    if (noise) *noise = 10 * std::log10 (tone / (rest + 1e-12));
    return r;
}
static double hz (double m) { return 440 * std::exp2 ((m - 69) / 12); }

int main()
{
    const double sr = 44100;
    // ---- melody with vibrato, an S, a repeated note and a slide
    auto tune = [] (double t) -> double
    {
        if (t < 0.2) return 0;
        if (t < 1.0) return 57.3;
        if (t < 1.12) return -1;
        if (t < 2.4) return 60 + 0.45 * std::sin (2 * 3.14159265 * 5.5 * t);
        if (t < 2.9) return 62.1;
        if (t < 3.0) return 0;
        if (t < 3.6) return 64 - 0.25;
        if (t < 3.7) return 63.75 + (t - 3.6) * 32.5;
        if (t < 4.6) return 67;
        return 0;
    };
    const auto x = sung (sr, 5, tune);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto v = listen (x, {}, sr);
    std::cout << "listening took " << juce::Time::getMillisecondCounterHiRes() - t0 << " ms for 5 s, clarity " << v->clarity << std::endl;
    double worst = 0, sum = 0; int n = 0, wrong = 0;
    for (double t = 0.3; t < 4.5; t += 0.005)
    {
        const double want = tune (t); bool edge = false; for (double d : { -0.03, 0.03 }) if (std::abs (tune (t + d) - want) > 0.5) edge = true;
        if (edge) continue;
        const float got = v->pitchAt (t);
        if ((want > 0) != (got > 0)) { ++wrong; continue; }
        if (want > 0) { const double e = 100 * std::abs (got - want); worst = juce::jmax (worst, e); sum += e; ++n; }
    }
    std::cout << "pitch error, cents: mean " << sum / n << " worst " << worst << ", wrong voicing " << wrong << std::endl;
    check (sum / n < 3 && worst < 25 && wrong < 9, "pitch is followed to within a few cents");
    const auto notes = findNotes (*v);
    for (auto& k : notes) std::cout << "   note " << k.a << " - " << k.b << "  " << k.centre << std::endl;
    check (notes.size() == 5 || notes.size() == 6, "the notes are found (" + juce::String ((int) notes.size()) + ")");

    std::vector<Shape> shapes; for (auto& k : notes) { Shape s; s.a = k.a; s.b = k.b; s.centre = k.centre; shapes.push_back (s); }
    TimeMap same; same.points = { { 0, 0 }, { 5, 5 } };
    {
        const auto y = sing (*v, shapes, same, 0, (int) x.size(), sr);
        double d = 0; for (size_t i = 100; i < x.size() - 100; ++i) d = juce::jmax (d, (double) std::abs (y.left[i] - x[i]));
        std::cout << "untouched: biggest difference " << d << std::endl;
        check (d < 1.0e-4, "what is not edited comes back identical");
    }
    // ---- shifting, against the truth
    for (double st : { -5.0, -2.0, 1.0, 2.0, 4.0, 7.0 }) for (double base : { 50.0, 62.0 })
    {
        const auto a = sung (sr, 1.6, [&] (double) { return base + 0.17; }), b = sung (sr, 1.6, [&] (double) { return base + 0.17 + st; });
        const auto va = listen (a, {}, sr); auto fn = findNotes (*va);
        std::vector<Shape> s; for (auto& k : fn) { Shape q; q.a = k.a; q.b = k.b; q.centre = k.centre; q.shift = (float) st; s.push_back (q); }
        const auto y = sing (*va, s, {}, 0, (int) a.size(), sr).left;
        const double f = hz (base + 0.17 + st); double ny, nb;
        const int count = (int) (5000 / f);
        const auto py = partials (y, sr, 0.6, f, count, &ny), pb = partials (b, sr, 0.6, f, count, &nb);
        // each partial counts as much as it is heard
        const double top = *std::max_element (pb.begin(), pb.end());
        double lift = 0, e = 0, w = 0; auto W = [&] (int i) { return juce::jmax (0.0, 1 + (pb[(size_t) i] - top) / 40); };
        for (int i = 0; i < count; ++i) { lift += W (i) * (py[(size_t) i] - pb[(size_t) i]); w += W (i); } lift /= w;
        for (int i = 0; i < count; ++i) e += W (i) * std::pow (py[(size_t) i] - pb[(size_t) i] - lift, 2) / w;
        const double got = centreOf (*listen (y, {}, sr), 0.5, 1.2);
        std::cout << std::fixed << std::setprecision (2) << "   " << base << (st > 0 ? " +" : " ") << st << ": off by " << 100 * (got - base - 0.17 - st) << " cents, colour differs " << std::sqrt (e) << " dB, level " << lift << " dB, clean " << ny << " dB (truth " << nb << ")" << std::endl;
        check (std::abs (got - base - 0.17 - st) < 0.03, "lands on the note");
        check (std::sqrt (e) < 4.0 && ny > 30, "keeps the singer's colour");
    }
    // ---- vibrato flattened, note made longer
    {
        auto s = shapes; for (auto& q : s) { q.drift = 0; q.vibrato = 0; q.shift = std::round (q.centre) - q.centre; }
        const auto y = sing (*v, s, same, 0, (int) x.size(), sr);
        const auto w = listen (y.left, {}, sr); double most = 0;
        for (double t = 1.3; t < 2.25; t += 0.005) most = juce::jmax (most, (double) std::abs (w->pitchAt (t) - 60));
        std::cout << "vibrato left: " << 100 * most << " cents" << std::endl; check (most < 0.08, "vibrato can be taken out");
        TimeMap longer; longer.points = { { 0, 0 }, { 0.2, 0.2 }, { 1.0, 1.8 }, { 5, 5.8 } };
        const auto z = sing (*v, shapes, longer, 0, (int) (5.8 * sr), sr); const auto k = listen (z.left, {}, sr);
        std::cout << "longer note: " << k->pitchAt (1.6) << std::endl; check (std::abs (k->pitchAt (1.6) - 57.3) < 0.05 && k->pitchAt (1.86) == 0, "a note can be made longer");
        const auto q = sing (*v, shapes, same, 0, (int) (5 * 48000), 48000); const auto u = listen (q.left, {}, 48000);
        check (std::abs (u->pitchAt (0.6) - 57.3) < 0.03, "works at another sample rate");
    }
    // ---- scales
    {
        auto melody = [&] (std::vector<int> m) { std::vector<FoundNote> f; double t = 0; for (int k : m) { f.push_back ({ t, t + 0.4, k + 0.2f }); t += 0.45; } return keyFromNotes (f); };
        auto g = melody ({ 57, 59, 60, 62, 64, 62, 60, 59, 57, 64, 65, 64, 62, 60, 59, 57 }); check (g.best.root == 9 && g.best.kind == 1, "A minor from singing"); check (std::abs (g.tuning - 0.2) < 0.03, "tuning of the singer");
        g = melody ({ 62, 64, 66, 67, 69, 71, 69, 67, 66, 64, 62, 66, 69, 74, 73, 74 }); check (g.best.root == 2 && g.best.kind == 0, "D major from singing");
        g = melody ({ 64, 66, 67, 69, 71, 72, 75, 76, 71, 67, 64, 72, 71, 67, 66, 75, 76 }); check (g.best.root == 4 && g.best.kind == 2, "E harmonic minor from singing");
        // a whole song: chords, bass, overtones and drums
        int right = 0; juce::Random r (5);
        for (int root = 0; root < 12; ++root) for (int minor = 0; minor < 2; ++minor)
        {
            std::vector<float> s ((size_t) (sr * 16), 0.0f);
            const int prog[2][4][3] { { { 0, 4, 7 }, { 7, 11, 14 }, { 9, 12, 16 }, { 5, 9, 12 } }, { { 0, 3, 7 }, { 8, 12, 15 }, { 3, 7, 10 }, { 10, 14, 17 } } };
            for (int bar = 0; bar < 8; ++bar)
            {
                auto play = [&] (double m, double a, double b, double g) { const double f = hz (m + 0.12); for (int i = (int) (a * sr); i < (int) (b * sr); ++i) { const double t = i / sr; double q = 0; for (int h = 1; h < 9; ++h) q += std::sin (6.283185307 * f * h * t) / h; s[(size_t) i] += (float) (g * q * std::exp (-(t - a) * 1.2)); } };
                for (int k = 0; k < 3; ++k) play (48 + root + prog[minor][bar % 4][k], bar * 2, bar * 2 + 2, 0.1);
                play (36 + root + prog[minor][bar % 4][0], bar * 2, bar * 2 + 2, 0.18);
                for (int k = 0; k < 4; ++k) play (60 + root + prog[minor][bar % 4][r.nextInt (3)], bar * 2 + k * 0.5, bar * 2 + k * 0.5 + 0.45, 0.12);
                for (int k = 0; k < 4; ++k) for (int i = 0; i < 4000; ++i) s[(size_t) ((bar * 2 + k * 0.5) * sr) + (size_t) i] += (r.nextFloat() - 0.5f) * 0.6f * std::exp (-(float) i / 900.0f);
            }
            const auto g = keyFromSound (s, sr); const bool ok = g.best.root == root && scaleKinds[g.best.kind].mask == scaleKinds[minor].mask; right += ok;
            if (! ok) std::cout << "   root " << root << " minor " << minor << " heard " << g.best.root << " " << scaleKinds[g.best.kind].name << ", then " << g.second.root << " " << scaleKinds[g.second.kind].name << std::endl;
        }
        check (right >= 22, "scale of a whole song, " + juce::String (right) + " of 24");
    }
    std::cout << (failed ? "FAILED " : "all good ") << failed << std::endl;
    return failed;
}
