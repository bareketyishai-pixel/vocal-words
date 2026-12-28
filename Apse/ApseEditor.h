// Apse - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "ApseProcessor.h"

/** A concert stage at night, seen from above. Oak risers in a half circle, one light for every singer. */
namespace night
{
    const juce::Colour sky (0xff0d1220), panel (0xff141a2b), raised (0xff1f273c), line (0xff2a334b), bed (0xff080b14);
    const juce::Colour ivory (0xfff4efe4), mist (0xffb3bacb), dim (0xff8a93a8), brass (0xffe8b45a);
    juce::Font text (float, bool bold = false);
    juce::Colour of (int section);
}

class NightLook : public juce::LookAndFeel_V4
{
public:
    NightLook();
    bool rtl = true;
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawPopupMenuBackground (juce::Graphics& g, int, int) override { g.fillAll (night::raised); }
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool, bool, const juce::String&, const juce::String&, const juce::Drawable*, const juce::Colour*) override;
    juce::Font getPopupMenuFont() override { return night::text (16); }
};

class ApseEditor;

class Stage : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Stage (ApseEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { held = -1; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool settle();                       // lets the lights follow; true while something moves
private:
    juce::Point<float> front() const { return { (float) getWidth() / 2, (float) getHeight() - 34 }; }
    float reach() const { return juce::jmin ((float) getWidth() * 0.44f, ((float) getHeight() - 44) / 1.18f); }
    juce::Point<float> spot (float x, float depth) const { return front() + juce::Point<float> (x * reach() * 1.12f, -depth * reach()); }
    int at (juce::Point<float>) const;
    ApseEditor& ed;
    std::vector<float> glow, born;
    float wall = 1;
    int hover = -1, held = -1;
};

/** The recording as one line of light; click to jump. */
class Ribbon : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Ribbon (ApseProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override { proc.seek (proc.seconds() * juce::jlimit (0.0, 1.0, (double) e.x / juce::jmax (1, getWidth()))); repaint(); }
private:
    ApseProcessor& proc;
};

/** Click to save, drag to carry the choir straight into the song. */
class CarryButton : public juce::TextButton
{
public:
    std::function<void()> carry;
    void mouseDrag (const juce::MouseEvent& e) override { if (! gone && isEnabled() && e.getDistanceFromDragStart() > 6) { gone = true; setState (buttonNormal); if (carry) carry(); } }
    void mouseDown (const juce::MouseEvent& e) override { gone = false; TextButton::mouseDown (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (! gone) TextButton::mouseUp (e); }
private:
    bool gone = false;
};

class ApseEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, public juce::DragAndDropContainer, private juce::ChangeListener, private juce::Timer
{
public:
    explicit ApseEditor (ApseProcessor&);
    ~ApseEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;
    void setLanguage (bool hebrew, bool remember);
    juce::String t (const char* hebrew, const char* english) const { return heb ? he (hebrew) : juce::String::fromUTF8 (english); }
    juce::String who (const Person&) const;
    ApseProcessor& proc;
    bool heb = true;
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    void refresh();
    void words();
    juce::String status() const;
    void choose();
    void set (const char* id, float v) { auto* p = proc.params.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); refresh(); }
    juce::Rectangle<int> flip (juce::Rectangle<int> r) const { return heb ? r : r.withX (getWidth() - r.getRight()); }

    NightLook style;
    juce::TooltipWindow tips { this, 600 };
    Stage stage; Ribbon ribbon;
    juce::TextButton openButton, playButton, language, homeButton, scaleButton;
    CarryButton carry;
    juce::TextButton kinds[numKinds], parts[numParts], rooms[3];
    juce::Slider count, together, colour, wet, lead;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att[5];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> partAtt[numParts];
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String note; juce::uint32 noteAt = 0;
    juce::Rectangle<int> cols[4], statusArea, nameArea;
    struct Label2 { juce::Rectangle<int> r; juce::String left, right; }; std::vector<Label2> labels;
    bool dropping = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ApseEditor)
};
