#include "KaraokeEditor.h"
#include <BinaryData.h>

namespace screen
{
    static juce::Typeface::Ptr face (int k)
    {
        static juce::Typeface::Ptr f[3] {
            juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_500Medium_ttf, BinaryData::IBMPlexSansHebrew_500Medium_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_700Bold_ttf, BinaryData::IBMPlexSansHebrew_700Bold_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::Karantina_700Bold_ttf, BinaryData::Karantina_700Bold_ttfSize) };
        return f[k];
    }
    juce::Font text (float s, bool b) { return juce::Font (juce::FontOptions (face (b ? 1 : 0)).withHeight (s)); }
    juce::Font display (float s)      { return juce::Font (juce::FontOptions (face (2)).withHeight (s)); }
}

ScreenLook::ScreenLook()
{
    setColour (juce::TooltipWindow::backgroundColourId, screen::white);
    setColour (juce::TooltipWindow::textColourId, screen::ink);
    setColour (juce::TooltipWindow::outlineColourId, juce::Colours::transparentBlack);
}

juce::Typeface::Ptr ScreenLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return screen::face (f.isBold() ? 1 : 0);
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void ScreenLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool overIt, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1);
    const bool on = b.getToggleState(), main = b.getComponentID() == "main";
    auto c = on || main ? screen::yellow : screen::lift;
    g.setColour (down ? c.darker (0.15f) : overIt ? c.brighter (0.15f) : c);
    g.fillRoundedRectangle (r, 4);
}

void ScreenLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (b.getToggleState() || b.getComponentID() == "main" ? screen::ink : screen::white);
    g.setFont (screen::text (17, true));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (8, 0), juce::Justification::centred, 1);
}

void ScreenLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    const float cy = (float) y + (float) h / 2, alpha = s.isEnabled() ? 1.0f : 0.45f;
    g.setColour (screen::lift); g.fillRoundedRectangle ((float) x, cy - 2, (float) w, 4, 2);
    g.setColour (screen::yellow.withAlpha (alpha)); g.fillRoundedRectangle ((float) x, cy - 2, pos - (float) x, 4, 2);
    g.setColour (screen::white.withAlpha (alpha)); g.fillEllipse (pos - 8, cy - 8, 16, 16);
}

// ------------------------------------------------------------------ finished pieces

ResultPiece::ResultPiece (KaraokeEditor& e, KaraokeProcessor::Listen k, const juce::String& l) : ed (e), kind (k), label (l)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip (he ("לחיצה משמיעה. גרירה לערוץ ב־Live מוסיפה את הקובץ לפרויקט"));
}

void ResultPiece::paint (juce::Graphics& g)
{
    const bool playingNow = ed.proc.listening() == kind, main = kind == KaraokeProcessor::Listen::karaoke;
    auto r = getLocalBounds().toFloat().reduced (1);
    const auto back = main ? screen::yellow : screen::white, front = screen::ink;
    g.setColour (isMouseOver() ? back.brighter (0.2f) : back);
    g.fillRoundedRectangle (r, 5);
    if (playingNow)
    {
        juce::Graphics::ScopedSaveState s (g);
        juce::Path p; p.addRoundedRectangle (r, 5); g.reduceClipRegion (p);
        g.setColour (front.withAlpha (0.16f));
        g.fillRect (r.withWidth (r.getWidth() * (float) ed.proc.playPosition()));
    }
    g.setColour (front);
    auto icon = r.removeFromRight (54).withSizeKeepingCentre (18, 20);
    if (playingNow) { g.fillRect (icon.removeFromLeft (6)); g.fillRect (icon.removeFromRight (6)); }
    else { juce::Path p; p.addTriangle (icon.getX(), icon.getY(), icon.getX(), icon.getBottom(), icon.getRight(), icon.getCentreY()); g.fillPath (p); }
    // grip: this can be dragged
    auto grip = r.removeFromLeft (40);
    for (int i = 0; i < 2; ++i) for (int k = 0; k < 3; ++k) g.fillEllipse (grip.getCentreX() - 5 + (float) i * 8, grip.getCentreY() - 9 + (float) k * 8, 3, 3);
    g.setFont (screen::display (34));
    g.drawText (label, r.removeFromTop (r.getHeight() * 0.62f), juce::Justification::bottomRight);
    g.setFont (screen::text (14));
    g.drawText (he ("גררו לערוץ ב־Live"), r, juce::Justification::topRight);
}

void ResultPiece::mouseDown (const juce::MouseEvent&) { dragged = false; }

