#include "ApseEditor.h"
#include <BinaryData.h>

namespace night
{
    static juce::Typeface::Ptr typeface (int k)
    {
        static juce::Typeface::Ptr f[2] { juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_500Medium_ttf, BinaryData::IBMPlexSansHebrew_500Medium_ttfSize), juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_700Bold_ttf, BinaryData::IBMPlexSansHebrew_700Bold_ttfSize) };
        return f[k];
    }
    juce::Font text (float s, bool b) { return juce::Font (juce::FontOptions (typeface (b ? 1 : 0)).withHeight (s)); }
    juce::Colour of (int s) { static const juce::uint32 c[] { 0xffffe2a0, 0xffffb287, 0xffa9cdf5, 0xff7d9bf0, 0xfffff3cf }; return juce::Colour (c[juce::jlimit (0, 4, s)]); }
    static float widthOf (const juce::String& s, float h, bool b) { return juce::GlyphArrangement::getStringWidth (text (h, b), s); }
}
using namespace night;
static const char* notesOf[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char* scaleHe[] { "מז׳ור", "מינור", "מינור הרמוני", "דורי", "מיקסולידי", "אהבה רבה", "כל הצלילים" };
static const char* scaleEn[] { "major", "minor", "harmonic minor", "dorian", "mixolydian", "Ahava Raba", "all notes" };

NightLook::NightLook()
{
    setColour (juce::TooltipWindow::backgroundColourId, ivory); setColour (juce::TooltipWindow::textColourId, sky); setColour (juce::TooltipWindow::outlineColourId, juce::Colours::transparentBlack);
}
juce::Typeface::Ptr NightLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return typeface (f.isBold() ? 1 : 0);
    return LookAndFeel_V4::getTypefaceForFont (f);
}
void NightLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto id = b.getComponentID(); const bool on = b.getToggleState();
    auto c = id == "main" ? brass : on ? ivory : id == "quiet" ? juce::Colours::transparentBlack : raised;
    if (! b.isEnabled()) c = c.withMultipliedAlpha (0.35f);
    else if (over && ! on) c = c.isTransparent() ? raised : c.brighter (0.12f);
    if (down) c = c.darker (0.15f);
    if (! c.isTransparent()) { g.setColour (c); g.fillRoundedRectangle (r, 5); }
}
void NightLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto id = b.getComponentID(); const bool on = b.getToggleState(), main = id == "main";
    g.setColour (main || on ? juce::Colour (0xff17130a) : b.isEnabled() ? ivory : dim);
    g.setFont (text (15.5f, main || on));
    auto r = b.getLocalBounds().reduced (7, 0);
    if (id == "field")
    {
        auto a = (rtl ? r.removeFromLeft (13) : r.removeFromRight (13)).toFloat().withSizeKeepingCentre (8, 4.5f);
        juce::Path p; p.startNewSubPath (a.getTopLeft()); p.lineTo (a.getCentreX(), a.getBottom()); p.lineTo (a.getTopRight());
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.drawFittedText (b.getButtonText(), r, juce::Justification::centred, 1, 0.8f);
}
void NightLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    const float cy = (float) y + (float) h / 2, X = (float) x, W = (float) w;
    g.setColour (bed); g.fillRoundedRectangle (X, cy - 2.5f, W, 5, 2.5f);
    const bool middle = s.getMinimum() < 0;
    const float zero = middle ? X + W / 2 : rtl ? X + W : X;
    g.setColour (brass); g.fillRoundedRectangle (juce::jmin (zero, pos), cy - 2.5f, std::abs (pos - zero), 5, 2.5f);
    if (middle) { g.setColour (dim); g.fillRect (zero - 0.5f, cy - 6, 1.0f, 12.0f); }
    g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillEllipse (pos - 8, cy - 6.5f, 16, 16);
    g.setColour (s.isMouseOverOrDragging() ? juce::Colours::white : ivory); g.fillEllipse (pos - 8, cy - 8, 16, 16);
}
void NightLook::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& a, bool sep, bool active, bool over, bool ticked, bool, const juce::String& s, const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (sep) { g.setColour (line); g.fillRect (a.withSizeKeepingCentre (a.getWidth() - 16, 1)); return; }
    if (over && active) { g.setColour (brass); g.fillRect (a); }
    g.setColour (over && active ? sky : ticked ? brass : ivory); g.setFont (text (16, ticked));
    g.drawText (s, a.reduced (14, 0), rtl ? juce::Justification::centredRight : juce::Justification::centredLeft);
}

