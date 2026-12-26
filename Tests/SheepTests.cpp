// Sheep Shears - (c) Bareket Studio - AGPLv3
#include "SheepProcessor.h"
#include "SheepEditor.h"
#include <iostream>

static int failed = 0;
static void check (bool ok, const char* what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl; if (! ok) ++failed; }
static double rms (const std::vector<float>& x, double a, double b, double sr)
{
    double s = 0; int n = 0;
    for (int i = (int) (a * sr); i < (int) (b * sr) && i < (int) x.size(); ++i, ++n) s += x[(size_t) i] * x[(size_t) i];
    return std::sqrt (s / juce::jmax (1, n));
}
struct Head : juce::AudioPlayHead
{
    double ppq = 0, bpm = 120; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p; }
};

/** A made-up singer: notes, then S at 1.0, T at 2.0, a breath at 3.0, a sharper S at 4.0. */
static std::vector<float> singer (double sr)
{
    std::vector<float> x ((size_t) (sr * 6), 0.0f);
    juce::Random r (7);
    auto note = [&] (double a, double b, double hz)
    {
        for (int i = (int) (a * sr); i < (int) (b * sr); ++i)
        {
            const double t = i / sr, e = juce::jmin (1.0, juce::jmin (t - a, b - t) / 0.03);
            double v = 0;
            for (int h = 1; h < 14; ++h) v += std::sin (6.283185307 * hz * h * t) / h * (h * hz > 400 && h * hz < 900 ? 1.6 : 0.7);
            x[(size_t) i] += (float) (0.13 * e * v);
        }
    };
    auto air = [&] (double a, double b, double lo, double hi, float level, double attack)
    {
        juce::IIRFilter h1, h2, l1;
        h1.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, lo)); h2.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, lo)); l1.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, hi));
        for (int i = (int) (a * sr); i < (int) (b * sr); ++i)
        {
            const double t = i / sr, e = juce::jmax (0.0, juce::jmin (1.0, (t - a) / attack, (b - t) / 0.02));
            x[(size_t) i] += level * (float) e * l1.processSingleSampleRaw (h2.processSingleSampleRaw (h1.processSingleSampleRaw (r.nextFloat() * 2 - 1)));
        }
    };
    note (0.2, 0.98, 220); air (1.0, 1.14, 5000, 14000, 0.35f, 0.012); note (1.15, 1.9, 247);
    air (2.0, 2.035, 2500, 9000, 0.5f, 0.001); note (2.045, 2.7, 262);
    air (3.0, 3.42, 700, 7000, 0.035f, 0.09); note (3.5, 3.98, 220);
    air (4.0, 4.15, 5000, 14000, 0.8f, 0.012); note (4.16, 5.6, 196);
    for (auto& v : x) v += (r.nextFloat() - 0.5f) * 0.0004f;
    return x;
}

