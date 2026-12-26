// Karaoke Maker - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <functional>

inline juce::String he (const char* utf8) { return juce::String::fromUTF8 (utf8); }

struct Song
{
    juce::String title;
    juce::File karaoke, vocals;
    bool ready() const { return karaoke.existsAsFile() && vocals.existsAsFile(); }
};

/** Takes a song file, writes one file without the singing and one with the singing alone. */
class Separator : private juce::Thread, private juce::AsyncUpdater
{
public:
    enum class Stage { idle, downloading, reading, working, saving, failed };
    Separator();
    ~Separator() override;

    void start (const juce::File& song);
    void cancel()               { signalThreadShouldExit(); }
    bool busy() const           { auto s = stage.load(); return s != Stage::idle && s != Stage::failed; }
    Stage getStage() const      { return stage; }
    float getProgress() const   { return progress; }
    int secondsLeft() const     { return left; }
    juce::String getError() const { const juce::ScopedLock sl (lock); return error; }
    std::function<void (Song)> onDone;

    static juce::File modelFile();
    static juce::File outputFolder();
    static juce::AudioFormatManager& formats();

    /** Splits 44.1 kHz stereo into singing and the rest. False if stopped or failed. Used by the tests too. */
    bool separate (const juce::File& model, const juce::AudioBuffer<float>& mix, juce::AudioBuffer<float>& singing, int workers);
    static int bestWorkerCount();

private:
    void run() override;
    void handleAsyncUpdate() override;
    bool download();
    void fail (const juce::String&);
    std::atomic<Stage> stage { Stage::idle };
    std::atomic<float> progress { 0 };
    std::atomic<int> left { -1 };
    juce::CriticalSection lock;
    juce::String error;
    juce::File input;
    Song result;
};
