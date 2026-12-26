#include "PluginEditor.h"
#include <BinaryData.h>

namespace look
{
    static juce::Typeface::Ptr face (int k)
    {
        static juce::Typeface::Ptr f[3] {
            juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_500Medium_ttf, BinaryData::IBMPlexSansHebrew_500Medium_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_700Bold_ttf, BinaryData::IBMPlexSansHebrew_700Bold_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::SecularOne_400Regular_ttf, BinaryData::SecularOne_400Regular_ttfSize) };
        return f[k];
    }
    juce::Font text (float s, bool b) { return juce::Font (juce::FontOptions (face (b ? 1 : 0)).withHeight (s)); }
    juce::Font display (float s)      { return juce::Font (juce::FontOptions (face (2)).withHeight (s)); }
    juce::Colour ofFx (int fx)        { return fx == fxDelay ? delay : fx == fxReverb ? reverb : stutter; }

    /** A stroke of grease pencil: waxy, a little uneven, always the same for the same word. */
    static void pencil (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, int seed)
    {
        juce::Random rnd (seed * 7919 + 13);
        juce::Path p;
        const float y = r.getCentreY();
        const int n = juce::jmax (3, (int) (r.getWidth() / 14));
        p.startNewSubPath (r.getX(), y + rnd.nextFloat() * 1.6f - 0.8f);
        for (int i = 1; i <= n; ++i)
            p.lineTo (r.getX() + r.getWidth() * (float) i / (float) n, y + rnd.nextFloat() * 2.2f - 1.1f);
        g.setColour (c);
        g.strokePath (p.createPathWithRoundedCorners (6), juce::PathStrokeType (r.getHeight(), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    /** A piece of leader tape, cut diagonally at both ends like a real splice. */
    static juce::Path splice (juce::Rectangle<float> r, float cut)
    {
        juce::Path p;
        p.addQuadrilateral (r.getX() + cut, r.getY(), r.getRight(), r.getY(), r.getRight() - cut, r.getBottom(), r.getX(), r.getBottom());
        return p;
    }
}

// ================================================================= style

StudioLook::StudioLook()
{
    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, look::room);
    setColour (TextEditor::backgroundColourId, look::leader);
    setColour (TextEditor::textColourId, look::ink);
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, look::delay);
    setColour (TextEditor::highlightColourId, look::delay.withAlpha (0.6f));
    setColour (TextEditor::highlightedTextColourId, look::ink);
    setColour (CaretComponent::caretColourId, look::rec);
    setColour (PopupMenu::backgroundColourId, look::bench);
    setColour (PopupMenu::textColourId, look::leader);
    setColour (PopupMenu::highlightedBackgroundColourId, look::rail);
    setColour (PopupMenu::highlightedTextColourId, look::leader);
    setColour (ComboBox::textColourId, look::leader);
    setColour (Label::textColourId, look::leader);
    setColour (ScrollBar::thumbColourId, look::rail.brighter (0.25f));
    setColour (TooltipWindow::backgroundColourId, look::leader);
    setColour (TooltipWindow::textColourId, look::ink);
    setColour (TooltipWindow::outlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxTextColourId, look::leader);
}

juce::Typeface::Ptr StudioLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return look::face (f.isBold() ? 1 : 0);
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void StudioLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1);
    const bool marking = b.getProperties().contains ("fx");
    juce::Colour c = marking ? look::ofFx (b.getProperties()["fx"]) : look::rail;
    if (b.getComponentID() == "rec") c = b.getToggleState() ? look::rec : look::rail;
    const bool on = b.getToggleState();
    if (! b.isEnabled()) { g.setColour (look::rail.withAlpha (0.45f)); g.fillRoundedRectangle (r, 5); return; }
    if (marking && ! on)
    {
        g.setColour (c.withAlpha (down ? 0.35f : over ? 0.22f : 0.12f)); g.fillRoundedRectangle (r, 5);
        g.setColour (c); g.drawRoundedRectangle (r.reduced (0.7f), 5, 1.4f);
        return;
    }
    if (b.getClickingTogglesState() && on) c = look::leader;
    g.setColour (down ? c.darker (0.2f) : over ? c.brighter (0.12f) : c);
    g.fillRoundedRectangle (r, 5);
    if (b.hasKeyboardFocus (false)) { g.setColour (look::leader); g.drawRoundedRectangle (r.reduced (1), 5, 1.5f); }
}

void StudioLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool marking = b.getProperties().contains ("fx");
    const bool dark = b.getToggleState() && (marking || b.getClickingTogglesState());
    g.setColour (! b.isEnabled() ? look::soft.withAlpha (0.65f) : dark ? look::ink : look::leader);
    g.setFont (marking ? look::display (22) : look::text (16, true));
    auto r = b.getLocalBounds().reduced (8, 0);
    if (b.getComponentID() == "rec")
    {
        auto dot = r.removeFromRight (16).toFloat().withSizeKeepingCentre (11, 11);
        juce::Graphics::ScopedSaveState s (g);
        g.setColour (b.getToggleState() ? look::leader : look::rec);
        if (b.getToggleState()) g.fillRect (dot); else g.fillEllipse (dot);
    }
    g.drawFittedText (b.getButtonText(), r, juce::Justification::centred, 1);
}

void StudioLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto c = s.findColour (juce::Slider::rotarySliderFillColourId).withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.35f);
    auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    r = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight())).reduced (3);
    const float ang = a0 + pos * (a1 - a0), rad = r.getWidth() / 2;
    juce::Path back, front;
    back.addCentredArc (r.getCentreX(), r.getCentreY(), rad - 1.5f, rad - 1.5f, 0, a0, a1, true);
    front.addCentredArc (r.getCentreX(), r.getCentreY(), rad - 1.5f, rad - 1.5f, 0, a0, ang, true);
    g.setColour (look::rail); g.strokePath (back, juce::PathStrokeType (3));
    g.setColour (c); g.strokePath (front, juce::PathStrokeType (3));
    auto knob = r.reduced (6.5f);
    g.setColour (look::room.darker (0.25f)); g.fillEllipse (knob);
    g.setColour (look::leader.withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.35f));
    juce::Path tick;
    tick.addRoundedRectangle (-1.4f, -knob.getWidth() / 2 + 3, 2.8f, knob.getWidth() * 0.27f, 1.2f);
    g.fillPath (tick, juce::AffineTransform::rotation (ang).translated (r.getCentre()));
}

void StudioLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& c)
{
    g.setColour (c.isMouseOver (true) ? look::rail.brighter (0.12f) : look::rail);
    g.fillRoundedRectangle (juce::Rectangle<int> (w, h).toFloat().reduced (1), 5);
    juce::Path p;
    p.startNewSubPath ((float) w - 18, (float) h / 2 - 2.5f); p.lineTo ((float) w - 13.5f, (float) h / 2 + 2.5f); p.lineTo ((float) w - 9, (float) h / 2 - 2.5f);
    g.setColour (look::leader); g.strokePath (p, juce::PathStrokeType (1.6f));
}

void StudioLook::positionComboBoxText (juce::ComboBox& c, juce::Label& l)
{
    l.setBounds (6, 1, c.getWidth() - 26, c.getHeight() - 2);
    l.setFont (look::text (15));
}

// ================================================================= knobs and strips

Knob::Knob (const juce::String& n, juce::Colour c) : title (n)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    slider.setPopupDisplayEnabled (true, true, nullptr);
    slider.setTitle (n);
    addAndMakeVisible (slider);
}
void Knob::resized() { slider.setBounds (getLocalBounds().withTrimmedBottom (19)); }
void Knob::paint (juce::Graphics& g)
{
    g.setColour (look::soft); g.setFont (look::text (14));
    g.drawText (title, getLocalBounds().removeFromBottom (18), juce::Justification::centred);
}

FxStrip::FxStrip (VocalWordsEditor& e, int f, const juce::String& n) : ed (e), fx (f), name (n)
{
    mark.setButtonText (n);
    mark.getProperties().set ("fx", f);
    mark.onClick = [this] { ed.toggleFx (fx); };
    addAndMakeVisible (mark);
}
void FxStrip::knob (const char* id, const juce::String& n)
{
    auto* k = knobs.add (new Knob (n, look::ofFx (fx)));
    addAndMakeVisible (k);
    sa.add (new APVTS::SliderAttachment (ed.proc.params, id, k->slider));
}
void FxStrip::choice (const char* id, const juce::String& n)
{
    comboTitle = n;
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (ed.proc.params.getParameter (id))) combo.addItemList (p->choices, 1);
    combo.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (combo);
    ca = std::make_unique<APVTS::ComboBoxAttachment> (ed.proc.params, id, combo);
}
void FxStrip::toggle (const char* id, const juce::String& n)
{
    tog.setButtonText (n);
    tog.setClickingTogglesState (true);
    addAndMakeVisible (tog);
    ba = std::make_unique<APVTS::ButtonAttachment> (ed.proc.params, id, tog);
}
void FxStrip::refresh()
{
    int with = 0;
    for (int i : ed.chosen) if (ed.proc.getWords()[(size_t) i].fx & fx) ++with;
    mark.setEnabled (! ed.chosen.empty());
    mark.setToggleState (with > 0 && with == (int) ed.chosen.size(), juce::dontSendNotification);
}
void FxStrip::resized()
{
    auto r = getLocalBounds().reduced (12, 0);
    mark.setBounds (r.removeFromTop (38));
    r.removeFromTop (12);
    auto top = r.removeFromTop (30);
    if (tog.isVisible() && tog.getParentComponent() != nullptr) { tog.setBounds (top.removeFromLeft (juce::jmin (96, top.getWidth() / 2 - 4))); top.removeFromLeft (8); }
    if (combo.getParentComponent() != nullptr) combo.setBounds (top.removeFromLeft (juce::jmin (92, top.getWidth() * 3 / 5)));
    r.removeFromTop (10);
    if (combo.getParentComponent() == nullptr) r = r.withTop (mark.getBottom() + 34);
    const int w = juce::jmin (78, r.getWidth() / juce::jmax (1, knobs.size()));
    auto row = r.withSizeKeepingCentre (w * knobs.size(), juce::jmin (r.getHeight(), 78));
    for (auto* k : knobs) k->setBounds (row.removeFromRight (w));
}
void FxStrip::paint (juce::Graphics& g)
{
    if (combo.getParentComponent() == nullptr) return;
    g.setColour (look::soft); g.setFont (look::text (14));
    g.drawText (comboTitle, combo.getBounds().withX (combo.getRight() + 8).withRight (getWidth() - 12), juce::Justification::centredLeft);
}

