// Sheep Shears - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>
#include "Shears.h"

inline juce::String he (const char* utf8) { return juce::String::fromUTF8 (utf8); }

/** One event in the voice: where it is, and what was done to it. */
struct Sheep
{
    int kind = kindS;
    double start = 0, end = 0;          // quarter notes
    float offset = 0;                   // dB, on top of the flock's setting
    float shift = 0;                    // semitones
    float eqHz[4] { 3000, 5500, 8000, 11500 };
    float eqDb[4] { 0, 0, 0, 0 };
    bool loose = false;                 // leave it alone
    bool manual = false;
    double swapFrom = -1, swapTo = -1;  // borrowed from another place in the take
    Clip clip; double clipRate = 44100;
    float level = -20;                  // dB, as recorded
    std::vector<float> tame;            // dB to take off along the event, at full strength

    bool hasEq() const { for (float d : eqDb) if (std::abs (d) > 0.05f) return true; return false; }
};

class SheepProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    SheepProcessor();
    ~SheepProcessor() override { stopTimer(); }
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Sheep Shears"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- message thread ----
    enum class Rec { off, armed, running, finished };
    void arm();
    void stop();
    Rec recState() const { return rec; }
    double recordedSeconds() const { return recPos / juce::jmax (1.0, recRate); }

    const std::vector<Sheep>& flock() const { return sheep; }
    void edit (const std::function<void (std::vector<Sheep>&)>&, bool undoable = true);
    void undo();
    bool canUndo() const { return ! history.empty(); }
    int addByHand (int kind, double a, double b);
    bool swapNext (int index);          // borrow the next softer one of the same kind
    void swapBack (int index);
    void setShift (int index, float semitones);

    /** Total change for a sheep in dB, the average along the event. */
    float totalDb (const Sheep&) const;
    float groupDb (int kind) const;

    static constexpr int peaksPerBeat = 64;
    const std::vector<juce::uint8>& peaks() const { return picture; }
    bool hasTake() const { return ! take.empty(); }
    double takeStart() const { return anchors.empty() ? 0 : anchors.front().ppq; }
    double takeEnd() const { return ppqAt ((double) take.size()); }

    void preview (double fromPpq, double toPpq);
    void stopPreview() { previewing = false; }
    bool isPreviewing() const { return previewing; }
    double songPosition() const { return uiPpq; }
    bool hostPlaying() const { return uiPlaying; }

    /** Gives the plugin a finished recording; the tests use it directly. */
    void acceptTake (std::vector<float> audio, double rate, double startPpq, double bpm);

    juce::AudioProcessorValueTreeState params;
    static juce::String id (const char* what, int kind) { return juce::String (what) + juce::String (kind); }

private:
    struct Anchor { int sample; double ppq; };
    void timerCallback() override;
    void takeFinished();
    void drawPicture();
    void findSheep();
    void measure (Sheep&);
    void render (Sheep&);
    void publish();
    double ppqAt (double sample) const;
    double sampleAt (double ppq) const;
    std::vector<float> cut (double fromSample, int length) const;
    float value (const juce::String& pid) const { return params.getRawParameterValue (pid)->load(); }

    Shears shears;
    juce::SpinLock planLock;
    std::shared_ptr<const Plan> plan { std::make_shared<Plan>() };
    double lastBpm = 120;

    std::vector<float> recBuffer;
    std::vector<Anchor> recAnchors;
    std::atomic<int> recPos { 0 }, recCount { 0 };
    std::atomic<Rec> rec { Rec::off };
    std::atomic<bool> stopAsked { false };
    double recRate = 44100, recExpected = 0;

    std::vector<Sheep> sheep;
    std::vector<std::vector<Sheep>> history;
    std::vector<float> take;
    std::vector<Anchor> anchors;
    double takeRate = 44100;
    Analysis analysis;
    juce::File takeFile;
    std::vector<juce::uint8> picture;
    float seenSettings[16] {}, seenSense[kinds] { 0.5f, 0.5f, 0.5f };

    std::atomic<bool> previewing { false };
    std::atomic<int> previewPos { 0 };
    int previewEnd = 0;
    std::atomic<double> uiPpq { 0 };
    std::atomic<bool> uiPlaying { false };
    std::atomic<float>* bypass = nullptr;
    std::atomic<float>* removed = nullptr;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SheepProcessor)
};
