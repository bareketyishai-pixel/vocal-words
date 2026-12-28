// Apse - (c) Bareket Studio - AGPLv3
#include "Choir.h"
#include "Singer.h"
#include <iostream>
static int failed = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl; if (! ok) ++failed; }
static double rms (const std::vector<float>& x, double a, double b, double sr) { double s = 0; long n = 0; for (size_t i = (size_t) (a * sr); i < (size_t) (b * sr) && i < x.size(); ++i, ++n) s += x[i] * x[i]; return std::sqrt (s / juce::jmax (1L, n)); }
int main()
{
    const double sr = 44100;
    auto tune = [] (double t) -> double { return t < 0.2 ? 0 : t < 1.2 ? 57.2 : t < 1.32 ? -1 : t < 2.4 ? 60 : t < 2.6 ? 0 : t < 3.8 ? 64.1 : 0; };
    const auto x = sung (sr, 4.2, tune, 0.02);
    const auto v = listen (x, {}, sr); const auto notes = findNotes (*v);
    check (notes.size() == 3, "the soloist is understood"); const float mid = middleOf (notes);
    Wishes w; w.scale = { 9, 1 }; w.together = 1;
    for (int k = 0; k < numKinds; ++k) { w.kind = k; auto all = gather (w, mid); juce::String s; for (auto& p : all) s << "SATBc"[p.section] << (p.octave > 0 ? "+" : p.octave < 0 ? "-" : "") << " "; std::cout << "   " << s << std::endl; }
    for (int kind : { (int) gospel, (int) children, (int) menOnly }) for (int part = 0; part < numParts; ++part)
    {
        w.kind = kind; w.parts = { true }; auto all = gather (w, mid); auto p = all[1 % all.size()]; p.part = part; if (part == octaveUp && p.octave > 0) p.octave = 0; if (part == octaveDown && p.octave < 0) p.octave = 0;
        const auto y = perform (*v, notes, p, w); const auto h = listen (y, {}, sr);
        double off = 0; for (auto& n : notes) off = juce::jmax (off, (double) std::abs (centreOf (*h, n.a + 0.1, n.b - 0.1) - std::round (n.centre) - interval (p, w, n.centre)));
        const double lift = 20 * std::log10 (rms (y, 0.4, 1.0, sr) / rms (x, 0.4, 1.0, sr));
        std::cout << "   kind " << kind << " part " << part << " octave " << p.octave << ": worst " << 100 * off << " cents, level " << lift << " dB, clear " << h->clarity << std::endl;
        check (off < 0.16 && h->clarity > 0.8 && std::abs (lift) < 7, "a single person sings the right notes");
    }
    w = {}; w.scale = { 9, 1 }; w.count = 16; w.kind = womenOnly;
    Person third; third.part = thirdUp; check (interval (third, w, 57) == 3 && interval (third, w, 60) == 4 && interval (third, w, 62) == 3, "thirds follow the scale"); third.part = fifthDown; check (interval (third, w, 64) == -7 && interval (third, w, 65) == -6, "fifths too");
    // copies would add up to 16 times one voice; people add up to about 4 times
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    std::vector<float> sum; double one = 0; auto all = gather (w, mid); for (auto& p : all) { auto y = perform (*v, notes, p, w); one += rms (y, 0.4, 1.1, sr) / 16; if (sum.empty()) sum = y; else for (size_t i = 0; i < y.size(); ++i) sum[i] += y[i]; }
    std::cout << "   16 people, 4.2 s: " << juce::Time::getMillisecondCounterHiRes() - t0 << " ms; together " << rms (sum, 0.4, 1.1, sr) / one << " times one" << std::endl;
    check (rms (sum, 0.4, 1.1, sr) / one < 6.5, "sixteen people, not sixteen copies");
    auto again = perform (*v, notes, all[3], w); check (again == perform (*v, notes, all[3], w), "the same person sings the same way every time");
    for (int t = 0; t < 3; ++t)
    {
        Space s; s.set (t); s.prepare (sr); const int n = (int) (sr * 8); std::vector<float> in ((size_t) n, 0.0f), z ((size_t) n, 0.0f), l ((size_t) n, 0.0f), r ((size_t) n, 0.0f); juce::Random q (3); for (int i = 0; i < 4410; ++i) in[(size_t) i] = q.nextFloat() - 0.5f;
        s.add (in.data(), in.data(), l.data(), r.data(), n, 1); const double a = 0.3, b = a + Space::decay (t) * 0.5, drop = 20 * std::log10 (rms (l, a, a + 0.1, sr) / rms (l, b, b + 0.1, sr));
        std::cout << "   room " << t << ": falls " << drop << " dB in half the time, first " << rms (l, 0, 0.3, sr) / rms (in, 0, 0.1, sr) << std::endl; check (drop > 22 && drop < 48, "the room fades the way it should");
        double lr = 0, ll = 1e-12, rr = 1e-12; for (size_t i = 8820; i < 44100; ++i) { lr += l[i] * r[i]; ll += l[i] * l[i]; rr += r[i] * r[i]; } check (std::abs (lr / std::sqrt (ll * rr)) < 0.35, "and is wide");
    }
    std::cout << (failed ? "FAILED " : "all good ") << failed << std::endl; return failed;
}