// ================================================================= tape

void TapeView::fit()
{
    const auto& p = ed.proc.getPeaks();
    const auto& w = ed.proc.getWords();
    double a = 1e9, b = -1e9;
    for (size_t i = 0; i < p.size(); ++i) if (p[i] > 6) { a = juce::jmin (a, (double) i / VocalWordsProcessor::peaksPerBeat); break; }
    for (size_t i = p.size(); i-- > 0;) if (p[i] > 6) { b = (double) i / VocalWordsProcessor::peaksPerBeat; break; }
    if (! w.empty()) { a = juce::jmin (a, w.front().start); b = juce::jmax (b, w.back().end); }
    if (b <= a) { a = 0; b = 32; }
    from = juce::jmax (0.0, a - 0.5); to = b + 0.5;
    repaint();
}

void TapeView::reveal (const Word& w)
{
    if (w.start < from || w.end > to)
    {
        const double len = to - from;
        from = juce::jmax (0.0, (w.start + w.end) / 2 - len / 2); to = from + len;
    }
    repaint();
}

bool TapeView::follow (double q)
{
    if (mode != none || (q >= from && q <= to)) return false;
    const double len = to - from;
    from = juce::jmax (0.0, q - len * 0.05); to = from + len;
    return true;
}

void TapeView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (look::tapeEdge); g.fillRect (r);
    auto body = r.reduced (0, 7);
    g.setColour (look::tape); g.fillRect (body);
    const float mid = body.getCentreY(), half = body.getHeight() / 2 - 8;

    // bar lines
    const double beats = to - from;
    const double step = beats > 256 ? 64 : beats > 64 ? 16 : beats > 20 ? 4 : 1;
    g.setFont (look::text (12));
    for (double q = std::ceil (from / step) * step; q < to; q += step)
    {
        const float x = q2x (q);
        g.setColour (look::leader.withAlpha (0.14f)); g.drawVerticalLine ((int) x, body.getY(), body.getBottom());
    }

    const auto& words = ed.proc.getWords();
    for (int i = 0; i < (int) words.size(); ++i)
    {
        const auto& w = words[(size_t) i];
        const float a = q2x (w.start), b = q2x (w.end);
        if (b < 0 || a > r.getWidth()) continue;
        juce::Rectangle<float> box (a, body.getY(), juce::jmax (1.5f, b - a), body.getHeight());
        if (ed.chosen.count (i)) { g.setColour (look::leader); g.fillPath (look::splice (box, juce::jmin (7.0f, box.getWidth() / 3))); }
        int k = 0;
        for (int f : { (int) fxDelay, (int) fxReverb, (int) fxStutter })
            if (w.fx & f) { g.setColour (look::ofFx (f)); g.fillRect (box.withTrimmedRight (1).withHeight (6).translated (0, (float) k++ * 7.0f)); }
    }

    const auto& p = ed.proc.getPeaks();
    if (! p.empty())
    {
        for (int x = 0; x < getWidth(); ++x)
        {
            const double q0 = x2q ((float) x), q1 = x2q ((float) x + 1);
            const int c0 = juce::jmax (0, (int) (q0 * VocalWordsProcessor::peaksPerBeat)), c1 = juce::jmax (c0 + 1, (int) (q1 * VocalWordsProcessor::peaksPerBeat));
            int v = 0;
            for (int c = c0; c < c1 && c < (int) p.size(); ++c) v = juce::jmax (v, (int) p[(size_t) c]);
            if (v == 0) continue;
            const float hgt = juce::jmax (0.7f, half * (float) v / 255.0f);
            bool lit = false;
            for (int i : ed.chosen) if (i < (int) words.size() && q0 >= words[(size_t) i].start && q0 < words[(size_t) i].end) lit = true;
            g.setColour (lit ? look::ink : look::leader.withAlpha (0.72f));
            g.fillRect ((float) x, mid - hgt, 1.0f, hgt * 2);
        }
    }

    // names on the tape, when there is room
    g.setFont (look::text (14, true));
    for (int i = 0; i < (int) words.size(); ++i)
    {
        const auto& w = words[(size_t) i];
        const float a = q2x (w.start), b = q2x (w.end);
        if (b < 0 || a > r.getWidth()) continue;
        if (b - a > juce::GlyphArrangement::getStringWidth (look::text (14, true), w.text) + 8)
        {
            g.setColour (ed.chosen.count (i) ? look::ink : look::leader);
            g.drawText (w.text, juce::Rectangle<float> (a, body.getBottom() - 21, b - a, 18), juce::Justification::centred);
        }
        g.setColour (look::leader.withAlpha (0.30f));
        g.drawLine (a, body.getBottom(), a + 5, body.getBottom() - 9, 1.2f);
    }

    if (mode == region)
    {
        const float a = q2x (juce::jmin (dragA, dragB)), b = q2x (juce::jmax (dragA, dragB));
        g.setColour (look::leader.withAlpha (0.45f));
        g.fillPath (look::splice ({ a, body.getY(), juce::jmax (1.0f, b - a), body.getHeight() }, juce::jmin (7.0f, (b - a) / 3)));
    }
    if (p.empty() && words.empty())
    {
        g.setColour (look::leader.withAlpha (0.85f)); g.setFont (look::text (16));
        g.drawText (he ("כאן תופיע השירה שלך אחרי ההקלטה"), r, juce::Justification::centred);
    }
    const float x = q2x (ed.proc.songPosition());
    if (x >= 0 && x <= r.getWidth()) { g.setColour (look::rec); g.fillRect (x - 1, 0.0f, 2.0f, r.getHeight()); }
}

