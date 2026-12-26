// Karaoke Maker - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "CenterRemover.h"
#include "Separator.h"

class KaraokeProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster
{
public:
    KaraokeProcessor();
    ~KaraokeProcessor() override = default;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Karaoke Maker"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // listening inside the plugin (message thread)
    enum class Listen { off, karaoke, vocals };
    void listen (Listen);
    Listen listening() const { return what; }
    double playPosition() const { return playLength > 0 ? (double) playAt / playLength : 0.0; }

    Song song;
    Separator separator;
    juce::AudioProcessorValueTreeState params;

private:
    CenterRemover remover;
    std::atomic<float>* on = nullptr;
    std::atomic<float>* amount = nullptr;
    juce::SmoothedValue<float> depth;
    juce::SpinLock playLock;
    juce::AudioBuffer<float> clip;
    double playPos = 0, clipRate = 44100;
    std::atomic<double> playAt { 0 };
    int playLength = 0;
    std::atomic<bool> playing { false };
    Listen what = Listen::off;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaraokeProcessor)
};