// ================================================================ the stage

void Stage::paint (juce::Graphics& g)
{
    const auto f = front(); const float R = reach(), W = (float) getWidth(), H = (float) getHeight();
    g.fillAll (sky);
    // the walls grow with the room
    {
        const float k = 1.06f + 0.06f * wall;
        juce::Path p; const float rx = R * 1.12f * k, ry = R * k;
        p.startNewSubPath (f.x - rx, H); p.lineTo (f.x - rx, f.y);
        for (int i = 0; i <= 80; ++i) { const float a = juce::MathConstants<float>::pi * (float) i / 80; p.lineTo (f.x - std::cos (a) * rx, f.y - std::sin (a) * ry); }
        p.lineTo (f.x + rx, H); p.closeSubPath();
        g.setColour (juce::Colour (0xff121829)); g.fillPath (p);
        g.setColour (juce::Colour (0xff3a4663)); g.strokePath (p, juce::PathStrokeType (1.4f));
        if (wall > 1.3f)      // the ribs of a church
        {
            g.setColour (juce::Colour (0xff3a4663).withAlpha (juce::jlimit (0.0f, 1.0f, (wall - 1.3f) * 1.4f)));
            for (int i = 1; i < 8; ++i) { const float a = juce::MathConstants<float>::pi * (float) i / 8, c = std::cos (a), s = std::sin (a); g.drawLine (f.x - c * rx, f.y - s * ry, f.x - c * rx * 0.95f, f.y - s * ry * 0.95f, 2.0f); }
        }
    }
    g.reduceClipRegion (getLocalBounds());
    // oak risers, plank by plank, each one a step higher and a little lighter
    const float edges[] { 1.05f, 0.83f, 0.61f, 0.36f };
    const juce::Colour oak[] { juce::Colour (0xff4d3724), juce::Colour (0xff432f1f), juce::Colour (0xff38281b) };
    for (int k = 0; k < 3; ++k)
    {
        const float a = R * edges[k], b = R * edges[k + 1];
        juce::Path band; const int n = 90;
        for (int i = 0; i <= n; ++i) { const float q = juce::jmap ((float) i / n, 0.06f, 3.0816f); const juce::Point<float> p (f.x - std::cos (q) * a * 1.12f, f.y - std::sin (q) * a); if (i == 0) band.startNewSubPath (p); else band.lineTo (p); }
        for (int i = n; i >= 0; --i) { const float q = juce::jmap ((float) i / n, 0.06f, 3.0816f); band.lineTo (f.x - std::cos (q) * b * 1.12f, f.y - std::sin (q) * b); }
        band.closeSubPath();
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillPath (band, juce::AffineTransform::translation (0, 5));
        g.setGradientFill (juce::ColourGradient (oak[k].brighter (0.10f), f.x, f.y - a, oak[k].darker (0.55f), f.x + a, f.y, true)); g.fillPath (band);
        g.setColour (juce::Colours::black.withAlpha (0.22f));
        const int planks = 26 - k * 5;
        for (int i = 1; i < planks; ++i) { const float q = juce::jmap ((float) i / (float) planks, 0.06f, 3.0816f); g.drawLine (f.x - std::cos (q) * a * 1.12f, f.y - std::sin (q) * a, f.x - std::cos (q) * b * 1.12f, f.y - std::sin (q) * b, 1.0f); }
        juce::Path lip; for (int i = 0; i <= n; ++i) { const float q = juce::jmap ((float) i / n, 0.06f, 3.0816f); const juce::Point<float> p (f.x - std::cos (q) * b * 1.12f, f.y - std::sin (q) * b); if (i == 0) lip.startNewSubPath (p); else lip.lineTo (p); }
        g.setColour (juce::Colour (0xffa87b4c).withAlpha (0.55f)); g.strokePath (lip, juce::PathStrokeType (1.3f));
    }
    // the conductor's stand
    g.setColour (juce::Colour (0xff4d3724)); g.fillRoundedRectangle (f.x - 21, f.y - 10, 42, 20, 3); g.setColour (ivory.withAlpha (0.85f)); g.fillRect (f.x - 12, f.y - 5, 11.0f, 9.0f); g.fillRect (f.x + 1, f.y - 5, 11.0f, 9.0f);

    const auto st = ed.proc.state();
    const auto& all = ed.proc.people();
    const bool empty = all.empty();
    std::vector<Person> show = all;
    if (empty) { Wishes w; w.kind = (int) ed.proc.value ("kind"); w.count = (int) ed.proc.value ("count"); show = gather (w, 57); }
    // light on the wood first, people above it
    for (size_t i = 0; i < show.size() && ! empty; ++i)
    {
        const float v = i < glow.size() ? glow[i] : 0, b = i < born.size() ? born[i] : 0; const auto p = spot (show[i].x, show[i].depth);
        const float r = 24 + 26 * v, a = b * (0.13f + 0.42f * v);
        if (a < 0.01f) continue;
        juce::ColourGradient q (of (show[i].section).withAlpha (a), p.x, p.y, of (show[i].section).withAlpha (0.0f), p.x + r, p.y, true); q.addColour (0.45, of (show[i].section).withAlpha (a * 0.35f));
        g.setGradientFill (q); g.fillEllipse (p.x - r, p.y - r, r * 2, r * 2);
    }
    for (size_t i = 0; i < show.size(); ++i)
    {
        const auto p = spot (show[i].x, show[i].depth); const float v = i < glow.size() ? glow[i] : 0, b = empty ? 0 : i < born.size() ? born[i] : 0;
        const bool sel = (int) i == hover || (int) i == held; const float r = 6.0f + 2.2f * v + (sel ? 1.5f : 0.0f);
        g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillEllipse (p.x - r, p.y - r + 2.5f, r * 2, r * 2);
        g.setColour (juce::Colour (0xff57606f).interpolatedWith (of (show[i].section).interpolatedWith (juce::Colours::white, 0.5f * v), b)); g.fillEllipse (p.x - r, p.y - r, r * 2, r * 2);
        if (sel && ! empty) { g.setColour (ivory); g.drawEllipse (p.x - r - 3.5f, p.y - r - 3.5f, r * 2 + 7, r * 2 + 7, 1.4f); }
    }
    const int tag = held >= 0 ? held : hover;
    if (tag >= 0 && tag < (int) all.size())
    {
        const auto s = ed.who (all[(size_t) tag]); const auto p = spot (all[(size_t) tag].x, all[(size_t) tag].depth); const float w = widthOf (s, 14.5f, true) + 18;
        juce::Rectangle<float> r (juce::jlimit (4.0f, W - w - 4, p.x - w / 2), p.y > 48 ? p.y - 40 : p.y + 16, w, 24);
        g.setColour (ivory); g.fillRoundedRectangle (r, 5); g.setColour (sky); g.setFont (text (14.5f, true)); g.drawText (s, r, juce::Justification::centred);
    }
    if (empty)
    {
        juce::String a = ed.t ("גוררים לכאן הקלטה של קול אחד", "Drop a recording of one voice here"), b = ed.t ("והמקהלה מתחילה לשיר אותה לבד, באותן מילים", "and the choir starts singing it by itself, in the same words");
        if (st == ApseProcessor::State::listening) { a = ed.t ("המקהלה מקשיבה לך", "The choir is listening to you"); b = ed.t ("לומדת את המנגינה, המילים והסולם", "learning the melody, the words and the key"); }
        if (st == ApseProcessor::State::unreadable) { a = ed.t ("את הקובץ הזה לא הצלחתי לפתוח", "This file could not be opened"); b = ed.t ("WAV, AIFF, FLAC ו־MP3 עובדים", "WAV, AIFF, FLAC and MP3 work"); }
        if (st == ApseProcessor::State::noVoice) { a = ed.t ("לא מצאתי שירה בקובץ", "No singing was found in this file"); b = ed.t ("הכי טוב: הקלטה נקייה של קול אחד, בלי ליווי", "Best is a clean recording of one voice, with no backing"); }
        if (st == ApseProcessor::State::missing) { a = ed.t ("קובץ ההקלטה לא נמצא במקום שלו", "The recording is no longer where it was"); b = ed.t ("גוררים אותו לכאן שוב, וההגדרות נשארות", "Drop it here again; your settings are kept"); }
        const float w = juce::jmax (widthOf (a, 25, true), widthOf (b, 16.5f, false)) + 60;
        juce::Rectangle<float> r (f.x - w / 2, f.y - R * 0.62f, w, 96);
        g.setColour (sky.withAlpha (0.93f)); g.fillRoundedRectangle (r, 8);
        g.setColour (ivory); g.setFont (text (25, true)); g.drawText (a, r.withTrimmedTop (15).withHeight (34), juce::Justification::centred);
        g.setColour (mist); g.setFont (text (16.5f)); g.drawText (b, r.withTrimmedTop (52).withHeight (26), juce::Justification::centred);
    }
}

