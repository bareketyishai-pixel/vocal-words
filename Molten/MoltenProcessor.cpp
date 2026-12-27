#include "MoltenProcessor.h"
#include "MoltenEditor.h"

using Pins = std::vector<std::pair<double, double>>;
static constexpr int win = 2048;
static constexpr float nothing = 2.0e-5f;

// ================================================================ places

double Place::along (const Pins& p, double x, bool back)
{
    auto in = [&] (size_t i) { return back ? p[i].second : p[i].first; };
    auto out = [&] (size_t i) { return back ? p[i].first : p[i].second; };
    if (p.empty()) return x;
    if (p.size() == 1) return out (0);
    size_t i = 1;
    while (i + 1 < p.size() && in (i) < x) ++i;
    return out (i - 1) + (x - in (i - 1)) * (out (i) - out (i - 1)) / juce::jmax (1.0e-9, in (i) - in (i - 1));
}

Place Place::part (double a, double b) const
{
    Place r { key, {}, linked };
    r.pins.push_back ({ secAt (a), a });
    for (auto& p : pins) if (p.second > a + 1.0e-6 && p.second < b - 1.0e-6) r.pins.push_back (p);
    r.pins.push_back ({ secAt (b), b });
    return r;
}

std::vector<Place> LiveClip::places (double bpm) const
{
    std::vector<Place> out;
    const double unit = warping ? 1.0 : 60.0 / juce::jmax (1.0, bpm);       // content per quarter note
    const bool map = warping && marks.size() >= 2;
    auto sec = [&] (double c) { return map ? Place::along (marks, c, false) : warping ? c * 60.0 / bpm : c; };
    double pos = start, c = looping ? startMarker : loopStart;
    for (int guard = 0; pos < end - 1.0e-6 && guard < 4000; ++guard)
    {
        const double room = looping ? (loopEnd - c) / unit : 1.0e9;
        if (room <= 1.0e-6) { if (loopEnd <= loopStart) break; c = loopStart; continue; }
        const double stop = juce::jmin (end, pos + room), cEnd = c + (stop - pos) * unit;
        Place p; p.key = path; p.linked = true;
        p.pins.push_back ({ sec (c), pos });
        if (map) for (auto& m : marks) if (m.first > c + 1.0e-4 && m.first < cEnd - 1.0e-4) p.pins.push_back ({ m.second, pos + (m.first - c) });
        p.pins.push_back ({ sec (cEnd), stop });
        // straight lines need no pins in the middle
        for (size_t i = 1; i + 1 < p.pins.size();)
        {
            const Pins two { p.pins[i - 1], p.pins[i + 1] };
            if (std::abs (Place::along (two, p.pins[i].second, true) - p.pins[i].first) < 2.0e-4) p.pins.erase (p.pins.begin() + (long) i); else ++i;
        }
        if (p.pins.back().first > p.pins.front().first + 0.001) out.push_back (std::move (p));
        pos = stop; c = looping ? loopStart : cEnd;
    }
    return out;
}

LiveNews readLive (const juce::String& text, int myId)
{
    LiveNews n;
    auto lines = juce::StringArray::fromLines (text);
    while (lines.size() > 0 && lines[lines.size() - 1].isEmpty()) lines.remove (lines.size() - 1);
    if (lines.size() < 2 || ! lines[0].startsWith ("MOLTEN\t1") || lines[lines.size() - 1] != "END") return n;
    n.valid = true;
    // which track is mine: by number, or if Live hides the number, the only Molten there is
    int tracks = 0, here = -1, only = -1;
    for (int i = 0; i < lines.size(); ++i)
        if (lines[i].startsWith ("T\t"))
        {
            ++tracks; only = i;
            for (auto& s : juce::StringArray::fromTokens (lines[i].substring (2), ",", "")) if (s.getIntValue() == myId) here = i;
        }
    if (here < 0 && tracks == 1 && lines[only].contains ("-1")) here = only;
    if (here < 0) return n;
    n.mine = true;
    for (int i = here + 1; i < lines.size() && lines[i].startsWith ("C\t"); ++i)
    {
        const auto f = juce::StringArray::fromTokens (lines[i], "\t", "");
        if (f.size() < 13) continue;
        LiveClip c;
        c.start = f[1].getDoubleValue(); c.end = f[2].getDoubleValue(); c.muted = f[3].getIntValue(); c.busy = f[4].getIntValue(); c.pitched = f[5].getIntValue();
        c.looping = f[6].getIntValue(); c.startMarker = f[7].getDoubleValue(); c.loopStart = f[8].getDoubleValue(); c.loopEnd = f[9].getDoubleValue();
        c.warping = f[10].getIntValue(); c.path = f[12];
        for (auto& m : juce::StringArray::fromTokens (f[11], ";", "")) if (m.isNotEmpty()) c.marks.push_back ({ m.upToFirstOccurrenceOf (":", false, false).getDoubleValue(), m.fromFirstOccurrenceOf (":", false, false).getDoubleValue() });
        n.clips.push_back (std::move (c));
        n.text << lines[i] << "\n";
    }
    return n;
}

// ================================================================ setup

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    const auto still = AudioParameterFloatAttributes().withAutomatable (false);
    for (auto [id, name] : { std::pair<const char*, const char*> { "tune", "Tune" }, { "steady", "Steady" }, { "quant", "Timing" } })
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0, 1, 0.01f), 0.0f, still));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "grid", 1 }, "Grid", 0, 4, 2, AudioParameterIntAttributes().withAutomatable (false)));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "root", 1 }, "Root", 0, 11, 9, AudioParameterIntAttributes().withAutomatable (false)));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "kind", 1 }, "Scale", 0, numScaleKinds - 1, 1, AudioParameterIntAttributes().withAutomatable (false)));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "auto", 1 }, "Find Scale", true, AudioParameterBoolAttributes().withAutomatable (false)));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "original", 1 }, "Original", false));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "link", 1 }, "Molten Link", 0, 4095, 0));
    return l;
}

MoltenProcessor::MoltenProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      params (*this, nullptr, "params", layout()), myId (1 + juce::Random::getSystemRandom().nextInt (4094))
{
    original = params.getRawParameterValue ("original");
    ringL.resize ((size_t) ring.getTotalSize()); ringR.resize (ringL.size()); blocks.resize ((size_t) blockRing.getTotalSize());
    startTimerHz (30);
}

MoltenProcessor::~MoltenProcessor()
{
    stopTimer();
    pool.removeAllJobs (true, 20000);
}

juce::File MoltenProcessor::home() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Molten"); }
juce::File MoltenProcessor::linkFile()
{
   #if JUCE_WINDOWS
    return juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Bareket Studio/Molten/live.txt");
   #else
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".local/share/Bareket Studio/Molten/live.txt");
   #endif
}

bool MoltenProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet();
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void MoltenProcessor::prepareToPlay (double, int size)
{
    spare.setSize (2, juce::jmax (size, 4096));
    stale = true;
}

// ================================================================ audio thread

void MoltenProcessor::apply (juce::AudioBuffer<float>& b, const MoltenPlan& plan, double ppq, double perBeat)
{
    const int n = b.getNumSamples();
    for (auto& isl : plan.islands)
    {
        const auto at = (juce::int64) std::floor ((ppq - isl.ppq) * perBeat + 0.51);     // position in the island of this block's first sample
        const int from = (int) juce::jmax<juce::int64> (0, -at), to = (int) juce::jmin<juce::int64> (n, isl.length - at);
        if (from >= to) continue;
        const float* s[2] { isl.sound->left.data(), isl.sound->right.empty() ? isl.sound->left.data() : isl.sound->right.data() };
        for (int c = 0; c < 2; ++c)
        {
            float* d = b.getWritePointer (c);
            for (int i = from; i < to; ++i)
            {
                const int k = (int) (at + i);
                const float w = juce::jlimit (0.0f, 1.0f, juce::jmin ((float) (k + 1) / (float) isl.fadeIn, (float) (isl.length - k) / (float) isl.fadeOut));
                d[i] += w * (s[c][k] - d[i]);
            }
        }
    }
}

void MoltenProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals quick;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() < 2) return;
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);
    bool playing = false, recording = false;
    double ppq = 0, bpm = lastBpm;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) if (*b > 1.0) bpm = *b;
            if (auto q = pos->getPpqPosition()) { ppq = *q; playing = pos->getIsPlaying(); }
            recording = pos->getIsRecording();
        }
    lastBpm = bpm; uiPlaying = playing; uiRecording = recording && playing;

    // Everything that passes by is remembered; there is nothing to press
    if (! isNonRealtime() && blockRing.getFreeSpace() > 0 && ring.getFreeSpace() >= n)
    {
        if (playing)
        {
            int a, na, b, nb;
            ring.prepareToWrite (n, a, na, b, nb);
            for (int c = 0; c < 2; ++c)
            {
                auto& r = c == 0 ? ringL : ringR;
                std::copy_n (buffer.getReadPointer (c), na, r.begin() + a);
                if (nb > 0) std::copy_n (buffer.getReadPointer (c) + na, nb, r.begin() + b);
            }
            ring.finishedWrite (na + nb);
        }
        int a, na, b, nb;
        blockRing.prepareToWrite (1, a, na, b, nb);
        blocks[(size_t) (na > 0 ? a : b)] = { n, ppq, bpm, playing, recording };
        blockRing.finishedWrite (1);
    }

    const bool trial = previewing && ! playing;
    std::shared_ptr<const MoltenPlan> plan; std::shared_ptr<const Tape> reel;
    {
        const juce::SpinLock::ScopedLockType sl (planLock);       // held elsewhere only to swap a pointer
        plan = trial && previewFile ? filePlan : channelPlan;
        reel = tape;
    }
    const double sr = getSampleRate();
    if (trial)
    {
        if (previewFile) bpm = 120;
        ppq = previewAt;
        const double step = bpm / 60.0 / sr;
        buffer.clear();
        for (auto& [place, voice] : reel->pieces)
        {
            if (place.start() > ppq + n * step || place.end() < ppq) continue;
            const double s0 = place.secAt (ppq) * voice->rate, ds = (place.secAt (ppq + n * step) * voice->rate - s0) / n;
            for (int c = 0; c < 2; ++c)
            {
                const auto& x = c == 1 && ! voice->right.empty() ? voice->right : voice->left;
                float* d = buffer.getWritePointer (c);
                for (int i = 0; i < n; ++i)
                {
                    const double q = ppq + i * step;
                    if (q < place.start() || q >= place.end()) continue;
                    const double at = s0 + ds * i; const int k = (int) std::floor (at); const float f = (float) (at - k);
                    if (k >= 0 && k + 1 < (int) x.size()) d[i] = x[(size_t) k] + f * (x[(size_t) k + 1] - x[(size_t) k]);
                }
            }
        }
        const double next = ppq + n * step;
        previewAt = next;
        if (next >= previewEnd) previewing = false;
    }
    uiPpq = ppq;
    if ((playing || trial) && *original < 0.5f)
    {
        const double perBeat = sr * 60.0 / bpm;
        if (playingPlan != nullptr && playingPlan != plan && n <= spare.getNumSamples())     // a change while playing slides in
        {
            for (int c = 0; c < 2; ++c) spare.copyFrom (c, 0, buffer, c, 0, n);
            juce::AudioBuffer<float> before (spare.getArrayOfWritePointers(), 2, n);
            apply (before, *playingPlan, ppq, perBeat);
            apply (buffer, *plan, ppq, perBeat);
            for (int c = 0; c < 2; ++c) { buffer.applyGainRamp (c, 0, n, 0, 1); buffer.addFromWithRamp (c, 0, before.getReadPointer (c), n, 1, 0); }
        }
        else apply (buffer, *plan, ppq, perBeat);
    }
    if (trial)      // no clicks at the ends of a preview
    {
        const double left = (previewEnd - ppq) * 60.0 / bpm;
        if (left < 0.03) buffer.applyGainRamp (0, n, 1.0f, 0.0f);
    }
    playingPlan = plan;
}

void MoltenProcessor::preview (double a, double b)
{
    if (uiPlaying) return;
    previewing = false; previewFile = fileView; previewAt = a; previewEnd = b; previewing = true;
}

// ================================================================ capture

void MoltenProcessor::drain()
{
    std::vector<float> l, r;
    while (blockRing.getNumReady() > 0)
    {
        int a, na, b, nb;
        blockRing.prepareToRead (1, a, na, b, nb);
        const Block k = blocks[(size_t) (na > 0 ? a : b)];
        blockRing.finishedRead (1);
        if (! k.playing) { endPass(); continue; }
        l.resize ((size_t) k.n); r.resize ((size_t) k.n);
        ring.prepareToRead (k.n, a, na, b, nb);
        std::copy_n (ringL.begin() + a, na, l.begin()); std::copy_n (ringR.begin() + a, na, r.begin());
        if (nb > 0) { std::copy_n (ringL.begin() + b, nb, l.begin() + na); std::copy_n (ringR.begin() + b, nb, r.begin() + na); }
        ring.finishedRead (na + nb);
        take (k, l.data(), r.data());
    }
}

void MoltenProcessor::take (const Block& k, const float* l, const float* r)
{
    if (passOpen && (std::abs (k.ppq - nextPpq) > 0.02 || std::abs (k.bpm - passBpm) > 0.01 || k.recording != passRecording)) endPass();
    if (! passOpen)
    {
        passOpen = true; passRemembered = false; passRecording = k.recording;
        passL.clear(); passR.clear(); passGone = 0; done = 0; runFrom = -1; calm = 0; silentFrom = -1;
        passStart = k.ppq; passBpm = k.bpm; captureRate = juce::jmax (8000.0, getSampleRate());
        live = {}; live.from = live.to = k.ppq;
    }
    passL.insert (passL.end(), l, l + k.n); passR.insert (passR.end(), r, r + k.n);
    nextPpq = k.ppq + k.n * k.bpm / 60.0 / captureRate;
    while ((int) passL.size() - done >= win) { window (done, win); done += win; }
    // nothing going on: forget what has passed
    if (runFrom < 0 && silentFrom < 0 && done > 1 << 18)
    {
        const int drop = done - (1 << 16);
        passL.erase (passL.begin(), passL.begin() + drop); passR.erase (passR.begin(), passR.begin() + drop);
        passGone += drop; done -= drop;
    }
}

bool MoltenProcessor::expected (double ppq, int n, std::vector<float>& x, bool& comparable) const
{
    x.assign ((size_t) n, 0.0f);
    comparable = true;
    bool any = false;
    const double step = passBpm / 60.0 / captureRate, last = ppq + n * step;
    for (auto& p : channelLane)
    {
        if (p.start() >= last || p.end() <= ppq) continue;
        const auto* s = source (p.key);
        if (s == nullptr || s->voice == nullptr) { comparable = false; continue; }
        const double a = p.secAt (ppq), b = p.secAt (last);
        if (std::abs (s->voice->rate - captureRate) > 0.5 || std::abs ((b - a) * captureRate - n) > 2.0) { comparable = false; continue; }
        const auto &L = s->voice->left, &R = s->voice->right;
        const long s0 = std::lround (a * captureRate);
        const int i0 = juce::jmax (0, (int) std::ceil ((p.start() - ppq) / step)), i1 = juce::jmin (n, (int) std::ceil ((p.end() - ppq) / step));
        for (int i = i0; i < i1; ++i)
        {
            const long k = s0 + i;
            if (k >= 0 && k < (long) L.size()) x[(size_t) i] = R.empty() ? L[(size_t) k] : 0.5f * (L[(size_t) k] + R[(size_t) k]);
        }
        any = true;
    }
    return any;
}

