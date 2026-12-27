// A made-up singer whose notes are known exactly, so the voice engine can be measured against the truth
#pragma once
#include <vector>
#include <cmath>
#include <functional>
#include <juce_audio_basics/juce_audio_basics.h>
struct Resonator
{
    double b0 = 0, a1 = 0, a2 = 0, y1 = 0, y2 = 0;
    Resonator (double hz, double bw, double sr) { const double r = std::exp (-juce::MathConstants<double>::pi * bw / sr); a1 = 2 * r * std::cos (2 * juce::MathConstants<double>::pi * hz / sr); a2 = -r * r; b0 = 1 - a1 - a2; }
    double go (double x) { const double y = b0 * x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; }
};
/** pitch(t) in MIDI notes, 0 is silence, below 0 is a sung S. */
inline std::vector<float> sung (double sr, double secs, const std::function<double (double)>& pitch, double air = 0.01, double formant = 1.0)
{
    const int over = 4, n = (int) (sr * secs);
    std::vector<Resonator> f; const double fs = sr * over;
    for (auto p : { std::pair<double, double> { 650, 80 }, { 1100, 90 }, { 2650, 140 }, { 3500, 180 }, { 4600, 260 } }) f.emplace_back (p.first * formant, p.second, fs);
    std::vector<float> y ((size_t) n);
    juce::Random r (3); double ph = 0, env = 0, last = 0, hp = 0, hx = 0, held = 0, s1 = 0, s2 = 0; const double k1 = 1 - std::exp (-2 * juce::MathConstants<double>::pi * 260 / fs); juce::IIRFilter hiss; hiss.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 5000));
    for (int i = 0; i < n * over; ++i)
    {
        const double p = pitch (i / fs), on = p > 0 ? 1 : 0;
        env += (on - env) * (1 - std::exp (-1 / (0.012 * fs)));
        if (p > 0) last = p;
        const double T = last > 0 ? 440 * std::exp2 ((last - 69) / 12) / fs : 0;
        // one pulse per vibration, placed between samples, softened the way vocal cords do
        double pulse = held; held = 0;
        ph += T;
        if (ph >= 1) { ph -= 1; const double q = ph / T; pulse += q; held = 1 - q; }
        s1 += k1 * (pulse * 60 - s1); s2 += k1 * (s1 - s2);
        const double g = s2;
        double x = env * (g + air * (r.nextDouble() * 2 - 1) * (0.3 + g));
        for (auto& k : f) x = k.go (x);
        const double o = x - hx + 0.9985 * hp; hx = x; hp = o;
        if (i % over == 0) y[(size_t) (i / over)] = (float) (0.5 * o + (p < 0 ? 0.12 * hiss.processSingleSampleRaw (r.nextFloat() * 2 - 1) : 0));
    }
    return y;
}
