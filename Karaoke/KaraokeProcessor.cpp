#include "KaraokeProcessor.h"
#include "KaraokeEditor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "instant", 1 }, "Instant Karaoke", false));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "amount", 1 }, "Voice Removal", juce::NormalisableRange<float> (0, 1), 1.0f));
    return l;
}

KaraokeProcessor::KaraokeProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      params (*this, nullptr, "params", layout())
{
    on = params.getRawParameterValue ("instant");
    amount = params.getRawParameterValue ("amount");
    separator.onDone = [this] (Song s)
    {
        listen (Listen::off);
        song = s;
        updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
        sendChangeMessage();
    };
    setLatencySamples (CenterRemover::size);
}

bool KaraokeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet();
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void KaraokeProcessor::prepareToPlay (double sr, int)
{
    remover.prepare (sr);
    depth.reset (sr, 0.05);
    depth.setCurrentAndTargetValue (*on > 0.5f ? amount->load() : 0.0f);
    setLatencySamples (CenterRemover::size);
}

void KaraokeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() < 2) return;
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);
    depth.setTargetValue (*on > 0.5f ? amount->load() : 0.0f);
    const float d = depth.skip (n);
    remover.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, d);

    if (playing)
    {
        const juce::SpinLock::ScopedTryLockType sl (playLock);
        if (sl.isLocked() && clip.getNumSamples() > 1)
        {
            const double step = clipRate / getSampleRate();
            const int last = clip.getNumSamples() - 1;
            for (int i = 0; i < n && playPos < last; ++i, playPos += step)
            {
                const int k = (int) playPos;
                const float f = (float) (playPos - k);
                for (int c = 0; c < 2; ++c)
                {
                    const float* p = clip.getReadPointer (c);
                    buffer.addSample (c, i, p[k] + f * (p[k + 1] - p[k]));
                }
            }
            playAt = playPos;
            if (playPos >= last) playing = false;
        }
    }
}

void KaraokeProcessor::listen (Listen w)
{
    playing = false;
    juce::AudioBuffer<float> fresh;
    double r = 44100;
    if (w != Listen::off)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (Separator::formats().createReaderFor (w == Listen::karaoke ? song.karaoke : song.vocals));
        if (reader == nullptr) w = Listen::off;
        else
        {
            r = reader->sampleRate;
            fresh.setSize (2, (int) reader->lengthInSamples);
            reader->read (&fresh, 0, fresh.getNumSamples(), 0, true, true);
        }
    }
    const bool sameSong = what != Listen::off && w != Listen::off;   // switching keeps the place in the song
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        std::swap (clip, fresh);
        clipRate = r;
        if (! sameSong) playPos = 0;
    }
    playLength = clip.getNumSamples();
    playAt = playPos;
    what = w;
    playing = w != Listen::off;
    sendChangeMessage();
}

void KaraokeProcessor::getStateInformation (juce::MemoryBlock& out)
{
    auto t = params.copyState();
    t.setProperty ("title", song.title, nullptr);
    t.setProperty ("karaoke", song.karaoke.getFullPathName(), nullptr);
    t.setProperty ("vocals", song.vocals.getFullPathName(), nullptr);
    juce::MemoryOutputStream s (out, false);
    t.writeToStream (s);
}

void KaraokeProcessor::setStateInformation (const void* data, int size)
{
    auto t = juce::ValueTree::readFromData (data, (size_t) size);
    if (! t.hasType (params.state.getType())) return;
    song.title = t["title"].toString();
    auto file = [&t] (const char* id) { const auto p = t[id].toString(); return juce::File::isAbsolutePath (p) ? juce::File (p) : juce::File(); };
    song.karaoke = file ("karaoke");
    song.vocals = file ("vocals");
    params.replaceState (t);
    sendChangeMessage();
}

juce::AudioProcessorEditor* KaraokeProcessor::createEditor() { return new KaraokeEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KaraokeProcessor(); }
