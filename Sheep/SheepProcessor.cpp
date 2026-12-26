#include "SheepProcessor.h"
#include "SheepEditor.h"

static constexpr double pad = 0.012;          // extra sound around a borrowed clip, for the fades
static const float startGain[kinds] = { -5.0f, -3.0f, -9.0f };

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    const char* names[kinds] { "S", "Hard", "Breath" };
    for (int k = 0; k < kinds; ++k)
    {
        const String n (names[k]);
        l.add (std::make_unique<AudioParameterBool> (ParameterID { SheepProcessor::id ("on", k), 1 }, n + " On", true));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { SheepProcessor::id ("gain", k), 1 }, n + " Level", NormalisableRange<float> (-30, 6, 0.1f), startGain[k]));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { SheepProcessor::id ("sense", k), 1 }, n + " Sensitivity", NormalisableRange<float> (0, 1, 0.01f), 0.5f));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { SheepProcessor::id ("tame", k), 1 }, n + " Tame Peaks", false));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { SheepProcessor::id ("amount", k), 1 }, n + " Tame Amount", NormalisableRange<float> (0, 1, 0.01f), 0.7f));
    }
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "fade", 1 }, "Crossfade", NormalisableRange<float> (1, 40, 0.5f, 0.5f), 7.0f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "removed", 1 }, "Listen To Removed", false));
    return l;
}

SheepProcessor::SheepProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      params (*this, nullptr, "params", layout())
{
    bypass = params.getRawParameterValue ("bypass");
    removed = params.getRawParameterValue ("removed");
    startTimerHz (20);
}

bool SheepProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet();
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void SheepProcessor::prepareToPlay (double sr, int)
{
    if (rec == Rec::running || rec == Rec::armed) rec = recPos > 0 ? Rec::finished : Rec::off;
    shears.prepare (sr);
    publish();
}

void SheepProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals quick;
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
    uiPlaying = playing;

    if (rec == Rec::armed && playing && ! stopAsked) { recPos = 0; recCount = 0; recExpected = ppq; rec = Rec::running; }
    if (rec == Rec::running)
    {
        if (! playing || std::abs (ppq - recExpected) > 0.06 || stopAsked || (int) recBuffer.size() - recPos < n) rec = Rec::finished;
        else
        {
            const int at = recPos, k = recCount;
            if ((k == 0 || at - recAnchors[(size_t) k - 1].sample >= 1024) && k < (int) recAnchors.size()) { recAnchors[(size_t) k] = { at, ppq }; recCount = k + 1; }
            const float* l = buffer.getReadPointer (0);
            const float* r = buffer.getReadPointer (1);
            for (int i = 0; i < n; ++i) recBuffer[(size_t) (at + i)] = 0.5f * (l[i] + r[i]);
            recPos = at + n;
            recExpected = ppq + n * lastBpm / 60.0 / getSampleRate();
        }
    }

    const juce::SpinLock::ScopedLockType sl (planLock);      // held elsewhere only to swap a pointer
    double bpm = lastBpm;
    if (previewing && ! playing)
    {
        // Play the recorded place through the same shears
        int p = previewPos;
        const double step = takeRate / getSampleRate();
        const double q0 = ppqAt (p), q1 = ppqAt (p + takeRate * 0.05);
        bpm = juce::jlimit (5.0, 1000.0, (q1 - q0) / 0.05 * 60.0);
        ppq = q0;
        for (int i = 0; i < n; ++i)
        {
            const double c = p + i * step;
            const int j = (int) c;
            const float f = (float) (c - j), v = j + 1 < (int) take.size() ? take[(size_t) j] * (1 - f) + take[(size_t) j + 1] * f : 0.0f;
            buffer.setSample (0, i, v);
            buffer.setSample (1, i, v);
        }
        p += juce::roundToInt (n * step);
        previewPos = p;
        if (p >= previewEnd) previewing = false;
        playing = true;
    }
    uiPpq = ppq;
    if (*bypass < 0.5f)
        shears.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, *plan, ppq, bpm, playing, *removed > 0.5f);
}

// ------------------------------------------------------------- recording

