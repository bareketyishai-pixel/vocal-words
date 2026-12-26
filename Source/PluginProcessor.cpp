#include "PluginProcessor.h"
#include "PluginEditor.h"

static const char* const ids[13] = { "delayTime", "delayFeedback", "delayLevel", "delayTone", "pingPong", "reverbSize", "reverbTone",
                                     "reverbLevel", "stutterTime", "stutterLevel", "output", "bypassFx", "reserved" };
static const float delayBeats[]   = { 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
static const float stutterBeats[] = { 0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.5f };

juce::AudioProcessorValueTreeState::ParameterLayout VocalWordsProcessor::layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [&l] (const char* id, const char* name, float def, float max = 1.0f)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0, max), def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100)) + "%"; })));
    };
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids[0], 1 }, "Delay Time", StringArray { "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2" }, 4));
    pct (ids[1], "Delay Repeats", 0.45f, 0.92f);
    pct (ids[2], "Delay Level", 0.6f);
    pct (ids[3], "Delay Tone", 0.5f);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { ids[4], 1 }, "Ping Pong", true));
    pct (ids[5], "Reverb Size", 0.7f);
    pct (ids[6], "Reverb Tone", 0.5f);
    pct (ids[7], "Reverb Level", 0.5f);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids[8], 1 }, "Stutter Time", StringArray { "1/32", "1/16T", "1/16", "1/8T", "1/8" }, 2));
    pct (ids[9], "Stutter Level", 1.0f);
    pct (ids[10], "Output", 1.0f, 1.5f);
    return l;
}

VocalWordsProcessor::VocalWordsProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      params (*this, nullptr, "params", layout())
{
    for (int i = 0; i < 11; ++i) pv[i] = params.getRawParameterValue (ids[i]);
    recognizer.onDone = [this] (std::vector<TimedWord> found)
    {
        std::vector<Word> w;
        for (auto& f : found) w.push_back ({ f.text, ppqAtSeconds (f.t0), ppqAtSeconds (f.t1), 0, 1.0f, f.newLine });
        acceptTake (takeStart, takeEnd, std::move (w));
    };
    startTimerHz (15);
}

VocalWordsProcessor::~VocalWordsProcessor() { stopTimer(); }

bool VocalWordsProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void VocalWordsProcessor::prepareToPlay (double sr, int block)
{
    if (rec == Rec::running || rec == Rec::armed) rec = recPos > 0 ? Rec::finished : Rec::off;
    effects.prepare (sr, juce::jmax (block, 64));
    maxBlockSeen = juce::jmax (block, 64);
}

FxSettings VocalWordsProcessor::settings() const
{
    FxSettings s;
    s.bpm = lastBpm;
    s.delayBeats = delayBeats[juce::jlimit (0, 6, (int) *pv[0])];
    s.delayFeedback = *pv[1]; s.delayLevel = *pv[2]; s.delayTone = *pv[3]; s.pingPong = *pv[4] > 0.5f;
    s.reverbSize = *pv[5]; s.reverbTone = *pv[6]; s.reverbLevel = *pv[7];
    s.stutterBeats = stutterBeats[juce::jlimit (0, 4, (int) *pv[8])]; s.stutterLevel = *pv[9];
    s.output = *pv[10];
    return s;
}

void VocalWordsProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)
{
    if (getTotalNumInputChannels() == 1 && b.getNumChannels() > 1) b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    juce::ignoreUnused (m);
}

void VocalWordsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() < 2) return;
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    bool playing = false;
    double ppq = 0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) if (*b > 1.0) lastBpm = *b;
            if (auto q = pos->getPpqPosition()) { ppq = *q; playing = pos->getIsPlaying(); }
        }
    uiPpq = ppq;
    uiPlaying = playing;
    const double perSample = lastBpm / 60.0 / getSampleRate();

    // --- recording ---
    if (rec == Rec::armed && playing && ! stopAsked)
    {
        recPos = 0; anchorCount = 0; recExpected = ppq;
        rec = Rec::running;
    }
    if (rec == Rec::running)
    {
        const bool jumped = std::abs (ppq - recExpected) > 0.06;
        const int room = (int) recBuffer.size() - recPos;
        if (! playing || jumped || stopAsked || room < n)
            rec = Rec::finished;
        else
        {
            const int at = recPos, k = anchorCount;
            if ((k == 0 || at - anchors[(size_t) k - 1].sample >= 1024) && k < (int) anchors.size())
            {
                anchors[(size_t) k] = { at, ppq };
                anchorCount = k + 1;
            }
            const float* l = buffer.getReadPointer (0);
            const float* r = buffer.getReadPointer (1);
            for (int i = 0; i < n; ++i) recBuffer[(size_t) (at + i)] = 0.5f * (l[i] + r[i]);
            recPos = at + n;
            recExpected = ppq + n * perSample;
        }
    }

    // --- effects ---
    const auto s = settings();
    const juce::SpinLock::ScopedLockType sl (markedLock);   // the other side holds it only for a pointer swap
    if (markedChanged.exchange (false)) effects.listChanged();
    for (int done = 0; done < n;)   // hosts may send more than they promised
    {
        const int part = juce::jmin (n - done, maxBlockSeen);
        effects.process (buffer.getWritePointer (0, done), buffer.getWritePointer (1, done), part, marked, ppq + done * perSample, playing, s);
        done += part;
    }
}

