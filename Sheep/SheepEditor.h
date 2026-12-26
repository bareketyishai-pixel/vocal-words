// Sheep Shears - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <complex>
#include <set>
#include "SheepProcessor.h"

/** A meadow in daylight. The voice is the hill, every S, consonant and breath is a sheep on it. */
namespace farm
{
    const juce::Colour sky (0xffbfe3ee), haze (0xffd9eff2), distant (0xff9ccf9a), grass (0xff5a9f52), deep (0xff2f6b3d), soil (0xff214a2d);
    const juce::Colour ink (0xff16301f), wool (0xfffdfdf8), shade (0xffd5dede), skin (0xfff0c9b8), face (0xff39424a), black (0xff3b4148), blackShade (0xff272c32), poppy (0xffd93a2b), sun (0xffffd447), paper (0xfff4faf5);
    juce::Font text (float, bool bold = false);
    juce::Font display (float);
    juce::String kindName (int kind);

    struct Pose { float wool = 1; bool chosen = false, loose = false, lifted = false, left = false; int seed = 0; };
    /** Draws one sheep standing at (x, ground), about `size` pixels wide. */
    void sheep (juce::Graphics&, float x, float ground, float size, int kind, const Pose&);
}

class FarmLook : public juce::LookAndFeel_V4
{
public:
    FarmLook();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
};

class SheepEditor;

class Meadow : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Meadow (SheepEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void showStart();
    void showAll();
    void reveal (int index);
    bool follow (double ppq);
private:
    double x2q (float x) const { return from + (to - from) * x / juce::jmax (1, getWidth()); }
    float q2x (double q) const { return (float) ((q - from) / (to - from) * getWidth()); }
    float ground (float x) const;
    float sizeOf (int index) const;
    int at (juce::Point<float>) const;
    int edge (float x, bool& isStart) const;
    juce::Rectangle<int> strip() const { return getLocalBounds().removeFromBottom (14); }
    void lay (double a, double len);
    SheepEditor& ed;
    double from = 0, to = 24, dragA = 0, dragB = 0;
    enum Mode { nothing, lift, trim, fresh, scroll } mode = nothing;
    int hover = -1, held = -1;
    bool heldStart = false, pushed = false;
    std::vector<float> before;
};

/** One kind of sheep: how short to shear the whole flock. */
class FlockCard : public juce::Component
{
public:
    FlockCard (SheepEditor&, int kind);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
private:
    using APVTS = juce::AudioProcessorValueTreeState;
    SheepEditor& ed;
    const int kind;
    int count = 0;
    juce::TextButton on, tame;
    juce::Slider gain, sense, amount;
    std::unique_ptr<APVTS::ButtonAttachment> onA, tameA;
    std::unique_ptr<APVTS::SliderAttachment> gainA, senseA, amountA;
};

/** Four points on a line: the tone of the chosen sheep. */
class ToneView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ToneView (SheepEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    juce::Point<float> place (float hz, float dB) const;
    int hit (juce::Point<float>) const;
    SheepEditor& ed;
    int held = -1;
    bool pushed = false;
};

class SheepEditor : public juce::AudioProcessorEditor, private juce::ChangeListener, private juce::Timer
{
public:
    explicit SheepEditor (SheepProcessor&);
    ~SheepEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void choose (int index, bool add);
    void refresh();
    void removeChosen();
    const Sheep* one() const;                 // the sheep shown in the side pen
    int oneIndex() const { return chosen.empty() ? -1 : *chosen.begin(); }
    SheepProcessor& proc;
    std::set<int> chosen;
    int lastKind = kindS;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    juce::String statusLine() const;
    void listenHere();

    FarmLook style;
    juce::TooltipWindow tips { this, 600 };
    juce::TextButton record, undo, whole, removedButton, bypassButton, play, swap, original, loose, remove;
    juce::Slider own, shift, fade;
    Meadow meadow;
    ToneView tone;
    juce::OwnedArray<FlockCard> cards;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> removedA, bypassA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> fadeA;
    juce::String status;
    juce::Rectangle<int> statusArea, pen;
    size_t seenCount = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SheepEditor)
};