void SheepProcessor::arm()
{
    if (rec != Rec::off || getSampleRate() <= 0) return;
    previewing = false;
    recRate = getSampleRate();
    recBuffer.assign ((size_t) (recRate * 60.0 * 10.0), 0.0f);
    recAnchors.assign (recBuffer.size() / 1024 + 2, {});
    recPos = 0; recCount = 0; stopAsked = false;
    rec = Rec::armed;
    sendChangeMessage();
}

void SheepProcessor::stop()
{
    if (rec == Rec::armed) { rec = Rec::off; std::vector<float>().swap (recBuffer); }
    else if (rec == Rec::running) stopAsked = true;
    sendChangeMessage();
}

void SheepProcessor::takeFinished()
{
    const int count = recPos;
    std::vector<float> audio (recBuffer.begin(), recBuffer.begin() + count);
    std::vector<Anchor> a (recAnchors.begin(), recAnchors.begin() + recCount);
    std::vector<float>().swap (recBuffer);
    rec = Rec::off;
    if (count > recRate * 0.3 && a.size() > 1)
    {
        previewing = false;
        {
            const juce::SpinLock::ScopedLockType sl (planLock);
            take.swap (audio);
            anchors.swap (a);
            takeRate = recRate;
        }
        // Kept next to the documents, so borrowing still works when the set is opened again
        const auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Sheep Shears");
        if (dir.createDirectory())
        {
            takeFile = dir.getNonexistentChildFile ("Take " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M"), ".wav");
            std::unique_ptr<juce::OutputStream> out (takeFile.createOutputStream());
            if (out != nullptr)
            {
                juce::WavAudioFormat wav;
                if (auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (takeRate).withNumChannels (1).withBitsPerSample (24)))
                {
                    const float* data[] { take.data() };
                    w->writeFromFloatArrays (data, 1, (int) take.size());
                }
            }
        }
        analysis = analyse (take, takeRate);
        drawPicture();
        history.clear();
        findSheep();
    }
    sendChangeMessage();
}

void SheepProcessor::acceptTake (std::vector<float> audio, double rate, double startPpq, double bpm)
{
    take = std::move (audio);
    takeRate = rate;
    anchors.clear();
    for (int s = 0; s < (int) take.size(); s += 4096) anchors.push_back ({ s, startPpq + s / rate * bpm / 60.0 });
    analysis = analyse (take, takeRate);
    drawPicture();
    findSheep();
}

double SheepProcessor::ppqAt (double s) const
{
    const auto& a = anchors;
    if (a.empty()) return 0;
    if (a.size() == 1) return a[0].ppq + s * 2.0 / takeRate;
    auto it = std::upper_bound (a.begin(), a.end(), s, [] (double v, const Anchor& x) { return v < x.sample; });
    const size_t i = juce::jlimit<size_t> (1, a.size() - 1, (size_t) (it - a.begin()));
    const auto &p = a[i - 1], &q = a[i];
    return p.ppq + (s - p.sample) * (q.ppq - p.ppq) / juce::jmax (1, q.sample - p.sample);
}

double SheepProcessor::sampleAt (double ppq) const
{
    const auto& a = anchors;
    if (a.size() < 2) return 0;
    auto it = std::upper_bound (a.begin(), a.end(), ppq, [] (double v, const Anchor& x) { return v < x.ppq; });
    const size_t i = juce::jlimit<size_t> (1, a.size() - 1, (size_t) (it - a.begin()));
    const auto &p = a[i - 1], &q = a[i];
    return p.sample + (ppq - p.ppq) * (q.sample - p.sample) / juce::jmax (1.0e-9, q.ppq - p.ppq);
}

void SheepProcessor::drawPicture()
{
    picture.clear();
    if (take.empty()) return;
    const int hop = juce::jmax (1, (int) (takeRate * 0.004));
    const int cells = juce::jlimit (1, 4000000, (int) (takeEnd() * peaksPerBeat) + 2);
    picture.assign ((size_t) cells, 0);
    int last = -1;
    for (int i = 0; i < (int) take.size(); i += hop)
    {
        float m = 0;
        for (int k = i; k < juce::jmin ((int) take.size(), i + hop); ++k) m = juce::jmax (m, std::abs (take[(size_t) k]));
        const int c = juce::jlimit (0, cells - 1, (int) std::floor (ppqAt (i) * peaksPerBeat));
        const auto v = (juce::uint8) juce::jlimit (0, 255, (int) (std::pow (m, 0.6f) * 255.0f));
        for (int x = last < 0 ? c : juce::jmin (last + 1, c); x <= c; ++x) picture[(size_t) x] = juce::jmax (picture[(size_t) x], v);
        last = c;
    }
}