int TapeView::hitEdge (float x, bool& isStart) const
{
    int best = -1; float dist = 6;
    const auto& w = ed.proc.getWords();
    for (int i : ed.chosen)
        if (i < (int) w.size())
        {
            const float a = std::abs (q2x (w[(size_t) i].start) - x), b = std::abs (q2x (w[(size_t) i].end) - x);
            if (a < dist) { dist = a; best = i; isStart = true; }
            if (b < dist) { dist = b; best = i; isStart = false; }
        }
    return best;
}

void TapeView::mouseMove (const juce::MouseEvent& e)
{
    bool s;
    setMouseCursor (hitEdge (e.position.x, s) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void TapeView::mouseDown (const juce::MouseEvent& e)
{
    mode = none; pushed = false;
    dragWord = hitEdge (e.position.x, dragStart);
    if (dragWord >= 0) { mode = edge; return; }
    dragA = dragB = juce::jmax (0.0, x2q (e.position.x));
}

void TapeView::mouseDrag (const juce::MouseEvent& e)
{
    const double q = juce::jmax (0.0, x2q (e.position.x));
    if (mode == edge)
    {
        const auto& all = ed.proc.getWords();
        if (dragWord >= (int) all.size()) return;
        const auto w = all[(size_t) dragWord];
        const double lo = dragWord > 0 ? all[(size_t) dragWord - 1].end : 0.0;
        const double hi = dragWord + 1 < (int) all.size() ? all[(size_t) dragWord + 1].start : 1e9;
        const int i = dragWord;
        const bool st = dragStart;
        ed.proc.edit ([&] (auto& l)
        {
            if (st) l[(size_t) i].start = juce::jlimit (lo, w.end - 0.03, q);
            else    l[(size_t) i].end = juce::jlimit (w.start + 0.03, hi, q);
        }, ! pushed);
        pushed = true;
        return;
    }
    if (e.getDistanceFromDragStart() > 4) { mode = region; dragB = q; repaint(); }
}

void TapeView::mouseUp (const juce::MouseEvent& e)
{
    const auto was = mode;
    mode = none;
    if (was == region) { ed.addRegion (juce::jmin (dragA, dragB), juce::jmax (dragA, dragB)); return; }
    if (was == edge) return;
    const double q = x2q (e.position.x);
    const auto& w = ed.proc.getWords();
    int hit = -1;
    for (int i = 0; i < (int) w.size(); ++i) if (q >= w[(size_t) i].start && q < w[(size_t) i].end) hit = i;
    ed.select (hit, e.mods.isCommandDown() || e.mods.isCtrlDown());
}

void TapeView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d)
{
    const double len = to - from;
    if (e.mods.isShiftDown() || std::abs (d.deltaX) > std::abs (d.deltaY))
    {
        const double move = -(std::abs (d.deltaX) > 0 ? d.deltaX : d.deltaY) * len * 0.5;
        from = juce::jmax (0.0, from + move); to = from + len;
    }
    else
    {
        const double at = x2q (e.position.x), next = juce::jlimit (1.0, 4000.0, len * std::pow (0.4, (double) d.deltaY));
        const double part = (at - from) / len;
        from = juce::jmax (0.0, at - next * part); to = from + next;
    }
    repaint();
}

// ================================================================= lyrics

int LyricsView::layoutFor (int width)
{
    const auto& w = ed.proc.getWords();
    const auto f = look::text (23);
    boxes.clear();
    const int rowH = 48, gap = 3;
    int x = width - 14, y = 6;
    for (size_t i = 0; i < w.size(); ++i)
    {
        const int bw = juce::jlimit (26, juce::jmax (30, width - 28), (int) juce::GlyphArrangement::getStringWidth (f, w[i].text) + 22);
        if (i > 0 && (w[i].newLine || x - bw < 14)) { x = width - 14; y += rowH; }
        boxes.push_back ({ x - bw, y, bw, 40 });
        x -= bw + gap;
    }
    return w.empty() ? 0 : y + rowH + 6;
}

void LyricsView::paint (juce::Graphics& g)
{
    const auto& w = ed.proc.getWords();
    if (w.empty())
    {
        auto r = getLocalBounds().reduced (30, 10);
        const auto st = ed.proc.recognizer.getStage();
        if (st != Recognizer::Stage::idle && st != Recognizer::Stage::failed) return;
        auto block = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), 150));
        g.setColour (look::leader); g.setFont (look::display (25));
        g.drawText (he ("מקליטים פעם אחת, ואז משחקים עם המילים"), block.removeFromTop (38), juce::Justification::centred);
        g.setColour (look::soft); g.setFont (look::text (16));
        for (auto* s : { "לוחצים על ״הקלטת השירה״ ומנגנים את הקטע ב־Live.",
                         "כשהמילים מופיעות כאן, לוחצים על מילה ובוחרים לה אפקט.",
                         "אפשר גם לגרור על הסרט למעלה ולסמן קטע ביד." })
            g.drawText (he (s), block.removeFromTop (27), juce::Justification::centred);
        return;
    }
    for (int i = 0; i < (int) juce::jmin (w.size(), boxes.size()); ++i)
    {
        const auto b = boxes[(size_t) i].toFloat();
        if (! g.getClipBounds().toFloat().intersects (b)) continue;
        const bool on = ed.chosen.count (i) > 0;
        if (on) { g.setColour (look::leader); g.fillPath (look::splice (b.reduced (0, 1), 8)); }
        else if (i == ed.playingWord) { g.setColour (look::rail); g.fillPath (look::splice (b.reduced (0, 1), 8)); }
        g.setColour (on ? look::ink : look::leader);
        g.setFont (look::text (23));
        g.drawText (w[(size_t) i].text, b.withTrimmedBottom (7), juce::Justification::centred, false);
        int k = 0;
        for (int f : { (int) fxDelay, (int) fxReverb, (int) fxStutter })
            if (w[(size_t) i].fx & f)
            {
                auto c = look::ofFx (f);
                look::pencil (g, { b.getX() + 9, b.getBottom() - 11 + (float) k * 4.6f, b.getWidth() - 18, 3.4f }, on ? c.darker (0.25f) : c, i * 3 + f);
                ++k;
            }
    }
}