// ---------------------------------------------------------------- recording

void VocalWordsProcessor::armRecording()
{
    if (rec != Rec::off || recognizer.busy() || getSampleRate() <= 0) return;
    recRate = getSampleRate();
    recBuffer.assign ((size_t) (recRate * 60.0 * maxMinutes), 0.0f);
    anchors.assign (recBuffer.size() / 1024 + 2, {});
    recPos = 0; anchorCount = 0; stopAsked = false;
    rec = Rec::armed;
    sendChangeMessage();
}

void VocalWordsProcessor::stopRecording()
{
    if (rec == Rec::armed) { rec = Rec::off; std::vector<float>().swap (recBuffer); }
    else if (rec == Rec::running) stopAsked = true;
    sendChangeMessage();
}

void VocalWordsProcessor::timerCallback()
{
    if (rec == Rec::finished) takeFinished();
}

double VocalWordsProcessor::ppqAtSeconds (double sec) const
{
    const auto& a = takeAnchors;
    if (a.empty()) return 0;
    const double smp = sec * takeRate;
    if (a.size() == 1) return a[0].ppq + smp * lastBpm / 60.0 / takeRate;
    auto it = std::upper_bound (a.begin(), a.end(), smp, [] (double v, const Anchor& x) { return v < x.sample; });
    size_t i = it == a.begin() ? 1 : (size_t) (it - a.begin());
    i = juce::jlimit<size_t> (1, a.size() - 1, i);
    const auto &p = a[i - 1], &q = a[i];
    return p.ppq + (smp - p.sample) * (q.ppq - p.ppq) / juce::jmax (1, q.sample - p.sample);
}

void VocalWordsProcessor::takeFinished()
{
    const int count = recPos;
    takeRate = recRate;
    takeAnchors.assign (anchors.begin(), anchors.begin() + anchorCount);
    recBuffer.resize ((size_t) count);
    std::vector<float> audio (recBuffer.begin(), recBuffer.end());
    std::vector<float>().swap (recBuffer);
    rec = Rec::off;
    if (count < (int) (takeRate * 0.3) || takeAnchors.empty()) { sendChangeMessage(); return; }

    takeStart = ppqAtSeconds (0);
    takeEnd = ppqAtSeconds (count / takeRate);
    const int hop = juce::jmax (1, (int) (takeRate * 0.005));
    const auto cell = [] (double q) { return (int) std::floor (q * peaksPerBeat); };
    const int c0 = juce::jmax (0, cell (takeStart)), c1 = juce::jlimit (0, 4000000, cell (takeEnd));
    if ((int) peaks.size() <= c1) peaks.resize ((size_t) c1 + 1, 0);
    std::fill (peaks.begin() + c0, peaks.begin() + juce::jmax (c0, c1 + 1), (juce::uint8) 0);
    int last = c0;
    for (int i = 0; i < count; i += hop)
    {
        float m = 0;
        for (int k = i; k < juce::jmin (count, i + hop); ++k) m = juce::jmax (m, std::abs (audio[(size_t) k]));
        const int c = juce::jlimit (c0, juce::jmax (c0, c1), cell (ppqAtSeconds (i / takeRate)));
        const auto v = (juce::uint8) juce::jlimit (0, 255, (int) (std::sqrt (m) * 255.0f));
        for (int x = juce::jmin (last + 1, c); x <= c; ++x) peaks[(size_t) x] = juce::jmax (peaks[(size_t) x], v);
        last = c;
    }
    recognizer.start (std::move (audio), takeRate);
    sendChangeMessage();
}

void VocalWordsProcessor::acceptTake (double a, double b, std::vector<Word> found)
{
    takeStart = a; takeEnd = b;
    auto replace = [a, b] (std::vector<Word>& dst, const std::vector<Word>& fresh)
    {
        std::vector<Word> old;
        for (auto& w : dst) if (w.end > a && w.start < b) old.push_back (w);
        dst.erase (std::remove_if (dst.begin(), dst.end(), [a, b] (auto& w) { return w.end > a && w.start < b; }), dst.end());
        for (auto w : fresh)
        {
            for (auto& o : old)   // sung again: keep the effects that were already chosen
                if (o.fx != 0 && juce::jmin (w.end, o.end) - juce::jmax (w.start, o.start) > 0.5 * juce::jmin (w.end - w.start, o.end - o.start))
                    { w.fx = o.fx; w.amount = o.amount; }
            dst.push_back (w);
        }
        std::stable_sort (dst.begin(), dst.end(), [] (auto& x, auto& y) { return x.start < y.start; });
    };
    replace (heard, found);
    if (lyrics.trim().isNotEmpty()) rebuildFromLyrics();
    else edit ([&] (auto& l) { replace (l, found); });
}

// ---------------------------------------------------------------- words