// ------------------------------------------------------------- the flock

std::vector<float> SheepProcessor::cut (double from, int length) const
{
    std::vector<float> v ((size_t) juce::jmax (0, length), 0.0f);
    const int s = (int) std::lround (from);
    for (int i = 0; i < length; ++i) if (s + i >= 0 && s + i < (int) take.size()) v[(size_t) i] = take[(size_t) (s + i)];
    return v;
}

void SheepProcessor::measure (Sheep& s)
{
    s.tame.clear();
    if (analysis.size() == 0) return;
    const double a = sampleAt (s.start), b = sampleAt (s.end);
    const int f0 = juce::jlimit (0, analysis.size() - 1, (int) (a / analysis.hop)), f1 = juce::jlimit (f0 + 1, analysis.size(), (int) std::ceil (b / analysis.hop) + 1);
    // How loud the singing is around here
    std::vector<float> nearby;
    const int reach = (int) (1.5 * takeRate / analysis.hop);
    for (int f = juce::jmax (0, f0 - reach); f < juce::jmin (analysis.size(), f1 + reach); ++f)
        if (analysis.periodic[(size_t) f] > 0.7f && analysis.all[(size_t) f] > analysis.loud - 25) nearby.push_back (analysis.all[(size_t) f]);
    float around = analysis.loud;
    if (nearby.size() > 30) { std::nth_element (nearby.begin(), nearby.begin() + (long) (nearby.size() * 6 / 10), nearby.end()); around = nearby[nearby.size() * 6 / 10]; }
    static const float below[kinds] = { -7.0f, -7.0f, -24.0f };
    const float target = around + below[s.kind];
    float top = -100;
    for (int f = f0; f < f1; ++f)
    {
        const float e = analysis.all[(size_t) f];
        top = juce::jmax (top, e);
        s.tame.push_back (juce::jlimit (0.0f, 18.0f, e - target));
    }
    s.level = top;
    for (int pass = 0; pass < 2; ++pass)          // no sudden steps
        for (size_t i = 1; i + 1 < s.tame.size(); ++i) s.tame[i] = 0.25f * s.tame[i - 1] + 0.5f * s.tame[i] + 0.25f * s.tame[i + 1];
}

void SheepProcessor::render (Sheep& s)
{
    const bool swapped = s.swapFrom >= 0;
    if (! swapped && std::abs (s.shift) < 0.05f) { s.clip = nullptr; return; }
    if (take.empty()) return;                      // keep the clip that was saved
    const double a = sampleAt (swapped ? s.swapFrom : s.start), b = sampleAt (swapped ? s.swapTo : s.end);
    const int p = (int) (pad * takeRate), wanted = (int) (sampleAt (s.end) - sampleAt (s.start)) + 2 * p;
    const auto source = cut (a - p, (int) (b - a) + 2 * p);
    auto made = std::abs (s.shift) < 0.05f ? stretchNoise (source, wanted, takeRate) : shiftNoise (source, s.shift, wanted, takeRate);
    s.clip = std::make_shared<const std::vector<float>> (std::move (made));
    s.clipRate = takeRate;
}

