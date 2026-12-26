// Karaoke Maker - (c) Bareket Studio - AGPLv3
#include "KaraokeProcessor.h"
#include "KaraokeEditor.h"
#include <iostream>

static int failed = 0;
static void check (bool ok, const char* what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl; if (! ok) ++failed; }
static double level (const std::vector<float>& x, int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / (b - a)); }
static double tone (const std::vector<float>& x, int a, int b, double hz, double sr)
{
    double c = 0, s = 0;
    for (int i = a; i < b; ++i) { c += x[(size_t) i] * std::cos (i * hz * 6.283185307 / sr); s += x[(size_t) i] * std::sin (i * hz * 6.283185307 / sr); }
    return 2.0 * std::sqrt (c * c + s * s) / (b - a);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 44100;
    const int n = 44100 * 4;

    for (float amt : { 0.0f, 1.0f })
    {
        std::vector<float> l ((size_t) n), r ((size_t) n), dry;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const float voice = 0.3f * (float) std::sin (t * 6.283185307 * 700), bass = 0.3f * (float) std::sin (t * 6.283185307 * 60);
            l[(size_t) i] = voice + bass + 0.2f * (float) std::sin (t * 6.283185307 * 1500);
            r[(size_t) i] = voice + bass + 0.2f * (float) std::sin (t * 6.283185307 * 2300);
        }
        dry = l;
        CenterRemover c; c.prepare (sr);
        for (int i = 0; i < n; i += 333) c.process (l.data() + i, r.data() + i, juce::jmin (333, n - i), amt);
        if (amt == 0.0f)
        {
            double worst = 0;
            for (int i = 20000; i < n; ++i) worst = juce::jmax (worst, (double) std::abs (l[(size_t) i] - dry[(size_t) (i - CenterRemover::size)]));
            check (worst < 1.0e-4, "switched off, the sound passes unchanged with the reported delay");
        }
        else
        {
            const double v = tone (l, 40000, n, 700, sr), b = tone (l, 40000, n, 60, sr), g = tone (l, 40000, n, 1500, sr);
            std::cout << "      voice " << v << " bass " << b << " side " << g << std::endl;
            check (v < 0.02, "instant mode removes the middle voice");
            check (b > 0.28 && g > 0.18, "instant mode keeps the bass and the sides");
        }
    }

    {
        KaraokeProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        check (p.getLatencySamples() == CenterRemover::size, "Live is told about the delay");
        p.song = { he ("שיר"), juce::File::getCurrentWorkingDirectory().getChildFile ("a.wav"), juce::File::getCurrentWorkingDirectory().getChildFile ("b.wav") };
        juce::MemoryBlock m; p.getStateInformation (m);
        KaraokeProcessor q; q.setStateInformation (m.getData(), (int) m.getSize());
        check (q.song.title == he ("שיר") && q.song.karaoke == p.song.karaoke, "the Live set remembers the song");
        q.setStateInformation ("junk", 4);
    }

    if (argc > 2 && juce::String (argv[1]) == "--model")
    {
        // A drum-less "song": chords left and right. The timing is what matters, and that nothing is lost on the way.
        const int len = 44100 * (argc > 3 ? juce::String (argv[3]).getIntValue() : 30);
        juce::AudioBuffer<float> mix (2, len), singing;
        if (argc > 4)
        {
            std::unique_ptr<juce::AudioFormatReader> rd (Separator::formats().createReaderFor (juce::File (argv[4])));
            if (rd != nullptr) { mix.setSize (2, (int) rd->lengthInSamples); rd->read (&mix, 0, mix.getNumSamples(), 0, true, true); }
        }
        else for (int i = 0; i < len; ++i) for (int c = 0; c < 2; ++c)
            mix.setSample (c, i, 0.15f * (float) (std::sin (i * 0.0313) + std::sin (i * 0.0394 + c) + std::sin (i * 0.0469 + 2 * c)));
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        Separator s;
        const int workers = Separator::bestWorkerCount();
        const bool ok = s.separate (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]), mix, singing, workers);
        const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, dur = mix.getNumSamples() / sr;
        bool finite = true;
        for (int i = 0; i < singing.getNumSamples(); ++i) finite = finite && std::isfinite (singing.getSample (0, i));
        std::cout << "      " << dur << " s of music in " << took << " s with " << workers << " workers (" << dur / took << "x), mix level "
                  << mix.getRMSLevel (0, 0, mix.getNumSamples()) << ", singing level " << (ok ? singing.getRMSLevel (0, 0, singing.getNumSamples()) : -1.0f) << " " << s.getError() << std::endl;
        check (ok && finite && singing.getNumSamples() == mix.getNumSamples(), "the separation runs from start to end");
    }

    if (argc > 2 && juce::String (argv[1]) == "--shots")
    {
        const juce::File dir (argv[2]);
        auto shot = [&] (KaraokeProcessor& p, const char* name, int w, int h, std::function<void (KaraokeEditor&)> f)
        {
            KaraokeEditor e (p);
            e.setSize (w, h);
            f (e);
            auto img = e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f);
            auto out = dir.getChildFile (name); out.deleteFile();
            juce::FileOutputStream s (out); juce::PNGImageFormat().writeImageToStream (img, s);
        };
        KaraokeProcessor p;
        shot (p, "k-empty.png", 720, 480, [] (auto&) {});
        shot (p, "k-work.png", 720, 480, [] (auto& e) { e.showForTest (he ("השיר שלי נשאר איתך"), 0.55f); });
        auto a = dir.getChildFile ("a.wav"), b = dir.getChildFile ("b.wav"); a.replaceWithText ("x"); b.replaceWithText ("x");
        p.song = { he ("השיר שלי נשאר איתך"), a, b };
        shot (p, "k-ready.png", 720, 480, [] (auto&) {});
        shot (p, "k-small.png", 560, 420, [] (auto&) {});
        a.deleteFile(); b.deleteFile();
    }
    std::cout << (failed ? "FAILED: " : "all good ") << failed << std::endl;
    return failed ? 1 : 0;
}