void VocalWordsProcessor::edit (const std::function<void (std::vector<Word>&)>& f, bool undoable)
{
    if (undoable)
    {
        history.push_back (list);
        if (history.size() > 60) history.erase (history.begin());
    }
    f (list);
    std::stable_sort (list.begin(), list.end(), [] (auto& x, auto& y) { return x.start < y.start; });
    for (size_t i = 0; i + 1 < list.size(); ++i) list[i].end = juce::jmin (list[i].end, list[i + 1].start);   // words never overlap
    list.erase (std::remove_if (list.begin(), list.end(), [] (auto& w) { return w.end - w.start < 0.005; }), list.end());
    publish();
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    sendChangeMessage();
}

void VocalWordsProcessor::undo()
{
    if (history.empty()) return;
    auto before = std::move (history.back());
    history.pop_back();
    edit ([&] (auto& l) { l = std::move (before); }, false);
}

void VocalWordsProcessor::publish()
{
    std::vector<Word> m;
    for (auto& w : list) if (w.fx != 0) { m.push_back (w); m.back().text = {}; }
    {
        const juce::SpinLock::ScopedLockType sl (markedLock);
        marked.swap (m);
        markedChanged = true;
    }
}

void VocalWordsProcessor::setLyrics (const juce::String& t)
{
    lyrics = t;
    if (hasRecording()) rebuildFromLyrics();
    sendChangeMessage();
}

void VocalWordsProcessor::rebuildFromLyrics()
{
    std::vector<Word> fresh;
    if (lyrics.trim().isEmpty()) fresh = heard;
    else
    {
        std::vector<TimedWord> h;
        for (auto& w : heard) h.push_back ({ w.text, w.start, w.end, w.newLine });
        const double from = h.empty() ? takeStart : juce::jmin (takeStart, h.front().t0), to = h.empty() ? takeEnd : juce::jmax (takeEnd, h.back().t1);
        for (auto& w : words::alignLyrics (lyrics, h, from, to)) fresh.push_back ({ w.text, w.t0, w.t1, 0, 1.0f, w.newLine });
    }
    edit ([&] (auto& l)
    {
        for (auto& w : fresh)
            for (auto& o : l)
                if (o.fx != 0 && juce::jmin (w.end, o.end) - juce::jmax (w.start, o.start) > 0.5 * juce::jmin (w.end - w.start, o.end - o.start))
                    { w.fx = o.fx; w.amount = o.amount; }
        l = std::move (fresh);
    });
}

// ---------------------------------------------------------------- saving with the Live set

static juce::ValueTree toTree (const char* name, const std::vector<Word>& v)
{
    juce::ValueTree t (name);
    for (auto& w : v)
        t.appendChild (juce::ValueTree ("w", { { "t", w.text }, { "a", w.start }, { "b", w.end }, { "fx", w.fx }, { "g", w.amount }, { "n", w.newLine } }), nullptr);
    return t;
}

static std::vector<Word> fromTree (const juce::ValueTree& t)
{
    std::vector<Word> v;
    for (auto c : t)
    {
        Word w { c["t"].toString(), (double) c["a"], (double) c["b"], (int) c["fx"] & 7, juce::jlimit (0.0f, 1.5f, (float) c["g"]), (bool) c["n"] };
        if (std::isfinite (w.start) && std::isfinite (w.end) && w.end > w.start) v.push_back (w);
    }
    return v;
}

void VocalWordsProcessor::getStateInformation (juce::MemoryBlock& out)
{
    juce::ValueTree root ("VocalWords");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("lyrics", lyrics, nullptr);
    root.setProperty ("takeStart", takeStart, nullptr);
    root.setProperty ("takeEnd", takeEnd, nullptr);
    root.setProperty ("peaks", juce::var (peaks.data(), peaks.size()), nullptr);
    root.appendChild (params.copyState(), nullptr);
    root.appendChild (toTree ("words", list), nullptr);
    root.appendChild (toTree ("heard", heard), nullptr);
    juce::MemoryOutputStream s (out, false);
    juce::GZIPCompressorOutputStream z (s);
    root.writeToStream (z);
}

void VocalWordsProcessor::setStateInformation (const void* data, int size)
{
    juce::MemoryInputStream in (data, (size_t) size, false);
    juce::GZIPDecompressorInputStream z (in);
    const auto root = juce::ValueTree::readFromStream (z);
    if (! root.hasType ("VocalWords")) return;
    if (auto p = root.getChildWithName ("params"); p.isValid()) params.replaceState (p.createCopy());
    lyrics = root["lyrics"].toString();
    takeStart = root["takeStart"]; takeEnd = root["takeEnd"];
    peaks.clear();
    if (auto* b = root["peaks"].getBinaryData())
        peaks.assign (static_cast<const juce::uint8*> (b->getData()), static_cast<const juce::uint8*> (b->getData()) + b->getSize());
    heard = fromTree (root.getChildWithName ("heard"));
    history.clear();
    auto w = fromTree (root.getChildWithName ("words"));
    list = std::move (w);
    publish();
    sendChangeMessage();
}

juce::AudioProcessorEditor* VocalWordsProcessor::createEditor() { return new VocalWordsEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VocalWordsProcessor(); }