void SheepProcessor::findSheep()
{
    if (take.empty()) return;
    float sense[kinds];
    for (int k = 0; k < kinds; ++k) seenSense[k] = sense[k] = value (id ("sense", k));
    const auto found = detect (analysis, take, sense);
    edit ([&] (std::vector<Sheep>& list)
    {
        std::vector<Sheep> fresh;
        for (auto& s : list) if (s.manual) fresh.push_back (s);
        for (auto& f : found)
        {
            Sheep s;
            s.kind = f.kind; s.start = ppqAt (f.begin); s.end = ppqAt (f.end);
            bool covered = false;
            for (auto& m : fresh) if (m.manual && m.start < s.end && m.end > s.start) covered = true;
            if (covered) continue;
            for (auto& o : list)                    // keep what was already done by hand
                if (! o.manual && o.kind == s.kind && juce::jmin (o.end, s.end) - juce::jmax (o.start, s.start) > 0.5 * juce::jmin (o.end - o.start, s.end - s.start))
                { const double x = s.start, y = s.end; s = o; if (o.clip == nullptr) { s.start = x; s.end = y; } break; }
            fresh.push_back (s);
        }
        list = std::move (fresh);
    }, ! sheep.empty());
}

void SheepProcessor::edit (const std::function<void (std::vector<Sheep>&)>& f, bool undoable)
{
    if (undoable) { history.push_back (sheep); if (history.size() > 60) history.erase (history.begin()); }
    f (sheep);
    std::stable_sort (sheep.begin(), sheep.end(), [] (auto& x, auto& y) { return x.start < y.start; });
    for (size_t i = 0; i + 1 < sheep.size(); ++i) sheep[i].end = juce::jmin (sheep[i].end, sheep[i + 1].start);
    sheep.erase (std::remove_if (sheep.begin(), sheep.end(), [] (auto& s) { return s.end - s.start < 0.004; }), sheep.end());
    for (auto& s : sheep) if (! take.empty()) measure (s);
    publish();
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    sendChangeMessage();
}

void SheepProcessor::undo()
{
    if (history.empty()) return;
    auto before = std::move (history.back());
    history.pop_back();
    edit ([&] (auto& l) { l = std::move (before); }, false);
}

int SheepProcessor::addByHand (int kind, double a, double b)
{
    Sheep s; s.kind = kind; s.start = a; s.end = b; s.manual = true;
    edit ([&] (auto& l)
    {
        l.erase (std::remove_if (l.begin(), l.end(), [&] (auto& w) { return w.start >= a && w.end <= b; }), l.end());
        for (auto& w : l) { if (w.start < a && w.end > a) w.end = a; else if (w.start < b && w.end > b) w.start = b; }
        l.push_back (s);
    });
    for (int i = 0; i < (int) sheep.size(); ++i) if (std::abs (sheep[(size_t) i].start - a) < 1.0e-9) return i;
    return -1;
}

bool SheepProcessor::swapNext (int index)
{
    if (take.empty() || index < 0 || index >= (int) sheep.size()) return false;
    const auto& me = sheep[(size_t) index];
    struct Option { double from, to; float score; };
    std::vector<Option> options;
    for (int i = 0; i < (int) sheep.size(); ++i)
    {
        const auto& o = sheep[(size_t) i];
        if (i == index || o.kind != me.kind || o.start < takeStart() || o.end > takeEnd()) continue;
        const double ratio = (o.end - o.start) / juce::jmax (1.0e-6, me.end - me.start);
        if (ratio < 0.45 || ratio > 2.5) continue;
        options.push_back ({ o.start, o.end, o.level + 12.0f * (float) std::abs (std::log2 (ratio)) });   // softer and of similar length first
    }
    if (options.empty()) return false;
    std::sort (options.begin(), options.end(), [] (auto& x, auto& y) { return x.score < y.score; });
    size_t pick = 0;
    for (size_t i = 0; i < options.size(); ++i) if (std::abs (options[i].from - me.swapFrom) < 1.0e-6) pick = (i + 1) % options.size();
    edit ([&] (auto& l) { auto& s = l[(size_t) index]; s.swapFrom = options[pick].from; s.swapTo = options[pick].to; render (s); });
    return true;
}

void SheepProcessor::swapBack (int index)
{
    if (index < 0 || index >= (int) sheep.size()) return;
    edit ([&] (auto& l) { auto& s = l[(size_t) index]; s.swapFrom = s.swapTo = -1; render (s); });
}

void SheepProcessor::setShift (int index, float st)
{
    if (index < 0 || index >= (int) sheep.size() || take.empty()) return;
    edit ([&] (auto& l) { auto& s = l[(size_t) index]; s.shift = st; render (s); }, false);
}

