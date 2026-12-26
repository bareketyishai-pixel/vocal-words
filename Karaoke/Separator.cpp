#include "Separator.h"
#include "../Engine/model.hpp"
#include <thread>

static const char* const modelUrl = "https://huggingface.co/datasets/Retrobear/demucs.cpp/resolve/main/ggml-model-htdemucs_ft_vocals-4s-f16.bin";
static constexpr double rate = 44100.0;

namespace { struct Stopped {}; }

Separator::Separator() : juce::Thread ("Karaoke separator") {}
Separator::~Separator()
{
    cancelPendingUpdate();
    signalThreadShouldExit();
    stopThread (-1);
}

juce::File Separator::modelFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Bareket Studio/Karaoke Maker/vocals-model.bin");
}

juce::File Separator::outputFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Karaoke Maker");
}

juce::AudioFormatManager& Separator::formats()
{
    static juce::AudioFormatManager m;
    static const bool once = [] { m.registerBasicFormats(); return true; }();
    juce::ignoreUnused (once);
    return m;
}

int Separator::bestWorkerCount()
{
    const int cores = juce::jmax (1, juce::SystemStats::getNumPhysicalCpus());
    const int byMemory = (juce::SystemStats::getMemorySizeInMegabytes() - 4000) / 1000;   // about 1 GB each
    return juce::jlimit (1, 12, juce::jmin (cores, byMemory));
}

void Separator::start (const juce::File& f)
{
    if (isThreadRunning()) return;
    input = f;
    progress = 0; left = -1;
    { const juce::ScopedLock sl (lock); error.clear(); }
    stage = Stage::reading;
    startThread (juce::Thread::Priority::normal);
}

void Separator::fail (const juce::String& e)
{
    { const juce::ScopedLock sl (lock); error = e; }
    stage = Stage::failed;
}

bool Separator::download()
{
    juce::InterProcessLock ipl ("BareketKaraokeModel");
    while (! ipl.enter (300)) if (threadShouldExit()) return false;
    const auto target = modelFile();
    if (target.existsAsFile()) return true;
    if (! target.getParentDirectory().createDirectory()) { fail (he ("אין הרשאה לשמור את המודל במחשב")); return false; }
    const auto part = target.getSiblingFile ("vocals-model.part");
    for (int attempt = 0; attempt < 4 && ! threadShouldExit(); ++attempt)
    {
        if (attempt > 0) wait (1500);
        int status = 0;
        auto in = juce::URL (modelUrl).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs (20000).withNumRedirectsToFollow (8).withStatusCode (&status));
        if (in == nullptr || status != 200) continue;
        const auto total = in->getTotalLength();
        part.deleteFile();
        juce::int64 done = 0;
        {
            juce::FileOutputStream out (part);
            if (! out.openedOk()) { fail (he ("אי אפשר לכתוב לדיסק")); return false; }
            juce::HeapBlock<char> buf (1 << 16);
            while (! threadShouldExit())
            {
                const int got = in->read (buf, 1 << 16);
                if (got <= 0) break;
                if (! out.write (buf, (size_t) got)) { fail (he ("הדיסק מלא")); return false; }
                done += got;
                progress = (float) ((double) done / (double) (total > 0 ? total : 84000000));
            }
        }
        if (threadShouldExit()) return false;
        juce::FileInputStream check (part);
        const bool good = check.openedOk() && (juce::uint32) check.readInt() == 0x646d6334u && (total > 0 ? done == total : done > 80000000);
        if (good) { if (part.moveFileTo (target)) return true; fail (he ("שמירת המודל נכשלה")); return false; }
    }
    if (! threadShouldExit()) fail (he ("ההורדה נקטעה. בדקו את החיבור לאינטרנט ונסו שוב"));
    return false;
}