int LyricsView::at (juce::Point<int> p) const
{
    for (int i = 0; i < (int) boxes.size(); ++i) if (boxes[(size_t) i].expanded (1, 4).contains (p)) return i;
    return -1;
}

void LyricsView::mouseDown (const juce::MouseEvent& e)
{
    const int i = at (e.getPosition());
    if (e.mods.isShiftDown() && anchor >= 0 && i >= 0) { ed.select (i, false, true, anchor); return; }
    anchor = i;
    ed.select (i, e.mods.isCommandDown() || e.mods.isCtrlDown());
}

void LyricsView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = at (e.getPosition());
    if (i < 0) return;
    field = std::make_unique<juce::TextEditor>();
    field->setFont (look::text (21));
    field->setJustification (juce::Justification::centred);
    field->setText (ed.proc.getWords()[(size_t) i].text, false);
    field->setBounds (boxes[(size_t) i].expanded (22, 0));
    addAndMakeVisible (*field);
    field->grabKeyboardFocus();
    field->selectAll();
    auto done = [this, i] (bool keep)
    {
        if (field == nullptr) return;
        const auto t = field->getText().trim();
        auto old = std::shared_ptr<juce::TextEditor> (field.release());   // alive until its callback ends
        old->setVisible (false);
        juce::MessageManager::callAsync ([old] {});
        if (keep && t.isNotEmpty() && i < (int) ed.proc.getWords().size() && t != ed.proc.getWords()[(size_t) i].text)
            ed.proc.edit ([&] (auto& l) { l[(size_t) i].text = t; });
    };
    field->onReturnKey = [done] { done (true); };
    field->onFocusLost = [done] { done (true); };
    field->onEscapeKey = [done] { done (false); };
}

// ================================================================= window

