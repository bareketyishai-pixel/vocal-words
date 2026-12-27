// Molten - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <set>
#include "MoltenProcessor.h"

/** A glass workshop in low light. Notes are bodies of glass: off-pitch they glow, in tune they cool down. */
namespace glass
{
    const juce::Colour room (0xff15181a), panel (0xff1b1f21), raised (0xff23282a), line (0xff2c3234), lane (0xff1f2426), laneDark (0xff171a1c), bed (0xff0e1011);
    const juce::Colour light (0xffe9ebe7), soft (0xffcfd5d1), dim (0xff98a09d), cool (0xff5fd3c3), hot (0xffff8a3c), ember (0xffffb27a);
    juce::Font text (float, bool bold = false);
    juce::String noteName (int midi);
}

class GlassLook : public juce::LookAndFeel_V4
{
public:
    GlassLook();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool, bool, const juce::String&, const juce::String&, const juce::Drawable*, const juce::Colour*) override;
    juce::Font getPopupMenuFont() override { return glass::text (16); }
};

class MoltenEditor;
enum class Tool { pitch, vibrato, time, volume, colour, cut };

/** One of the tools above the notes, with its own little drawing. */
class ToolButton : public juce::Button
{
public:
    ToolButton (Tool, const juce::String&);
    void paintButton (juce::Graphics&, bool, bool) override;
    const Tool tool;
};

/** A number that is dragged up and down. */
class Dial : public juce::Component, public juce::SettableTooltipClient
{
public:
    juce::String name, shown;
    bool enabled = false;
    std::function<void()> begin;
    std::function<void (float)> drag;       // pixels upwards since the last call
    std::function<void()> reset;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { last = e.y; if (enabled && begin) begin(); }
    void mouseDrag (const juce::MouseEvent& e) override { if (enabled && drag && e.y != last) drag ((float) (last - e.y) * (e.mods.isShiftDown() ? 0.2f : 1.0f)); last = e.y; }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (enabled && reset) reset(); }
private:
    int last = 0;
};

class ScaleKeys : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ScaleKeys (MoltenProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    MoltenProcessor& proc;
};

class Bench : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Bench (MoltenEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void gather();              // collects what has to be drawn
    void fit();
    bool follow (double ppq);
    double from = 0, to = 16;
    float top = 72, rows = 18;
private:
    struct Body { int id, place; const Source* src; Note note; double q0, q1; float land; TimeMap map; };
    static constexpr int keysWide = 62, stripHigh = 14, rulerHigh = 20;
    double x2q (float x) const { return from + (to - from) * (x - keysWide) / juce::jmax (1, getWidth() - keysWide); }
    float q2x (double q) const { return (float) (keysWide + (q - from) / (to - from) * (getWidth() - keysWide)); }
    float rowHigh() const { return (float) (getHeight() - stripHigh) / rows; }
    float y (float midi) const { return (top - midi + 0.5f) * rowHigh(); }
    float y2midi (float v) const { return top + 0.5f - v / rowHigh(); }
    int at (juce::Point<float>, int* edge = nullptr) const;
    void drawBody (juce::Graphics&, const Body&, bool chosen, bool over);
    void menu (int id);
    juce::Rectangle<int> strip() const { return getLocalBounds().removeFromBottom (stripHigh).withTrimmedLeft (keysWide); }
    std::pair<double, double> extent() const;
    MoltenEditor& ed;
    std::vector<Body> bodies;
    int hover = -1, held = -1, heldEdge = 0;
    enum { idle, work, lasso, scroll, ruler } mode = idle;
    juce::Point<float> began, lastPoint;
    double beganQ = 0, beganFrom = 0, beganTo = 0;
    float beganTop = 0;
    std::map<int, Note> before;
    bool pushed = false, fitted = false;
    int heard = -1000;
    friend class MoltenEditor;
};

class MoltenEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, public juce::DragAndDropContainer, private juce::ChangeListener, private juce::Timer
{
public:
    explicit MoltenEditor (MoltenProcessor&);
    ~MoltenEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;
    void refresh();
    void forChosen (const std::function<void (Note&, Source&)>&, bool undoable);
    void play();
    void setTool (Tool);
    void showHelp (bool b) { help = b; repaint(); }

    MoltenProcessor& proc;
    std::set<int> chosen;
    Tool tool = Tool::pitch;
    Bench bench;
    juce::Rectangle<int> toolBar;
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    void mouseDown (const juce::MouseEvent&) override { if (help) showHelp (false); }
    juce::String status (juce::Colour& dot) const;
    void scaleMenu();
    void gridMenu();
    void chooseFile();
    void saveFile();

    GlassLook style;
    juce::TooltipWindow tips { this, 600 };
    juce::TextButton undo, original, playButton, channel, file, closeFile, save, connect, scaleName, find, gridName;
    juce::Slider tune, steady, quant;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tuneA, steadyA, quantA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> originalA;
    juce::OwnedArray<ToolButton> tools;
    juce::OwnedArray<Dial> dials;
    ScaleKeys keys;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> cols[5];
    bool dropping = false, help = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MoltenEditor)
};
