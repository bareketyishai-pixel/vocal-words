// Vocal Words - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include <set>

/** An editing room: words on splicing tape, marked with a grease pencil in one colour per effect. */
namespace look
{
    const juce::Colour room (0xff22282a), bench (0xff2c3436), rail (0xff3b4548), tape (0xff4a3a32), tapeEdge (0xff33271f);
    const juce::Colour leader (0xffe9e8df), ink (0xff1b2022), soft (0xffaab6b6), rec (0xffe2463c);
    const juce::Colour delay (0xfff2c02e), reverb (0xff5fb2ea), stutter (0xffff7a59);
    juce::Font text (float size, bool bold = false);
    juce::Font display (float size);
    juce::Colour ofFx (int fx);
}

class StudioLook : public juce::LookAndFeel_V4
{
public:
    StudioLook();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return look::text (15); }
    juce::Font getPopupMenuFont() override { return look::text (15); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
};

class VocalWordsEditor;

/** The recording as a strip of tape, left to right like the arrangement in Live. */
class TapeView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TapeView (VocalWordsEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void fit();
    void reveal (const Word&);
    bool follow (double ppq);
    double x2q (float x) const { return from + (to - from) * x / juce::jmax (1, getWidth()); }
    float q2x (double q) const { return (float) ((q - from) / (to - from) * getWidth()); }
private:
    int hitEdge (float x, bool& isStart) const;
    VocalWordsEditor& ed;
    double from = 0, to = 32, dragA = 0, dragB = 0;
    enum { none, edge, region } mode = none;
    int dragWord = -1;
    bool dragStart = false, pushed = false;
};

/** The lyrics, right to left. */
class LyricsView : public juce::Component
{
public:
    explicit LyricsView (VocalWordsEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    int layoutFor (int width);
    juce::Rectangle<int> boxOf (int i) const { return i >= 0 && i < (int) boxes.size() ? boxes[(size_t) i] : juce::Rectangle<int>(); }
private:
    int at (juce::Point<int>) const;
    VocalWordsEditor& ed;
    std::vector<juce::Rectangle<int>> boxes;
    std::unique_ptr<juce::TextEditor> field;
    int anchor = -1;
    friend class VocalWordsEditor;
};

struct Knob : juce::Component
{
    Knob (const juce::String& name, juce::Colour);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
    juce::String title;
};

/** One effect: a wide marking button, and its controls. */
class FxStrip : public juce::Component
{
public:
    FxStrip (VocalWordsEditor&, int fx, const juce::String& name);
    void resized() override;
    void paint (juce::Graphics&) override;
    void knob (const char* id, const juce::String& name);
    void choice (const char* id, const juce::String& name);
    void toggle (const char* id, const juce::String& name);
    void refresh();
    juce::TextButton mark;
private:
    using APVTS = juce::AudioProcessorValueTreeState;
    VocalWordsEditor& ed;
    const int fx;
    juce::String name;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<APVTS::SliderAttachment> sa;
    juce::ComboBox combo;
    juce::String comboTitle;
    std::unique_ptr<APVTS::ComboBoxAttachment> ca;
    juce::TextButton tog;
    std::unique_ptr<APVTS::ButtonAttachment> ba;
};

class VocalWordsEditor : public juce::AudioProcessorEditor, private juce::ChangeListener, private juce::Timer
{
public:
    explicit VocalWordsEditor (VocalWordsProcessor&);
    ~VocalWordsEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void select (int word, bool add, bool range = false, int rangeFrom = -1);
    void selectionChanged();
    void toggleFx (int fx);
    void removeSelected();
    void addRegion (double a, double b);
    void refresh();
    void showLyricsPage (bool);

    VocalWordsProcessor& proc;
    std::set<int> chosen;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    juce::String statusLine() const;

    StudioLook style;
    juce::TooltipWindow tips { this, 600 };
    juce::TextButton recButton, lyricsButton, undoButton, removeButton, fitButton, applyLyrics, closeLyrics;
    TapeView tapeView;
    LyricsView lyricsView;
    juce::Viewport scroller;
    juce::TextEditor lyricsField;
    FxStrip delay, reverb, stutter;
    Knob amount, output;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputAttachment;
    juce::String status;
    bool lyricsPage = false;
    int playingWord = -1;
    size_t lastCount = 0;
    juce::Rectangle<int> statusArea, benchArea;
    friend class LyricsView;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalWordsEditor)
};
