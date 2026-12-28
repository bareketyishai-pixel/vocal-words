#include "ApseProcessor.h"
#include "ApseEditor.h"

static const char* partIds[numParts] { "", "octUp", "octDown", "thirdUp", "thirdDown", "fifthUp", "fifthDown" };

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    const auto ni = AudioParameterIntAttributes().withAutomatable (false); const auto nf = AudioParameterFloatAttributes().withAutomatable (false); const auto nb = AudioParameterBoolAttributes().withAutomatable (false);
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "kind", 1 }, "Choir", 0, numKinds - 1, 0, ni));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "count", 1 }, "Singers", 4, 32, 16, ni));
    for (int p = 1; p < numParts; ++p) l.add (std::make_unique<AudioParameterBool> (ParameterID { partIds[p], 1 }, partIds[p], false, nb));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "together", 1 }, "Together", NormalisableRange<float> (0, 1, 0.01f), 0.6f, nf));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "colour", 1 }, "Colour", NormalisableRange<float> (-1, 1, 0.01f), 0.0f, nf));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "root", 1 }, "Root", 0, 11, 9, ni));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "scale", 1 }, "Scale", 0, numScaleKinds - 1, 1, ni));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "autoScale", 1 }, "Find Scale", true, nb));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "room", 1 }, "Room", 0, 2, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "wet", 1 }, "Space", NormalisableRange<float> (0, 1, 0.01f), 0.35f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "lead", 1 }, "Your Voice", NormalisableRange<float> (0, 1, 0.01f), 0.0f));
    return l;
}

ApseProcessor::ApseProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())), params (*this, nullptr, "params", layout())
{
    wet = params.getRawParameterValue ("wet"); lead = params.getRawParameterValue ("lead"); room = params.getRawParameterValue ("room");
    startTimerHz (30);
}

ApseProcessor::~ApseProcessor() { stopTimer(); *stop = true; pool.removeAllJobs (true, 30000); }

juce::File ApseProcessor::home() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Apse"); }

bool ApseProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet();
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void ApseProcessor::prepareToPlay (double sr, int size)
{
    space.prepare (sr);
    dry.setSize (2, juce::jmax (4096, size)); send.setSize (2, juce::jmax (4096, size));
}

// ================================================================ heard inside the plug-in

static float wetGain (float w) { return 1.9f * w * w; }
static float leadGain (float l) { return l * 1.25f; }
static float choirGain (float l) { return 1.0f - 0.35f * l; }

static float between (const std::vector<float>& x, int i, float f)       // four-point interpolation
{
    if (f == 0) return i >= 0 && i < (int) x.size() ? x[(size_t) i] : 0.0f;
    auto X = [&] (int k) { return k >= 0 && k < (int) x.size() ? x[(size_t) k] : 0.0f; };
    const float a = X (i - 1), b = X (i), c = X (i + 1), d = X (i + 2);
    const float c1 = c - a / 3 - b / 2 - d / 6, c2 = (a + c) / 2 - b, c3 = (d - a) / 6 + (b - c) / 2;
    return ((c3 * f + c2) * f + c1) * f + b;
}

void ApseProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals quick;
    const int all = b.getNumSamples();
    if (all == 0 || b.getNumChannels() < 2) return;
    if (getTotalNumInputChannels() == 1) b.copyFrom (1, 0, b, 0, 0, all);
    if (auto* h = getPlayHead()) if (auto q = h->getPosition()) hostRolling = q->getIsPlaying();
    std::shared_ptr<const Show> s;
    { const juce::SpinLock::ScopedLockType sl (showLock); s = show; }
    space.set ((int) std::lround (room->load()));
    const float w = wetGain (*wet), l = leadGain (*lead), c = choirGain (*lead);
    for (int from = 0; from < all; from += dry.getNumSamples())
    {
        const int n = juce::jmin (dry.getNumSamples(), all - from);
        dry.clear (0, n); send.clear (0, n);
        if (s != nullptr)
        {
            if (const double q = wanted.exchange (-1); q >= 0) at = q * s->rate;
            if (s.get() != going) { going = s.get(); swap = last != nullptr && last != s && last->rate == s->rate ? 0.0f : 1.0f; }
            const double step = s->rate / getSampleRate();
            double p = at;
            const auto* old = swap < 1 ? last.get() : nullptr;
            for (int i = 0; i < n; ++i)
            {
                fade = juce::jlimit (0.0f, 1.0f, fade + (playing ? 1.0f : -1.0f) / 600.0f);
                wetNow += 0.002f * (w - wetNow); leadNow += 0.002f * (l - leadNow); choirNow += 0.002f * (c - choirNow);
                if (fade <= 0) continue;
                const int k = (int) p; const float f = step == 1.0 && p == k ? 0.0f : (float) (p - k);
                const float g = fade * s->norm * choirNow;
                float v[4] { g * between (s->left, k, f), g * between (s->right, k, f), g * between (s->sendLeft, k, f), g * between (s->sendRight, k, f) };
                if (old != nullptr && swap < 1)          // people changing places
                {
                    const float h = fade * old->norm * choirNow; const float o[4] { h * between (old->left, k, f), h * between (old->right, k, f), h * between (old->sendLeft, k, f), h * between (old->sendRight, k, f) };
                    for (int j = 0; j < 4; ++j) v[j] = o[j] + swap * (v[j] - o[j]);
                    swap = juce::jmin (1.0f, swap + 1.0f / 1500.0f);
                }
                dry.setSample (0, i, v[0] + fade * leadNow * between (s->leadLeft, k, f)); dry.setSample (1, i, v[1] + fade * leadNow * between (s->leadRight, k, f));
                send.setSample (0, i, v[2] * wetNow); send.setSample (1, i, v[3] * wetNow);
                p += step;
            }
            if (fade > 0) { at = p; if (p >= s->length()) { playing = false; at = 0; fade = 0; } }
        }
        space.add (send.getReadPointer (0), send.getReadPointer (1), dry.getWritePointer (0), dry.getWritePointer (1), n, 1.0f);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) b.addSample (ch, from + i, juce::jlimit (-1.0f, 1.0f, dry.getSample (ch, i)));
        if (swap >= 1 || s == nullptr) { last = s; if (s == nullptr) going = nullptr; }
    }
}

void ApseProcessor::play (bool on)
{
    if (on && master == nullptr) return;
    playing = on; sendChangeMessage();
}

// ================================================================ from one to many

Wishes ApseProcessor::wishes() const
{
    Wishes w;
    w.kind = (int) std::lround (value ("kind")); w.count = (int) std::lround (value ("count")); w.together = value ("together"); w.colour = value ("colour");
    for (int p = 1; p < numParts; ++p) w.parts[(size_t) p] = value (partIds[p]) > 0.5f;
    w.scale = { juce::jlimit (0, 11, (int) std::lround (value ("root"))), juce::jlimit (0, numScaleKinds - 1, (int) std::lround (value ("scale"))) };
    return w;
}