VocalWordsEditor::VocalWordsEditor (VocalWordsProcessor& p)
    : AudioProcessorEditor (p), proc (p), tapeView (*this), lyricsView (*this),
      delay (*this, fxDelay, he ("דיליי")), reverb (*this, fxReverb, he ("ריוורב")), stutter (*this, fxStutter, he ("סטאטר")),
      amount (he ("עוצמה במילה"), look::leader), output (he ("יציאה"), look::soft)
{
    setLookAndFeel (&style);
    juce::Desktop::getInstance();
    recButton.setComponentID ("rec");
    recButton.onClick = [this]
    {
        const auto s = proc.recState();
        if (proc.recognizer.busy()) proc.recognizer.cancel();
        else if (s == VocalWordsProcessor::Rec::off) proc.armRecording();
        else proc.stopRecording();
        refresh();
    };
    lyricsButton.setButtonText (he ("מילות השיר"));
    lyricsButton.setTooltip (he ("מדביקים את מילות השיר, והזיהוי רק מתאים אותן לזמנים"));
    lyricsButton.onClick = [this] { showLyricsPage (! lyricsPage); };
    undoButton.setButtonText (he ("ביטול פעולה"));
    undoButton.onClick = [this] { chosen.clear(); proc.undo(); };
    removeButton.setButtonText (he ("מחיקת סימון"));
    removeButton.setTooltip (he ("מוחק את המילים שנבחרו מהרשימה. ההקלטה ב־Live לא משתנה"));
    removeButton.onClick = [this] { removeSelected(); };
    fitButton.setButtonText (he ("כל השיר"));
    fitButton.setTooltip (he ("גלגלת העכבר מקרבת ומרחיקה. עם Shift היא מזיזה"));
    fitButton.onClick = [this] { tapeView.fit(); };
    applyLyrics.setButtonText (he ("שמירת המילים"));
    applyLyrics.onClick = [this] { const auto t = lyricsField.getText(); showLyricsPage (false); chosen.clear(); proc.setLyrics (t); };
    closeLyrics.setButtonText (he ("חזרה בלי לשמור"));
    closeLyrics.onClick = [this] { showLyricsPage (false); };

    delay.choice ("delayTime", he ("זמן")); delay.toggle ("pingPong", he ("צד לצד"));
    delay.knob ("delayFeedback", he ("חזרות")); delay.knob ("delayTone", he ("בהירות")); delay.knob ("delayLevel", he ("עוצמה"));
    reverb.knob ("reverbSize", he ("גודל")); reverb.knob ("reverbTone", he ("בהירות")); reverb.knob ("reverbLevel", he ("עוצמה"));
    stutter.choice ("stutterTime", he ("אורך חיתוך")); stutter.knob ("stutterLevel", he ("עוצמה"));

    amount.slider.setRange (0, 1.5, 0.01);
    amount.slider.setDoubleClickReturnValue (true, 1.0);
    amount.slider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; };
    amount.slider.setValue (1.0, juce::dontSendNotification);
    amount.slider.onDragStart = [this] { proc.edit ([] (auto&) {}); };
    amount.slider.onValueChange = [this]
    {
        const float v = (float) amount.slider.getValue();
        proc.edit ([&] (auto& l) { for (int i : chosen) if (i < (int) l.size()) l[(size_t) i].amount = v; }, false);
    };
    outputAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, "output", output.slider);

    lyricsField.setMultiLine (true); lyricsField.setReturnKeyStartsNewLine (true);
    lyricsField.setFont (look::text (19)); lyricsField.setJustification (juce::Justification::topRight);
    lyricsField.setIndents (16, 12); lyricsField.setScrollbarsShown (true);
    lyricsField.setTextToShowWhenEmpty (he ("הדביקו כאן את מילות השיר, שורה אחר שורה"), look::ink.withAlpha (0.62f));

    scroller.setViewedComponent (&lyricsView, false);
    scroller.setScrollBarsShown (true, false);
    for (auto* c : std::initializer_list<juce::Component*> { &recButton, &lyricsButton, &undoButton, &removeButton, &fitButton, &tapeView, &scroller, &delay, &reverb, &stutter, &amount, &output })
        addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &lyricsField, &applyLyrics, &closeLyrics }) addChildComponent (c);
    setWantsKeyboardFocus (true);
    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (780, 560, 1800, 1200);
    setSize (980, 660);
    lastCount = proc.getWords().size();
    tapeView.fit();
    refresh();
    startTimerHz (30);
}

VocalWordsEditor::~VocalWordsEditor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

