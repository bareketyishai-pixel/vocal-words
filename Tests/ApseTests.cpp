// Apse - (c) Bareket Studio - AGPLv3
#include "ApseProcessor.h"
#include "ApseEditor.h"
#include "Singer.h"
#include <iostream>
static int failed = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl; if (! ok) ++failed; }
static const double sr = 44100;
static juce::File write (const juce::File& f, const std::vector<float>& x) { f.deleteFile(); std::unique_ptr<juce::OutputStream> o (f.createOutputStream()); juce::WavAudioFormat w; auto q = w.createWriterFor (o, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (1).withBitsPerSample (24)); const float* c[] { x.data() }; q->writeFromFloatArrays (c, 1, (int) x.size()); return f; }
static juce::AudioBuffer<float> run (ApseProcessor& p, double secs, float in = 0) { const int n = (int) (secs * sr) / 512 * 512; juce::AudioBuffer<float> all (2, n); juce::MidiBuffer m; for (int i = 0; i < n; i += 512) { juce::AudioBuffer<float> b (2, 512); for (int c = 0; c < 2; ++c) for (int k = 0; k < 512; ++k) b.setSample (c, k, in); p.processBlock (b, m); for (int c = 0; c < 2; ++c) all.copyFrom (c, i, b, c, 0, 512); } return all; }
static void set (ApseProcessor& p, const char* id, float v) { auto* q = p.params.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; juce::String shots; for (int i = 1; i + 1 < argc; ++i) if (juce::String (argv[i]) == "--shots") shots = argv[i + 1];
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("apse-test"); dir.createDirectory();
    static const double m[] { 57, 60, 62, 64, 62, 60, 59, 57 };
    const auto f = write (dir.getChildFile ("Lead vocal.wav"), sung (sr, 5.2, [] (double t) -> double { const int k = (int) ((t - 0.2) / 0.6); return t < 0.2 || k > 7 || std::fmod (t - 0.2, 0.6) > 0.55 ? 0 : m[k] + 0.1; }, 0.02));
    ApseProcessor p; p.setPlayConfigDetails (2, 2, sr, 512); p.prepareToPlay (sr, 512);
    auto quiet = run (p, 0.2, 0.25f); check (quiet.getSample (0, 500) == 0.25f, "the track passes through untouched");
    const auto t0 = juce::Time::getMillisecondCounterHiRes(); p.open (f); p.settle(); std::cout << "   ready after " << juce::Time::getMillisecondCounterHiRes() - t0 << " ms" << std::endl;
    check (p.state() == ApseProcessor::State::ready && p.people().size() == 16, "drop a file, and sixteen people sing"); check (p.isPlaying(), "without pressing anything"); p.play (false); check (p.wishes().scale.root == 9 && p.wishes().scale.kind == 1, "in the right scale");
    set (p, "wet", 0); p.settle(); p.play (true); auto a = run (p, 5.4);
    check (a.getRMSLevel (0, 20000, 180000) > 0.01f && a.getMagnitude (0, a.getNumSamples()) < 1.0f, "it can be heard, and does not clip (" + juce::String (a.getMagnitude (0, a.getNumSamples())) + ")");
    p.play (false); run (p, 0.1); const auto out = p.save(); check (out.existsAsFile() && p.save() == out, "saved once, not again and again");
    { juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatReader> r (w.createReaderFor (out.createInputStream().release(), true)); juce::AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); double d = 0; for (int i = 2000; i < 200000; ++i) d = juce::jmax (d, (double) std::abs (b.getSample (0, i) - a.getSample (0, i))); std::cout << "   file against preview " << d << std::endl; check (d < 2.0e-3 && r->bitsPerSample == 24 && r->numChannels == 2, "the file is exactly what was heard"); }
    out.deleteFile();
    const auto before = a.getRMSLevel (1, 20000, 160000); for (int i = 0; i < 16; ++i) p.move (i, -1, 0.3f); p.seek (0); p.play (true); a = run (p, 5.0); check (a.getRMSLevel (1, 20000, 160000) < before * 0.4f, "people who move are heard from there"); p.play (false); p.sendHome();
    juce::MemoryBlock s; set (p, "kind", chamber); set (p, "count", 9); set (p, "thirdUp", 1); p.move (2, 0.1f, 0.9f); p.settle(); check (p.people().size() == 9 && p.state() == ApseProcessor::State::ready, "wishes are granted"); p.getStateInformation (s);
    { ApseProcessor q; q.prepareToPlay (48000, 512); q.setStateInformation (s.getData(), (int) s.getSize()); q.settle(); check (! q.isPlaying() && q.people().size() == 9 && std::abs (q.people()[2].x - 0.1f) < 1e-5f && q.state() == ApseProcessor::State::ready, "comes back with the Live set"); q.setStateInformation ("rubbish", 7); }
    p.open (juce::File (__FILE__)); p.settle(); check (p.state() == ApseProcessor::State::unreadable, "a file that is not sound is refused politely");
    p.open (write (dir.getChildFile ("silence.wav"), std::vector<float> (60000, 0.0f))); p.settle(); check (p.state() == ApseProcessor::State::noVoice, "silence is not a singer");
    if (shots.isNotEmpty())
    {
        ApseProcessor q; q.setPlayConfigDetails (2, 2, sr, 512); q.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> e (q.createEditor()); auto* ed = dynamic_cast<ApseEditor*> (e.get());
        auto shoot = [&] (const char* name) { for (int i = 0; i < 40; ++i) for (auto* c : e->getChildren()) if (auto* st = dynamic_cast<Stage*> (c)) st->settle(); auto file = juce::File (shots).getChildFile (name); file.deleteFile(); juce::FileOutputStream o (file); juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.5f), o); };
        ed->setLanguage (true, false); shoot ("apse-1-empty.png");
        set (q, "count", 24); set (q, "thirdUp", 1); q.open (f); q.settle(); q.play (true); run (q, 2.1); ed->setLanguage (true, false); shoot ("apse-2-singing.png");
        set (q, "room", 2); q.move (3, 0.55f, 0.3f); ed->setLanguage (false, false); shoot ("apse-3-english.png"); e->setSize (1060, 680); shoot ("apse-4-small.png"); q.play (false);
    }
    std::cout << (failed ? "FAILED " : "all good ") << failed << std::endl; return failed;
}