bool Separator::separate (const juce::File& modelPath, const juce::AudioBuffer<float>& mix, juce::AudioBuffer<float>& singing, int workers)
{
    auto model = std::make_unique<demucscpp::demucs_model>();
    if (! demucscpp::load_demucs_model (modelPath.getFullPathName().toStdString(), model.get()) || ! model->is_4sources)
    {
        fail (he ("קובץ המודל פגום. מחקו אותו ונסו שוב: ") + modelPath.getFullPathName());
        return false;
    }
    const int length = mix.getNumSamples(), segment = (int) (demucscpp::SEGMENT_LEN_SECS * rate);
    const int stride = (int) (segment * 0.88);
    const int count = juce::jmax (1, (int) std::ceil (juce::jmax (1.0, (double) (length - (segment - stride))) / stride));
    workers = juce::jlimit (1, count, workers);

    // Same level normalisation the model was trained with
    double sum = 0, sq = 0;
    for (int i = 0; i < length; ++i) sum += 0.5 * (mix.getSample (0, i) + mix.getSample (1, i));
    const double mean = sum / length;
    for (int i = 0; i < length; ++i) { const double d = 0.5 * (mix.getSample (0, i) + mix.getSample (1, i)) - mean; sq += d * d; }
    const float dev = (float) std::sqrt (sq / juce::jmax (1, length - 1)), avg = (float) mean;
    singing.setSize (2, length);
    singing.clear();
    if (dev < 1.0e-6f) return true;   // silence

    std::vector<float> weightSum ((size_t) length, 0.0f);
    std::atomic<int> next { 0 }, finished { 0 };
    std::atomic<bool> broken { false };
    juce::CriticalSection mixLock;
    const auto began = juce::Time::getMillisecondCounterHiRes();
    std::vector<std::atomic<float>> partial ((size_t) workers);
    for (auto& p : partial) p = 0;

    struct Worker : juce::Thread
    {
        Worker (std::function<void()> f) : juce::Thread ("Karaoke worker", 16 * 1024 * 1024), job (std::move (f)) {}
        ~Worker() override { stopThread (-1); }
        void run() override { job(); }
        std::function<void()> job;
    };
    juce::OwnedArray<Worker> pool;
    for (int w = 0; w < workers; ++w)
        pool.add (new Worker ([&, w]
        {
            juce::ScopedNoDenormals quick;
            try
            {
                demucscpp::demucs_segment_buffers buffers (2, segment, 4);
                demucscpp::stft_buffers stft (buffers.padded_segment_samples);
                for (int s = next++; s < count; s = next++)
                {
                    const int from = s * stride, n = juce::jmin (segment, length - from), pad = (segment - n) / 2;
                    buffers.mix.setZero();
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < n; ++i) buffers.mix (c, pad + i) = (mix.getSample (c, from + i) - avg) / dev;
                    demucscpp::model_inference (*model, buffers, stft, [&] (float p, const std::string&)
                    {
                        if (threadShouldExit() || broken) throw Stopped();
                        partial[(size_t) w] = p;
                        float all = (float) finished;
                        for (auto& q : partial) all += q;
                        progress = juce::jmin (1.0f, all / (float) count);
                        const double took = juce::Time::getMillisecondCounterHiRes() - began;
                        if (all > 0.7f) left = (int) (took * (count - all) / all / 1000.0);
                    }, 0.0f, 1.0f);
                    const int fade = segment - stride;
                    const juce::ScopedLock sl (mixLock);
                    for (int i = 0; i < n; ++i)
                    {
                        float g = 1.0f;
                        if (s > 0 && i < fade) g = juce::jmax (1.0e-3f, (float) i / (float) fade);
                        if (s < count - 1 && i >= n - fade) g = juce::jmin (g, juce::jmax (1.0e-3f, (float) (n - i) / (float) fade));
                        for (int c = 0; c < 2; ++c) singing.addSample (c, from + i, g * (buffers.targets_out (3, c, pad + i) * dev));
                        weightSum[(size_t) (from + i)] += g;
                    }
                    partial[(size_t) w] = 0;
                    ++finished;
                }
            }
            catch (const Stopped&) {}
            catch (const std::exception&) { broken = true; }   // out of memory
        }));
    for (auto* w : pool) w->startThread (juce::Thread::Priority::normal);
    for (auto* w : pool) w->waitForThreadToExit (-1);
    pool.clear();
    if (threadShouldExit()) return false;
    if (broken)
    {
        if (workers > 1) return separate (modelPath, mix, singing, workers / 2);
        fail (he ("אין מספיק זיכרון פנוי. סגרו תוכנות אחרות ונסו שוב"));
        return false;
    }
    for (int i = 0; i < length; ++i)
        for (int c = 0; c < 2; ++c) singing.setSample (c, i, singing.getSample (c, i) / juce::jmax (1.0e-6f, weightSum[(size_t) i]));
    return true;
}

