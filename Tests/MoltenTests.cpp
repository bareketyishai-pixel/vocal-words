// Molten - (c) Bareket Studio - AGPLv3
#include "MoltenProcessor.h"
#include "MoltenEditor.h"
#include "Singer.h"
#include <iostream>
static int failed = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl; if (! ok) ++failed; }
static const double sr = 44100, bpm = 120;
struct Head : juce::AudioPlayHead
{
    double ppq = 0; bool playing = false, recording = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); p.setIsRecording (recording); return p; }
};
using Track = std::vector<float>;
/** Plays the timeline (a track of samples from quarter note 0) through the plugin. */
static Track play (MoltenProcessor& p, Head& h, const Track& t, double from, double to, bool rec = false, Track* right = nullptr)
{
    Track out; juce::MidiBuffer m; const int n = 256;
    h.playing = true; h.recording = rec;
    for (long i = std::lround (from * 60 / bpm * sr), e = std::lround (to * 60 / bpm * sr); i < e; i += n)
    {
        juce::AudioBuffer<float> b (2, n); b.clear();
        for (int k = 0; k < n; ++k) for (int c = 0; c < 2; ++c) if (i + k < (long) t.size()) b.setSample (c, k, t[(size_t) (i + k)]);
        h.ppq = i / sr * bpm / 60; p.processBlock (b, m);
        for (int k = 0; k < n; ++k) { out.push_back (b.getSample (0, k)); if (right) right->push_back (b.getSample (1, k)); }
        if ((i / n) % 40 == 0) p.pump();
    }
    h.playing = h.recording = false;
    juce::AudioBuffer<float> b (2, n); b.clear(); p.processBlock (b, m); p.settle();
    return out;
}
static Track laid (const Track& x, double ppq, double length = 20) { Track t ((size_t) (length * 60 / bpm * sr), 0.0f); const long s = std::lround (ppq * 60 / bpm * sr); for (size_t i = 0; i < x.size() && s + (long) i < (long) t.size(); ++i) t[(size_t) s + i] = x[i]; return t; }
static float pitchOf (const Track& x, double ppqFromStart, double secs = 0.25) { const auto a = (size_t) ((ppqFromStart * 60 / bpm - secs / 2 - 0.1) * sr); Track y (x.begin() + (long) a, x.begin() + (long) juce::jmin (x.size(), a + (size_t) ((secs + 0.2) * sr))); const auto v = listen (y, {}, sr); return centreOf (*v, 0.1, 0.1 + secs); }
static double power (const Track& x, double q0, double q1) { double s = 0; long n = 0; for (long i = std::lround (q0 * 60 / bpm * sr); i < std::lround (q1 * 60 / bpm * sr) && i < (long) x.size(); ++i, ++n) s += x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / juce::jmax (1L, n)); }
static int visible (MoltenProcessor& p) { int n = 0; for (auto& l : p.lane()) if (auto* s = p.source (l.key)) for (auto& k : s->notes) n += l.covers (k); return n; }
static std::pair<const Place*, const Note*> nearQ (MoltenProcessor& p, double q) { for (auto& l : p.lane()) if (auto* s = p.source (l.key)) for (auto& k : s->notes) if (l.covers (k) && l.ppqAt (k.a) <= q && l.ppqAt (k.b) >= q) return { &l, &k }; return { nullptr, nullptr }; }
static juce::String mock (int id, const juce::File& f, const char* what)
{
    juce::ChildProcess c; const auto s = juce::File (__FILE__).getSiblingFile ("live_mock.py");
    for (auto* py : { "python3", "python" }) if (c.start (juce::StringArray { py, s.getFullPathName(), juce::String (id), f.getFullPathName(), juce::String (bpm), what })) { auto t = c.readAllProcessOutput(); if (t.contains ("MOLTEN")) return t; std::cout << t << std::endl; }
    return {};
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String shots;
    for (int i = 1; i + 1 < argc; ++i) if (juce::String (argv[i]) == "--shots") shots = argv[i + 1];
    // Four sung notes, 5 seconds = 10 quarter notes: sour, sour, with vibrato, long
    const auto tune = [] (double t) -> double { return t < 0.1 ? 0 : t < 1.1 ? 57.3 : t < 1.2 ? -1 : t < 2.2 ? 59.7 : t < 2.4 ? 0 : t < 3.2 ? 62 + 0.4 * std::sin (34.6 * t) : t < 3.45 ? 0 : t < 4.8 ? 64.35 : 0; };
    const auto x = sung (sr, 5, tune);
    MoltenProcessor::linkFile().deleteFile();
    {
        std::cout << "--- on its own" << std::endl;
        MoltenProcessor p; Head h; p.setPlayHead (&h); p.setPlayConfigDetails (2, 2, sr, 256); p.prepareToPlay (sr, 256);
        // recording with monitoring: the sound arrives 40 ms late
        play (p, h, laid (x, 4.08), 2, 16, true);
        check (visible (p) == 4, "a recording walks in by itself (" + juce::String (visible (p)) + " notes)");
        auto n = nearQ (p, 5.5); check (n.second != nullptr && std::abs (n.second->centre - 57.3f) < 0.05f, "with the right pitch");
        const auto clip = laid (x, 4);
        auto y = play (p, h, clip, 0, 16);
        n = nearQ (p, 5.5); check (visible (p) == 4 && std::abs (n.first->ppqAt (n.second->a) - 4.2) < 0.06, "and finds its exact place on the first playback (" + juce::String (n.first->ppqAt (n.second->a)) + ")");
        double d = 0; for (size_t i = 0; i < y.size(); ++i) d = juce::jmax (d, (double) std::abs (y[i] - clip[i])); check (d < 1.0e-6, "nothing edited, nothing changed");
        p.setScale ({ 9, 1 }, true); p.params.getParameter ("tune")->setValueNotifyingHost (1); p.settle();
        y = play (p, h, clip, 0, 16);
        std::cout << "   " << pitchOf (y, 5.4) << " " << pitchOf (y, 7.6) << " " << pitchOf (y, 9.6) << " " << pitchOf (y, 12) << std::endl;
        check (std::abs (pitchOf (y, 5.4) - 57) < 0.04 && std::abs (pitchOf (y, 7.6) - 60) < 0.04f && std::abs (pitchOf (y, 12) - 64) < 0.04f, "one slider brings every note to the scale");
        d = 0; for (long i = 0; i < (long) (2.0 * sr); ++i) d = juce::jmax (d, (double) std::abs (y[(size_t) i] - clip[(size_t) i])); check (d < 1.0e-6, "silence stays silent");
        const int before = visible (p); play (p, h, clip, 0, 16); check (visible (p) == before && p.lane().size() == 1, "playing again adds nothing");
        // edit by hand
        const int id = nearQ (p, 7.6).second->id;
        p.edit ([&] { auto* k = p.find (id); k->shift = 62 - k->centre; k->byHand = true; k->gain = -6; }); p.settle();
        y = play (p, h, clip, 0, 16); check (std::abs (pitchOf (y, 7.6) - 62) < 0.04f, "a note moved by hand");
        check (std::abs (20 * std::log10 (power (y, 7, 8) / power (clip, 7, 8)) + 6) < 2.2, "and made quieter");
        p.edit ([&] { auto* k = p.find (id); k->da = 0.1; k->db = 0.1; k->timed = true; }); p.settle();
        y = play (p, h, clip, 0, 16); check (std::abs (pitchOf (y, 8.0) - 62) < 0.05f, "and later in time");
        // saved with the set
        juce::MemoryBlock saved; p.getStateInformation (saved);
        {
            MoltenProcessor q; q.setPlayHead (&h); q.setPlayConfigDetails (2, 2, sr, 256); q.prepareToPlay (sr, 256); q.setStateInformation (saved.getData(), (int) saved.getSize()); q.settle();
            const auto z = play (q, h, clip, 0, 16); double e = 0; for (size_t i = 0; i < z.size(); ++i) e = juce::jmax (e, (double) std::abs (z[i] - y[i]));
            check (visible (q) == 4 && e < 2.0e-3, "comes back with the Live set (difference " + juce::String (e, 6) + ")");
        }
        // cut in Live, without the link: heard on the next playback
        auto chopped = clip; std::fill (chopped.begin() + (long) (6.3 * 0.5 * sr), chopped.begin() + (long) (8.7 * 0.5 * sr), 0.0f);
        y = play (p, h, chopped, 0, 16); check (visible (p) == 3, "a part deleted in Live is deleted here after playing (" + juce::String (visible (p)) + ")");
        y = play (p, h, chopped, 0, 16); check (power (y, 6.5, 8.5) < 1.0e-5, "and is not heard any more");
        p.undo(); check (visible (p) == 4, "undo");
        // a new take over the old one
        const auto other = laid (sung (sr, 2, [] (double t) { return t > 0.1 && t < 1.8 ? 67.0 : 0.0; }), 4);
        play (p, h, other, 0, 9, true); n = nearQ (p, 5.5); check (n.second != nullptr && std::abs (n.second->centre - 67) < 0.05f, "a new take replaces the old one");
    }
    {
        std::cout << "--- with the link to Live" << std::endl;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("molten-test"); dir.createDirectory();
        const auto wav = dir.getChildFile ("Voice 1.wav"); wav.deleteFile();
        { std::unique_ptr<juce::OutputStream> o (wav.createOutputStream()); juce::WavAudioFormat f; auto w = f.createWriterFor (o, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (1).withBitsPerSample (24)); const float* c[] { x.data() }; w->writeFromFloatArrays (c, 1, (int) x.size()); }
        MoltenProcessor p; Head h; p.setPlayHead (&h); p.setPlayConfigDetails (2, 2, sr, 256); p.prepareToPlay (sr, 256); p.pump();
        const auto clip = laid (x, 4);
        p.hearLive (mock (p.linkId(), wav, "recording")); play (p, h, laid (x, 4.08), 2, 15, true); check (p.isLinked() && p.lane().empty(), "while recording it waits for Live's own file");
        p.hearLive (mock (p.linkId(), wav, "whole")); p.settle(); check (visible (p) == 4 && p.lane().size() == 1, "the finished recording appears without playing");
        p.setScale ({ 9, 1 }, true); p.params.getParameter ("tune")->setValueNotifyingHost (1); p.settle();
        const int last = nearQ (p, 12).second->id; p.edit ([&] { auto* k = p.find (last); k->shift = 65 - k->centre; k->byHand = true; }); p.settle();
        auto y = play (p, h, clip, 0, 16); check (std::abs (pitchOf (y, 5.4) - 57) < 0.04f && std::abs (pitchOf (y, 12) - 65) < 0.04f, "and is tuned on the very first playback");
        check (p.lane().size() == 1 && p.lane()[0].linked, "still the same clip");
        p.hearLive (mock (p.linkId(), wav, "cut")); p.settle(); check (visible (p) == 3 && p.lane().size() == 2, "cut in Live, cut here, at once");
        p.hearLive (mock (p.linkId(), wav, "moved")); p.settle();
        auto moved = laid (x, 4); std::fill (moved.begin() + (long) (6.4 * 0.5 * sr), moved.end(), 0.0f); { const auto tail = laid (x, 6); for (size_t i = (size_t) (12 * 0.5 * sr); i < (size_t) (16 * 0.5 * sr); ++i) moved[i] = tail[i]; }
        y = play (p, h, moved, 0, 17); auto n = nearQ (p, 14); check (n.second != nullptr && n.second->id == last && std::abs (pitchOf (y, 14) - 65) < 0.04f, "a clip that moves takes its edits along");
        check (power (y, 7, 11.9) < 1.0e-5, "nothing is left behind");
        // half the level before Molten
        auto quiet = moved; for (auto& v : quiet) v *= 0.5f;
        play (p, h, quiet, 0, 17); y = play (p, h, quiet, 0, 17); check (std::abs (20 * std::log10 (power (y, 13, 15) / power (moved, 13, 15)) + 6) < 1.2, "a level change before Molten is respected");
        p.hearLive (mock (p.linkId(), wav, "none")); p.settle(); check (visible (p) == 0, "deleted in Live, gone here");
        p.hearLive (mock (p.linkId(), wav, "unwarped")); p.settle(); check (visible (p) == 4 && std::abs (nearQ (p, 5.5).first->ppqAt (nearQ (p, 5.5).second->a) - 4.2) < 0.05, "a clip without warp");
        p.hearLive (mock (p.linkId(), wav, "loop")); p.settle(); check (p.lane().size() == 4, "a looped clip (" + juce::String ((int) p.lane().size()) + " rounds)");
        check (! readLive ("MOLTEN\t1\t5\nT\t7\nC\t0", 7).valid, "half a message is ignored");

        std::cout << "--- a file" << std::endl;
        p.openFile (wav); p.settle(); check (p.isFileView() && visible (p) == 4 && p.message.contains ("הסולם של") == p.message.isNotEmpty(), "a file can be opened");
        std::cout << "   " << p.message << std::endl;
        const auto out = p.exportFile(); check (out.existsAsFile() && out.getSize() > 100000, "and saved after editing"); out.deleteFile();
        juce::MemoryBlock junk; junk.append ("nonsense", 8); p.setStateInformation (junk.getData(), 8); check (true, "nonsense state survives");
        p.openFile (juce::File (__FILE__)); p.settle(); check (p.message.isNotEmpty(), "a file that is not sound is refused politely");
    }
    if (shots.isNotEmpty())
    {
        const auto phrase = [] (double t) -> double
        {
            struct N { double a, l, m; }; static const N s[] { { .1, 1.0, 57.05 }, { 1.12, .7, 60.4 }, { 1.86, .55, 61.95 }, { 2.45, 1.7, 64.38 }, { 4.5, .5, 62.04 }, { 5.05, .6, 59.7 }, { 5.7, 1.5, 59.03 }, { 7.6, .45, 57.07 }, { 8.1, .75, 59.95 }, { 8.9, .6, 64.05 }, { 9.55, 2.1, 65.33 }, { 11.8, .6, 63.96 }, { 12.45, .7, 62.05 }, { 13.2, .6, 59.64 }, { 13.85, 1.9, 57.02 } };
            for (auto& n : s) { const double a = n.a * 0.62, b = (n.a + n.l) * 0.62; if (t >= a && t < b) return n.m + (n.l > 1 && t > a + 0.35 ? 0.35 * std::sin (34 * t) * juce::jmin (1.0, (t - a - 0.35) * 4) : 0) - 0.8 * std::exp (-(t - a) * 30); if (t >= b && t < b + 0.012) return n.m; }
            return 0;
        };
        MoltenProcessor p; Head h; p.setPlayHead (&h); p.setPlayConfigDetails (2, 2, sr, 256); p.prepareToPlay (sr, 256);
        std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); auto* ed = dynamic_cast<MoltenEditor*> (e.get());
        auto shoot = [&] (const char* name) { auto f = juce::File (shots).getChildFile (name); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.5f), o); };
        shoot ("molten-1-empty.png");
        ed->showHelp (true); shoot ("molten-2-help.png"); ed->showHelp (false);
        play (p, h, laid (sung (sr, 10.5, phrase, 0.02), 4, 30), 3, 27); ed->refresh(); shoot ("molten-3-notes.png");
        ed->chosen = { nearQ (p, 4 + 3.2 * 1.24).second->id }; ed->refresh(); shoot ("molten-4-chosen.png");
        p.params.getParameter ("tune")->setValueNotifyingHost (0.9f); p.settle(); ed->refresh(); shoot ("molten-5-tuned.png");
        e->setSize (1080, 640); shoot ("molten-6-small.png");
    }
    std::cout << (failed ? "FAILED " : "all good ") << failed << std::endl;
    return failed;
}