void MoltenProcessor::window (int from, int n)
{
    float peak = 0;
    for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (passL[(size_t) (from + i)]), std::abs (passR[(size_t) (from + i)]));
    live.peaks.push_back (peak); live.to = passPpq (from + n);

    static constexpr int slack = 3;
    bool comparable = true;
    const bool any = expected (passPpq (from - slack), n + 2 * slack, scratch, comparable);
    float want = 0;
    for (float v : scratch) want = juce::jmax (want, std::abs (v));

    enum { same, hush, other } what = other;
    if (! comparable) what = same;
    else if (peak < nothing) what = hush;
    else if (peak < 0.004f && want < 0.004f) what = any ? same : hush;
    else if (any)
    {
        // a window that Live cuts in the middle is still the same up to the cut
        auto still = [&] (int i) { return std::abs (passL[(size_t) (from + i)]) < nothing && std::abs (passR[(size_t) (from + i)]) < nothing; };
        int i0 = 0, i1 = n;
        while (i0 < n && still (i0)) ++i0;
        while (i1 > i0 && still (i1 - 1)) --i1;
        if (i0 < 48) i0 = 0;
        if (n - i1 < 48) i1 = n;
        double e = 1.0e-9, bestD = 1.0e18;
        for (int i = i0; i < i1; ++i) e += scratch[(size_t) (i + slack)] * scratch[(size_t) (i + slack)];
        for (int lag = 0; lag <= 2 * slack; ++lag)
        {
            double d = 0;
            for (int i = i0; i < i1; ++i) { const double q = 0.5 * (passL[(size_t) (from + i)] + passR[(size_t) (from + i)]) - scratch[(size_t) (i + lag)]; d += q * q; }
            bestD = juce::jmin (bestD, d);
        }
        if (bestD < 0.012 * e + 1.0e-8 * n) what = same;
    }

    // A part that was cut in Live arrives as complete silence
    const bool gone = peak < nothing && comparable;
    if (gone)
    {
        if (silentFrom < 0 && want > 0.004f && ! passRecording && ! linked)
        {
            silentFrom = from;
            while (silentFrom > 0 && std::abs (passL[(size_t) silentFrom - 1]) < nothing && std::abs (passR[(size_t) silentFrom - 1]) < nothing) --silentFrom;
        }
        if (silentFrom >= 0 && from + n - silentFrom > (int) (0.4 * captureRate)) { cut (passPpq (silentFrom), passPpq (from + n)); silentFrom = from + n; }
    }
    else if (silentFrom >= 0)
    {
        int stop = from;
        while (stop < from + n && std::abs (passL[(size_t) stop]) < nothing && std::abs (passR[(size_t) stop]) < nothing) ++stop;
        if (stop - silentFrom > (int) (0.1 * captureRate) || (silentFrom > 0 && stop > silentFrom && passRemembered)) cut (passPpq (silentFrom), passPpq (stop));
        silentFrom = -1;
    }

    if (what == other)
    {
        if (runFrom < 0) runFrom = juce::jmax (0, from - (int) (0.1 * captureRate));
        runTo = from + n; calm = 0;
    }
    else if (runFrom >= 0)
    {
        calm += what == same ? 3 : 1;
        if (calm >= (runTo - runFrom > 12 * captureRate ? 4 : 15)) endRun();
    }
}

void MoltenProcessor::endRun()
{
    if (runFrom < 0) return;
    const int a = runFrom, b = juce::jmin ((int) passL.size(), runTo + (int) (0.12 * captureRate));
    runFrom = -1; calm = 0;
    if (b - a < (int) (0.2 * captureRate)) return;
    float peak = 0;
    for (int i = a; i < b; ++i) peak = juce::jmax (peak, std::abs (passL[(size_t) i]), std::abs (passR[(size_t) i]));
    if (peak < 0.008f) return;                                    // hiss, not a performance
    if (realign (a, b, linked)) return;
    const double mid = passPpq ((a + b) / 2);
    const Place* under = nullptr;
    for (auto& p : channelLane) if (p.start() <= mid && p.end() > mid) under = &p;
    if (under != nullptr && under->linked) { hearAgain (a, b); return; }
    if (linked && passRecording) return;                          // Live hands over the finished recording itself
    newTake (a, b);
}

void MoltenProcessor::endPass()
{
    if (! passOpen) return;
    if (silentFrom >= 0 && done - silentFrom > (int) (0.1 * captureRate)) cut (passPpq (silentFrom), passPpq (done));
    silentFrom = -1;
    endRun();
    passOpen = false;
    live = {};
    sendChangeMessage();
}

/** The same performance, only earlier or later than thought: monitoring adds delay that the finished clip does not have. */
bool MoltenProcessor::realign (int a, int b, bool onlyLinked)
{
    const int reach = (int) (0.26 * captureRate), len = juce::jmin (b - a, (int) (5 * captureRate));
    // the liveliest few seconds
    int best = a; double most = -1;
    for (int s = a; s + len <= b; s += juce::jmax (1, len / 4)) { double e = 0; for (int i = 0; i < len; i += 7) e += passL[(size_t) (s + i)] * passL[(size_t) (s + i)]; if (e > most) { most = e; best = s; } }
    std::vector<float> x; bool comparable = true;
    if (! expected (passPpq (best - reach), len + 2 * reach, x, comparable) || ! comparable) return false;
    std::vector<float> y ((size_t) len);
    for (int i = 0; i < len; ++i) y[(size_t) i] = 0.5f * (passL[(size_t) (best + i)] + passR[(size_t) (best + i)]);
    auto match = [&] (const std::vector<float>& p, const std::vector<float>& q, int off)
    {
        double xy = 0, xx = 1.0e-12, yy = 1.0e-12;
        for (size_t i = 0; i < p.size(); ++i) { const double u = p[i], v = q[(size_t) off + i]; xy += u * v; xx += u * u; yy += v * v; }
        return xy / std::sqrt (xx * yy);
    };
    const int k = 6;
    auto thin = [&] (const std::vector<float>& v) { std::vector<float> t (v.size() / k); for (size_t i = 0; i < t.size(); ++i) { float s = 0; for (int j = 0; j < k; ++j) s += v[i * k + (size_t) j]; t[i] = s / k; } return t; };
    const auto tx = thin (x), ty = thin (y);
    double top = -1; int at = 0;
    for (int o = 0; o + (int) ty.size() <= (int) tx.size(); ++o) if (const double m = match (ty, tx, o); m > top) { top = m; at = o; }
    if (top < 0.6) return false;
    const int mid = at * k; top = -1;
    for (int o = juce::jmax (0, mid - k); o <= juce::jmin (2 * reach, mid + k); ++o) if (const double m = match (y, x, o); m > top) { top = m; at = o; }
    const int lag = reach - at;                                   // samples the sound arrives later than expected
    if (top < 0.93 || std::abs (lag) <= 3) return false;
    const double move = lag * passBpm / 60.0 / captureRate, p0 = passPpq (a), p1 = passPpq (b);
    for (auto& p : channelLane)
        if (p.start() < p1 && p.end() > p0 && (! onlyLinked || p.linked))
        {
            // a linked window stays where Live says; only its sound moves inside
            if (p.linked) { for (auto& q : p.pins) q.first -= move * 60.0 / passBpm; nudges[p.key] += -move * 60.0 / passBpm; }
            else for (auto& q : p.pins) q.second += move;
        }
    changed();
    return true;
}