float SheepProcessor::groupDb (int k) const { return value (id ("gain", k)); }

float SheepProcessor::totalDb (const Sheep& s) const
{
    if (s.loose || value (id ("on", s.kind)) < 0.5f) return 0;
    float t = groupDb (s.kind) + s.offset;
    if (value (id ("tame", s.kind)) > 0.5f && s.swapFrom < 0 && ! s.tame.empty())
    {
        float sum = 0;
        for (float d : s.tame) sum += d;
        t -= value (id ("amount", s.kind)) * sum / (float) s.tame.size();
    }
    return juce::jlimit (-60.0f, 12.0f, t);
}

void SheepProcessor::publish()
{
    auto fresh = std::make_shared<Plan>();
    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0, beat = 60.0 / juce::jmax (1.0, lastBpm);
    const float fade = value ("fade") * 0.001f;
    for (size_t i = 0; i < sheep.size(); ++i)
    {
        const auto& s = sheep[i];
        if (s.loose || value (id ("on", s.kind)) < 0.5f) continue;
        Piece p;
        p.start = s.start; p.end = s.end;
        p.gain = juce::Decibels::decibelsToGain (juce::jlimit (-60.0f, 12.0f, groupDb (s.kind) + s.offset), -59.0f);
        if (value (id ("tame", s.kind)) > 0.5f && s.swapFrom < 0)
            for (float d : s.tame) p.curve.push_back (juce::Decibels::decibelsToGain (-d * value (id ("amount", s.kind))));
        p.curveStep = (float) (analysis.hop / juce::jmax (1.0, analysis.rate));
        if (s.hasEq()) for (int b = 0; b < 4; ++b) p.eq.push_back (BandFilter::bell (sr, s.eqHz[b], s.eqDb[b]));
        p.clip = s.clip; p.clipRate = s.clipRate; p.clipLead = pad;
        // fades share the space between neighbours
        const double before = i > 0 ? (s.start - sheep[i - 1].end) * beat : 1.0, after = i + 1 < sheep.size() ? (sheep[i + 1].start - s.end) * beat : 1.0;
        const float most = s.clip != nullptr ? juce::jmin (fade, (float) pad * 0.9f) : fade;
        p.fadeIn = juce::jlimit (0.0005f, most, (float) before * 0.5f);
        p.fadeOut = juce::jlimit (0.0005f, most, (float) after * 0.5f);
        fresh->push_back (std::move (p));
    }
    std::shared_ptr<const Plan> next = fresh;
    {
        const juce::SpinLock::ScopedLockType sl (planLock);
        std::swap (plan, next);
        shears.reset();
    }
}

void SheepProcessor::timerCallback()
{
    if (rec == Rec::finished) takeFinished();
    float now[16];
    int n = 0;
    for (int k = 0; k < kinds; ++k) for (auto* w : { "on", "gain", "tame", "amount" }) now[n++] = value (id (w, k));
    now[n++] = value ("fade");
    bool changed = false, sense = false;
    for (int i = 0; i < n; ++i) if (now[i] != seenSettings[i]) { changed = true; seenSettings[i] = now[i]; }
    for (int k = 0; k < kinds; ++k) if (value (id ("sense", k)) != seenSense[k]) sense = true;
    if (sense && ! take.empty()) findSheep();
    else if (changed) { publish(); sendChangeMessage(); }
}

void SheepProcessor::preview (double from, double to)
{
    if (take.empty() || uiPlaying) return;
    previewing = false;
    previewPos = juce::jlimit (0, (int) take.size() - 1, (int) sampleAt (from));
    previewEnd = juce::jlimit (0, (int) take.size(), (int) sampleAt (to));
    previewing = true;
}

// ------------------------------------------------------------- saving with the Live set