bool Stage::settle()
{
    const auto n = ed.proc.people().size(); bool busy = false;
    glow.resize (n, 0); born.resize (n, 0);
    auto go = [&] (float& v, float to, float k) { if (std::abs (v - to) < 0.004f) { v = to; return; } v += k * (to - v); busy = true; };
    for (size_t i = 0; i < n; ++i) { const float w = std::pow (ed.proc.glow ((int) i), 0.7f); go (glow[i], w, w > glow[i] ? 0.55f : 0.18f); if (! ed.proc.arrived ((int) i)) { if (born[i] != 0) busy = true; born[i] = 0; } else go (born[i], 1, 0.16f); }
    go (wall, ed.proc.value ("room"), 0.14f);
    return busy;
}

int Stage::at (juce::Point<float> p) const
{
    int best = -1; float d = 20; const auto& all = ed.proc.people();
    for (int i = 0; i < (int) all.size(); ++i) if (const float q = spot (all[(size_t) i].x, all[(size_t) i].depth).getDistanceFrom (p); q < d) { d = q; best = i; }
    return best;
}
void Stage::mouseMove (const juce::MouseEvent& e) { const int h = at (e.position); if (h != hover) { hover = h; setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); repaint(); } }
void Stage::mouseDown (const juce::MouseEvent& e) { ed.grabKeyboardFocus(); held = at (e.position); repaint(); }
void Stage::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0) return;
    const auto f = front(); ed.proc.move (held, juce::jlimit (-1.0f, 1.0f, (e.position.x - f.x) / (reach() * 1.12f)), juce::jlimit (0.05f, 1.0f, (f.y - e.position.y) / reach())); repaint();
}
void Stage::mouseDoubleClick (const juce::MouseEvent& e) { if (const int i = at (e.position); i >= 0) { const auto p = ed.proc.people()[(size_t) i]; ed.proc.move (i, p.home, p.homeDepth); repaint(); } }