void ResultPiece::mouseDrag (const juce::MouseEvent& e)
{
    if (dragged || e.getDistanceFromDragStart() < 6) return;
    dragged = true;
    const auto f = kind == KaraokeProcessor::Listen::karaoke ? ed.proc.song.karaoke : ed.proc.song.vocals;
    if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

void ResultPiece::mouseUp (const juce::MouseEvent&)
{
    if (! dragged) ed.proc.listen (ed.proc.listening() == kind ? KaraokeProcessor::Listen::off : kind);
}

// ------------------------------------------------------------------ window

KaraokeEditor::KaraokeEditor (KaraokeProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      karaoke (*this, KaraokeProcessor::Listen::karaoke, he ("קריוקי")), vocals (*this, KaraokeProcessor::Listen::vocals, he ("שירה לבד"))
{
    setLookAndFeel (&style);
    pick.setComponentID ("main");
    pick.onClick = [this] { choose(); };
    stop.setButtonText (he ("עצירה"));
    stop.onClick = [this] { proc.separator.cancel(); };
    folder.setButtonText (he ("פתיחת התיקייה"));
    folder.onClick = [this] { proc.song.karaoke.revealToUser(); };
    instant.setButtonText (he ("קריוקי מיידי"));
    instant.setClickingTogglesState (true);
    instant.setTooltip (he ("מחליש את השירה במה שמתנגן עכשיו בערוץ, בלי לחכות. פחות נקי מההפרדה המלאה"));
    amount.setSliderStyle (juce::Slider::LinearHorizontal);
    amount.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    amount.setTitle (he ("כמה להחליש את השירה"));
    ba = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.params, "instant", instant);
    sa = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, "amount", amount);
    for (auto* c : std::initializer_list<juce::Component*> { &pick, &stop, &folder, &instant, &amount, &karaoke, &vocals }) addAndMakeVisible (c);
    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (560, 420, 1400, 900);
    setSize (720, 480);
    refresh();
    startTimerHz (24);
}

KaraokeEditor::~KaraokeEditor() { proc.removeChangeListener (this); setLookAndFeel (nullptr); }

bool KaraokeEditor::isInterestedInFileDrag (const juce::StringArray& f)
{
    return ! proc.separator.busy() && f.size() == 1 && Separator::formats().findFormatForFileExtension (juce::File (f[0]).getFileExtension()) != nullptr;
}

void KaraokeEditor::filesDropped (const juce::StringArray& f, int, int) { over = false; begin (juce::File (f[0])); }

void KaraokeEditor::mouseUp (const juce::MouseEvent& e)
{
    if (stageArea.contains (e.getPosition()) && ! proc.separator.busy() && ! proc.song.ready()) choose();
}

void KaraokeEditor::choose()
{
    chooser = std::make_unique<juce::FileChooser> (he ("בחירת שיר"), juce::File::getSpecialLocation (juce::File::userMusicDirectory), Separator::formats().getWildcardForAllFormats());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
    {
        if (c.getResult().existsAsFile()) begin (c.getResult());
    });
}

void KaraokeEditor::begin (const juce::File& f)
{
    proc.listen (KaraokeProcessor::Listen::off);
    working = f.getFileNameWithoutExtension();
    proc.separator.start (f);
    refresh();
}

juce::String KaraokeEditor::status() const
{
    using S = Separator::Stage;
    const auto pct = juce::String (juce::roundToInt (proc.separator.getProgress() * 100)) + "%";
    switch (proc.separator.getStage())
    {
        case S::downloading: return he ("מוריד את מודל ההפרדה, פעם אחת בלבד (84 מגה): ") + pct;
        case S::reading:     return he ("קורא את השיר");
        case S::working:
        {
            const int s = proc.separator.secondsLeft();
            if (s < 0) return he ("מוריד את השירה");
            return he ("מוריד את השירה. נשארו בערך ") + (s >= 90 ? juce::String (juce::roundToInt (s / 60.0)) + he (" דקות") : juce::String (juce::jmax (1, s)) + he (" שניות"));
        }
        case S::saving:      return he ("שומר");
        case S::failed:      return proc.separator.getError();
        case S::idle: break;
    }
    return proc.song.ready() ? he ("מוכן. נשמר גם בתיקייה Karaoke Maker במוזיקה") : he ("קובץ WAV או MP3, עד 15 דקות");
}

void KaraokeEditor::refresh()
{
    const bool busy = proc.separator.busy() || testProgress >= 0, ready = proc.song.ready() && ! busy;
    pick.setButtonText (proc.song.ready() ? he ("שיר אחר") : he ("בחירת שיר"));
    pick.setVisible (! busy);
    stop.setVisible (busy);
    folder.setVisible (ready);
    karaoke.setVisible (ready); vocals.setVisible (ready);
    amount.setEnabled (instant.getToggleState());
    lastStatus = status();
    resized();
    repaint();
}

