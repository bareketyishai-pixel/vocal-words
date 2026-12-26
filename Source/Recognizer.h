// Vocal Words - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_events/juce_events.h>
#include <functional>
#include "Words.h"

/** Fetches the Hebrew model once, then turns a recording into timed words. All off the audio thread. */
class Recognizer : private juce::Thread, private juce::AsyncUpdater
{
public:
    enum class Stage { idle, downloading, loading, listening, failed };

    Recognizer();
    ~Recognizer() override;

    /** mono at sampleRate. onDone is called on the message thread. */
    void start (std::vector<float> mono, double sampleRate);
    void cancel();
    bool busy() const           { auto s = stage.load(); return s != Stage::idle && s != Stage::failed; }
    Stage getStage() const      { return stage; }
    float getProgress() const   { return progress; }
    juce::String getError() const { const juce::ScopedLock sl (lock); return error; }

    std::function<void (std::vector<TimedWord>)> onDone;

    static juce::File modelFile();
    static bool modelReady()    { return modelFile().existsAsFile(); }

    /** Used by the tests as well. */
    std::vector<TimedWord> transcribe (const juce::File& model, const std::vector<float>& mono16k);

private:
    void run() override;
    void handleAsyncUpdate() override;
    bool download();
    void fail (const juce::String&);

    std::atomic<Stage> stage { Stage::idle };
    std::atomic<float> progress { 0 };
    juce::CriticalSection lock;
    juce::String error;
    std::vector<float> audio;
    double rate = 44100;
    std::vector<TimedWord> result;
};