void Ribbon::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); g.setColour (bed); g.fillRect (r);
    const auto& p = proc.outline(); if (p.empty()) return;
    const float now = (float) (proc.position() / juce::jmax (0.01, proc.seconds())) * r.getWidth(), mid = r.getCentreY();
    juce::Path a; const int n = getWidth() / 2;
    auto H = [&] (int i) { return 0.8f + (r.getHeight() * 0.42f) * std::pow (p[(size_t) juce::jlimit (0, (int) p.size() - 1, i * (int) p.size() / juce::jmax (1, n))], 0.7f); };
    for (int i = 0; i <= n; ++i) { if (i == 0) a.startNewSubPath (0, mid - H (0)); else a.lineTo ((float) i * 2, mid - H (i)); }
    for (int i = n; i >= 0; --i) a.lineTo ((float) i * 2, mid + H (i));
    a.closeSubPath();
    g.setColour (juce::Colour (0xff46516e)); g.fillPath (a);
    { juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (0, 0, (int) now, getHeight()); g.setColour (brass); g.fillPath (a); }
    g.setColour (ivory); g.fillRect (now, 0.0f, 1.5f, r.getHeight());
}

// ================================================================ the window

static std::unique_ptr<juce::PropertiesFile> settings()
{
    juce::PropertiesFile::Options o; o.applicationName = "Apse"; o.filenameSuffix = ".settings"; o.folderName = "Bareket Studio"; o.osxLibrarySubFolder = "Application Support";
    return std::make_unique<juce::PropertiesFile> (o);
}