void ApseProcessor::setScale (Scale s, bool byUser)
{
    auto set = [&] (const char* id, float v) { auto* p = params.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    set ("root", (float) s.root); set ("scale", (float) s.kind); if (byUser) set ("autoScale", 0);
    sendChangeMessage();
}

void ApseProcessor::open (const juce::File& f, bool singWhenReady)
{
    const juce::ScopedLock sl (model);
    singNext = singWhenReady;
    playing = false; at = 0; ++round; *stop = true; stop = std::make_shared<std::atomic<bool>> (false);
    file = f; voice = nullptr; notes.clear(); peaks.clear(); songs.clear(); here.clear(); crowd.clear(); everBuilt = false; master = nullptr; savedFor = {};
    { std::shared_ptr<const Show> none; const juce::SpinLock::ScopedLockType l (showLock); show.swap (none); keep.push_back (none); }
    now = State::listening;
    const int mine = ++listenRound;
    ++jobs;
    pool.addJob ([this, f, mine]
    {
        Heard h; h.round = mine;
        juce::AudioFormatManager m; m.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> in (m.createReaderFor (f));
        if (in != nullptr && in->lengthInSamples > 2000 && in->sampleRate >= 8000)
        {
            const int n = (int) std::min<juce::int64> (in->lengthInSamples, (juce::int64) (in->sampleRate * 60 * 10));
            juce::AudioBuffer<float> b (2, n);
            if (in->read (&b, 0, n, 0, true, true))
            {
                std::vector<float> l (b.getReadPointer (0), b.getReadPointer (0) + n), r; if (in->numChannels > 1) r.assign (b.getReadPointer (1), b.getReadPointer (1) + n);
                h.readable = true; h.voice = listen (std::move (l), std::move (r), in->sampleRate); h.notes = findNotes (*h.voice); h.key = keyFromNotes (h.notes);
                const auto& x = h.voice->left; const size_t step = std::max<size_t> (1, x.size() / 1600);
                for (size_t i = 0; i < x.size(); i += step) { float p = 0; for (size_t k = i; k < juce::jmin (x.size(), i + step); ++k) p = juce::jmax (p, std::abs (x[k])); h.peaks.push_back (p); }
                const float top = h.peaks.empty() ? 0 : *std::max_element (h.peaks.begin(), h.peaks.end()); if (top > 0) for (auto& p : h.peaks) p /= top;
            }
        }
        { const juce::ScopedLock al (lock); heard.push_back (std::move (h)); }
        --jobs;
    });
    sendChangeMessage();
}

void ApseProcessor::rebuild()
{
    ++round; *stop = true; stop = std::make_shared<std::atomic<bool>> (false);
    built = wishes(); everBuilt = true; now = State::singing;
    crowd = gather (built, middleOf (notes));
    for (auto& [i, p] : places) if (i < (int) crowd.size()) { crowd[(size_t) i].x = p.first; crowd[(size_t) i].depth = p.second; }
    songs.assign (crowd.size(), nullptr); here.assign (crowd.size(), false); glowing.assign (crowd.size(), {});
    for (int i = 0; i < (int) crowd.size(); ++i)
    {
        ++jobs;
        pool.addJob ([this, i, mine = round, v = voice, n = notes, p = crowd[(size_t) i], w = built, halt = stop]
        {
            if (! *halt)
            {
                Arrival a { mine, i, std::make_shared<const std::vector<float>> (perform (*v, n, p, w, halt.get())), {} };
                const int step = (int) (0.02 * v->rate); float top = 0.02f;
                for (size_t k = 0; k < a.song->size(); k += (size_t) step) { double e = 0; const size_t z = juce::jmin (a.song->size(), k + (size_t) step); for (size_t j = k; j < z; ++j) e += (*a.song)[j] * (*a.song)[j]; a.glow.push_back ((float) std::sqrt (e / step)); top = juce::jmax (top, a.glow.back()); }
                for (auto& g : a.glow) g /= top;
                if (! *halt) { const juce::ScopedLock al (lock); arrivals.push_back (std::move (a)); }
            }
            --jobs;
        });
    }
    sendChangeMessage();
}

void ApseProcessor::mix()
{
    auto s = std::make_shared<Show>();
    s->rate = voice->rate;
    size_t n = 0; for (auto& x : songs) n = juce::jmax (n, x->size());
    s->left.assign (n, 0); s->right.assign (n, 0); s->sendLeft.assign (n, 0); s->sendRight.assign (n, 0);
    for (size_t i = 0; i < songs.size(); ++i)
    {
        const auto p = standing (crowd[i]); const auto& x = *songs[i];
        float *a = s->left.data(), *b = s->right.data(), *c = s->sendLeft.data(), *d = s->sendRight.data();
        for (size_t k = 0; k < x.size(); ++k) { a[k] += p.left * x[k]; b[k] += p.right * x[k]; c[k] += p.sendLeft * x[k]; d[k] += p.sendRight * x[k]; }
    }
    s->leadLeft = voice->left; s->leadRight = voice->right.empty() ? voice->left : voice->right;
    // as loud as the voice that came in, and never over the top
    double e = 1.0e-12, f = 1.0e-12, ee = 1.0e-12; float top = 0.001f;
    for (size_t k = 0; k < n; ++k) { e += (double) s->left[k] * s->left[k]; f += (double) s->right[k] * s->right[k]; top = juce::jmax (top, std::abs (s->left[k]), std::abs (s->right[k])); }
    for (float v : voice->left) ee += (double) v * v;
    s->norm = juce::jmin ((float) std::sqrt (ee / (0.5 * (e + f))), 0.8f / top);
    master = s; savedFor = {};
    std::shared_ptr<const Show> fresh = s; keep.push_back (fresh); showRate = s->rate;
    { const juce::SpinLock::ScopedLockType sl (showLock); show.swap (fresh); }
    now = notes.empty() ? State::noVoice : State::ready;
    if (singNext && ! hostRolling) { at = 0; playing = true; }
    singNext = false;
    sendChangeMessage();
}

float ApseProcessor::progress() const { if (here.empty()) return 0; int n = 0; for (bool b : here) n += b; return (float) n / (float) here.size(); }

float ApseProcessor::glow (int i) const
{
    if (! playing || i >= (int) glowing.size()) return 0;
    const auto& g = glowing[(size_t) i]; const int k = (int) (position() / 0.02);
    return k >= 0 && k < (int) g.size() ? g[(size_t) k] : 0.0f;
}

void ApseProcessor::move (int i, float x, float depth)
{
    if (i < 0 || i >= (int) crowd.size()) return;
    const juce::ScopedLock sl (model);
    places[i] = { x, depth }; crowd[(size_t) i].x = x; crowd[(size_t) i].depth = depth;
    if (now == State::ready) mix();
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void ApseProcessor::sendHome()
{
    const juce::ScopedLock sl (model);
    places.clear(); for (auto& p : crowd) { p.x = p.home; p.depth = p.homeDepth; }
    if (now == State::ready) mix(); else sendChangeMessage();
}

void ApseProcessor::pump()
{
    const juce::ScopedLock sl (model);
    std::vector<Arrival> a; std::vector<Heard> h;
    { const juce::ScopedLock al (lock); a.swap (arrivals); h.swap (heard); }
    for (auto& k : h)
    {
        if (k.round != listenRound) continue;
        if (! k.readable) { now = State::unreadable; sendChangeMessage(); continue; }
        voice = k.voice; notes = std::move (k.notes); peaks = std::move (k.peaks);
        if (notes.empty()) { now = State::noVoice; sendChangeMessage(); continue; }
        if (value ("autoScale") > 0.5f && notes.size() > 3) setScale (k.key.best, false);
        rebuild(); pending = built;
    }
    bool any = false;
    for (auto& k : a) if (k.round == round && k.person < (int) songs.size()) { songs[(size_t) k.person] = k.song; glowing[(size_t) k.person] = std::move (k.glow); here[(size_t) k.person] = true; any = true; }
    if (any) { if (std::all_of (here.begin(), here.end(), [] (bool b) { return b; })) mix(); else sendChangeMessage(); }
    if (voice != nullptr && everBuilt && now != State::noVoice)
    {
        // a wish is granted once the hand rests
        const auto w = wishes();
        if (! (w == pending)) { pending = w; changedAt = juce::Time::getMillisecondCounter(); }
        else if (! (w == built) && juce::Time::getMillisecondCounter() - changedAt > 250) rebuild();
    }
    keep.erase (std::remove_if (keep.begin(), keep.end(), [] (auto& p) { return p == nullptr || p.use_count() == 1; }), keep.end());
}

void ApseProcessor::settle()
{
    for (int i = 0; i < 12000; ++i)
    {
        pump();
        bool busy = jobs > 0 || (voice != nullptr && everBuilt && ! (wishes() == built)) || now == State::listening || now == State::singing;
        { const juce::ScopedLock al (lock); busy = busy || ! arrivals.empty() || ! heard.empty(); }
        if (! busy) return;
        juce::Thread::sleep (5);
    }
}

juce::File ApseProcessor::save()
{
    const juce::ScopedLock sl (model);
    if (master == nullptr || now != State::ready) return {};
    const float w = wetGain (value ("wet")), l = leadGain (value ("lead")), c = choirGain (value ("lead")); const int r = (int) std::lround (value ("room"));
    const auto name = juce::String (w) + " " + juce::String (l) + " " + juce::String (r);
    if (savedFor == name && saved.existsAsFile()) return saved;
    const auto& s = *master;
    const int n = s.length() + (w > 0.001f ? (int) (Space::decay (r) * 1.1 * s.rate) : 0);
    juce::AudioBuffer<float> b (2, n); b.clear();
    std::vector<float> a ((size_t) n, 0.0f), d ((size_t) n, 0.0f);
    for (int i = 0; i < s.length(); ++i)
    {
        const auto k = (size_t) i;
        b.setSample (0, i, c * s.norm * s.left[k] + (k < s.leadLeft.size() ? l * s.leadLeft[k] : 0)); b.setSample (1, i, c * s.norm * s.right[k] + (k < s.leadRight.size() ? l * s.leadRight[k] : 0));
        a[k] = w * c * s.norm * s.sendLeft[k]; d[k] = w * c * s.norm * s.sendRight[k];
    }
    Space hall; hall.set (r); hall.prepare (s.rate);
    hall.add (a.data(), d.data(), b.getWritePointer (0), b.getWritePointer (1), n, 1.0f);
    const float top = b.getMagnitude (0, n); if (top > 0.98f) b.applyGain (0.98f / top);
    b.applyGainRamp (n - juce::jmin (n, 2000), juce::jmin (n, 2000), 1, 0);
    if (! home().createDirectory()) return {};
    const auto f = home().getNonexistentChildFile (fileName() + " - Apse", ".wav");
    std::unique_ptr<juce::OutputStream> out (f.createOutputStream());
    if (out == nullptr) return {};
    juce::WavAudioFormat wav; auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (s.rate).withNumChannels (2).withBitsPerSample (24));
    if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (b, 0, n)) return {};
    writer.reset();
    saved = f; savedFor = name;
    return f;
}