void SheepProcessor::getStateInformation (juce::MemoryBlock& out)
{
    juce::ValueTree root ("SheepShears");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("take", takeFile.getFullPathName(), nullptr);
    root.setProperty ("rate", takeRate, nullptr);
    root.setProperty ("picture", juce::var (picture.data(), picture.size()), nullptr);
    root.setProperty ("anchors", juce::var (anchors.data(), anchors.size() * sizeof (Anchor)), nullptr);
    root.appendChild (params.copyState(), nullptr);
    juce::ValueTree list ("flock");
    for (auto& s : sheep)
    {
        juce::ValueTree t ("s", { { "k", s.kind }, { "a", s.start }, { "b", s.end }, { "o", s.offset }, { "t", s.shift }, { "l", s.loose }, { "m", s.manual }, { "p", s.swapFrom }, { "q", s.swapTo }, { "v", s.level } });
        for (int b = 0; b < 4; ++b) { t.setProperty ("h" + juce::String (b), s.eqHz[b], nullptr); t.setProperty ("d" + juce::String (b), s.eqDb[b], nullptr); }
        if (! s.tame.empty()) t.setProperty ("tame", juce::var (s.tame.data(), s.tame.size() * sizeof (float)), nullptr);
        if (s.clip != nullptr) { t.setProperty ("clip", juce::var (s.clip->data(), s.clip->size() * sizeof (float)), nullptr); t.setProperty ("cr", s.clipRate, nullptr); }
        list.appendChild (t, nullptr);
    }
    root.appendChild (list, nullptr);
    juce::MemoryOutputStream m (out, false);
    juce::GZIPCompressorOutputStream z (m);
    root.writeToStream (z);
}

template <typename T> static std::vector<T> unpack (const juce::var& v)
{
    std::vector<T> r;
    if (auto* b = v.getBinaryData()) { r.resize (b->getSize() / sizeof (T)); if (! r.empty()) std::memcpy (static_cast<void*> (r.data()), b->getData(), r.size() * sizeof (T)); }
    return r;
}

void SheepProcessor::setStateInformation (const void* data, int size)
{
    juce::MemoryInputStream in (data, (size_t) size, false);
    juce::GZIPDecompressorInputStream z (in);
    const auto root = juce::ValueTree::readFromStream (z);
    if (! root.hasType ("SheepShears")) return;
    previewing = false;
    if (auto p = root.getChildWithName ("params"); p.isValid()) params.replaceState (p.createCopy());
    takeRate = juce::jlimit (8000.0, 400000.0, (double) root["rate"]);
    picture = unpack<juce::uint8> (root["picture"]);
    const auto path = root["take"].toString();
    takeFile = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    std::vector<float> audio;
    if (takeFile.existsAsFile())
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (takeFile.createInputStream().release(), true));
        if (r != nullptr && r->lengthInSamples < 200000000)
        {
            juce::AudioBuffer<float> b (1, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, false);
            audio.assign (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
        }
    }
    {
        const juce::SpinLock::ScopedLockType sl (planLock);
        take.swap (audio);
        anchors = unpack<Anchor> (root["anchors"]);
    }
    if (anchors.size() < 2) take.clear();
    analysis = take.empty() ? Analysis() : analyse (take, takeRate);
    std::vector<Sheep> list;
    for (auto t : root.getChildWithName ("flock"))
    {
        Sheep s;
        s.kind = juce::jlimit (0, kinds - 1, (int) t["k"]); s.start = t["a"]; s.end = t["b"]; s.offset = t["o"]; s.shift = t["t"];
        s.loose = t["l"]; s.manual = t["m"]; s.swapFrom = t["p"]; s.swapTo = t["q"]; s.level = t["v"];
        for (int b = 0; b < 4; ++b) { s.eqHz[b] = t["h" + juce::String (b)]; s.eqDb[b] = t["d" + juce::String (b)]; }
        s.tame = unpack<float> (t["tame"]);
        auto clip = unpack<float> (t["clip"]);
        if (! clip.empty()) { s.clip = std::make_shared<const std::vector<float>> (std::move (clip)); s.clipRate = juce::jmax (8000.0, (double) t["cr"]); }
        if (std::isfinite (s.start) && std::isfinite (s.end) && s.end > s.start) list.push_back (std::move (s));
    }
    sheep = std::move (list);
    history.clear();
    for (int k = 0; k < kinds; ++k) seenSense[k] = value (id ("sense", k));
    publish();
    sendChangeMessage();
}

juce::AudioProcessorEditor* SheepProcessor::createEditor() { return new SheepEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SheepProcessor(); }