ApseEditor::ApseEditor (ApseProcessor& p) : AudioProcessorEditor (p), proc (p), stage (*this), ribbon (p)
{
    setLookAndFeel (&style);
    addAndMakeVisible (stage); addAndMakeVisible (ribbon);
    auto add = [&] (juce::TextButton& b, const char* id = "") { b.setComponentID (id); b.setWantsKeyboardFocus (false); addAndMakeVisible (b); };
    add (openButton); openButton.onClick = [this] { choose(); };
    add (playButton); playButton.onClick = [this] { proc.play (! proc.isPlaying()); };
    add (carry, "main");
    carry.onClick = [this] { const auto f = proc.save(); note = f.existsAsFile() ? t ("נשמר: ", "Saved: ") + f.getFileName() : t ("השמירה לא הצליחה. כדאי לבדוק שיש מקום בתיקיית המסמכים.", "Saving failed. Please check there is room in your Documents folder."); noteAt = juce::Time::getMillisecondCounter(); if (f.existsAsFile()) f.revealToUser(); repaint(); };
    carry.carry = [this] { const auto f = proc.save(); if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this); };
    add (language, "quiet"); language.onClick = [this] { setLanguage (! heb, true); };
    add (homeButton, "quiet"); homeButton.onClick = [this] { proc.sendHome(); };
    add (scaleButton, "field");
    scaleButton.onClick = [this]
    {
        juce::PopupMenu m, roots; m.setLookAndFeel (&style); const auto s = proc.wishes().scale;
        for (int i = 0; i < 12; ++i) roots.addItem (100 + i, notesOf[i], true, i == s.root);
        for (int i = 0; i < numScaleKinds - 1; ++i) m.addItem (1 + i, heb ? he (scaleHe[i]) : juce::String (scaleEn[i]), true, i == s.kind);
        m.addSeparator(); m.addSubMenu (t ("צליל הבסיס", "Root note"), roots);
        juce::Component::SafePointer<ApseEditor> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (scaleButton), [safe] (int r) { if (safe == nullptr || r == 0) return; auto k = safe->proc.wishes().scale; if (r >= 100) k.root = r - 100; else k.kind = r - 1; safe->proc.setScale (k, true); });
    };
    for (int i = 0; i < numKinds; ++i) { add (kinds[i]); kinds[i].onClick = [this, i] { set ("kind", (float) i); }; }
    for (int i = 0; i < 3; ++i) { add (rooms[i]); rooms[i].onClick = [this, i] { set ("room", (float) i); }; }
    const char* ids[] { "", "octUp", "octDown", "thirdUp", "thirdDown", "fifthUp", "fifthDown" };
    for (int i = 1; i < numParts; ++i) { add (parts[i]); parts[i].setClickingTogglesState (true); partAtt[i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.params, ids[i], parts[i]); }
    juce::Slider* s[] { &count, &together, &colour, &wet, &lead }; const char* sid[] { "count", "together", "colour", "wet", "lead" }; const double def[] { 16, 0.6, 0, 0.35, 0 };
    for (int i = 0; i < 5; ++i)
    {
        s[i]->setSliderStyle (juce::Slider::LinearHorizontal); s[i]->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0); s[i]->setWantsKeyboardFocus (false); addAndMakeVisible (s[i]);
        att[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, sid[i], *s[i]);
        s[i]->setDoubleClickReturnValue (true, def[i]);
    }
    setWantsKeyboardFocus (true);
    setResizable (true, true); setResizeLimits (1060, 680, 2400, 1500); setSize (1180, 760);
    auto file = settings();
    setLanguage (file->getValue ("language", "he") != "en", false);
    proc.addChangeListener (this); startTimerHz (30); refresh();
}

ApseEditor::~ApseEditor()
{
    proc.removeChangeListener (this); proc.play (false);
    for (auto& a : att) a.reset();
    for (auto& a : partAtt) a.reset();
    setLookAndFeel (nullptr);
}