// ================================================================ saved with the Live set

void ApseProcessor::getStateInformation (juce::MemoryBlock& out)
{
    const juce::ScopedLock sl (model);
    juce::ValueTree t ("Apse"); t.setProperty ("file", file.getFullPathName(), nullptr);
    t.appendChild (params.copyState(), nullptr);
    juce::ValueTree p ("places"); for (auto& [i, q] : places) p.appendChild ({ "p", { { "i", i }, { "x", q.first }, { "d", q.second } } }, nullptr);
    t.appendChild (p, nullptr);
    juce::MemoryOutputStream m (out, false); t.writeToStream (m);
}

void ApseProcessor::setStateInformation (const void* data, int size)
{
    const auto t = juce::ValueTree::readFromData (data, (size_t) size);
    if (! t.hasType ("Apse")) return;
    const juce::ScopedLock sl (model);
    if (auto p = t.getChildWithName ("params"); p.isValid()) params.replaceState (p.createCopy());
    places.clear();
    for (auto p : t.getChildWithName ("places")) { const float x = p["x"], d = p["d"]; if (std::isfinite (x) && std::isfinite (d)) places[(int) p["i"]] = { juce::jlimit (-1.0f, 1.0f, x), juce::jlimit (0.0f, 1.0f, d) }; }
    const auto path = t["file"].toString();
    if (juce::File::isAbsolutePath (path)) { if (juce::File (path).existsAsFile()) open (juce::File (path), false); else { file = juce::File (path); now = State::missing; } }
    sendChangeMessage();
}

juce::AudioProcessorEditor* ApseProcessor::createEditor() { return new ApseEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ApseProcessor(); }
