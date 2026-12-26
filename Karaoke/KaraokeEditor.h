// Karaoke Maker - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "KaraokeProcessor.h"

/** The karaoke screen itself: plain blue, white words, and yellow that sweeps across them. */
namespace screen
{
    const juce::Colour blue (0xff1a3fa8), deep (0xff122c78), lift (0xff2a55cb), white (0xffffffff), pale (0xffcfdcff), yellow (0xffffde2e), ink (0xff0c1a44), alarm (0xffffb3a6);
    juce::Font text (float, bool bold = false);
    juce::Font display (float);
}

class ScreenLook : public juce::LookAndFeel_V4
{
public:
    ScreenLook();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
};

class KaraokeEditor;

/** A finished file: press to listen, drag to put it in Live. */
class ResultPiece : public juce::Component, public juce::SettableTooltipClient
{
public:
    ResultPiece (KaraokeEditor&, KaraokeProcessor::Listen, const juce::String&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    KaraokeEditor& ed;
    const KaraokeProcessor::Listen kind;
    juce::String label;
    bool dragged = false;
};

class KaraokeEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, public juce::DragAndDropContainer,
                      private juce::ChangeListener, private juce::Timer
{
public:
    explicit KaraokeEditor (KaraokeProcessor&);
    ~KaraokeEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { over = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { over = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;
    void mouseUp (const juce::MouseEvent&) override;
    KaraokeProcessor& proc;
    void showForTest (const juce::String& name, float progress) { working = name; testProgress = progress; repaint(); }
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    void refresh();
    void choose();
    void begin (const juce::File&);
    juce::String status() const;
    ScreenLook style;
    juce::TooltipWindow tips { this, 600 };
    juce::TextButton pick, stop, folder, instant;
    juce::Slider amount;
    ResultPiece karaoke, vocals;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ba;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sa;
    juce::String working, lastStatus;
    juce::Rectangle<int> stageArea, bar;
    float testProgress = -1;
    bool over = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaraokeEditor)
};