void ApseEditor::setLanguage (bool hebrew, bool rememberIt)
{
    heb = hebrew; style.rtl = hebrew;
    // sliders run in reading direction
    for (auto [s, id] : { std::pair<juce::Slider*, const char*> { &count, "count" }, { &together, "together" }, { &colour, "colour" }, { &wet, "wet" }, { &lead, "lead" } })
    {
        const auto r = proc.params.getParameterRange (id); const double a = r.start, b = r.end, step = r.interval;
        const double now = proc.value (id);
        if (hebrew) s->setNormalisableRange ({ a, b, [] (double x, double y, double v) { return y - v * (y - x); }, [] (double x, double y, double v) { return (y - v) / (y - x); }, [step] (double x, double y, double v) { return juce::jlimit (x, y, x + step * std::round ((v - x) / step)); } });
        else s->setNormalisableRange ({ a, b, step });
        s->setValue (now, juce::dontSendNotification);
    }
    if (rememberIt) { auto f = settings(); f->setValue ("language", heb ? "he" : "en"); f->saveIfNeeded(); }
    words(); resized(); refresh();
}

void ApseEditor::words()
{
    language.setButtonText (heb ? "English" : he ("עברית"));
    openButton.setButtonText (t ("פתיחת הקלטה", "Open recording")); openButton.setTooltip (t ("הקלטה נקייה של קול אחד. אפשר גם לגרור אותה לחלון.", "A clean recording of one voice. You can also drop it on the window."));
    carry.setButtonText (t ("לגרור לאבלטון", "Drag into Live")); carry.setTooltip (t ("גוררים מכאן לערוץ באבלטון. לחיצה שומרת WAV בתיקיית Apse שבמסמכים.", "Drag from here onto a track in Live. A click saves a WAV in Documents, Apse."));
    homeButton.setButtonText (t ("חזרה למקומות", "Back to places")); homeButton.setTooltip (t ("מחזיר את כל הזמרים למקום שלהם", "Returns every singer to their own place"));
    const char* kh[] { "גוספל", "ילדים", "גברים", "נשים", "קאמרית" }; const char* ke[] { "Gospel", "Children", "Men", "Women", "Chamber" };
    for (int i = 0; i < numKinds; ++i) kinds[i].setButtonText (t (kh[i], ke[i]));
    const char* rh[] { "חדר", "אולם", "כנסייה" }; const char* re[] { "Room", "Hall", "Church" };
    for (int i = 0; i < 3; ++i) rooms[i].setButtonText (t (rh[i], re[i]));
    const char* ph[] { "", "אוקטבה מעל", "אוקטבה מתחת", "טרצה מעל", "טרצה מתחת", "קווינטה מעל", "קווינטה מתחת" }; const char* pe[] { "", "Octave up", "Octave down", "Third up", "Third down", "Fifth up", "Fifth down" };
    for (int i = 1; i < numParts; ++i) parts[i].setButtonText (t (ph[i], pe[i]));
    count.setTooltip (t ("כמה אנשים שרים", "How many people are singing"));
    together.setTooltip (t ("מאוחד: כולם יחד בזמן ובגובה. חופשי: מקהלה גדולה וחמה יותר.", "Tight: everyone together in time and pitch. Loose: a bigger, warmer crowd."));
    colour.setTooltip (t ("קולות עבים וכהים או דקים ובהירים", "Darker, bigger voices or lighter, smaller ones"));
    wet.setTooltip (t ("כמה שומעים את החלל", "How much of the room is heard")); lead.setTooltip (t ("ההקלטה המקורית שלך, מעל המקהלה", "Your own recording, on top of the choir"));
    stage.setTooltip ({}); ribbon.setTooltip (t ("לחיצה קופצת למקום אחר", "Click to jump"));
}

juce::String ApseEditor::who (const Person& p) const
{
    const char* sh[] { "סופרן", "אלט", "טנור", "בס", "קול ילד" }; const char* se[] { "Soprano", "Alto", "Tenor", "Bass", "Child" };
    auto s = t (sh[p.section], se[p.section]);
    if (p.part != unison) s << ", " << parts[p.part].getButtonText().toLowerCase();
    return s;
}

juce::String ApseEditor::status() const
{
    using S = ApseProcessor::State;
    if (note.isNotEmpty() && juce::Time::getMillisecondCounter() - noteAt < 7000) return note;
    switch (proc.state())
    {
        case S::empty: return {};
        case S::listening: return t ("מקשיב להקלטה…", "Listening to your recording…");
        case S::singing: { int n = 0; for (int i = 0; i < (int) proc.people().size(); ++i) n += proc.arrived (i); return t ("הזמרים עולים לבמה, ", "Singers are taking their places, ") + juce::String (n) + t (" מתוך ", " of ") + juce::String (proc.people().size()); }
        case S::ready: return proc.manyInstruments() ? t ("נשמע שיש בקובץ כמה כלים. עם קול נקי זה יישמע הרבה יותר טוב.", "There seem to be several instruments in this file. A clean voice will sound much better.") : proc.fileName();
        default: return proc.fileName();
    }
}

