// Molten - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>
#include <map>
#include <set>
#include "Voice.h"

inline juce::String he (const char* utf8) { return juce::String::fromUTF8 (utf8); }

struct Note
{
    int id = 0;
    double a = 0, b = 0;            // seconds in the recording
    float centre = 60;
    float shift = 0;                // semitones, when the pitch was set by hand
    bool byHand = false;
    float straight = 0;             // 0..1, how much drift to take out, on top of the general setting
    float vibrato = 1, formant = 0, gain = 0;     // gain in dB
    bool mute = false;
    double da = 0, db = 0;          // seconds the start and the end were moved
    bool timed = false;
    bool plain() const { return ! byHand && ! timed && ! mute && straight == 0 && vibrato == 1 && formant == 0 && gain == 0; }
};

/** A recording and its notes. */
struct Source
{
    juce::String key, name;
    juce::File file;
    std::shared_ptr<const Voice> voice;
    std::vector<Note> notes;
    std::vector<float> peaks;       // one per 5 ms
    bool loading = false, missing = false, noted = false;
};

/** A window of a source, lying on the timeline. */
struct Place
{
    juce::String key;
    std::vector<std::pair<double, double>> pins;       // seconds in the recording, quarter notes in the song
    bool linked = false;
    double start() const { return pins.front().second; }
    double end() const { return pins.back().second; }
    double secAt (double ppq) const { return along (pins, ppq, true); }
    double ppqAt (double sec) const { return along (pins, sec, false); }
    static double along (const std::vector<std::pair<double, double>>&, double x, bool back);   // goes on at the same speed past the ends
    Place part (double ppqA, double ppqB) const;
    bool covers (const Note& n) const { return n.b > pins.front().first + 0.02 && n.a < pins.back().first - 0.02; }
};

struct Island { double ppq = 0; int length = 0; std::shared_ptr<const Rendered> sound; int fadeIn = 64, fadeOut = 64; };
struct MoltenPlan { std::vector<Island> islands; };

/** One clip, as Live describes it. */
struct LiveClip
{
    double start = 0, end = 0, startMarker = 0, loopStart = 0, loopEnd = 0;
    bool muted = false, busy = false, pitched = false, looping = false, warping = false;
    std::vector<std::pair<double, double>> marks;      // beats in the clip, seconds in the file
    juce::String path;
    std::vector<Place> places (double bpm) const;
};
struct LiveNews { bool valid = false, mine = false; juce::String text; std::vector<LiveClip> clips; };
LiveNews readLive (const juce::String& text, int myId);

class MoltenProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    MoltenProcessor();
    ~MoltenProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Molten"; }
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
    const std::vector<Place>& lane() const { return fileView ? fileLane : channelLane; }
    const Source* source (const juce::String& key) const { auto it = sources.find (key); return it == sources.end() ? nullptr : it->second.get(); }
    Note* find (int id, Source** where = nullptr);
    /** What the note sounds like once everything is applied. */
    float landing (const Place&, const Note&) const;
    std::pair<double, double> timing (const Place&, const Note&) const;    // quarter notes
    TimeMap timeMap (const Place&, const Source&) const;
    bool touched (const Place&, const Note&) const;

    void edit (const std::function<void()>&, bool undoable = true);
    void remember();                            // before a drag
    void undo();
    bool canUndo() const { return ! history.empty(); }
    int split (int id, double sec);
    bool join (int id);

    Scale scale() const;
    void setScale (Scale, bool byUser);
    bool scaleIsAuto() const { return value ("auto") > 0.5f; }
    void findScale();

    bool isFileView() const { return fileView; }
    void showFile (bool);
    void openFile (const juce::File&);
    void closeFile();
    juce::String fileName() const;
    juce::File exportFile();                    // writes the edited file and says where
    juce::String message;                       // the last thing worth saying

    bool isBusy() const { return jobs > 0; }
    bool isLinked() const { return linked; }
    struct Live { double from = 0, to = 0; std::vector<float> peaks; };
    const Live& incoming() const { return live; }    // what is coming in right now

    void preview (double fromPpq, double toPpq);
    void stopPreview() { previewing = false; }
    bool isPreviewing() const { return previewing; }
    double songPosition() const { return uiPpq; }
    bool hostPlaying() const { return uiPlaying; }
    bool hostRecording() const { return uiRecording; }
    double bpm() const { return lastBpm; }

    juce::AudioProcessorValueTreeState params;
    float value (const char* id) const { return params.getRawParameterValue (id)->load(); }
    int linkId() const { return myId; }

    void pump();                                // everything the timer does; tests call it directly
    void settle();                              // waits for all background work
    void hearLive (const juce::String& text);   // news from the link, as text
    static juce::File linkFile();
    static juce::File home();