juce::String VocalWordsEditor::statusLine() const
{
    using S = Recognizer::Stage;
    using R = VocalWordsProcessor::Rec;
    const auto pct = juce::String (juce::roundToInt (proc.recognizer.getProgress() * 100)) + "%";
    if (proc.recState() == R::armed) return he ("מוכן. לחצו Play ב־Live, וההקלטה תתחיל");
    if (proc.recState() == R::running)
    {
        const int s = (int) proc.recordedSeconds();
        return he ("מקליט ") + juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2) + he (". לסיום עצרו את Live או לחצו כאן");
    }
    switch (proc.recognizer.getStage())
    {
        case S::downloading: return he ("מוריד את מודל העברית, פעם אחת בלבד (1.6 ג׳יגה): ") + pct;
        case S::loading:     return he ("פותח את מודל העברית");
        case S::listening:   return he ("מקשיב לשירה ומזהה מילים: ") + pct;
        case S::failed:      return proc.recognizer.getError();
        case S::idle: break;
    }
    if (proc.getWords().empty()) return proc.hasRecording() ? he ("לא זוהו מילים. אפשר להקליט שוב או לסמן ביד על הסרט") : juce::String();
    if (chosen.empty()) return he ("לחצו על מילה כדי לבחור אותה. לחיצה כפולה מתקנת את הכתיב");
    if (chosen.size() == 1) return he ("בחרו אפקט למילה. את הקצוות שלה אפשר לגרור על הסרט");
    return he ("נבחרו ") + juce::String ((int) chosen.size()) + he (" מילים");
}

void VocalWordsEditor::refresh()
{
    const int count = (int) proc.getWords().size();
    for (auto it = chosen.begin(); it != chosen.end();) it = *it >= count ? chosen.erase (it) : std::next (it);
    const auto s = proc.recState();
    const bool rolling = s == VocalWordsProcessor::Rec::armed || s == VocalWordsProcessor::Rec::running, busy = proc.recognizer.busy();
    recButton.setToggleState (rolling || busy, juce::dontSendNotification);
    recButton.setButtonText (rolling ? he ("סיום הקלטה") : busy ? he ("עצירת הזיהוי") : he ("הקלטת השירה"));
    undoButton.setEnabled (proc.canUndo());
    removeButton.setEnabled (! chosen.empty());
    if (((size_t) count) != lastCount)
    {
        if (lastCount == 0 || std::abs (count - (int) lastCount) > 1) tapeView.fit();
        lastCount = (size_t) count;
    }
    const int h = lyricsView.layoutFor (scroller.getMaximumVisibleWidth());
    lyricsView.setSize (scroller.getMaximumVisibleWidth(), juce::jmax (h, scroller.getMaximumVisibleHeight()));
    selectionChanged();
}

void VocalWordsEditor::selectionChanged()
{
    delay.refresh(); reverb.refresh(); stutter.refresh();
    removeButton.setEnabled (! chosen.empty());
    amount.setEnabled (! chosen.empty());
    amount.slider.setEnabled (! chosen.empty());
    if (! chosen.empty() && ! amount.slider.isMouseButtonDown()) amount.slider.setValue (proc.getWords()[(size_t) *chosen.begin()].amount, juce::dontSendNotification);
    status = statusLine();
    repaint();
}

void VocalWordsEditor::select (int i, bool add, bool range, int rangeFrom)
{
    if (range) { chosen.clear(); for (int k = juce::jmin (i, rangeFrom); k <= juce::jmax (i, rangeFrom); ++k) chosen.insert (k); }
    else if (i < 0) { if (! add) chosen.clear(); }
    else if (add) { if (! chosen.erase (i)) chosen.insert (i); }
    else chosen = { i };
    if (i >= 0 && i < (int) proc.getWords().size())
    {
        tapeView.reveal (proc.getWords()[(size_t) i]);
        const auto b = lyricsView.boxOf (i);
        if (! scroller.getViewArea().contains (b)) scroller.setViewPosition (0, juce::jmax (0, b.getY() - 60));
    }
    selectionChanged();
}

void VocalWordsEditor::toggleFx (int f)
{
    bool all = ! chosen.empty();
    for (int i : chosen) all = all && (proc.getWords()[(size_t) i].fx & f);
    proc.edit ([&] (auto& l) { for (int i : chosen) l[(size_t) i].fx = all ? l[(size_t) i].fx & ~f : l[(size_t) i].fx | f; });
    refresh();
}

void VocalWordsEditor::removeSelected()
{
    if (chosen.empty()) return;
    const auto gone = chosen;
    chosen.clear();
    proc.edit ([&] (auto& l) { for (auto it = gone.rbegin(); it != gone.rend(); ++it) l.erase (l.begin() + *it); });
    refresh();
}

void VocalWordsEditor::addRegion (double a, double b)
{
    if (b - a < 0.03) return;
    proc.edit ([&] (auto& l)
    {
        l.erase (std::remove_if (l.begin(), l.end(), [&] (auto& w) { return w.start >= a && w.end <= b; }), l.end());
        for (auto& w : l) { if (w.start < a && w.end > a) w.end = a; else if (w.start < b && w.end > b) w.start = b; }
        l.push_back ({ he ("קטע"), a, b, 0, 1.0f, false });
    });
    const auto& w = proc.getWords();
    for (int i = 0; i < (int) w.size(); ++i) if (std::abs (w[(size_t) i].start - a) < 1e-9) chosen = { i };
    refresh();
}

