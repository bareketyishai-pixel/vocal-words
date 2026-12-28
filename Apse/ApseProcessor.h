// Apse - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Choir.h"

inline juce::String he (const char* utf8) { return juce::String::fromUTF8 (utf8); }

/** Everything that is ready to be heard. Never changed once made. */
struct Show
{
    double rate = 44100;
    std::vector<float> left, right, sendLeft, sendRight;      // the choir, and what it sends to the room
    std::vector<float> leadLeft, leadRight;
    float norm = 1;
    int length() const { return (int) left.size(); }
};

class ApseProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    ApseProcessor();
    ~ApseProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Apse"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 5; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- message thread ----
    void open (const juce::File&, bool singWhenReady = true);
    juce::String fileName() const { return file.getFileNameWithoutExtension(); }
    enum class State { empty, listening, singing, ready, unreadable, missing, noVoice };
    State state() const { return now; }
    bool manyInstruments() const { return voice != nullptr && voice->clarity < 0.5f; }
    float progress() const;                               // 0..1, how many people have arrived
    bool arrived (int person) const { return person < (int) here.size() && here[(size_t) person]; }
    const std::vector<Person>& people() const { return crowd; }
    void move (int person, float x, float depth);         // rearranges the sound at once
    void sendHome();
    bool moved() const { return ! places.empty(); }
    float glow (int person) const;                        // 0..1, how loud this person is right now
    const std::vector<float>& outline() const { return peaks; }
    double seconds() const { return voice != nullptr ? voice->seconds() : 0; }

    void play (bool);
    bool isPlaying() const { return playing; }
    double position() const { return at / juce::jmax (1.0, showRate.load()); }
    void seek (double sec) { wanted = sec; }

    juce::File save();                                    // writes what is heard, 24 bit; the same file while nothing changes
    Wishes wishes() const;
    void setScale (Scale, bool byUser);
    float value (const char* id) const { return params.getRawParameterValue (id)->load(); }
    juce::AudioProcessorValueTreeState params;
    static juce::File home();
    void pump();
    void settle();

private:
    void timerCallback() override { pump(); }
    void rebuild();
    void mix();

    juce::File file, saved;
    juce::String savedFor;
    State now = State::empty;
    std::shared_ptr<const Voice> voice;
    std::vector<FoundNote> notes;
    std::vector<float> peaks;
    std::vector<Person> crowd;
    std::map<int, std::pair<float, float>> places;        // people the user has put somewhere
    std::vector<std::shared_ptr<const std::vector<float>>> songs;
    std::vector<std::vector<float>> glowing;              // loudness per 20 ms
    std::vector<bool> here;
    Wishes built; bool everBuilt = false;
    juce::uint32 changedAt = 0; Wishes pending;

    struct Arrival { int round, person; std::shared_ptr<const std::vector<float>> song; std::vector<float> glow; };
    struct Heard { int round; bool readable = false; std::shared_ptr<Voice> voice; std::vector<FoundNote> notes; std::vector<float> peaks; KeyGuess key; };
    juce::CriticalSection lock, model;
    std::vector<Arrival> arrivals; std::vector<Heard> heard;
    std::shared_ptr<std::atomic<bool>> stop { std::make_shared<std::atomic<bool>> (false) };
    bool singNext = false; std::atomic<bool> hostRolling { false };
    int round = 0, listenRound = 0;
    std::atomic<int> jobs { 0 };
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Apse").withNumberOfThreads (juce::jlimit (2, 10, juce::SystemStats::getNumCpus() - 1)) };

    std::shared_ptr<Show> master;                         // the message thread's own copy
    juce::SpinLock showLock;
    std::shared_ptr<const Show> show, last;
    std::vector<std::shared_ptr<const Show>> keep;
    std::atomic<bool> playing { false };
    std::atomic<double> at { 0 }, wanted { -1 }, showRate { 44100 };
    const Show* going = nullptr;
    float fade = 0, swap = 1, wetNow = 0, leadNow = 0, choirNow = 1;
    Space space;
    std::atomic<float> *wet = nullptr, *lead = nullptr, *room = nullptr;
    juce::AudioBuffer<float> dry, send;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ApseProcessor)
};
