// Vocal Words - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Effects.h"
#include "Recognizer.h"

class VocalWordsProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    VocalWordsProcessor();
    ~VocalWordsProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Vocal Words"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- everything below is for the message thread ----
    enum class Rec { off, armed, running, finished };
    void armRecording();
    void stopRecording();
    Rec recState() const { return rec; }
    double recordedSeconds() const { return recPos / juce::jmax (1.0, recRate); }

    const std::vector<Word>& getWords() const { return list; }
    void edit (const std::function<void (std::vector<Word>&)>&, bool undoable = true);
    void undo();
    bool canUndo() const { return ! history.empty(); }

    void setLyrics (const juce::String&);
    juce::String getLyrics() const { return lyrics; }

    /** Loudness picture of the song, peaksPerBeat values for each quarter note. */
    static constexpr int peaksPerBeat = 48;
    const std::vector<juce::uint8>& getPeaks() const { return peaks; }

    double songPosition() const { return uiPpq; }
    bool hostPlaying() const { return uiPlaying; }
    bool hasRecording() const { return ! heard.empty() || takeEnd > takeStart; }

    /** What the tests use instead of a real recording. */
    void acceptTake (double startPpq, double endPpq, std::vector<Word> found);
    void setPeaksForTest (std::vector<juce::uint8> p) { peaks = std::move (p); }

    juce::AudioProcessorValueTreeState params;
    Recognizer recognizer;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void timerCallback() override;
    void takeFinished();
    void rebuildFromLyrics();
    void publish();
    double ppqAtSeconds (double) const;
    FxSettings settings() const;

    WordEffects effects;
    double lastBpm = 120;
    int maxBlockSeen = 512;

    // words, shared with the audio thread
    juce::SpinLock markedLock;
    std::vector<Word> marked;
    std::atomic<bool> markedChanged { false };

    // recording
    static constexpr double maxMinutes = 10.0;
    struct Anchor { int sample; double ppq; };
    std::vector<float> recBuffer;
    std::vector<Anchor> anchors;
    std::atomic<int> recPos { 0 }, anchorCount { 0 };
    std::atomic<Rec> rec { Rec::off };
    std::atomic<bool> stopAsked { false };
    double recRate = 44100, recExpected = 0;

    // document
    std::vector<Word> list, heard;       // heard = recognised, before lyrics
    std::vector<std::vector<Word>> history;
    std::vector<juce::uint8> peaks;
    juce::String lyrics;
    double takeStart = 0, takeEnd = 0;
    std::vector<Anchor> takeAnchors;
    double takeRate = 44100;

    std::atomic<double> uiPpq { 0 };
    std::atomic<bool> uiPlaying { false };
    std::atomic<float>* pv[13] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalWordsProcessor)
};