void VocalWordsEditor::showLyricsPage (bool on)
{
    lyricsPage = on;
    if (on) lyricsField.setText (proc.getLyrics(), false);
    scroller.setVisible (! on);
    lyricsField.setVisible (on); applyLyrics.setVisible (on); closeLyrics.setVisible (on);
    if (on && isShowing()) lyricsField.grabKeyboardFocus();
    resized(); repaint();
}

bool VocalWordsEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { if (chosen.empty()) return false; removeSelected(); return true; }
    if (k == juce::KeyPress::escapeKey && ! chosen.empty()) { chosen.clear(); selectionChanged(); return true; }
    return false;   // everything else, Space included, belongs to Live
}

void VocalWordsEditor::timerCallback()
{
    const auto s = statusLine();
    if (s != status) refresh();
    const bool playing = proc.hostPlaying();
    const double q = proc.songPosition();
    int now = -1;
    const auto& w = proc.getWords();
    if (playing)
    {
        for (int i = 0; i < (int) w.size(); ++i) if (q >= w[(size_t) i].start && q < w[(size_t) i].end) now = i;
        if (! w.empty() && q < w.back().end + 4 && q > w.front().start - 8) tapeView.follow (q);
    }
    if (now != playingWord) { playingWord = now; lyricsView.repaint(); }
    tapeView.repaint();
}

void VocalWordsEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (58).reduced (16, 11);
    top.removeFromRight (156);   // the name
    recButton.setBounds (top.removeFromRight (142)); top.removeFromRight (8);
    lyricsButton.setBounds (top.removeFromRight (110));
    undoButton.setBounds (top.removeFromLeft (110)); top.removeFromLeft (8);
    removeButton.setBounds (top.removeFromLeft (114)); top.removeFromLeft (8);
    fitButton.setBounds (top.removeFromLeft (84));

    tapeView.setBounds (r.removeFromTop (juce::jlimit (110, 190, getHeight() / 5)));
    statusArea = r.removeFromTop (34).reduced (18, 0);
    benchArea = r.removeFromBottom (206);
    if (lyricsPage)
    {
        auto a = r.reduced (16, 0).withTrimmedBottom (12);
        auto row = a.removeFromBottom (36);
        a.removeFromBottom (8);
        applyLyrics.setBounds (row.removeFromRight (150)); row.removeFromRight (8);
        closeLyrics.setBounds (row.removeFromRight (150));
        lyricsField.setBounds (a);
    }
    scroller.setBounds (r.withTrimmedBottom (6));

    auto b = benchArea.reduced (8, 16);
    auto side = b.removeFromLeft (104);
    amount.setBounds (side.removeFromTop (side.getHeight() / 2 - 2).reduced (4, 0));
    output.setBounds (side.reduced (4, 0));
    const int w = b.getWidth();
    delay.setBounds (b.removeFromRight (w * 39 / 100));
    reverb.setBounds (b.removeFromRight (w * 34 / 100));
    stutter.setBounds (b);

    const int h = lyricsView.layoutFor (scroller.getMaximumVisibleWidth());
    lyricsView.setSize (scroller.getMaximumVisibleWidth(), juce::jmax (h, scroller.getMaximumVisibleHeight()));
}

void VocalWordsEditor::paint (juce::Graphics& g)
{
    g.fillAll (look::room);
    g.setColour (look::bench); g.fillRect (benchArea);
    auto name = juce::Rectangle<int> (getWidth() - 172, 0, 156, 58);
    g.setColour (look::leader); g.setFont (look::display (24));
    g.drawText ("Vocal Words", name.withTrimmedBottom (14), juce::Justification::bottomRight);
    g.setColour (look::soft); g.setFont (look::text (12));
    g.drawText (juce::String::fromUTF8 ("© Bareket Studio"), name.withTrimmedTop (42).withTrimmedBottom (1), juce::Justification::topRight);

    const bool bad = proc.recognizer.getStage() == Recognizer::Stage::failed;
    g.setColour (bad ? look::stutter : look::leader); g.setFont (look::text (16));
    g.drawText (status, statusArea, juce::Justification::centredRight);
    if (proc.recognizer.busy())
    {
        auto bar = statusArea.withTrimmedTop (30).toFloat().withHeight (3);
        g.setColour (look::rail); g.fillRect (bar);
        g.setColour (look::delay); g.fillRect (bar.removeFromRight (bar.getWidth() * juce::jlimit (0.0f, 1.0f, proc.recognizer.getProgress())));
    }
    g.setColour (look::rail);
    for (auto* c : { &delay, &reverb }) g.drawVerticalLine (c->getX(), (float) benchArea.getY() + 18, (float) benchArea.getBottom() - 18);
    g.drawVerticalLine (stutter.getX(), (float) benchArea.getY() + 18, (float) benchArea.getBottom() - 18);
}