/** Something before Molten on the track (level, an EQ) makes the clip sound different from its file. */
void MoltenProcessor::hearAgain (int a, int b)
{
    for (auto& p : channelLane)
    {
        if (! p.linked) continue;
        const int from = juce::jmax (a, (int) ((p.start() - passStart) * 60 / passBpm * captureRate) - (int) passGone + 1), to = juce::jmin (b, (int) ((p.end() - passStart) * 60 / passBpm * captureRate) - (int) passGone);
        auto it = sources.find (p.key);
        if (to - from < 4000 || it == sources.end() || it->second->voice == nullptr) continue;
        auto& s = *it->second;
        if (std::abs (s.voice->rate - captureRate) > 0.5) continue;
        const long at = std::lround (p.secAt (passPpq (from)) * captureRate);
        const auto& was = *s.voice;
        double xy = 0, xx = 1.0e-9, yy = 1.0e-9;
        for (int i = 0; i < to - from; ++i)
        {
            if (at + i < 0 || at + i >= (long) was.left.size()) continue;
            const double u = passL[(size_t) (from + i)], v = was.left[(size_t) (at + i)]; xy += u * v; xx += u * u; yy += v * v;
        }
        if (xy / std::sqrt (xx * yy) < 0.4) continue;
        auto now = std::make_shared<Voice> (was);
        bool wide = ! now->right.empty();
        if (! wide) for (int i = from; i < to; i += 5) if (std::abs (passL[(size_t) i] - passR[(size_t) i]) > 1.0e-4f) wide = true;
        if (wide && now->right.empty()) now->right = now->left;
        const int fade = 220;
        for (int i = 0; i < to - from; ++i)
        {
            const long k = at + i;
            if (k < 0 || k >= (long) now->left.size()) continue;
            const float w = juce::jmin (1.0f, (float) (juce::jmin (i, to - from - 1 - i) + 1) / fade);
            now->left[(size_t) k] += w * (passL[(size_t) (from + i)] - now->left[(size_t) k]);
            if (wide) now->right[(size_t) k] += w * (passR[(size_t) (from + i)] - now->right[(size_t) k]);
        }
        s.voice = now;
    }
    changed();
}

void MoltenProcessor::newTake (int a, int b)
{
    Place p;
    p.key = "take:" + juce::Uuid().toString();
    p.pins = { { 0.0, passPpq (a) }, { (b - a) / captureRate, passPpq (b) } };
    auto s = std::make_shared<Source>();
    s->key = p.key; s->name = he ("הקלטה"); s->loading = true;
    sources[p.key] = s;
    std::vector<float> l (passL.begin() + a, passL.begin() + b), r (passR.begin() + a, passR.begin() + b);
    const auto dir = home().getChildFile ("Takes");
    if (dir.createDirectory()) s->file = dir.getNonexistentChildFile ("Take " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"), ".wav");
    waiting[p.key] = channelLane;
    insert (p);
    load (p.key, s->file, std::move (l), std::move (r), captureRate);
}

void MoltenProcessor::cut (double a, double b)
{
    if (b <= a) return;
    bool hit = false;
    for (auto& p : channelLane) if (p.start() < b && p.end() > a) hit = true;
    if (! hit) return;
    if (passOpen && ! passRemembered) { remember(); passRemembered = true; }
    std::vector<Place> next;
    for (auto& p : channelLane)
    {
        if (p.start() >= b || p.end() <= a) { next.push_back (p); continue; }
        if (a - p.start() > 0.02) next.push_back (p.part (p.start(), a));
        if (p.end() - b > 0.02) next.push_back (p.part (b, p.end()));
    }
    channelLane = std::move (next);
    changed();
}

void MoltenProcessor::insert (const Place& p)
{
    cut (p.start(), p.end());
    channelLane.push_back (p);
    std::sort (channelLane.begin(), channelLane.end(), [] (auto& x, auto& y) { return x.start() < y.start(); });
    changed();
}

// ================================================================ listening in the background

static bool readSound (const juce::File& f, std::vector<float>& l, std::vector<float>& r, double& rate)
{
    juce::AudioFormatManager m;
    m.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> in (m.createReaderFor (f));
    if (in == nullptr || in->lengthInSamples < 64 || in->sampleRate < 8000) return false;
    const int n = (int) juce::jmin<juce::int64> (in->lengthInSamples, (juce::int64) (in->sampleRate * 60 * 30));
    juce::AudioBuffer<float> b (2, n);
    if (! in->read (&b, 0, n, 0, true, true)) return false;
    l.assign (b.getReadPointer (0), b.getReadPointer (0) + n);
    if (in->numChannels > 1) r.assign (b.getReadPointer (1), b.getReadPointer (1) + n);
    rate = in->sampleRate;
    return true;
}

static bool writeSound (const juce::File& f, const std::vector<float>& l, const std::vector<float>& r, double rate)
{
    std::unique_ptr<juce::OutputStream> out (f.createOutputStream());
    if (out == nullptr) return false;
    const bool wide = r.size() == l.size() && r != l;
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (wide ? 2 : 1).withBitsPerSample (24));
    if (w == nullptr) return false;
    const float* d[] { l.data(), wide ? r.data() : l.data() };
    return w->writeFromFloatArrays (d, wide ? 2 : 1, (int) l.size());
}

void MoltenProcessor::load (const juce::String& key, const juce::File& file, std::vector<float> l, std::vector<float> r, double rate)
{
    ++jobs;
    pool.addJob ([this, key, file, l = std::move (l), r = std::move (r), rate]() mutable
    {
        Heard h; h.key = key;
        bool ok = true;
        if (l.empty()) ok = readSound (file, l, r, rate);
        else if (file != juce::File()) writeSound (file, l, r, rate);
        if (ok)
        {
            h.voice = listen (std::move (l), std::move (r), rate);
            h.notes = findNotes (*h.voice);
            const auto& x = h.voice->left; const int step = juce::jmax (1, (int) (h.voice->rate * Voice::hop));
            for (size_t i = 0; i < x.size(); i += (size_t) step) { float p = 0; for (size_t k = i; k < juce::jmin (x.size(), i + (size_t) step); ++k) p = juce::jmax (p, std::abs (x[k])); h.peaks.push_back (p); }
            if (key.startsWith ("file:"))
            {
                std::vector<float> mono = x;
                if (! h.voice->right.empty()) for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (mono[i] + h.voice->right[i]);
                h.song = h.voice->clarity > 0.72f && h.notes.size() > 5 ? keyFromNotes (h.notes) : keyFromSound (mono, h.voice->rate);
                h.hasSong = true;
            }
        }
        { const juce::ScopedLock sl (arrivalsLock); arrivals.push_back (std::move (h)); }
        --jobs;
    });
}