static std::vector<float> through (SheepProcessor& p, Head& head, const std::vector<float>& x, double sr)
{
    std::vector<float> y;
    juce::MidiBuffer m;
    head.ppq = 0;
    for (int i = 0; i + 256 <= (int) x.size(); i += 256)
    {
        juce::AudioBuffer<float> b (2, 256);
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, x.data() + i, 256);
        p.processBlock (b, m);
        for (int k = 0; k < 256; ++k) y.push_back (b.getSample (0, k));
        head.ppq += 256 / sr * head.bpm / 60.0;
    }
    return y;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000;
    const auto x = singer (sr);
    SheepProcessor p;
    Head head;
    p.setPlayHead (&head);
    p.setPlayConfigDetails (2, 2, sr, 256);
    p.prepareToPlay (sr, 256);
    auto set = [&p] (const juce::String& id, float v) { auto* q = p.params.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    auto apply = [&p] { p.edit ([] (auto&) {}, false); };

    p.acceptTake (x, sr, 0, 120);
    for (auto& s : p.flock()) std::cout << "      kind " << s.kind << "  " << s.start / 2 << " - " << s.end / 2 << " s, level " << s.level << std::endl;
    auto findAt = [&] (double t, int kind) { for (int i = 0; i < (int) p.flock().size(); ++i) { auto& s = p.flock()[(size_t) i]; if (s.kind == kind && s.start / 2 < t && s.end / 2 > t) return i; } return -1; };
    const int s1 = findAt (1.07, kindS), t1 = findAt (2.015, kindHard), b1 = findAt (3.2, kindBreath), s2 = findAt (4.07, kindS);
    check (s1 >= 0 && s2 >= 0, "both S sounds are found");
    check (t1 >= 0, "the hard consonant is found");
    check (b1 >= 0, "the breath is found");
    check (p.flock().size() == 4, "the sung notes are left out");
    if (s1 < 0 || s2 < 0 || t1 < 0 || b1 < 0) { std::cout << "FAILED" << std::endl; return 1; }

    set ("gain0", -12); set ("gain1", -6); set ("gain2", -20); apply();
    auto y = through (p, head, x, sr);
    auto change = [&] (double a, double b) { return 20 * std::log10 (rms (y, a, b, sr) / rms (x, a, b, sr)); };
    std::cout << "      S " << change (1.03, 1.11) << " dB, T " << change (2.005, 2.025) << " dB, breath " << change (3.1, 3.35) << " dB, note " << change (1.3, 1.8) << " dB" << std::endl;
    check (std::abs (change (1.03, 1.11) + 12) < 0.5 && std::abs (change (3.1, 3.35) + 20) < 0.7 && std::abs (change (2.008, 2.022) + 6) < 0.7, "each flock gets its own level");
    double worst = 0;
    for (int i = (int) (1.3 * sr); i < (int) (1.8 * sr); ++i) worst = juce::jmax (worst, (double) std::abs (y[(size_t) i] - x[(size_t) i]));
    check (worst == 0.0, "the singing itself is untouched, to the last bit");
    float jump = 0, was = 0;
    for (size_t i = 1; i < y.size(); ++i) { jump = juce::jmax (jump, std::abs (y[i] - y[i - 1])); was = juce::jmax (was, std::abs (x[i] - x[i - 1])); }
    check (jump <= was * 1.02f, "no clicks at the edges");

    set ("removed", 1); auto d = through (p, head, x, sr); set ("removed", 0);
    double back = 0;
    for (size_t i = 0; i < y.size(); ++i) back = juce::jmax (back, (double) std::abs (d[i] + y[i] - x[i]));
    check (back < 1.0e-5, "what was shorn plus what is left is the original");

    set ("gain0", 0); set ("gain1", 0); set ("gain2", 0); set ("tame0", 1); set ("amount0", 1); apply();
    y = through (p, head, x, sr);
    std::cout << "      tame: soft S " << change (1.03, 1.11) << " dB, sharp S " << change (4.03, 4.12) << " dB" << std::endl;
    check (change (4.03, 4.12) < change (1.03, 1.11) - 2, "taming works harder on the sharper S");
    set ("tame0", 0); apply();

    check (p.swapNext (s2), "the sharp S can borrow the softer one");
    y = through (p, head, x, sr);
    std::cout << "      swapped S " << change (4.03, 4.12) << " dB" << std::endl;
    check (change (4.03, 4.12) < -4 && change (4.03, 4.12) > -14, "the borrowed S sounds at its own softer level");
    juce::MemoryBlock mb; p.getStateInformation (mb);
    p.swapBack (s2);

    p.setShift (s2, -5);
    y = through (p, head, x, sr);
    check (std::abs (change (4.03, 4.12)) < 4, "moving the colour keeps the loudness");
    p.setShift (s2, 0);
    p.edit ([&] (auto& l) { l[(size_t) s1].eqHz[2] = 8000; l[(size_t) s1].eqDb[2] = -18; });
    y = through (p, head, x, sr);
    check (change (1.03, 1.11) < -3 && change (4.03, 4.12) > -0.1, "tone changes one sheep and not the other");

    SheepProcessor q;
    q.setPlayHead (&head); q.setPlayConfigDetails (2, 2, sr, 256); q.prepareToPlay (sr, 256);
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    check (q.flock().size() == 4 && q.flock()[(size_t) s2].clip != nullptr && ! q.hasTake(), "the Live set remembers the flock, also without the take file");
    y = through (q, head, x, sr);
    check (change (4.03, 4.12) < -4, "a borrowed S still plays after reopening");
    q.setStateInformation ("junk", 4);
    check (q.flock().size() == 4, "a damaged state is ignored");

    head.playing = false;
    { juce::AudioBuffer<float> b (2, 256); b.clear(); juce::MidiBuffer m; p.processBlock (b, m); }
    p.preview (1.5, 3.0);
    { juce::AudioBuffer<float> b (2, 256); b.clear(); juce::MidiBuffer m; float loud = 0; for (int i = 0; i < 400; ++i) { b.clear(); p.processBlock (b, m); loud = juce::jmax (loud, b.getMagnitude (0, 256)); } check (loud > 0.05f && ! p.isPreviewing(), "listening inside the plugin plays and stops by itself"); }

    if (argc > 2 && juce::String (argv[1]) == "--shots")
    {
        const juce::File dir (argv[2]);
        auto shot = [&] (SheepProcessor& pr, const char* name, int w, int h, std::function<void (SheepEditor&)> f)
        {
            SheepEditor e (pr);
            e.setSize (w, h);
            f (e);
            auto img = e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f);
            auto out = dir.getChildFile (name); out.deleteFile();
            juce::FileOutputStream s (out); juce::PNGImageFormat().writeImageToStream (img, s);
        };
        SheepProcessor empty; shot (empty, "s-empty.png", 1060, 700, [] (auto&) {});
        SheepProcessor big; big.setPlayConfigDetails (2, 2, sr, 256); big.prepareToPlay (sr, 256);
        std::vector<float> longer; for (int k = 0; k < 2; ++k) longer.insert (longer.end(), x.begin(), x.end());
        big.acceptTake (longer, sr, 0, 120);
        if (big.flock().size() > 5) big.edit ([] (auto& l) { l[0].offset = 5; l[3].offset = -9; l[4].offset = -13; l[5].loose = true; l[3].eqDb[1] = -7; l[3].eqDb[2] = -11; l[3].eqDb[3] = 4; });
        shot (big, "s-meadow.png", 1060, 700, [] (auto& e) { e.choose (3, false); });
        shot (big, "s-small.png", 900, 640, [] (auto&) {});
    }
    std::cout << (failed ? "FAILED: " : "all good ") << failed << std::endl;
    return failed ? 1 : 0;
}