void ApseEditor::refresh()
{
    const auto w = proc.wishes(); const bool ready = proc.state() == ApseProcessor::State::ready;
    for (int i = 0; i < numKinds; ++i) kinds[i].setToggleState (i == w.kind, juce::dontSendNotification);
    for (int i = 0; i < 3; ++i) rooms[i].setToggleState (i == (int) std::lround (proc.value ("room")), juce::dontSendNotification);
    scaleButton.setButtonText (juce::String (notesOf[w.scale.root]) + " " + (heb ? he (scaleHe[w.scale.kind]) : juce::String (scaleEn[w.scale.kind])));
    playButton.setButtonText (proc.isPlaying() ? t ("עצירה", "Stop") : t ("נגינה", "Play")); playButton.setTooltip (t ("גם במקש הרווח", "Or press the space bar"));
    playButton.setEnabled (ready || proc.isPlaying()); carry.setEnabled (ready); homeButton.setVisible (proc.moved());
    resized(); repaint();
}

void ApseEditor::timerCallback()
{
    const bool was = playButton.getButtonText() == t ("עצירה", "Stop"); if (was != proc.isPlaying()) refresh();
    if (stage.settle() || proc.isPlaying()) stage.repaint();
    if (proc.isPlaying()) ribbon.repaint();
    if (note.isNotEmpty() && juce::Time::getMillisecondCounter() - noteAt > 7000) { note = {}; repaint(); }
}

bool ApseEditor::keyPressed (const juce::KeyPress& k) { if (k == juce::KeyPress::spaceKey) { proc.play (! proc.isPlaying()); return true; } return false; }

static const char* readable = "wav;aif;aiff;flac;ogg;mp3;m4a;wma";
void ApseEditor::choose()
{
    chooser = std::make_unique<juce::FileChooser> (t ("בחירת הקלטה", "Choose a recording"), juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.wma");
    juce::Component::SafePointer<ApseEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& c) { if (safe != nullptr && c.getResult().existsAsFile()) safe->proc.open (c.getResult()); });
}
bool ApseEditor::isInterestedInFileDrag (const juce::StringArray& f) { for (auto& s : f) if (juce::File (s).hasFileExtension (readable)) return true; return false; }
void ApseEditor::filesDropped (const juce::StringArray& f, int, int) { dropping = false; for (auto& s : f) if (juce::File (s).hasFileExtension (readable)) { proc.open (juce::File (s)); break; } repaint(); }