static const char* rootNames[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

void MoltenProcessor::arrived (Heard h)
{
    auto it = sources.find (h.key);
    if (it == sources.end()) return;
    auto& s = *it->second;
    s.loading = false;
    if (h.voice == nullptr) { s.missing = true; if (h.key.startsWith ("file:")) message = he ("לא הצלחתי לקרוא את הקובץ הזה. WAV, AIFF, FLAC ו־MP3 עובדים."); sendChangeMessage(); return; }
    s.missing = false; s.voice = h.voice; s.peaks = std::move (h.peaks);
    const bool knownAlready = s.noted;
    if (! s.noted)
        for (auto& f : h.notes) { Note n; n.id = nextId++; n.a = f.a; n.b = f.b; n.centre = f.centre; s.notes.push_back (n); }
    s.noted = true;
    if (auto w = waiting.find (h.key); w != waiting.end())
    {
        for (auto& p : channelLane) if (p.key == h.key) adopt (s, p, w->second);
        waiting.erase (w);
    }
    if (h.key.startsWith ("file:") && h.key == fileKey)
    {
        fileLane.clear();
        Place p; p.key = h.key; p.pins = { { 0.0, 0.0 }, { s.voice->seconds(), s.voice->seconds() * 2.0 } };
        fileLane.push_back (p);
        if (h.hasSong && ! knownAlready)
        {
            setScale (h.song.best, true);
            message = he ("הסולם של ״") + s.name + he ("״: ") + rootNames[h.song.best.root] + " " + scaleKinds[h.song.best.kind].name + he (". מעכשיו גם הכוונון של הערוץ עובד לפיו.");
            if (s.voice->clarity < 0.55f) message << he (" בקובץ מנגנים כמה כלים יחד, אז את הצלילים שבו עדיף לא לערוך.");
        }
    }
    else if (scaleIsAuto()) findScale();
    changed();
}

void MoltenProcessor::adopt (Source& fresh, const Place& where, const std::vector<Place>& old)
{
    for (auto& p : old)
    {
        const auto* s = source (p.key);
        if (s == nullptr || p.key == fresh.key || p.end() < where.start() || p.start() > where.end()) continue;
        for (auto& o : s->notes)
        {
            if (o.plain() || ! p.covers (o)) continue;
            const double at = p.ppqAt (o.a), beat = lastBpm / 60.0;
            Note* best = nullptr; double d = 0.15 * beat;
            for (auto& n : fresh.notes) if (std::abs (n.centre - o.centre) < 0.8f && std::abs (where.ppqAt (n.a) - at) < d) { d = std::abs (where.ppqAt (n.a) - at); best = &n; }
            if (best == nullptr) continue;
            const Note keepIt = *best;
            *best = o; best->id = keepIt.id; best->a = keepIt.a; best->b = keepIt.b; best->centre = keepIt.centre;
            if (o.byHand) best->shift = o.centre + o.shift - keepIt.centre;
        }
    }
}

// ================================================================ news from Live

void MoltenProcessor::hearLive (const juce::String& text)
{
    const auto news = readLive (text, myId);
    if (! news.valid) return;
    if (linked != news.mine) { linked = news.mine; if (! linked) liveText = {}; sendChangeMessage(); }
    if (! linked) return;
    const double tempo = lastBpm;
    if (news.text == liveText && std::abs (tempo - seenBpm) < 0.001) return;
    const bool first = liveText.isEmpty() && coverage.empty();
    liveText = news.text.isEmpty() ? juce::String (" ") : news.text; seenBpm = tempo;

    std::vector<Place> fresh; std::vector<std::pair<double, double>> cover;
    for (auto& c : news.clips)
    {
        if (c.muted) continue;
        cover.push_back ({ c.start, c.end });
        if (c.busy || c.pitched || c.path.isEmpty()) continue;
        for (auto& p : c.places (tempo))
        {
            if (auto n = nudges.find (p.key); n != nudges.end()) for (auto& q : p.pins) q.first += n->second;
            fresh.push_back (p);
        }
    }
    const auto old = channelLane;
    std::vector<Place> next;
    auto remove = [] (std::vector<Place>& list, double a, double b)
    {
        std::vector<Place> r;
        for (auto& p : list)
        {
            if (p.start() >= b || p.end() <= a) { r.push_back (p); continue; }
            if (a - p.start() > 0.02) r.push_back (p.part (p.start(), a));
            if (p.end() - b > 0.02) r.push_back (p.part (b, p.end()));
        }
        list = std::move (r);
    };
    for (auto& p : old) if (! p.linked) next.push_back (p);
    for (auto& p : fresh) remove (next, p.start(), p.end());
    // where a clip used to be and is no longer, nothing stays behind
    if (first && ! cover.empty() && ! next.empty()) coverage = { { -1.0e6, 1.0e6 } };
    for (auto& c : coverage)
    {
        std::vector<std::pair<double, double>> gone { c };
        for (auto& k : cover)
        {
            std::vector<std::pair<double, double>> rest;
            for (auto& g : gone)
            {
                if (k.first >= g.second || k.second <= g.first) { rest.push_back (g); continue; }
                if (k.first > g.first) rest.push_back ({ g.first, k.first });
                if (k.second < g.second) rest.push_back ({ k.second, g.second });
            }
            gone = std::move (rest);
        }
        for (auto& g : gone) remove (next, g.first, g.second);
    }
    coverage = std::move (cover);
    std::set<juce::String> known;
    for (auto& p : old) known.insert (p.key);
    for (auto& p : fresh)
    {
        auto& s = sources[p.key];
        if (s == nullptr)
        {
            s = std::make_shared<Source>();
            s->key = p.key; s->file = juce::File::isAbsolutePath (p.key) ? juce::File (p.key) : juce::File(); s->name = s->file.getFileNameWithoutExtension();
            waiting[p.key] = old;
            if (s->file.existsAsFile()) { s->loading = true; load (p.key, s->file, {}, {}, 0); }
            else s->missing = true;
        }
        else if (known.count (p.key) == 0 && s->voice != nullptr) adopt (*s, p, old);
        next.push_back (p);
    }
    channelLane = std::move (next);
    std::sort (channelLane.begin(), channelLane.end(), [] (auto& x, auto& y) { return x.start() < y.start(); });
    changed();
}

// ================================================================ notes

Note* MoltenProcessor::find (int id, Source** where)
{
    for (auto& p : lane())
        if (auto it = sources.find (p.key); it != sources.end())
            for (auto& n : it->second->notes) if (n.id == id) { if (where != nullptr) *where = it->second.get(); return &n; }
    return nullptr;
}

Scale MoltenProcessor::scale() const { return { juce::jlimit (0, 11, (int) std::lround (value ("root"))), juce::jlimit (0, numScaleKinds - 1, (int) std::lround (value ("kind"))) }; }

void MoltenProcessor::setScale (Scale s, bool byUser)
{
    auto set = [&] (const char* id, float v) { auto* p = params.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    set ("root", (float) s.root); set ("kind", (float) s.kind);
    if (byUser) set ("auto", 0);
    changed();
}

void MoltenProcessor::findScale()
{
    std::vector<FoundNote> all;
    for (auto& p : lane()) if (auto* s = source (p.key)) for (auto& n : s->notes) if (p.covers (n)) all.push_back ({ n.a, n.b, n.centre });
    if (all.size() < 5) return;
    setScale (keyFromNotes (all).best, false);
}

float MoltenProcessor::landing (const Place&, const Note& n) const
{
    if (n.byHand) return n.centre + n.shift;
    const float t = value ("tune");
    return t <= 0 ? n.centre : n.centre + t * (nearestInScale (scale(), n.centre) - n.centre);
}

static const double gridSteps[] { 1.0, 0.5, 0.25, 1.0 / 3.0, 1.0 / 6.0 };

TimeMap MoltenProcessor::timeMap (const Place& place, const Source& s) const
{
    struct Edge { double a, b, x, y; bool moved; };
    std::vector<Edge> e;
    const double q = value ("quant"), grid = gridSteps[juce::jlimit (0, 4, (int) std::lround (value ("grid")))];
    for (auto& n : s.notes)
    {
        Edge k { n.a, n.b, n.a, n.b, false };
        if (n.timed) { k.x += n.da; k.y += n.db; k.moved = true; }
        else if (q > 0 && ! fileView && place.covers (n))
        {
            const double at = place.ppqAt (n.a), to = std::round (at / grid) * grid;
            const double d = q * (place.secAt (to) - n.a);
            if (std::abs (d) > 0.002) { k.x += d; k.y += d; k.moved = true; }
        }
        e.push_back (k);
    }
    TimeMap m;
    auto put = [&] (double from, double to)
    {
        if (! m.points.empty())
        {
            if (from <= m.points.back().first + 1.0e-6) return;
            to = juce::jmax (to, m.points.back().second + juce::jmin (0.012, (from - m.points.back().first) * 0.2));
        }
        m.points.push_back ({ from, to });
    };
    put (juce::jmin (0.0, e.empty() ? 0.0 : e.front().a - 0.3), juce::jmin (0.0, e.empty() ? 0.0 : e.front().a - 0.3));
    for (size_t i = 0; i < e.size(); ++i)
    {
        auto& k = e[i];
        const bool joined = i > 0 && k.a - e[i - 1].b < 0.012;
        if (joined)       // notes that touch share an edge; the one that was moved decides
        {
            const double u = e[i - 1].y - e[i - 1].b, v = k.x - k.a;
            put (k.a, k.a + (std::abs (v) >= std::abs (u) ? v : u));
        }
        else
        {
            const double before = i > 0 ? e[i - 1].b : m.points.front().first;
            if (i > 0) put (e[i - 1].b, e[i - 1].y);
            if (k.a - before > 0.5)     // long silences do not stretch
            {
                if (i > 0 && e[i - 1].y < before + 0.22) put (before + 0.25, before + 0.25);
                if (k.x > k.a - 0.22) put (k.a - 0.25, k.a - 0.25);
            }
            put (k.a, k.x);
        }
    }
    if (! e.empty()) { put (e.back().b, e.back().y); const double z = juce::jmax (e.back().b, e.back().y) + 0.25; put (z, z); }
    const double total = s.voice != nullptr ? s.voice->seconds() + 0.5 : 1.0e5;
    put (total, total);
    return m;
}

std::pair<double, double> MoltenProcessor::timing (const Place& p, const Note& n) const
{
    if (value ("quant") <= 0)
    {
        bool any = false;
        if (auto* s = source (p.key)) for (auto& k : s->notes) any = any || k.timed;
        if (! any) return { p.ppqAt (n.a), p.ppqAt (n.b) };
    }
    const auto m = timeMap (p, *source (p.key));
    return { p.ppqAt (m.to (n.a)), p.ppqAt (m.to (n.b)) };
}

bool MoltenProcessor::touched (const Place& p, const Note& n) const
{
    return ! n.plain() || std::abs (landing (p, n) - n.centre) > 0.004f || value ("steady") > 0.004f;
}

MoltenProcessor::Snapshot MoltenProcessor::snapshot() const
{
    Snapshot s;
    for (auto& [k, v] : sources) s.notes[k] = v->notes;
    s.lane = channelLane;
    return s;
}

void MoltenProcessor::remember()
{
    history.push_back (snapshot());
    if (history.size() > 80) history.erase (history.begin());
}

void MoltenProcessor::edit (const std::function<void()>& f, bool undoable)
{
    const juce::ScopedLock sl (model);
    if (undoable) remember();
    f();
    changed();
}

void MoltenProcessor::undo()
{
    if (history.empty()) return;
    const juce::ScopedLock sl (model);
    auto s = std::move (history.back());
    history.pop_back();
    for (auto& [k, v] : s.notes) if (auto it = sources.find (k); it != sources.end() && (! v.empty() || ! it->second->noted)) it->second->notes = v;
    if (! linked) channelLane = s.lane;
    changed();
}

int MoltenProcessor::split (int id, double sec)
{
    Source* s = nullptr;
    Note* n = find (id, &s);
    if (n == nullptr || s->voice == nullptr || sec < n->a + 0.04 || sec > n->b - 0.04) return -1;
    remember();
    const juce::ScopedLock sl (model);
    Note second = *n;
    second.id = nextId++; second.a = sec; n->b = sec;
    const float aim = n->centre + n->shift;
    n->centre = centreOf (*s->voice, n->a, n->b); second.centre = centreOf (*s->voice, second.a, second.b);
    if (n->byHand) { second.shift = n->shift; juce::ignoreUnused (aim); }
    if (n->timed) { const double cutTo = n->da + (n->db - n->da) * (sec - n->a) / juce::jmax (0.01, second.b - n->a); second.da = cutTo; n->db = cutTo; }
    const int fresh = second.id;
    s->notes.insert (s->notes.begin() + (n - s->notes.data()) + 1, second);
    changed();
    return fresh;
}

bool MoltenProcessor::join (int id)
{
    Source* s = nullptr;
    Note* n = find (id, &s);
    if (n == nullptr || s->voice == nullptr) return false;
    const size_t i = (size_t) (n - s->notes.data());
    if (i + 1 >= s->notes.size() || s->notes[i + 1].a - n->b > 0.08) return false;
    remember();
    const juce::ScopedLock sl (model);
    n->b = s->notes[i + 1].b; n->db = s->notes[i + 1].db; n->timed = n->timed || s->notes[i + 1].timed;
    n->centre = centreOf (*s->voice, n->a, n->b);
    s->notes.erase (s->notes.begin() + (long) i + 1);
    changed();
    return true;
}

void MoltenProcessor::changed (bool sound)
{
    if (sound) stale = true;
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    sendChangeMessage();
}

// ================================================================ from notes to sound

std::vector<Island> MoltenProcessor::plan (const std::vector<Place>& places, double rate, double tempo, bool now)
{
    std::vector<Island> out;
    bool missing = false;
    const float steady = value ("steady");
    for (auto& place : places)
    {
        const auto* s = source (place.key);
        if (s == nullptr || s->voice == nullptr || s->notes.empty()) continue;
        const auto map = timeMap (place, *s);
        std::vector<Shape> shapes;
        std::vector<bool> on;
        for (auto& n : s->notes)
        {
            Shape k;
            k.a = n.a; k.b = n.b; k.centre = n.centre; k.shift = landing (place, n) - n.centre;
            if (std::abs (k.shift) < 0.002f) k.shift = 0;
            k.drift = (1 - steady) * (1 - n.straight); k.vibrato = n.vibrato; k.formant = n.formant;
            k.gain = n.mute ? 0.0f : juce::Decibels::decibelsToGain (n.gain);
            on.push_back (k.shift != 0 || k.drift != 1 || k.vibrato != 1 || k.formant != 0 || k.gain != 1 || std::abs (map.to (n.a) - n.a) > 1.0e-5 || std::abs (map.to (n.b) - n.b) > 1.0e-5);
            shapes.push_back (k);
        }
        const double w0 = place.pins.front().first, w1 = place.pins.back().first;
        const double first = place.start();
        bool native = true;
        for (auto& p : place.pins) if (std::abs ((p.second - first) * 60.0 / tempo - (p.first - w0)) > 0.002) native = false;
        for (size_t i = 0; i < shapes.size();)
        {
            if (! on[i]) { ++i; continue; }
            auto lowOf = [&] (size_t k) { return k > 0 && shapes[k].a - shapes[k - 1].b <= 0.5 ? shapes[k - 1].b - 0.08 : shapes[k].a - 0.3; };
            auto highOf = [&] (size_t k) { return k + 1 < shapes.size() && shapes[k + 1].a - shapes[k].b <= 0.5 ? shapes[k + 1].a + 0.08 : juce::jmax (shapes[k].b, map.to (shapes[k].b)) + 0.3; };
            size_t j = i;
            double hi = highOf (i);
            const double lo = lowOf (i);
            for (size_t k = i + 1; k < shapes.size() && (shapes[k].a < hi || (on[k] && lowOf (k) < hi)); ++k) if (on[k]) { hi = juce::jmax (hi, highOf (k)); j = k; }
            double d0 = juce::jmax (map.to (lo), w0, 0.0), d1 = juce::jmin (map.to (hi), w1, s->voice->seconds());
            const bool cutIn = d0 > map.to (lo) + 1.0e-9, cutOut = d1 < map.to (hi) - 1.0e-9;
            i = j + 1;
            d0 = std::ceil (d0 * s->voice->rate - 1.0e-6) / s->voice->rate;
            if (d1 - d0 < 0.01) continue;
            const double q0 = place.ppqAt (d0), beat = 60.0 / tempo;
            TimeMap whole;
            if (native) { for (auto& p : map.points) whole.points.push_back ({ p.first, p.second - d0 }); }
            else
            {
                std::vector<double> at;       // moments in the edited recording
                for (auto& p : map.points) if (p.second > d0 - 2 && p.second < d1 + 2) at.push_back (p.second);
                for (auto& p : place.pins) at.push_back (p.first);
                at.push_back (d0 - 1); at.push_back (d1 + 1);
                std::sort (at.begin(), at.end());
                for (double d : at) { const double f = map.from (d); if (whole.points.empty() || f > whole.points.back().first + 1.0e-7) whole.points.push_back ({ f, (place.ppqAt (d) - q0) * beat }); }
            }
            const double secs = native ? d1 - d0 : (place.ppqAt (d1) - q0) * beat;
            const int length = (int) (secs * rate);
            std::vector<Shape> mine;
            for (auto& k : shapes) if (k.b > lo - 0.5 && k.a < hi + 0.5) mine.push_back (k);
            // the same request always has the same name
            juce::MemoryOutputStream m;
            m.writeInt64 ((juce::int64) (juce::pointer_sized_int) s->voice.get()); m.writeDouble (rate); m.writeInt (length);
            for (auto& k : mine) { m.writeDouble (k.a); m.writeDouble (k.b); for (float f : { k.centre, k.shift, k.drift, k.vibrato, k.formant, k.gain }) m.writeFloat (f); }
            for (auto& p : whole.points) if (p.first > lo - 1 && p.first < hi + 1) { m.writeDouble (p.first); m.writeDouble (p.second); }
            juce::uint64 h1 = 1469598103934665603ull, h2 = 88172645463325252ull;
            for (size_t b = 0; b < m.getDataSize(); ++b) { const auto v = (juce::uint64) static_cast<const juce::uint8*> (m.getData())[b]; h1 = (h1 ^ v) * 1099511628211ull; h2 = (h2 + v) * 6364136223846793005ull + 1442695040888963407ull; }
            const auto name = juce::String::toHexString ((juce::int64) h1) + juce::String::toHexString ((juce::int64) h2);

            Island isl;
            isl.ppq = q0; isl.length = length;
            isl.fadeIn = (int) ((cutIn ? 0.003 : 0.02) * rate); isl.fadeOut = (int) ((cutOut ? 0.003 : 0.02) * rate);
            if (auto it = rendered.find (name); it != rendered.end()) isl.sound = it->second;
            else if (now) isl.sound = rendered[name] = std::make_shared<const Rendered> (sing (*s->voice, mine, whole, 0, length, rate));
            else
            {
                missing = true;
                if (asked.insert (name).second)
                {
                    ++jobs;
                    pool.addJob ([this, name, voice = s->voice, mine, whole, length, rate]
                    {
                        auto r = std::make_shared<const Rendered> (sing (*voice, mine, whole, 0, length, rate));
                        { const juce::ScopedLock sl (arrivalsLock); freshSounds.push_back ({ name, r }); }
                        --jobs;
                    });
                }
                continue;
            }
            out.push_back (std::move (isl));
        }
    }
    if (missing) out.push_back ({ 0, -1, nullptr, 1, 1 });      // not all here yet
    return out;
}

void MoltenProcessor::build()
{
    if (! asked.empty()) return;                                  // one round at a time; the newest wish comes next
    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    auto reel = std::make_shared<Tape>();
    for (auto& p : lane()) if (auto* s = source (p.key); s != nullptr && s->voice != nullptr) reel->pieces.push_back ({ p, s->voice });
    auto a = std::make_shared<MoltenPlan>(), b = std::make_shared<MoltenPlan>();
    const bool view = fileView;
    fileView = false; a->islands = plan (channelLane, sr, lastBpm, false);
    fileView = true;  b->islands = plan (fileLane, sr, 120.0, false);
    fileView = view;
    auto whole = [] (const MoltenPlan& p) { return p.islands.empty() || p.islands.back().length >= 0; };
    if (! whole (*a) || ! whole (*b)) return;
    std::shared_ptr<const MoltenPlan> x = a, y = b; std::shared_ptr<const Tape> t = reel;
    keep.push_back (x); keep.push_back (y); keep.push_back (t);
    for (auto& i : a->islands) keep.push_back (i.sound);
    {
        const juce::SpinLock::ScopedLockType sl (planLock);
        channelPlan.swap (x); filePlan.swap (y); tape.swap (t);
    }
    seenBpm = lastBpm;
    stale = false;
    keep.erase (std::remove_if (keep.begin(), keep.end(), [] (auto& p) { return p.use_count() == 1; }), keep.end());
    if (rendered.size() > 400)
        for (auto it = rendered.begin(); it != rendered.end();) it = it->second.use_count() == 1 ? rendered.erase (it) : std::next (it);
    sendChangeMessage();
}

void MoltenProcessor::pump()
{
    const juce::ScopedLock sl (model);
    // Live needs my number to know which track I am on
    if (auto* p = params.getParameter ("link")) { const float v = (float) myId / 4095.0f; if (std::abs (p->getValue() - v) > 1.0e-5f) p->setValueNotifyingHost (v); }
    if (++ticks % 3 == 0)
    {
        const auto f = linkFile(); const auto stamp = f.getLastModificationTime(), now = juce::Time::getCurrentTime();
        if (stamp != liveStamp) { liveStamp = stamp; liveSeen = now; if ((now - stamp).inSeconds() < 20) hearLive (f.loadFileAsString()); }
        else if (linked && (now - liveSeen).inSeconds() > 8 && liveSeen != juce::Time()) { linked = false; liveText = {}; sendChangeMessage(); }
        else if (linked && std::abs (lastBpm - seenBpm) > 0.001) hearLive (f.loadFileAsString());
    }
    if (ticks % 30 == 0)
        for (auto& [k, s] : sources) if (s->missing && ! s->loading && s->file.existsAsFile()) { s->missing = false; s->loading = true; load (k, s->file, {}, {}, 0); }
    drain();
    std::vector<Heard> h; std::vector<std::pair<juce::String, std::shared_ptr<const Rendered>>> f;
    { const juce::ScopedLock al (arrivalsLock); h.swap (arrivals); f.swap (freshSounds); }
    for (auto& k : h) arrived (std::move (k));
    for (auto& k : f) { rendered[k.first] = k.second; asked.erase (k.first); }
    const float is[8] { value ("tune"), value ("steady"), value ("quant"), value ("grid"), value ("root"), value ("kind"), std::abs (lastBpm - seenBpm) > 0.001 ? (float) lastBpm.load() : seen[6], 0 };
    if (std::memcmp (is, seen, sizeof (is)) != 0) { std::memcpy (seen, is, sizeof (is)); stale = true; sendChangeMessage(); }
    if (stale) build();
}

void MoltenProcessor::settle()
{
    for (int i = 0; i < 6000; ++i)
    {
        pump();
        bool pending = jobs > 0 || stale;
        { const juce::ScopedLock al (arrivalsLock); pending = pending || ! arrivals.empty() || ! freshSounds.empty(); }
        if (! pending) return;
        juce::Thread::sleep (5);
    }
}

// ================================================================ files

void MoltenProcessor::showFile (bool on)
{
    if (on && fileKey.isEmpty()) return;
    previewing = false; fileView = on; changed();
}

void MoltenProcessor::openFile (const juce::File& f)
{
    const juce::ScopedLock sl (model);
    closeFile();
    fileKey = "file:" + f.getFullPathName();
    auto s = std::make_shared<Source>();
    s->key = fileKey; s->file = f; s->name = f.getFileNameWithoutExtension(); s->loading = true;
    sources[fileKey] = s;
    fileView = true;
    message = he ("מקשיב לקובץ ומחפש את הסולם שלו…");
    load (fileKey, f, {}, {}, 0);
    changed();
}

void MoltenProcessor::closeFile()
{
    previewing = false; fileView = false;
    if (fileKey.isNotEmpty()) sources.erase (fileKey);
    fileKey = {}; fileLane.clear(); message = {};
    changed();
}

juce::String MoltenProcessor::fileName() const { auto* s = source (fileKey); return s != nullptr ? s->name : juce::String(); }

juce::File MoltenProcessor::exportFile()
{
    const juce::ScopedLock sl (model);
    const auto* s = source (fileKey);
    if (s == nullptr || s->voice == nullptr) return {};
    const auto& v = *s->voice;
    juce::AudioBuffer<float> b (2, (int) v.left.size());
    b.copyFrom (0, 0, v.left.data(), (int) v.left.size());
    b.copyFrom (1, 0, (v.right.empty() ? v.left : v.right).data(), (int) v.left.size());
    MoltenPlan p;
    const bool view = fileView;
    fileView = true; p.islands = plan (fileLane, v.rate, 120.0, true); fileView = view;
    apply (b, p, 0, v.rate * 0.5);
    const auto dir = home();
    if (! dir.createDirectory()) return {};
    const auto f = dir.getNonexistentChildFile (s->name + " - Molten", ".wav");
    return writeSound (f, { b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples() }, { b.getReadPointer (1), b.getReadPointer (1) + b.getNumSamples() }, v.rate) ? f : juce::File();
}

// ================================================================ saving with the Live set

static juce::ValueTree toTree (const Place& p)
{
    juce::MemoryOutputStream m;
    for (auto& q : p.pins) { m.writeDouble (q.first); m.writeDouble (q.second); }
    return { "place", { { "key", p.key }, { "linked", p.linked }, { "pins", juce::var (m.getData(), m.getDataSize()) } } };
}

void MoltenProcessor::getStateInformation (juce::MemoryBlock& out)
{
    const juce::ScopedLock sl (model);
    juce::ValueTree root ("Molten");
    root.setProperty ("version", 1, nullptr); root.setProperty ("file", fileKey, nullptr); root.setProperty ("view", fileView, nullptr);
    root.appendChild (params.copyState(), nullptr);
    juce::ValueTree l ("lane"), all ("sources");
    std::set<juce::String> used { fileKey };
    for (auto& p : channelLane) { l.appendChild (toTree (p), nullptr); used.insert (p.key); }
    for (auto& [k, s] : sources)
    {
        bool worked = false;
        for (auto& n : s->notes) worked = worked || ! n.plain();
        if (used.count (k) == 0 && ! worked) continue;
        juce::MemoryOutputStream m;
        for (auto& n : s->notes)
        {
            m.writeDouble (n.a); m.writeDouble (n.b); m.writeDouble (n.da); m.writeDouble (n.db);
            for (float f : { n.centre, n.shift, n.straight, n.vibrato, n.formant, n.gain }) m.writeFloat (f);
            m.writeInt ((n.byHand ? 1 : 0) | (n.mute ? 2 : 0) | (n.timed ? 4 : 0));
        }
        juce::ValueTree t ("s", { { "key", k }, { "name", s->name }, { "file", s->file.getFullPathName() }, { "noted", s->noted }, { "notes", juce::var (m.getData(), m.getDataSize()) } });
        if (auto n = nudges.find (k); n != nudges.end()) t.setProperty ("nudge", n->second, nullptr);
        all.appendChild (t, nullptr);
    }
    root.appendChild (l, nullptr); root.appendChild (all, nullptr);
    juce::MemoryOutputStream m (out, false);
    juce::GZIPCompressorOutputStream z (m);
    root.writeToStream (z);
}

void MoltenProcessor::setStateInformation (const void* data, int size)
{
    juce::MemoryInputStream in (data, (size_t) size, false);
    juce::GZIPDecompressorInputStream z (in);
    const auto root = juce::ValueTree::readFromStream (z);
    if (! root.hasType ("Molten")) return;
    const juce::ScopedLock sl (model);
    previewing = false;
    if (auto p = root.getChildWithName ("params"); p.isValid()) params.replaceState (p.createCopy());
    sources.clear(); channelLane.clear(); fileLane.clear(); history.clear(); waiting.clear(); nudges.clear(); coverage.clear(); liveText = {};
    fileKey = root["file"].toString(); fileView = root["view"];
    auto readBlock = [] (const juce::var& v) { return v.getBinaryData() != nullptr ? *v.getBinaryData() : juce::MemoryBlock(); };
    for (auto t : root.getChildWithName ("sources"))
    {
        auto s = std::make_shared<Source>();
        s->key = t["key"].toString(); s->name = t["name"].toString(); s->noted = t["noted"];
        const auto path = t["file"].toString();
        if (juce::File::isAbsolutePath (path)) s->file = juce::File (path);
        const auto b = readBlock (t["notes"]);
        juce::MemoryInputStream m (b, false);
        while (m.getNumBytesRemaining() >= 60)
        {
            Note n; n.id = nextId++;
            n.a = m.readDouble(); n.b = m.readDouble(); n.da = m.readDouble(); n.db = m.readDouble();
            for (float* f : { &n.centre, &n.shift, &n.straight, &n.vibrato, &n.formant, &n.gain }) *f = m.readFloat();
            const int f = m.readInt(); n.byHand = f & 1; n.mute = f & 2; n.timed = f & 4;
            if (std::isfinite (n.a) && std::isfinite (n.b) && n.b > n.a && std::isfinite (n.centre + n.shift + n.gain + n.formant + n.vibrato + n.straight)) s->notes.push_back (n);
        }
        if (t.hasProperty ("nudge")) nudges[s->key] = t["nudge"];
        if (s->file.existsAsFile()) { s->loading = true; load (s->key, s->file, {}, {}, 0); } else s->missing = true;
        sources[s->key] = s;
    }
    for (auto t : root.getChildWithName ("lane"))
    {
        Place p; p.key = t["key"].toString(); p.linked = t["linked"];
        const auto b = readBlock (t["pins"]);
        juce::MemoryInputStream m (b, false);
        while (m.getNumBytesRemaining() >= 16) { const double x = m.readDouble(), y = m.readDouble(); if (std::isfinite (x) && std::isfinite (y) && (p.pins.empty() || y > p.pins.back().second)) p.pins.push_back ({ x, y }); }
        if (p.pins.size() >= 2 && sources.count (p.key) > 0) channelLane.push_back (std::move (p));
    }
    if (fileKey.isNotEmpty() && sources.count (fileKey) == 0) { fileKey = {}; fileView = false; }
    changed();
}

juce::AudioProcessorEditor* MoltenProcessor::createEditor() { return new MoltenEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MoltenProcessor(); }