private:
    void timerCallback() override { pump(); }
    // capture
    struct Block { int n; double ppq, bpm; bool playing, recording; };
    void drain();
    void take (const Block&, const float*, const float*);
    void window (int from, int n);
    void endRun();
    void endPass();
    void newTake (int from, int to);
    void hearAgain (int from, int to);
    bool realign (int from, int to, bool onlyLinked);
    void cut (double ppqA, double ppqB);
    bool expected (double ppq, int n, std::vector<float>& l, bool& comparable) const;
    double passPpq (int sample) const { return passStart + (passGone + sample) * passBpm / 60.0 / captureRate; }

    // model
    void load (const juce::String& key, const juce::File&, std::vector<float> l, std::vector<float> r, double rate);
    struct Heard { juce::String key; std::shared_ptr<Voice> voice; std::vector<FoundNote> notes; std::vector<float> peaks; KeyGuess song; bool hasSong = false; };
    void arrived (Heard);
    void adopt (Source& fresh, const Place& where, const std::vector<Place>& old);
    void insert (const Place&);
    void build();                               // plan for the audio thread
    std::vector<Island> plan (const std::vector<Place>&, double rate, double bpm, bool now);
    void changed (bool sound = true);

    std::map<juce::String, std::shared_ptr<Source>> sources;
    std::vector<Place> channelLane, fileLane;
    std::map<juce::String, std::vector<Place>> waiting;      // edits to pass on when a recording has been heard
    std::map<juce::String, double> nudges;                   // small corrections of where a clip really sounds
    bool fileView = false;
    juce::String fileKey;
    int nextId = 1;
    struct Snapshot { std::map<juce::String, std::vector<Note>> notes; std::vector<Place> lane; };
    Snapshot snapshot() const;
    std::vector<Snapshot> history;

    // link
    const int myId;
    bool linked = false;
    juce::String liveText;
    juce::Time liveSeen, liveStamp;
    std::vector<std::pair<double, double>> coverage;
    double seenBpm = 0;
    int ticks = 0;

    // capture state (message thread)
    std::vector<float> passL, passR, scratch;
    double passStart = 0, passBpm = 120, captureRate = 44100, nextPpq = 0;
    juce::int64 passGone = 0;
    bool passOpen = false, passRecording = false;
    int done = 0, runFrom = -1, calm = 0, silentFrom = -1;
    Live live;

    // audio thread
    std::vector<float> ringL, ringR;
    juce::AbstractFifo ring { 1 << 19 };
    std::vector<Block> blocks;
    juce::AbstractFifo blockRing { 8192 };
    juce::SpinLock planLock;
    std::shared_ptr<const MoltenPlan> channelPlan { std::make_shared<MoltenPlan>() }, filePlan { std::make_shared<MoltenPlan>() }, playingPlan;
    struct Tape { std::vector<std::pair<Place, std::shared_ptr<const Voice>>> pieces; };
    std::shared_ptr<const Tape> tape { std::make_shared<Tape>() };
    void apply (juce::AudioBuffer<float>&, const MoltenPlan&, double ppq, double samplesPerBeat);
    juce::AudioBuffer<float> spare;
    std::atomic<double> lastBpm { 120 }, uiPpq { 0 };
    std::atomic<bool> uiPlaying { false }, uiRecording { false }, previewing { false }, previewFile { false };
    std::atomic<double> previewAt { 0 }, previewEnd { 0 };
    std::atomic<float>* original = nullptr;

    // background
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Molten").withNumberOfThreads (2) };
    std::atomic<int> jobs { 0 };
    juce::CriticalSection arrivalsLock, model;
    std::vector<Heard> arrivals;
    std::map<juce::String, std::shared_ptr<const Rendered>> rendered;
    std::vector<std::pair<juce::String, std::shared_ptr<const Rendered>>> freshSounds;
    std::set<juce::String> asked;
    bool stale = true;
    float seen[8] {};
    bool passRemembered = false;
    int runTo = 0;
    std::vector<std::shared_ptr<const void>> keep;     // so nothing is ever freed on the audio thread
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MoltenProcessor)
};