void KaraokeEditor::timerCallback()
{
    if (status() != lastStatus) refresh();
    if (proc.separator.busy()) repaint (stageArea);
    if (proc.listening() != KaraokeProcessor::Listen::off) { karaoke.repaint(); vocals.repaint(); }
    if (amount.isEnabled() != instant.getToggleState()) amount.setEnabled (instant.getToggleState());
}

void KaraokeEditor::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (54);
    bar = r.removeFromBottom (72);
    stageArea = r;
    auto actions = r.removeFromBottom (54).withTrimmedBottom (14);
    const int w = 150;
    if (folder.isVisible())
    {
        auto pair = actions.withSizeKeepingCentre (w * 2 + 10, 40);
        pick.setBounds (pair.removeFromRight (w)); folder.setBounds (pair.removeFromLeft (w));
    }
    else pick.setBounds (actions.withSizeKeepingCentre (w, 40));
    stop.setBounds (actions.withSizeKeepingCentre (120, 40));
    if (karaoke.isVisible())
    {
        auto row = r.removeFromBottom (92).withTrimmedBottom (12);
        row = row.withSizeKeepingCentre (juce::jmin (620, row.getWidth() - 48), row.getHeight());
        karaoke.setBounds (row.removeFromRight (row.getWidth() * 56 / 100).withTrimmedLeft (6));
        vocals.setBounds (row.withTrimmedRight (6));
    }
    auto b = bar.reduced (20, 16);
    instant.setBounds (b.removeFromRight (150));
    b.removeFromRight (18);
    amount.setBounds (b.removeFromRight (juce::jmin (200, b.getWidth() / 2)));
}

void KaraokeEditor::paint (juce::Graphics& g)
{
    g.fillAll (over ? screen::lift : screen::blue);
    g.setColour (screen::white); g.setFont (screen::text (18, true));
    g.drawText ("Karaoke Maker", 0, 8, getWidth() - 20, 24, juce::Justification::centredRight);
    g.setColour (screen::pale); g.setFont (screen::text (13));
    g.drawText (juce::String::fromUTF8 ("© Bareket Studio"), 0, 30, getWidth() - 20, 18, juce::Justification::centredRight);

    // The words on the screen, and the yellow that runs over them
    const bool busy = proc.separator.busy() || testProgress >= 0, ready = proc.song.ready() && ! busy;
    juce::String words = busy ? (working.isNotEmpty() ? working : proc.song.title) : ready ? proc.song.title : he ("גררו לכאן שיר");
    if (over) words = he ("אפשר לשחרר");
    auto area = stageArea.withTrimmedBottom (54 + (ready ? 92 : 0)).reduced (28, 0);
    auto line = area.removeFromBottom (34);
    float size = juce::jlimit (34.0f, 84.0f, (float) area.getHeight() * 0.62f);
    const float want = juce::GlyphArrangement::getStringWidth (screen::display (size), words);
    if (want > (float) area.getWidth()) size = juce::jmax (30.0f, size * (float) area.getWidth() / want);
    const auto font = screen::display (size);
    const int tw = juce::jmin (area.getWidth(), (int) juce::GlyphArrangement::getStringWidth (font, words) + 6);
    auto box = area.withSizeKeepingCentre (tw, area.getHeight());
    g.setFont (font);
    auto draw = [&] (juce::Colour c)
    {
        g.setColour (screen::deep); g.drawFittedText (words, box.translated (0, juce::jmax (2, (int) (size / 26))), juce::Justification::centred, 1, 1.0f);
        g.setColour (c);            g.drawFittedText (words, box, juce::Justification::centred, 1, 1.0f);
    };
    draw (screen::white);
    const float p = testProgress >= 0 ? testProgress : proc.separator.getProgress();
    if (busy || ready)
    {
        const bool rtl = [&] { for (auto t = words.getCharPointer(); ! t.isEmpty(); ++t) { if (*t >= 0x590 && *t < 0x700) return true; if (juce::CharacterFunctions::isLetter (*t)) return false; } return true; }();
        const int cut = ready ? box.getWidth() : juce::roundToInt (p * (float) box.getWidth());
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (rtl ? box.withTrimmedLeft (box.getWidth() - cut) : box.withWidth (cut));
        draw (screen::yellow);
    }
    const bool bad = proc.separator.getStage() == Separator::Stage::failed;
    g.setColour (bad ? screen::alarm : screen::pale); g.setFont (screen::text (17));
    g.drawFittedText (testProgress >= 0 ? he ("מוריד את השירה. נשארו בערך 40 שניות") : lastStatus, line, juce::Justification::centred, 1);

    g.setColour (screen::deep); g.fillRect (bar);
    g.setColour (screen::pale); g.setFont (screen::text (14));
    g.drawFittedText (he ("פועל ישר על מה שמתנגן בערוץ"), bar.reduced (20, 0).withRight (amount.getX() - 14), juce::Justification::centredRight, 2);
}
