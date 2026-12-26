// Vocal Words - (c) Bareket Studio - AGPLv3
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <iostream>

static int failed = 0;
static void check (bool ok, const char* what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << "\n"; if (! ok) ++failed; }

struct Head : juce::AudioPlayHead
{
    double ppq = 0, bpm = 120; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p;
    }
};

static float energy (const std::vector<float>& x, double a, double b, double sr)
{
    double s = 0; int n = 0;
    for (int i = (int) (a * sr); i < (int) (b * sr) && i < (int) x.size(); ++i, ++n) s += x[(size_t) i] * x[(size_t) i];
    return (float) std::sqrt (s / juce::jmax (1, n));
}

/** Plays a steady tone through the plugin and returns what came out minus what went in. */
static std::vector<float> difference (VocalWordsProcessor& p, Head& head, double seconds, double sr, int block)
{
    std::vector<float> d;
    juce::MidiBuffer m;
    head.ppq = 0;
    int t = 0;
    for (int k = 0; k < (int) (seconds * sr / block); ++k)
    {
        juce::AudioBuffer<float> b (2, block), in;
        for (int i = 0; i < block; ++i, ++t)
            for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.3f * (float) std::sin (t * 2 * juce::MathConstants<double>::pi * 333.0 / sr));
        in.makeCopyOf (b);
        p.processBlock (b, m);
        for (int i = 0; i < block; ++i) d.push_back (b.getSample (0, i) - in.getSample (0, i));
        head.ppq += block * head.bpm / 60.0 / sr;
    }
    return d;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000;

    // ---- lyrics alignment
    std::vector<TimedWord> heard { { he ("אני"), 1, 1.4 }, { he ("הולך"), 1.4, 1.9 }, { he ("לבת"), 1.9, 2.5 }, { he ("שלחן"), 3.0, 3.6 }, { he ("לך"), 3.6, 4.2 } };
    auto al = words::alignLyrics (he ("אֲנִי הולך הביתה,\nשלך שוב שלך"), heard, 0, 5);
    check (al.size() == 6, "every lyric word is placed");
    check (al[0].text == he ("אֲנִי") && std::abs (al[0].t0 - 1) < 1e-6, "vowel points do not disturb matching");
    check (al[2].t0 >= 1.8 && al[2].t1 <= 3.01, "a misheard word gets the place where it was sung");
    bool order = true;
    for (size_t i = 1; i < al.size(); ++i) order = order && al[i].t0 >= al[i - 1].t1 - 1e-6 && al[i].t1 > al[i].t0;
    check (order, "words stay in order without overlap");
    check (al[0].newLine && al[3].newLine && ! al[1].newLine, "line breaks are kept");
    auto part = words::alignLyrics (he ("בית ראשון שלא הוקלט בכלל כאן\nאני הולך לבת\nועוד בית שלם שלא נשמע"), { heard.begin(), heard.begin() + 3 }, 1, 2.5);
    check (part.size() == 3 && std::abs (part[0].t0 - 1) < 1e-6, "lyrics outside the recording are left out");

    // ---- finding the voice
    std::vector<float> v (16000 * 70, 0.0f);
    auto tone = [&] (double a, double b) { for (int i = (int) (a * 16000); i < (int) (b * 16000); ++i) v[(size_t) i] = 0.2f * (float) std::sin (i * 0.12); };
    tone (2, 5); tone (6, 10); tone (30, 68);
    const auto voice = words::findVoice (v, 16000);
    const auto chunks = words::makeChunks (voice, v, 16000, 27);
    bool small = true; for (auto& c : chunks) small = small && c.end - c.begin <= 27 * 16000;
    check (voice.size() == 3 && small && chunks.size() == 3, "voice is found and cut into pieces the model can take");
    std::vector<TimedWord> tw { { "a", 2, 2.2 }, { "b", 6.5, 6.6 } };
    words::tidyEnds (tw, v, 16000);
    check (tw[0].t1 > 4.9 && tw[0].t1 < 5.1, "a held note belongs to its word until the voice stops");

    // ---- effects reach only the marked word
    for (int fx : { (int) fxDelay, (int) fxReverb, (int) fxStutter })
    {
        VocalWordsProcessor p;
        Head head;
        p.setPlayHead (&head);
        p.setPlayConfigDetails (2, 2, sr, 256);
        p.prepareToPlay (sr, 256);
        p.edit ([&] (auto& l) { l.push_back ({ "x", 2, 3, 0, 1, true }); l.push_back ({ "y", 4, 5, fx, 1, false }); });   // y: 2.0 to 2.5 s
        auto d = difference (p, head, 5, sr, 256);
        float peak = 0; bool finite = true;
        for (auto s : d) { peak = juce::jmax (peak, std::abs (s)); finite = finite && std::isfinite (s); }
        std::cout << "      fx " << fx << " before " << energy (d, 0, 1.99, sr) << " word " << energy (d, 2.0, 2.5, sr) << " after " << energy (d, 2.6, 4, sr) << " peak " << peak << "\n";
        check (energy (d, 0, 1.99, sr) < 1e-5f, "nothing changes before the marked word");
        check (finite && peak < 1.5f, "the sound stays in bounds");
        if (fx == fxStutter) { check (energy (d, 2.05, 2.5, sr) > 0.01f, "stutter is heard on the word"); check (energy (d, 2.52, 5, sr) < 1e-5f, "stutter ends with the word"); }
        else check (energy (d, 2.6, 4, sr) > 0.005f, "a tail follows the word");
    }

    // ---- recording, tempo and saving
    {
        VocalWordsProcessor p;
        Head head;
        p.setPlayHead (&head);
        p.setPlayConfigDetails (2, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        p.armRecording();
        juce::MidiBuffer m; juce::AudioBuffer<float> b (2, 512);
        head.ppq = 8;
        for (int i = 0; i < 300; ++i) { b.clear(); p.processBlock (b, m); head.ppq += 512 * 2.0 / sr; }
        check (p.recState() == VocalWordsProcessor::Rec::running && std::abs (p.recordedSeconds() - 3.2) < 0.02, "recording follows the song");
        head.ppq = 0; p.processBlock (b, m);
        check (p.recState() == VocalWordsProcessor::Rec::finished, "a jump in the song ends the recording");

        VocalWordsProcessor q;
        q.edit ([] (auto& l) { l.push_back ({ he ("שלום"), 1, 2, fxDelay | fxStutter, 0.8f, true }); });
        q.acceptTake (0, 4, { { he ("שלומי"), 1.1, 2.1, 0, 1, true }, { he ("עולם"), 2.2, 3, 0, 1, false } });
        check (q.getWords().size() == 2 && q.getWords()[0].fx == (fxDelay | fxStutter), "recording again keeps the chosen effects");
        q.setLyrics (he ("שלום עולם"));
        juce::MemoryBlock mb; q.getStateInformation (mb);
        VocalWordsProcessor z; z.setStateInformation (mb.getData(), (int) mb.getSize());
        check (z.getWords().size() == 2 && z.getWords()[0].text == he ("שלום") && z.getWords()[0].fx == (fxDelay | fxStutter) && z.getLyrics() == he ("שלום עולם"), "the Live set remembers everything");
        z.undo(); q.undo();
        check (true, "undo survives an empty history");
        const char junk[] = "not a state"; z.setStateInformation (junk, 11);
        check (z.getWords().size() == 2, "a damaged state is ignored");
    }

    // ---- optional: run the recogniser's code path with a model given on the command line
    if (argc > 2 && juce::String (argv[1]) == "--model")
    {
        Recognizer r;
        auto w = r.transcribe (juce::File (argv[2]), v);
        std::cout << "      recogniser returned " << w.size() << " words, error: " << r.getError() << "\n";
    }

    // ---- optional: pictures of the window
    if (argc > 2 && juce::String (argv[1]) == "--shots")
    {
        const juce::File dir (argv[2]);
        auto shot = [&] (VocalWordsProcessor& p, const char* name, int w, int h, std::function<void (VocalWordsEditor&)> f)
        {
            VocalWordsEditor e (p);
            e.setSize (w, h);
            f (e);
            auto img = e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f);
            juce::File out = dir.getChildFile (name); out.deleteFile();
            juce::FileOutputStream s (out); juce::PNGImageFormat().writeImageToStream (img, s);
        };
        VocalWordsProcessor empty; shot (empty, "empty.png", 980, 660, [] (auto&) {});
        VocalWordsProcessor p;
        const char* lines[] = { "הבוקר בא לאט על הגבעה", "ואני מחכה לך ליד הדלת", "כל הרחוב מתעורר לאט לאט", "ורק השיר שלי נשאר איתך" };
        std::vector<Word> w; double q = 2; juce::Random rnd (4);
        for (auto* l : lines) { bool first = true; for (auto& t : juce::StringArray::fromTokens (he (l), " ", "")) { const double len = 0.5 + rnd.nextInt (3) * 0.5; w.push_back ({ t, q, q + len * 0.92, 0, 1, first }); q += len; first = false; } q += 1.5; }
        w[4].fx = fxDelay; w[9].fx = fxDelay | fxReverb; w[14].fx = fxStutter; w[19].fx = fxReverb | fxDelay | fxStutter;
        std::vector<juce::uint8> pk ((size_t) (q * 48), 0);
        for (auto& x : w) for (int c = (int) (x.start * 48); c < (int) (x.end * 48); ++c) { const double u = (c / 48.0 - x.start) / (x.end - x.start); pk[(size_t) c] = (juce::uint8) (40 + 190 * std::sin (juce::MathConstants<double>::pi * std::pow (u, 0.6)) * (0.7 + 0.3 * rnd.nextFloat())); }
        p.setPeaksForTest (pk); p.acceptTake (0, q, w);
        shot (p, "words.png", 980, 660, [] (auto& e) { e.select (9, false); });
        shot (p, "small.png", 780, 560, [] (auto& e) { e.select (4, false); e.select (5, true); });
        shot (p, "lyrics.png", 980, 660, [] (auto& e) { e.proc.setLyrics (he ("הבוקר בא לאט על הגבעה\nואני מחכה לך ליד הדלת")); e.showLyricsPage (true); });
    }
    std::cout << (failed ? "FAILED: " : "all good ") << failed << "\n";
    return failed ? 1 : 0;
}