// Laid out from the right for Hebrew; English is its mirror image
void ApseEditor::resized()
{
    labels.clear();
    auto r = juce::Rectangle<int> (0, 0, getWidth(), getHeight());
    auto head = r.removeFromTop (58).reduced (18, 11);
    nameArea = flip (head.removeFromRight (108));
    auto put = [&] (juce::TextButton& b, int extra) { if (! b.isVisible()) return; b.setBounds (flip (head.removeFromLeft ((int) widthOf (b.getButtonText(), 15.5f, true) + extra))); head.removeFromLeft (6); };
    put (carry, 34); put (playButton, 30); put (openButton, 30); put (language, 24); put (homeButton, 22);
    statusArea = flip (head.withTrimmedRight (10));
    auto foot = r.removeFromBottom (186); ribbon.setBounds (r.removeFromBottom (40)); stage.setBounds (r);
    foot = foot.reduced (10, 16);
    const float share[] { 0.26f, 0.25f, 0.24f }; const int W = foot.getWidth();
    for (int i = 0; i < 4; ++i) cols[i] = i < 3 ? foot.removeFromRight ((int) ((float) W * share[i])) : foot;
    auto label = [&] (juce::Rectangle<int> a, juce::String name, juce::String value) { labels.push_back ({ flip (a), value, name }); };
    auto rowOf = [&] (juce::Rectangle<int> a, juce::TextButton* b, int n, int first = 0) { const int gap = 5, w = (a.getWidth() - gap * (n - 1)) / n; for (int i = 0; i < n; ++i) b[first + i].setBounds (flip ({ a.getRight() - (i + 1) * w - i * gap, a.getY(), w, a.getHeight() })); };
    auto slide = [&] (juce::Slider& s, juce::Rectangle<int>& c, juce::String name, juce::String value) { label (c.removeFromTop (22), name, value); s.setBounds (flip (c.removeFromTop (24).expanded (8, 0))); };
    auto pct = [&] (const char* id) { return juce::String (juce::roundToInt (proc.value (id) * 100)) + "%"; };
    {
        auto c = cols[0].reduced (14, 0); label (c.removeFromTop (22), t ("המקהלה", "Choir"), {}); c.removeFromTop (6);
        rowOf (c.removeFromTop (30), kinds, 3); c.removeFromTop (5); { auto a = c.removeFromTop (30); const int w = (a.getWidth() - 10) / 3; rowOf (a.withLeft (a.getRight() - 2 * w - 5), kinds, 2, 3); }
        c.removeFromTop (9); slide (count, c, t ("זמרים", "Singers"), juce::String ((int) std::lround (proc.value ("count"))));
    }
    {
        auto c = cols[1].reduced (14, 0); auto a = c.removeFromTop (28); scaleButton.setBounds (flip (a.removeFromLeft (150))); label (a.withHeight (22), t ("הרמוניה", "Harmony"), {}); c.removeFromTop (6);
        for (int i = 0; i < 3; ++i) { rowOf (c.removeFromTop (30), parts, 2, 1 + i * 2); c.removeFromTop (5); }
    }
    {
        auto c = cols[2].reduced (14, 0); const float g = proc.value ("together"), k = proc.value ("colour");
        slide (together, c, t ("אחידות", "Togetherness"), pct ("together")); juce::ignoreUnused (g); c.removeFromTop (6);
        slide (colour, c, t ("גוון הקולות", "Voice colour"), std::abs (k) < 0.01f ? t ("טבעי", "natural") : k > 0 ? t ("בהיר", "light") : t ("כהה", "dark")); c.removeFromTop (6);
        slide (lead, c, t ("הקול שלך", "Your voice"), pct ("lead"));
    }
    {
        auto c = cols[3].reduced (14, 0); label (c.removeFromTop (22), t ("חלל", "Space"), {}); c.removeFromTop (6);
        rowOf (c.removeFromTop (30), rooms, 3); c.removeFromTop (12); slide (wet, c, t ("כמה מהחלל", "Amount"), pct ("wet"));
    }
}

void ApseEditor::paint (juce::Graphics& g)
{
    g.fillAll (panel);
    const auto start = heb ? juce::Justification::centredRight : juce::Justification::centredLeft, end = heb ? juce::Justification::centredLeft : juce::Justification::centredRight;
    g.setColour (ivory); g.setFont (text (24, true)); g.drawText ("Apse", nameArea.withTrimmedTop (-3).withHeight (26), start);
    g.setColour (dim); g.setFont (text (12)); g.drawText (he ("© Bareket Studio"), nameArea.withTrimmedTop (22).withHeight (16), start);
    g.setColour (mist); g.setFont (text (15.5f)); g.drawFittedText (status(), statusArea, start, 2, 0.85f);
    for (int i = 0; i < 3; ++i) { const auto c = flip (cols[i]); g.setColour (line); g.fillRect (heb ? c.getX() : c.getRight() - 1, c.getY() + 2, 1, c.getHeight() - 6); }
    for (auto& l : labels) { g.setColour (ivory); g.setFont (text (15.5f, true)); g.drawText (l.right, l.r, start); g.setColour (brass); g.setFont (text (15)); g.drawText (l.left, l.r, end); }
}

void ApseEditor::paintOverChildren (juce::Graphics& g)
{
    if (! dropping) return;
    const auto r = stage.getBounds(); g.setColour (sky.withAlpha (0.84f)); g.fillRect (r); g.setColour (brass); g.drawRect (r.reduced (10), 2);
    g.setColour (ivory); g.setFont (text (27, true)); g.drawText (t ("עוזבים כאן, והמקהלה מתחילה", "Let go, and the choir begins"), r, juce::Justification::centred);
}
