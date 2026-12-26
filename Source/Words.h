// Vocal Words - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

inline juce::String he (const char* utf8) { return juce::String::fromUTF8 (utf8); }

enum Fx : int { fxDelay = 1, fxReverb = 2, fxStutter = 4 };

/** A word on the song's timeline. Times are in quarter notes, so they follow the tempo. */
struct Word
{
    juce::String text;
    double start = 0, end = 0;
    int fx = 0;
    float amount = 1.0f;
    bool newLine = false;
};

/** A word with times in seconds inside one recording. */
struct TimedWord
{
    juce::String text;
    double t0 = 0, t1 = 0;
    bool newLine = false;
};

struct Span { int begin = 0, end = 0; };   // samples

namespace words
{
    juce::String normalise (const juce::String&);
    float similarity (const juce::String& a, const juce::String& b);   // 0..1, both normalised

    /** Parts of the audio that contain voice. */
    std::vector<Span> findVoice (const std::vector<float>& mono, int sampleRate);

    /** Groups voiced parts into pieces no longer than maxSeconds, cutting only in quiet places. */
    std::vector<Span> makeChunks (const std::vector<Span>& voice, const std::vector<float>& mono, int sampleRate, double maxSeconds);

    /** Stretches each word's end to where the voice really stops or the next word begins. */
    void tidyEnds (std::vector<TimedWord>&, const std::vector<float>& mono, int sampleRate);

    void breakLines (std::vector<TimedWord>&);

    /** Puts the pasted lyrics on the times of the recognised words. */
    std::vector<TimedWord> alignLyrics (const juce::String& lyrics, const std::vector<TimedWord>& heard, double from, double to);
}