static bool writeWav (juce::File& f, const juce::AudioBuffer<float>& b)
{
    if (! f.deleteFile()) f = f.getNonexistentSibling();   // Live may be playing the older one
    std::unique_ptr<juce::OutputStream> out (f.createOutputStream());
    if (out == nullptr) return false;
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

void Separator::run()
{
    if (! juce::SystemStats::hasAVX2()) { fail (he ("המעבד במחשב הזה ישן מדי להפרדה. המצב המיידי עדיין עובד")); return; }

    std::unique_ptr<juce::AudioFormatReader> reader (formats().createReaderFor (input));
    if (reader == nullptr || reader->lengthInSamples < 2000 || reader->sampleRate <= 0)
    {
        fail (he ("לא הצלחתי לקרוא את הקובץ. נסו WAV או MP3"));
        return;
    }
    const double seconds = (double) reader->lengthInSamples / reader->sampleRate;
    if (seconds > 15 * 60) { fail (he ("השיר ארוך מ־15 דקות. חתכו אותו ונסו שוב")); return; }

    if (! modelFile().existsAsFile())
    {
        stage = Stage::downloading;
        if (! download()) { if (stage != Stage::failed) stage = Stage::idle; return; }
        stage = Stage::reading;
        progress = 0;
    }

    juce::AudioBuffer<float> source (2, (int) reader->lengthInSamples + 64);
    source.clear();
    reader->read (&source, 0, (int) reader->lengthInSamples, 0, true, true);
    if (reader->numChannels == 1) source.copyFrom (1, 0, source, 0, 0, source.getNumSamples());
    juce::AudioBuffer<float> mix;
    const double ratio = reader->sampleRate / rate;
    if (std::abs (ratio - 1.0) < 1.0e-6)
    {
        mix.makeCopyOf (source);
        mix.setSize (2, (int) reader->lengthInSamples, true);
    }
    else
    {
        mix.setSize (2, (int) (seconds * rate));
        for (int c = 0; c < 2; ++c)
        {
            if (ratio > 1.0)
                for (int k = 0; k < 2; ++k)
                {
                    juce::IIRFilter f;
                    f.setCoefficients (juce::IIRCoefficients::makeLowPass (reader->sampleRate, 20500.0));
                    f.processSamples (source.getWritePointer (c), source.getNumSamples());
                }
            juce::WindowedSincInterpolator sinc;   // it delays by a fixed amount; feed that much ahead
            const int lead = (int) std::round (juce::WindowedSincInterpolator::getBaseLatency());
            juce::AudioBuffer<float> longer (1, source.getNumSamples() + 2 * lead + 64);
            longer.clear();
            longer.copyFrom (0, 0, source, c, 0, source.getNumSamples());
            juce::HeapBlock<float> drop (lead + 16);
            const int used = lead > 0 ? sinc.process (ratio, longer.getReadPointer (0), drop, juce::roundToInt (lead / ratio)) : 0;
            sinc.process (ratio, longer.getReadPointer (0, used), mix.getWritePointer (c), mix.getNumSamples());
        }
    }
    reader.reset();
    source.setSize (0, 0);
    if (threadShouldExit()) { stage = Stage::idle; return; }

    stage = Stage::working;
    juce::AudioBuffer<float> singing;
    const bool ok = separate (modelFile(), mix, singing, bestWorkerCount());
    if (stage == Stage::failed) return;
    if (! ok) { stage = Stage::idle; return; }

    stage = Stage::saving;
    for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, singing, c, 0, mix.getNumSamples(), -1.0f);   // everything but the singing, untouched
    const auto name = juce::File::createLegalFileName (input.getFileNameWithoutExtension()).trim();
    Song s { input.getFileNameWithoutExtension(), outputFolder().getChildFile (name + he (" - קריוקי.wav")), outputFolder().getChildFile (name + he (" - שירה.wav")) };
    if (! outputFolder().createDirectory() || ! writeWav (s.karaoke, mix) || ! writeWav (s.vocals, singing))
    {
        fail (he ("לא הצלחתי לשמור בתיקייה ") + outputFolder().getFullPathName());
        return;
    }
    { const juce::ScopedLock sl (lock); result = s; }
    stage = Stage::idle;
    triggerAsyncUpdate();
}

void Separator::handleAsyncUpdate()
{
    Song s;
    { const juce::ScopedLock sl (lock); s = result; }
    if (onDone) onDone (s);
}
