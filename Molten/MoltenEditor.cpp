#include "MoltenEditor.h"
#include <BinaryData.h>

namespace glass
{
    static juce::Typeface::Ptr typeface (int k)
    {
        static juce::Typeface::Ptr f[2] {
            juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_500Medium_ttf, BinaryData::IBMPlexSansHebrew_500Medium_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_700Bold_ttf, BinaryData::IBMPlexSansHebrew_700Bold_ttfSize) };
        return f[k];
    }
    juce::Font text (float s, bool b) { return juce::Font (juce::FontOptions (typeface (b ? 1 : 0)).withHeight (s)); }
    static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    juce::String noteName (int m) { return juce::String (names[(m % 12 + 12) % 12]) + juce::String (juce::roundToInt (std::floor (m / 12.0)) - 1); }
    static juce::Colour mix (juce::Colour a, juce::Colour b, float t) { return a.interpolatedWith (b, t); }
    static const char* kindNames[] { "מז׳ור", "מינור", "מינור הרמוני", "דורי", "מיקסולידי", "אהבה רבה", "כל הצלילים" };
    static const char* gridNames[] { "1/4", "1/8", "1/16", "1/8T", "1/16T" };
}
using namespace glass;

// ================================================================ look

GlassLook::GlassLook()
{
    setColour (juce::TooltipWindow::backgroundColourId, light); setColour (juce::TooltipWindow::textColourId, room);
    setColour (juce::TooltipWindow::outlineColourId, juce::Colours::transparentBlack);
}
juce::Typeface::Ptr GlassLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return typeface (f.isBold() ? 1 : 0);
    return LookAndFeel_V4::getTypefaceForFont (f);
}
void GlassLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto id = b.getComponentID();
    juce::Colour c = juce::Colours::transparentBlack;
    if (b.getToggleState()) c = light;
    else if (id == "field") c = raised;
    else if (id == "call") c = raised;
    if (over && b.isEnabled()) c = b.getToggleState() ? c : c.isTransparent() ? raised : c.brighter (0.12f);
    if (down) c = c.darker (0.15f);
    if (! c.isTransparent()) { g.setColour (c); g.fillRoundedRectangle (r, 5); }
    if (b.hasKeyboardFocus (false)) { g.setColour (cool); g.drawRoundedRectangle (r, 5, 1.2f); }
}
void GlassLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState(), call = b.getComponentID() == "call";
    g.setColour ((on ? room : call ? ember : soft).withAlpha (b.isEnabled() ? 1.0f : 0.38f));
    g.setFont (text (15.5f, on || call));
    auto r = b.getLocalBounds().reduced (6, 0);
    if (b.getComponentID() == "field")
    {
        auto a = r.removeFromLeft (14).toFloat().withSizeKeepingCentre (8, 4.5f);
        juce::Path p; p.startNewSubPath (a.getTopLeft()); p.lineTo (a.getCentreX(), a.getBottom()); p.lineTo (a.getTopRight());
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.drawFittedText (b.getButtonText(), r, juce::Justification::centred, 1, 0.8f);
}
void GlassLook::drawLinearSlider (juce::Graphics& g, int x, int y0, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    // Hebrew reads from the right, and so does the slider
    const float cy = (float) y0 + (float) h / 2, X = (float) x, W = (float) w;
    g.setColour (bed); g.fillRoundedRectangle (X, cy - 3, W, 6, 3);
    const float right = X + W;
    if (right - pos > 1)
    {
        g.setGradientFill (juce::ColourGradient (cool, pos, 0, hot, right, 0, false));
        g.fillRoundedRectangle (pos, cy - 3, right - pos, 6, 3);
    }
    g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillEllipse (pos - 9, cy - 7.5f, 18, 18);
    g.setColour (s.isMouseOverOrDragging() ? juce::Colours::white : light); g.fillEllipse (pos - 9, cy - 9, 18, 18);
}
void GlassLook::drawPopupMenuBackground (juce::Graphics& g, int, int) { g.fillAll (raised); }
void GlassLook::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool sep, bool active, bool over, bool ticked, bool, const juce::String& t, const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (sep) { g.setColour (line); g.fillRect (area.reduced (8, 0).withSizeKeepingCentre (area.getWidth() - 16, 1)); return; }
    if (over && active) { g.setColour (hot); g.fillRect (area); }
    g.setColour ((over && active ? room : ticked ? cool : light).withAlpha (active ? 1.0f : 0.4f));
    g.setFont (text (16, ticked)); g.drawText (t, area.reduced (14, 0), juce::Justification::centredRight);
}

ToolButton::ToolButton (Tool t, const juce::String& n) : juce::Button (n), tool (t) { setWantsKeyboardFocus (false); }
void ToolButton::paintButton (juce::Graphics& g, bool over, bool)
{
    const bool on = getToggleState();
    if (on || over) { g.setColour (on ? hot : line); g.fillRoundedRectangle (getLocalBounds().toFloat(), 5); }
    g.setColour (on ? juce::Colour (0xff1a0d04) : soft);
    auto r = getLocalBounds().reduced (11, 0);
    auto i = r.removeFromRight (17).toFloat().withSizeKeepingCentre (16, 16);
    juce::Path p;
    auto M = [&] (float a, float b) { p.startNewSubPath (i.getX() + a, i.getY() + b); };
    auto L = [&] (float a, float b) { p.lineTo (i.getX() + a, i.getY() + b); };
    auto C = [&] (float a, float b, float c, float d, float e, float f) { p.cubicTo (i.getX() + a, i.getY() + b, i.getX() + c, i.getY() + d, i.getX() + e, i.getY() + f); };
    switch (tool)
    {
        case Tool::pitch:   M (8, 2); L (8, 14); M (4.5f, 5.5f); L (8, 2); L (11.5f, 5.5f); M (4.5f, 10.5f); L (8, 14); L (11.5f, 10.5f); break;
        case Tool::vibrato: M (1, 8); C (2.7f, 3, 4.3f, 3, 6, 8); C (7.7f, 13, 9.3f, 13, 11, 8); C (12.5f, 4, 14, 4.5f, 15, 6); break;
        case Tool::time:    M (2, 8); L (14, 8); M (5, 4.5f); L (1.5f, 8); L (5, 11.5f); M (11, 4.5f); L (14.5f, 8); L (11, 11.5f); break;
        case Tool::volume:  M (3, 13); L (3, 8); M (6.3f, 13); L (6.3f, 3); M (9.7f, 13); L (9.7f, 6); M (13, 13); L (13, 10); break;
        case Tool::colour:  M (1.5f, 13); C (4, 13, 4, 4, 6, 4); C (8, 4, 7.5f, 9, 9.3f, 9); C (11, 9, 11, 6.5f, 12, 6.5f); C (13, 6.5f, 13, 13, 14.5f, 13); break;
        case Tool::cut:     M (8, 1.5f); L (8, 14.5f); M (3, 5); L (5.5f, 8); L (3, 11); M (13, 5); L (10.5f, 8); L (13, 11); break;
    }
    g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setFont (glass::text (15.5f, on));
    g.drawText (getName(), r.withTrimmedRight (6), juce::Justification::centred);
}

void Dial::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    if (enabled && isMouseOver()) { g.setColour (raised); g.fillRoundedRectangle (r.toFloat(), 5); }
    r.reduce (7, 3);
    g.setColour (dim); g.setFont (text (14)); g.drawText (name, r.removeFromTop (18), juce::Justification::centredRight);
    g.setColour (enabled ? light : dim.withAlpha (0.5f)); g.setFont (text (18.5f, true)); g.drawFittedText (enabled ? shown : juce::String (juce::CharPointer_UTF8 ("–")), r, juce::Justification::centredRight, 1);
}

void ScaleKeys::paint (juce::Graphics& g)
{
    const auto s = proc.scale();
    const float w = (float) getWidth() / 12;
    for (int k = 0; k < 12; ++k)
    {
        juce::Rectangle<float> r ((float) k * w, 0, w - 3, (float) getHeight());
        const bool in = inScale (s, k), root = k == s.root;
        g.setColour (root ? light : in ? cool : juce::Colour (0xff2a2f31)); g.fillRoundedRectangle (r, 3);
        g.setColour (root || in ? juce::Colour (0xff0c1f1c) : dim); g.setFont (text (12.5f, root || in));
        g.drawText (names[k], r.withTrimmedTop (r.getHeight() - 19), juce::Justification::centred);
    }
}
void ScaleKeys::mouseDown (const juce::MouseEvent& e)
{
    auto s = proc.scale(); s.root = juce::jlimit (0, 11, e.x * 12 / juce::jmax (1, getWidth()));
    proc.setScale (s, true);
}

// ================================================================ the bench

void Bench::gather()
{
    bodies.clear();
    const auto& lane = ed.proc.lane();
    for (int i = 0; i < (int) lane.size(); ++i)
    {
        const auto& p = lane[(size_t) i];
        const auto* s = ed.proc.source (p.key);
        if (s == nullptr || s->voice == nullptr) continue;
        const auto map = ed.proc.timeMap (p, *s);
        for (auto& n : s->notes)
        {
            if (! p.covers (n)) continue;
            Body b { n.id, i, s, n, juce::jmax (p.start(), p.ppqAt (map.to (n.a))), juce::jmin (p.end(), p.ppqAt (map.to (n.b))), ed.proc.landing (p, n), {} };
            // a small map is enough for drawing
            b.map.points = { { n.a, map.to (n.a) }, { n.b, map.to (n.b) } };
            if (b.q1 > b.q0) bodies.push_back (std::move (b));
        }
    }
    if (bodies.empty()) fitted = false;
    else if (! fitted) { fitted = true; fit(); }
    repaint();
}

std::pair<double, double> Bench::extent() const
{
    double a = 1.0e9, b = -1.0e9;
    for (auto& p : ed.proc.lane()) { a = juce::jmin (a, p.start()); b = juce::jmax (b, p.end()); }
    const auto& l = ed.proc.incoming();
    if (! ed.proc.isFileView() && l.to > l.from) { a = juce::jmin (a, l.from); b = juce::jmax (b, l.to); }
    return b > a ? std::pair<double, double> { a, b } : std::pair<double, double> { 0, 16 };
}

void Bench::fit()
{
    if (bodies.empty()) return;
    double a = 1.0e9;
    for (auto& b : bodies) a = juce::jmin (a, b.q0);
    from = a - 0.4; to = juce::jmin (extent().second + 0.4, from + 24.0); to = juce::jmax (to, from + 4);
    float lo = 200, hi = 0;
    for (auto& b : bodies) if (b.q0 < to) { lo = juce::jmin (lo, b.land); hi = juce::jmax (hi, b.land); }
    rows = juce::jlimit (15.0f, 40.0f, hi - lo + 7.5f);
    top = std::ceil ((hi + lo) / 2 + rows / 2 + 1.2f);
    repaint();
}

bool Bench::follow (double q)
{
    if (mode != idle || (q >= from && q <= to)) return false;
    const double w = to - from; from = q - w * 0.05; to = from + w; repaint(); return true;
}

void Bench::drawBody (juce::Graphics& g, const Body& b, bool isChosen, bool over)
{
    const auto& v = *b.src->voice;
    const auto& place = ed.proc.lane()[(size_t) b.place];
    const float x0 = q2x (b.q0), x1 = juce::jmax (x0 + 3, q2x (b.q1)), rh = rowHigh();
    if (x1 < keysWide - 4 || x0 > (float) getWidth() + 4) return;
    const float a0 = juce::jmax (x0, (float) keysWide - 30), a1 = juce::jmin (x1, (float) getWidth() + 30);
    const auto scale = ed.proc.scale();
    const float d = b.land - nearestInScale (scale, b.land), heat = juce::jlimit (0.0f, 1.0f, (std::abs (d) - 0.07f) / 0.28f), cy = y (b.land);
    const float steady = (1 - ed.proc.value ("steady")) * (1 - b.note.straight);

    const int n = juce::jmax (4, (int) ((a1 - a0) / 2));
    std::vector<float> half ((size_t) n + 1), bend ((size_t) n + 1);
    const float big = std::pow (10.0f, b.note.gain * 0.025f);
    for (int k = 0; k <= n; ++k)
    {
        const float x = a0 + (a1 - a0) * (float) k / (float) n;
        const double sec = b.map.from (place.secAt (x2q (x)));
        const int f = juce::jlimit (0, juce::jmax (0, (int) b.src->peaks.size() - 1), (int) (sec / Voice::hop));
        float p = 0;
        for (int j = -2; j <= 2; ++j) if (f + j >= 0 && f + j < (int) b.src->peaks.size()) p = juce::jmax (p, b.src->peaks[(size_t) (f + j)] * (1 - 0.12f * (float) std::abs (j)));
        const float edge = juce::jlimit (0.0f, 1.0f, juce::jmin (x - x0, x1 - x) / 7.0f), round = std::sqrt (edge * (2 - edge));
        half[(size_t) k] = juce::jmin (rh * 0.95f, (rh * (0.16f + 0.62f * std::pow (p, 0.55f)) * big)) * round;
        const float m = v.pitchAt (sec), s = v.slowAt (sec);
        bend[(size_t) k] = m > 0 ? -juce::jlimit (-2.5f, 2.5f, (s - b.note.centre) * steady + (m - s) * b.note.vibrato) * rh : (k > 0 ? bend[(size_t) k - 1] : 0.0f);
    }
    for (int pass = 0; pass < 2; ++pass) for (int k = 1; k < n; ++k) half[(size_t) k] = 0.25f * half[(size_t) k - 1] + 0.5f * half[(size_t) k] + 0.25f * half[(size_t) k + 1];
    std::vector<float> lean = bend;
    for (int pass = 0; pass < 5; ++pass) for (int k = 1; k < n; ++k) lean[(size_t) k] = 0.25f * lean[(size_t) k - 1] + 0.5f * lean[(size_t) k] + 0.25f * lean[(size_t) k + 1];
    auto X = [&] (int k) { return a0 + (a1 - a0) * (float) k / (float) n; };
    auto band = [&] (float up, float down)       // a stretch of the body, from top to bottom
    {
        juce::Path p;
        for (int k = 0; k <= n; ++k) { const float q = cy + 0.4f * lean[(size_t) k] - half[(size_t) k] * up; if (k == 0) p.startNewSubPath (X (k), q); else p.lineTo (X (k), q); }
        for (int k = n; k >= 0; --k) p.lineTo (X (k), cy + 0.4f * lean[(size_t) k] - half[(size_t) k] * down);
        p.closeSubPath(); return p;
    };
    const auto A = mix (juce::Colour (0xff8be8da), juce::Colour (0xffffc45c), heat), B = mix (juce::Colour (0xff2f968e), juce::Colour (0xffec4a1e), heat), D = mix (juce::Colour (0xff144e4e), juce::Colour (0xff78180e), heat);
    const float alpha = b.note.mute ? 0.25f : 1.0f;
    const auto body = band (1, -1);
    g.setColour (juce::Colours::black.withAlpha (0.4f * alpha)); g.fillPath (body, juce::AffineTransform::translation (0, 4));
    juce::ColourGradient grad (A.withAlpha (alpha), 0, cy - rh * 0.7f, D.withAlpha (alpha), 0, cy + rh * 0.7f, false);
    grad.addColour (0.45, B.withAlpha (alpha));
    g.setGradientFill (grad); g.fillPath (body);
    g.setColour (juce::Colours::white.withAlpha (0.28f * alpha)); g.fillPath (band (0.82f, 0.54f));
    g.setColour (A.withAlpha (0.5f * alpha)); g.fillPath (band (-0.78f, -0.9f));
    if (std::abs (d) > 0.07f)        // where it wants to be
    {
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        const float dash[] { 3, 4 }; g.drawDashedLine ({ juce::jmax (x0, 0.0f), y (nearestInScale (scale, b.land)), x1, y (nearestInScale (scale, b.land)) }, dash, 2, 1.0f);
    }
    if (over && ! isChosen) { g.setColour (juce::Colours::white.withAlpha (0.5f)); g.strokePath (body, juce::PathStrokeType (1.0f)); }
    if (isChosen) { g.setColour (juce::Colours::white); g.strokePath (body, juce::PathStrokeType (1.7f)); }
    juce::Path curve;
    for (int k = 0; k <= n; ++k) if (k == 0) curve.startNewSubPath (X (k), cy + bend[0]); else curve.lineTo (X (k), cy + bend[(size_t) k]);
    g.setColour (juce::Colours::white.withAlpha (b.note.mute ? 0.3f : 0.95f)); g.strokePath (curve, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
}

void Bench::paint (juce::Graphics& g)
{
    const float W = (float) getWidth(), H = (float) (getHeight() - stripHigh), rh = rowHigh();
    const auto scale = ed.proc.scale();
    const bool all = scaleKinds[scale.kind].mask == 0xfff;
    const int hi = (int) std::ceil (top + 1), lo = (int) std::floor (top - rows - 1);
    for (int m = hi; m >= lo; --m)
    {
        const float t = y ((float) m) - rh / 2;
        const bool black = juce::MidiMessage::isMidiNoteBlack ((m % 12 + 12) % 12);
        g.setColour ((all ? ! black : inScale (scale, m)) ? lane : laneDark); g.fillRect ((float) keysWide, t, W, rh);
        g.setColour (juce::Colour (0xff0f1213)); g.fillRect ((float) keysWide, t, W, 1.0f);
        if (! all && ((m - scale.root) % 12 + 12) % 12 == 0) { g.setColour (light.withAlpha (0.035f)); g.fillRect ((float) keysWide, t, W, rh); }
    }
    // time
    const double span = to - from;
    const bool file = ed.proc.isFileView();
    double step = span > 200 ? 16 : span > 60 ? 4 : span > 3 ? 1 : 0.25;
    for (double q = std::ceil (from / step) * step; q < to; q += step)
    {
        const bool bar = std::abs (std::remainder (q, file ? 2.0 : 4.0)) < 1.0e-6;
        const float x = q2x (q);
        g.setColour (juce::Colours::white.withAlpha (bar ? 0.11f : 0.03f)); g.fillRect (x, 0.0f, 1.0f, H);
        const bool room4 = span < 70 || std::abs (std::remainder (q, 16.0)) < 1.0e-6;
        if (bar && room4)
        {
            g.setColour (dim); g.setFont (text (12.5f));
            const int s = juce::roundToInt (q / 2);
            g.drawText (file ? juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2) : juce::String (juce::roundToInt (q / 4) + 1), juce::Rectangle<float> (x + 5, 3, 50, 15), juce::Justification::centredLeft);
        }
    }
    const auto& live = ed.proc.incoming();
    g.saveState();
    g.reduceClipRegion (keysWide, 0, getWidth() - keysWide, (int) H);
    // what is coming in at this moment: a glowing thread
    if (! file && ed.proc.hostPlaying() && live.peaks.size() > 1 && (ed.proc.hostRecording() || bodies.empty()))
    {
        juce::Path p; const float mid = H * 0.5f;
        const int n = (int) live.peaks.size(); const double dq = (live.to - live.from) / n;
        const int s = juce::jmax (1, (int) (1.5 / juce::jmax (0.01f, q2x (dq) - q2x (0))));
        for (int i = 0; i < n; i += s) { float m = 0; for (int k = i; k < juce::jmin (n, i + s); ++k) m = juce::jmax (m, live.peaks[(size_t) k]); const float x = q2x (live.from + i * dq), h = 2 + rh * 1.4f * std::pow (m, 0.6f); if (i == 0) p.startNewSubPath (x, mid - h); else p.lineTo (x, mid - h); }
        for (int i = ((n - 1) / s) * s; i >= 0; i -= s) { float m = 0; for (int k = i; k < juce::jmin (n, i + s); ++k) m = juce::jmax (m, live.peaks[(size_t) k]); p.lineTo (q2x (live.from + i * dq), mid + 2 + rh * 1.4f * std::pow (m, 0.6f)); }
        p.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffc45c), 0, mid - rh, juce::Colour (0xffd2381a), 0, mid + rh, false)); g.fillPath (p);
    }
    // the voice's way from note to note
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    for (size_t i = 1; i < bodies.size(); ++i)
    {
        const auto &a = bodies[i - 1], &b = bodies[i];
        if (a.place != b.place || b.q0 - a.q1 > 0.6 || q2x (b.q0) < keysWide || q2x (a.q1) > W) continue;
        juce::Path p; const float x = q2x (a.q1), z = q2x (b.q0);
        p.startNewSubPath (x, y (a.land)); p.cubicTo (x + 8, y (a.land), z - 8, y (b.land), z, y (b.land));
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }
    for (int pass = 0; pass < 2; ++pass)
        for (auto& b : bodies) { const bool c = ed.chosen.count (b.id) > 0; if (c == (pass == 1)) drawBody (g, b, c, b.id == hover); }
    // a tag on the note in hand
    const int tagged = mode == work ? held : hover;
    for (auto& b : bodies)
    {
        if (b.id != tagged) continue;
        const int m = juce::roundToInt (b.land), cents = juce::roundToInt (100 * (b.land - (float) m));
        juce::String t = noteName (m) + (cents != 0 ? "  " + juce::String (cents > 0 ? "+" : "") + juce::String (cents) + " ct" : juce::String());
        if (ed.tool == Tool::volume) t = juce::String (b.note.gain, 1) + " dB";
        if (ed.tool == Tool::colour) t = (b.note.formant > 0 ? "+" : "") + juce::String (b.note.formant, 1) + " st";
        if (ed.tool == Tool::vibrato) t = juce::String (juce::roundToInt (b.note.vibrato * 100)) + "%";
        const auto f = text (14, true);
        const float w = juce::GlyphArrangement::getStringWidth (f, t) + 16, cx = (juce::jmax (q2x (b.q0), (float) keysWide) + juce::jmin (q2x (b.q1), W)) / 2;
        float ty = y (b.land) - rh * 1.15f - 23; if (ty < 62) ty = y (b.land) + rh * 1.15f;
        juce::Rectangle<float> r (juce::jlimit ((float) keysWide + 2, W - w - 2, cx - w / 2), ty, w, 23);
        g.setColour (light); g.fillRoundedRectangle (r, 5); g.setColour (room); g.setFont (f); g.drawText (t, r, juce::Justification::centred);
    }
    if (mode == lasso)
    {
        const juce::Rectangle<float> r (began, lastPoint);
        g.setColour (cool.withAlpha (0.12f)); g.fillRect (r); g.setColour (cool); g.drawRect (r, 1.0f);
    }
    if (ed.proc.hostPlaying() || ed.proc.isPreviewing())
        if (! file || ed.proc.isPreviewing()) { g.setColour (light); g.fillRect (q2x (ed.proc.songPosition()), 0.0f, 1.5f, H); }
    if (bodies.empty() && live.peaks.empty())
    {
        const bool wait = ed.proc.isBusy();
        auto r = juce::Rectangle<float> ((float) keysWide, H * 0.5f - 46, W - keysWide, 92);
        g.setColour (light); g.setFont (text (25, true));
        g.drawText (wait ? he ("מחמם את הזכוכית…") : he ("מקליטים באבלטון, והשירה מופיעה כאן לבד"), r.removeFromTop (36), juce::Justification::centred);
        g.setColour (dim); g.setFont (text (17));
        g.drawText (wait ? he ("מקשיב להקלטה ומפריד אותה לצלילים") : he ("יש כבר הקלטה בערוץ? נגינה אחת שלה מספיקה. אפשר גם לגרור לכאן קובץ ולמצוא את הסולם שלו."), r.removeFromTop (28), juce::Justification::centred);
    }
    g.restoreState();
    // keys
    for (int m = hi; m >= lo; --m)
    {
        const bool black = juce::MidiMessage::isMidiNoteBlack ((m % 12 + 12) % 12);
        const float t = y ((float) m) - rh / 2;
        g.setColour (black ? juce::Colour (0xff0f1213) : juce::Colour (0xffd9dcd7)); g.fillRect (0.0f, t, (float) keysWide, rh - 1);
        const int k = (m % 12 + 12) % 12;
        if (! black && (k == 0 || k == 4 || k == 9 || rh > 28)) { g.setColour (juce::Colour (0xff3a4142)); g.setFont (text (12.5f)); g.drawText (noteName (m), juce::Rectangle<float> (28, t, 30, rh), juce::Justification::centredRight); }
    }
    {
        const auto t = ed.toolBar.translated (-getX(), -getY()).toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (t.translated (0, 4).expanded (1), 9);
        g.setColour (raised); g.fillRoundedRectangle (t, 8);
    }
    // everything in miniature
    const auto s = strip().toFloat();
    g.setColour (bed); g.fillRect (s.withLeft (0));
    const auto [a, b] = extent();
    auto X = [&, a = a, b = b] (double q) { return s.getX() + s.getWidth() * (float) juce::jlimit (0.0, 1.0, (q - a) / (b - a)); };
    g.setColour (line.brighter (0.15f)); g.fillRoundedRectangle (X (from), s.getY() + 2, juce::jmax (10.0f, X (to) - X (from)), s.getHeight() - 4, 3);
    if (! bodies.empty())
    {
        float low = 200, high = 0; for (auto& n : bodies) { low = juce::jmin (low, n.land); high = juce::jmax (high, n.land); }
        for (auto& n : bodies)
        {
            const float h = juce::jlimit (0.0f, 1.0f, (std::abs (n.land - nearestInScale (scale, n.land)) - 0.07f) / 0.28f);
            g.setColour (mix (cool, hot, h)); g.fillRect (X (n.q0), s.getBottom() - 4 - (s.getHeight() - 7) * (n.land - low) / juce::jmax (1.0f, high - low), juce::jmax (1.0f, X (n.q1) - X (n.q0)), 1.6f);
        }
    }
}

int Bench::at (juce::Point<float> p, int* edge) const
{
    if (p.x < keysWide || p.y > (float) (getHeight() - stripHigh)) return -1;
    int best = -1; float dist = 1.0e9f;
    for (auto& b : bodies)
    {
        const float a = q2x (b.q0), z = q2x (b.q1), dy = std::abs (p.y - y (b.land));
        if (p.x < a - 3 || p.x > z + 3 || dy > juce::jmax (12.0f, rowHigh() * 0.9f) || dy > dist) continue;
        dist = dy; best = b.id;
        if (edge != nullptr) { const float m = juce::jmin (9.0f, (z - a) * 0.25f); *edge = p.x < a + m ? -1 : p.x > z - m ? 1 : 0; }
    }
    return best;
}

void Bench::mouseMove (const juce::MouseEvent& e)
{
    int edge = 0;
    const int was = hover;
    hover = at (e.position, &edge);
    using C = juce::MouseCursor;
    setMouseCursor (hover < 0 ? C::NormalCursor : ed.tool == Tool::cut ? C::IBeamCursor : ed.tool == Tool::time ? (edge != 0 ? C::LeftRightResizeCursor : C::DraggingHandCursor) : C::UpDownResizeCursor);
    if (hover != was) repaint();
}

void Bench::mouseDown (const juce::MouseEvent& e)
{
    ed.grabKeyboardFocus(); ed.showHelp (false);
    began = lastPoint = e.position; beganQ = x2q (e.position.x); beganFrom = from; beganTo = to; beganTop = top; pushed = false; heard = -1000;
    if (e.position.y > (float) (getHeight() - stripHigh)) { mode = scroll; mouseDrag (e); return; }
    if (e.mods.isMiddleButtonDown() || e.position.x < keysWide || e.position.y < rulerHigh) { mode = ruler; return; }
    const int id = at (e.position, &heldEdge);
    if (id < 0)
    {
        if (! e.mods.isShiftDown()) ed.chosen.clear();
        mode = lasso; ed.refresh(); return;
    }
    if (e.mods.isShiftDown() || e.mods.isCommandDown()) { if (! ed.chosen.erase (id)) ed.chosen.insert (id); ed.refresh(); return; }
    if (ed.chosen.count (id) == 0) { ed.chosen = { id }; ed.refresh(); }
    if (e.mods.isPopupMenu()) { menu (id); return; }
    if (ed.tool == Tool::cut)
    {
        for (auto& b : bodies) if (b.id == id) { const auto& place = ed.proc.lane()[(size_t) b.place]; const int fresh = ed.proc.split (id, b.map.from (place.secAt (x2q (e.position.x)))); if (fresh > 0) ed.chosen = { fresh }; break; }
        ed.refresh(); return;
    }
    held = id; mode = work; before.clear();
    for (int c : ed.chosen) if (auto* n = ed.proc.find (c)) before[c] = *n;
}

void Bench::mouseDrag (const juce::MouseEvent& e)
{
    lastPoint = e.position;
    const float dx = e.position.x - began.x, dy = began.y - e.position.y;
    const double w = beganTo - beganFrom;
    if (mode == scroll)
    {
        const auto s = strip(); const auto [a, b] = extent();
        const double q = a + (b - a) * (e.position.x - (float) s.getX()) / juce::jmax (1, s.getWidth()), z = to - from;
        from = q - z / 2; to = from + z; repaint(); return;
    }
    if (mode == ruler)
    {
        const double d = dx / juce::jmax (1, getWidth() - keysWide) * w;
        if (began.x >= keysWide) { from = beganFrom - d; to = beganTo - d; }
        top = beganTop - dy / rowHigh(); repaint(); return;
    }
    if (mode == lasso)
    {
        const juce::Rectangle<float> r (began, lastPoint);
        ed.chosen.clear();
        for (auto& b : bodies) if (r.intersects (juce::Rectangle<float> (q2x (b.q0), y (b.land) - 6, juce::jmax (2.0f, q2x (b.q1) - q2x (b.q0)), 12))) ed.chosen.insert (b.id);
        ed.refresh(); return;
    }
    if (mode != work || (! pushed && std::abs (dx) < 3 && std::abs (dy) < 3)) return;
    if (! pushed) { ed.proc.remember(); pushed = true; }
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    const auto scale = ed.proc.scale();
    double secMove = 0; float semis = 0;
    for (auto& b : bodies)
        if (b.id == held)
        {
            const auto& place = ed.proc.lane()[(size_t) b.place];
            secMove = (place.secAt (beganQ + dx * w / juce::jmax (1, getWidth() - keysWide)) - place.secAt (beganQ)) * fine;
        }
    if (ed.tool == Tool::pitch && before.count (held))
    {
        // jumps between the notes of the scale; Alt lets go of it
        const auto& h = before[held];
        float base = h.centre + h.shift;
        if (! h.byHand) for (auto& p : ed.proc.lane()) if (auto* s = ed.proc.source (p.key)) for (auto& n : s->notes) if (n.id == held) base = ed.proc.landing (p, h);
        const float want = base + dy / rowHigh() * fine;
        semis = (e.mods.isAltDown() || fine < 1 ? want : nearestInScale (scale, want)) - base;
    }
    ed.proc.edit ([&]
    {
        for (auto& [id, old] : before)
        {
            auto* n = ed.proc.find (id);
            if (n == nullptr) continue;
            switch (ed.tool)
            {
                case Tool::pitch:
                {
                    float base = old.shift;
                    if (! old.byHand) for (auto& p : ed.proc.lane()) if (auto* s = ed.proc.source (p.key)) for (auto& k : s->notes) if (k.id == id) base = ed.proc.landing (p, old) - old.centre;
                    n->shift = juce::jlimit (-24.0f, 24.0f, base + semis); n->byHand = true; break;
                }
                case Tool::vibrato: n->vibrato = juce::jlimit (0.0f, 3.0f, old.vibrato + dy * 0.01f * fine); n->straight = juce::jlimit (0.0f, 1.0f, old.straight + dx * 0.005f * fine); break;
                case Tool::volume:  n->gain = juce::jlimit (-36.0f, 12.0f, old.gain + dy * 0.12f * fine); break;
                case Tool::colour:  n->formant = juce::jlimit (-7.0f, 7.0f, old.formant + dy * 0.04f * fine); break;
                case Tool::time:
                {
                    const double len = old.b - old.a;
                    if (heldEdge <= 0) n->da = old.da + secMove;
                    if (heldEdge >= 0) n->db = old.db + secMove;
                    if (heldEdge < 0) n->da = juce::jmin (n->da, n->db + len - 0.04);
                    if (heldEdge > 0) n->db = juce::jmax (n->db, n->da - len + 0.04);
                    n->timed = true; break;
                }
                case Tool::cut: break;
            }
        }
    }, false);
    if (ed.tool == Tool::pitch) if (auto* n = ed.proc.find (held)) if (const int k = juce::roundToInt (n->centre + n->shift); k != heard) { heard = k; }
}

void Bench::mouseUp (const juce::MouseEvent&)
{
    const bool worked = mode == work && pushed;
    mode = idle; held = -1; heard = -1000;
    if (worked && ! ed.proc.hostPlaying()) ed.play();        // hear what was just made
    repaint();
}

void Bench::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.position.y < rulerHigh || e.position.y > (float) (getHeight() - stripHigh)) { const auto x = extent(); from = x.first - 0.3; to = x.second + 0.3; repaint(); return; }
    const int id = at (e.position);
    if (id < 0 || ed.tool == Tool::cut) return;
    const auto scale = ed.proc.scale();
    ed.forChosen ([&] (Note& n, Source&)
    {
        switch (ed.tool)
        {
            case Tool::pitch:   { const float now = n.centre + n.shift, aim = nearestInScale (scale, now); if (n.byHand && std::abs (now - aim) < 0.005f) { n.byHand = false; n.shift = 0; } else { n.shift = aim - n.centre; n.byHand = true; } break; }
            case Tool::vibrato: n.vibrato = 1; n.straight = 0; break;
            case Tool::volume:  n.gain = 0; break;
            case Tool::colour:  n.formant = 0; break;
            case Tool::time:    n.da = n.db = 0; n.timed = false; break;
            case Tool::cut: break;
        }
    }, true);
}

void Bench::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d)
{
    const double w = to - from;
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        const double c = x2q (e.position.x), k = std::exp2 (-d.deltaY * 1.6), z = juce::jlimit (0.5, 3000.0, w * k);
        from = c - (c - from) * z / w; to = from + z;
    }
    else if (e.mods.isAltDown())
    {
        const float c = y2midi (e.position.y), old = rows; rows = juce::jlimit (8.0f, 60.0f, rows * (float) std::exp2 (-d.deltaY * 1.6f)); top = c + (top - c) * rows / old;
    }
    else
    {
        const float sideways = e.mods.isShiftDown() ? d.deltaY : d.deltaX;
        const double s = -sideways * w * 0.5; from += s; to += s;
        if (! e.mods.isShiftDown()) top = juce::jlimit (rows * 0.5f, 125.0f, top + d.deltaY * rows * 0.45f);
    }
    repaint();
}

void Bench::menu (int id)
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    auto* n = ed.proc.find (id);
    if (n == nullptr) return;
    m.addItem (1, he ("תיקון לצליל הקרוב בסולם"));
    m.addItem (2, n->mute ? he ("ביטול ההשתקה") : he ("השתקה"));
    m.addItem (3, he ("חיבור לצליל הבא"));
    m.addSeparator();
    m.addItem (4, he ("החזרה למקור"));
    juce::Component::SafePointer<MoltenEditor> safe (&ed);
    const bool mute = ! n->mute;
    m.showMenuAsync (juce::PopupMenu::Options(), [safe, id, mute] (int r)
    {
        if (safe == nullptr || r == 0) return;
        const auto scale = safe->proc.scale();
        if (r == 1) safe->forChosen ([&] (Note& k, Source&) { k.shift = nearestInScale (scale, k.centre + k.shift) - k.centre; k.byHand = true; }, true);
        if (r == 2) safe->forChosen ([&] (Note& k, Source&) { k.mute = mute; }, true);
        if (r == 3) safe->proc.join (id);
        if (r == 4) safe->forChosen ([&] (Note& k, Source&) { Note c; c.id = k.id; c.a = k.a; c.b = k.b; c.centre = k.centre; k = c; }, true);
    });
}

// ================================================================ the window

MoltenEditor::MoltenEditor (MoltenProcessor& p) : AudioProcessorEditor (p), proc (p), bench (*this), keys (p)
{
    setLookAndFeel (&style);
    auto button = [&] (juce::TextButton& b, const char* t, const char* tip, const char* id = "")
    {
        b.setButtonText (he (t)); b.setTooltip (he (tip)); b.setComponentID (id); b.setWantsKeyboardFocus (false); addAndMakeVisible (b);
    };
    addAndMakeVisible (bench);
    bench.setWantsKeyboardFocus (false);
    button (undo, "ביטול", "מבטל את הפעולה האחרונה (Ctrl+Z)"); undo.onClick = [this] { proc.undo(); };
    button (original, "מקור", "להשמיע את ההקלטה בלי שום שינוי, כדי להשוות"); original.setClickingTogglesState (true);
    originalA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.params, "original", original);
    button (playButton, "נגינה", "מנגן את הצלילים שנבחרו כשאבלטון עצור (רווח)"); playButton.onClick = [this] { play(); };
    button (channel, "ערוץ", "ההקלטה שבערוץ של אבלטון"); channel.onClick = [this] { bench.fitted = false; proc.showFile (false); };
    button (file, "פתיחת קובץ", "פותח קובץ שמע ומוצא את הסולם שלו. אפשר גם לגרור אותו לכאן."); file.onClick = [this] { if (proc.fileName().isEmpty()) chooseFile(); else { bench.fitted = false; proc.showFile (true); } };
    button (closeFile, "סגירה", "סוגר את הקובץ. הסולם שנמצא נשאר."); closeFile.onClick = [this] { bench.fitted = false; proc.closeFile(); };
    button (save, "שמירה כ־WAV", "שומר את הקובץ הערוך בתיקיית Molten שבמסמכים, מוכן לגרירה לאבלטון", "call"); save.onClick = [this] { saveFile(); };
    button (connect, "חיבור לאבלטון", "כדי שחיתוכים ומחיקות יתעדכנו מיד", "call"); connect.onClick = [this] { showHelp (! help); };
    button (scaleName, "", "החלפת הסולם", "field"); scaleName.onClick = [this] { scaleMenu(); };
    button (find, "זיהוי", "מוצא שוב את הסולם לפי הצלילים", "field"); find.setComponentID (""); find.onClick = [this] { proc.findScale(); };
    button (gridName, "", "לאיזו חלוקה של התיבה להצמיד", "field"); gridName.onClick = [this] { gridMenu(); };
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    for (auto [s, id, a, tip] : { std::tuple<juce::Slider*, const char*, std::unique_ptr<SA>*, const char*> { &tune, "tune", &tuneA, "כמה לקרב כל צליל לתו הנכון בסולם" }, { &steady, "steady", &steadyA, "כמה ליישר סטיות איטיות בתוך הצליל" }, { &quant, "quant", &quantA, "כמה לקרב את תחילת הצלילים לקצב" } })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal); s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0); s->setTooltip (he (tip)); s->setWantsKeyboardFocus (false);
        addAndMakeVisible (s);
        *a = std::make_unique<SA> (proc.params, id, *s);
        auto range = s->getNormalisableRange();       // from right to left
        s->setNormalisableRange (juce::NormalisableRange<double> (0, 1, [] (double, double, double v) { return 1 - v; }, [] (double, double, double v) { return 1 - v; }, [] (double, double, double v) { return std::round (v * 100) / 100; }));
        s->setValue (proc.value (id), juce::dontSendNotification);
        s->setDoubleClickReturnValue (true, 0);
    }
    const std::pair<Tool, const char*> list[] { { Tool::pitch, "גובה" }, { Tool::vibrato, "ויברטו" }, { Tool::time, "זמן" }, { Tool::volume, "עוצמה" }, { Tool::colour, "גוון קול" }, { Tool::cut, "חיתוך" } };
    const char* tipsFor[] { "גוררים צליל למעלה או למטה. עם Alt בלי הצמדה לסולם. לחיצה כפולה מתקנת. (1)", "למעלה: יותר ויברטו, למטה: פחות. ימינה: מיישר. (2)", "גוררים צליל או קצה שלו כדי להזיז ולהאריך (3)", "גוררים למעלה או למטה (4)", "קול דק יותר או עבה יותר, באותו תו (5)", "לחיצה בתוך צליל מחלקת אותו לשניים (6)" };
    int i = 0;
    for (auto& t : list)
    {
        auto* b = tools.add (new ToolButton (t.first, he (t.second)));
        b->setTooltip (he (tipsFor[i++])); b->onClick = [this, x = t.first] { setTool (x); }; addAndMakeVisible (b);
    }
    auto dial = [&] (const char* n, const char* tip, std::function<void (Note&, float)> move, std::function<void (Note&)> zero)
    {
        auto* d = dials.add (new Dial());
        d->name = he (n); d->setTooltip (he (tip)); d->setMouseCursor (juce::MouseCursor::UpDownResizeCursor); d->setRepaintsOnMouseActivity (true);
        d->begin = [this] { proc.remember(); };
        d->drag = [this, move] (float v) { forChosen ([&] (Note& k, Source&) { move (k, v); }, false); };
        d->reset = [this, zero] { forChosen ([&] (Note& k, Source&) { zero (k); }, true); };
        addAndMakeVisible (d);
    };
    dial ("תו", "גוררים למעלה או למטה. לחיצה כפולה מחזירה.", [this] (Note& n, float v) { static float rest = 0; rest += v * 0.06f; const float s = std::trunc (rest); rest -= s; juce::ignoreUnused (this); n.shift = juce::jlimit (-24.0f, 24.0f, n.shift + s); n.byHand = true; }, [] (Note& n) { n.shift = 0; n.byHand = false; });
    dial ("סטייה", "כוונון עדין, בסנטים", [] (Note& n, float v) { n.shift += v * 0.01f; n.byHand = true; }, [] (Note& n) { n.shift = std::round (n.centre + n.shift) - n.centre; n.byHand = true; });
    dial ("ויברטו", "כמה הקול רועד סביב הצליל", [] (Note& n, float v) { n.vibrato = juce::jlimit (0.0f, 3.0f, n.vibrato + v * 0.01f); }, [] (Note& n) { n.vibrato = 1; });
    dial ("יישור", "כמה ליישר סטיות איטיות בצליל הזה", [] (Note& n, float v) { n.straight = juce::jlimit (0.0f, 1.0f, n.straight + v * 0.01f); }, [] (Note& n) { n.straight = 0; });
    dial ("גוון קול", "קול דק יותר או עבה יותר", [] (Note& n, float v) { n.formant = juce::jlimit (-7.0f, 7.0f, n.formant + v * 0.04f); }, [] (Note& n) { n.formant = 0; });
    dial ("עוצמה", "בדציבלים", [] (Note& n, float v) { n.gain = juce::jlimit (-36.0f, 12.0f, n.gain + v * 0.12f); }, [] (Note& n) { n.gain = 0; });
    addAndMakeVisible (keys); keys.setTooltip (he ("לוחצים על תו כדי להפוך אותו לבסיס הסולם"));
    setTool (Tool::pitch);
    proc.addChangeListener (this);
    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (1080, 640, 2600, 1600);
    setSize (1280, 760);
    startTimerHz (30);
    refresh();
}

MoltenEditor::~MoltenEditor()
{
    proc.removeChangeListener (this); proc.stopPreview();
    tuneA.reset(); steadyA.reset(); quantA.reset(); originalA.reset();
    setLookAndFeel (nullptr);
}

void MoltenEditor::setTool (Tool t)
{
    tool = t;
    for (auto* b : tools) b->setToggleState (b->tool == t, juce::dontSendNotification);
    bench.repaint();
}

void MoltenEditor::forChosen (const std::function<void (Note&, Source&)>& f, bool undoable)
{
    if (chosen.empty()) return;
    proc.edit ([&] { for (int id : chosen) { Source* s = nullptr; if (auto* n = proc.find (id, &s)) f (*n, *s); } }, undoable);
}

void MoltenEditor::play()
{
    if (proc.isPreviewing()) { proc.stopPreview(); return; }
    double a = 1.0e9, b = -1.0e9;
    for (auto& k : bench.bodies) if (chosen.count (k.id)) { a = juce::jmin (a, k.q0); b = juce::jmax (b, k.q1); }
    if (b < a) { const auto e = bench.extent(); a = juce::jmax (e.first, bench.from); b = proc.isFileView() ? e.second : juce::jmin (e.second, bench.to); }
    else { a -= 0.15; b += 0.2; }
    // the new sound has to be ready first
    juce::Component::SafePointer<MoltenEditor> safe (this);
    juce::Timer::callAfterDelay (proc.isBusy() ? 180 : 60, [safe, a, b] { if (safe != nullptr) safe->proc.preview (a, b); });
}

juce::String MoltenEditor::status (juce::Colour& dot) const
{
    dot = cool;
    if (proc.hostRecording()) { dot = hot; return he ("ההקלטה נכנסת לכאן"); }
    if (proc.isFileView() && proc.message.isNotEmpty()) return proc.message;
    if (proc.isBusy()) { dot = ember; return he ("עובד על הצלילים…"); }
    for (auto& p : proc.lane()) if (auto* s = proc.source (p.key)) if (s->missing) { dot = hot; return he ("חסר קובץ ההקלטה ") + s->name + he (". נגינה אחת תחזיר אותו."); }
    if (proc.isLinked()) return he ("מחובר לאבלטון. כל חיתוך מתעדכן כאן");
    return he ("מאזין לערוץ. מה שמתנגן נכנס לבד");
}

void MoltenEditor::refresh()
{
    bench.gather();
    for (auto it = chosen.begin(); it != chosen.end();) it = proc.find (*it) == nullptr ? chosen.erase (it) : std::next (it);
    undo.setEnabled (proc.canUndo());
    const bool f = proc.isFileView(), has = proc.fileName().isNotEmpty();
    channel.setToggleState (! f, juce::dontSendNotification); file.setToggleState (f, juce::dontSendNotification);
    file.setButtonText (has ? proc.fileName() : he ("פתיחת קובץ"));
    closeFile.setVisible (has); save.setVisible (f); connect.setVisible (! f && ! proc.isLinked());
    const auto s = proc.scale();
    scaleName.setButtonText (juce::String (names[s.root]) + " " + he (kindNames[s.kind]));
    gridName.setButtonText (gridNames[juce::jlimit (0, 4, (int) std::lround (proc.value ("grid")))]);
    const Bench::Body* one = nullptr;
    for (auto& b : bench.bodies) if (chosen.count (b.id)) { one = &b; break; }
    for (auto* d : dials) d->enabled = one != nullptr;
    if (one != nullptr)
    {
        const auto& n = one->note; const int m = juce::roundToInt (one->land), c = juce::roundToInt (100 * (one->land - (float) m));
        dials[0]->shown = noteName (m); dials[1]->shown = (c > 0 ? "+" : "") + juce::String (c) + " ct";
        dials[2]->shown = juce::String (juce::roundToInt (n.vibrato * 100)) + "%"; dials[3]->shown = juce::String (juce::roundToInt (n.straight * 100)) + "%";
        dials[4]->shown = (n.formant > 0.04f ? "+" : "") + juce::String (n.formant, 1); dials[5]->shown = (n.gain > 0.04f ? "+" : "") + juce::String (n.gain, 1) + " dB";
    }
    resized();
    repaint();
}

void MoltenEditor::timerCallback()
{
    playButton.setButtonText (proc.isPreviewing() ? he ("עצירה") : he ("נגינה"));
    playButton.setEnabled (! proc.hostPlaying() && ! bench.bodies.empty());
    if (proc.hostPlaying() || proc.isPreviewing())
    {
        if (! proc.isFileView() || proc.isPreviewing()) bench.follow (proc.songPosition());
        bench.repaint();
        repaint (0, 0, getWidth(), 60);
    }
}

bool MoltenEditor::keyPressed (const juce::KeyPress& k)
{
    using K = juce::KeyPress;
    if (k == K ('z', juce::ModifierKeys::commandModifier, 0)) { proc.undo(); return true; }
    if (k == K ('a', juce::ModifierKeys::commandModifier, 0)) { for (auto& b : bench.bodies) chosen.insert (b.id); refresh(); return true; }
    if (k == K::spaceKey && ! proc.hostPlaying()) { play(); return true; }
    if (k == K::escapeKey) { chosen.clear(); help = false; refresh(); return true; }
    if ((k == K::deleteKey || k == K::backspaceKey) && ! chosen.empty()) { forChosen ([] (Note& n, Source&) { n.mute = ! n.mute; }, true); return true; }
    if ((k.isKeyCode (K::upKey) || k.isKeyCode (K::downKey)) && ! chosen.empty())
    {
        const float dir = k.isKeyCode (K::upKey) ? 1.0f : -1.0f;
        const auto s = proc.scale(); const bool fine = k.getModifiers().isShiftDown();
        forChosen ([&] (Note& n, Source&) { const float now = n.centre + n.shift; float to = now + dir * 0.1f; if (! fine) { int m = juce::roundToInt (now); do { m += (int) dir; } while (! inScale (s, m)); to = (float) m; } n.shift = to - n.centre; n.byHand = true; }, true);
        return true;
    }
    const int d = k.getKeyCode() - '1';
    if (d >= 0 && d < tools.size() && ! k.getModifiers().isAnyModifierKeyDown()) { setTool (tools[d]->tool); return true; }
    return false;
}

void MoltenEditor::scaleMenu()
{
    juce::PopupMenu m; m.setLookAndFeel (&style);
    const auto s = proc.scale();
    for (int i = 0; i < numScaleKinds; ++i) m.addItem (i + 1, he (kindNames[i]), true, i == s.kind);
    juce::Component::SafePointer<MoltenEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (scaleName), [safe] (int r) { if (safe != nullptr && r > 0) { auto k = safe->proc.scale(); k.kind = r - 1; safe->proc.setScale (k, true); } });
}
void MoltenEditor::gridMenu()
{
    juce::PopupMenu m; m.setLookAndFeel (&style);
    for (int i = 0; i < 5; ++i) m.addItem (i + 1, gridNames[i], true, i == (int) std::lround (proc.value ("grid")));
    juce::Component::SafePointer<MoltenEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (gridName), [safe] (int r) { if (safe != nullptr && r > 0) { auto* p = safe->proc.params.getParameter ("grid"); p->setValueNotifyingHost (p->convertTo0to1 ((float) (r - 1))); safe->refresh(); } });
}

static const char* readable = "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.wma";
void MoltenEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> (he ("בחירת קובץ שמע"), juce::File::getSpecialLocation (juce::File::userMusicDirectory), readable);
    juce::Component::SafePointer<MoltenEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& c) { if (safe != nullptr && c.getResult().existsAsFile()) { safe->bench.fitted = false; safe->proc.openFile (c.getResult()); } });
}
bool MoltenEditor::isInterestedInFileDrag (const juce::StringArray& f) { for (auto& s : f) if (juce::File (s).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;m4a;wma")) return true; return false; }
void MoltenEditor::filesDropped (const juce::StringArray& f, int, int)
{
    dropping = false;
    for (auto& s : f) if (juce::File (s).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;m4a;wma")) { bench.fitted = false; proc.openFile (juce::File (s)); break; }
    repaint();
}
void MoltenEditor::saveFile()
{
    const auto f = proc.exportFile();
    proc.message = f.existsAsFile() ? he ("נשמר בשם ") + f.getFileName() : he ("השמירה לא הצליחה. בדקו שיש מקום בתיקיית המסמכים.");
    if (f.existsAsFile()) f.revealToUser();
    repaint();
}

void MoltenEditor::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (60).reduced (18, 12);
    auto put = [&] (juce::TextButton& b, int extra = 24) { if (! b.isVisible()) return; const int w = juce::jlimit (56, 190, (int) juce::GlyphArrangement::getStringWidth (text (15.5f, true), b.getButtonText()) + extra); b.setBounds (head.removeFromLeft (w)); head.removeFromLeft (5); };
    put (original); put (undo); put (playButton); head.removeFromLeft (14); put (channel); put (file); put (closeFile); put (save); put (connect);
    auto foot = r.removeFromBottom (172);
    bench.setBounds (r);
    toolBar = r.withTrimmedTop (22).removeFromTop (44).withSizeKeepingCentre (8 + 6 * 98, 44);
    toolBar.setX (juce::jmax (70, (getWidth() - toolBar.getWidth()) / 2));
    auto t = toolBar.reduced (4);
    for (auto* b : tools) b->setBounds (t.removeFromRight (98));
    foot = foot.reduced (10, 16);
    const float share[] { 0.185f, 0.185f, 0.185f, 0.215f, 0.23f };
    const int W = foot.getWidth();
    for (int i = 0; i < 5; ++i) cols[i] = i < 4 ? foot.removeFromRight ((int) ((float) W * share[i])) : foot;
    juce::Slider* s[] { &tune, &steady, &quant };
    for (int i = 0; i < 3; ++i) s[i]->setBounds (cols[i].reduced (14, 0).withTrimmedTop (30).withHeight (26).expanded (8, 0));
    gridName.setBounds (cols[2].reduced (14, 0).withTrimmedTop (64).removeFromRight (84).withHeight (27));
    auto k = cols[3].reduced (14, 0);
    auto row = k.removeFromTop (28); find.setBounds (row.removeFromLeft (58)); row.removeFromLeft (4);
    scaleName.setBounds (row.removeFromLeft (juce::jmin (150, row.getWidth() - 46)));
    k.removeFromTop (10); keys.setBounds (k.removeFromTop (44));
    auto n = cols[4].reduced (8, 0); n.removeFromTop (26);
    for (int i = 0; i < 6; ++i) { const int w = n.getWidth() / 3; dials[i]->setBounds (n.getRight() - (i % 3 + 1) * w, n.getY() + (i / 3) * 52, w, 50); }
}

void MoltenEditor::paint (juce::Graphics& g)
{
    g.fillAll (room);
    auto r = getLocalBounds();
    g.setColour (panel); g.fillRect (r.removeFromTop (60)); g.fillRect (r.removeFromBottom (172));
    g.setColour (juce::Colours::black); g.fillRect (0, 59, getWidth(), 1); g.fillRect (0, getHeight() - 172, getWidth(), 1);
    auto head = getLocalBounds().removeFromTop (60).reduced (20, 0);
    auto name = head.removeFromRight (104);
    g.setColour (light); g.setFont (text (23, true)); g.drawText ("Molten", name.withTrimmedTop (9).removeFromTop (26), juce::Justification::centredRight);
    g.setColour (dim); g.setFont (text (12)); g.drawText (juce::CharPointer_UTF8 ("© Bareket Studio"), name.withTrimmedTop (34).removeFromTop (16), juce::Justification::centredRight);
    juce::Colour dot; const auto st = status (dot);
    int left = 0; for (auto* b : { &playButton, &channel, &file, &closeFile, &save, &connect }) if (b->isVisible()) left = juce::jmax (left, b->getRight());
    auto a = head.withLeft (left + 12).withTrimmedRight (16);
    g.setColour (dot); g.fillEllipse (a.removeFromRight (9).toFloat().withSizeKeepingCentre (9, 9)); a.removeFromRight (9);
    g.setColour (soft); g.setFont (text (15.5f)); g.drawFittedText (st, a, juce::Justification::centredRight, 2, 0.85f);

    const char* titles[] { "כוונון", "ייצוב הצליל", "הצמדה לקצב", "סולם", "הצליל הנבחר" };
    const char* notes[] { "מקרב כל צליל לתו שלו. ככל שהוא מדויק יותר, הזכוכית מתקררת.", "מיישר סטיות איטיות ומשאיר את הוויברטו.", "", "", "" };
    const char* ids[] { "tune", "steady", "quant" };
    for (int i = 0; i < 5; ++i)
    {
        auto c = cols[i];
        if (i < 4) { g.setColour (line); g.fillRect (c.getX(), c.getY() + 2, 1, c.getHeight() - 8); }
        c.reduce (14, 0);
        auto t = c.removeFromTop (28);
        g.setColour (light); g.setFont (text (16, true)); g.drawText (he (titles[i]), t, juce::Justification::centredRight);
        if (i < 3) { g.setColour (ember); g.setFont (text (15.5f)); g.drawText (juce::String (juce::roundToInt (proc.value (ids[i]) * 100)) + "%", t, juce::Justification::centredLeft); }
        g.setColour (dim); g.setFont (text (14));
        if (notes[i][0] != 0) g.drawFittedText (he (notes[i]), c.withTrimmedTop (34).withHeight (60), juce::Justification::topRight, 3, 1.0f);
        if (i == 3) g.drawFittedText (proc.scaleIsAuto() && bench.bodies.empty() ? he ("יזוהה לבד כשתהיה כאן שירה.") : proc.scaleIsAuto() ? he ("זוהה מהשירה. לוחצים על תו כדי לשנות.") : proc.fileName().isNotEmpty() ? he ("לפי הקובץ. אפשר לשנות בכל רגע.") : he ("נבחר ידנית. ״זיהוי״ מוצא אותו מחדש."), c.withTrimmedTop (62).withHeight (40), juce::Justification::topRight, 2, 1.0f);
        if (i == 2 && proc.isFileView()) g.drawFittedText (he ("עובד רק בערוץ, לפי הקצב של אבלטון."), c.withTrimmedTop (70).withHeight (40), juce::Justification::topRight, 2, 1.0f);
        if (i == 4 && chosen.size() > 1) g.drawText (juce::String ((int) chosen.size()) + he (" צלילים"), t, juce::Justification::centredLeft);
    }
}

void MoltenEditor::paintOverChildren (juce::Graphics& g)
{
    if (dropping)
    {
        auto r = bench.getBounds();
        g.setColour (room.withAlpha (0.86f)); g.fillRect (r);
        g.setColour (hot); g.drawRect (r.reduced (10), 2);
        g.setColour (light); g.setFont (text (26, true)); g.drawText (he ("עוזבים כאן, ו־Molten מוצא את הסולם"), r, juce::Justification::centred);
    }
    if (help)
    {
        auto r = bench.getBounds().withSizeKeepingCentre (560, 300);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRect (bench.getBounds());
        g.setColour (light); g.fillRoundedRectangle (r.toFloat(), 8);
        auto c = r.reduced (30, 24);
        g.setColour (room); g.setFont (text (22, true)); g.drawText (he ("חיבור לאבלטון, פעם אחת וזהו"), c.removeFromTop (34), juce::Justification::centredRight);
        c.removeFromTop (8); g.setFont (text (17));
        for (auto* t : { "סוגרים ופותחים את אבלטון אחרי ההתקנה של Molten.", "פותחים Preferences ובוחרים את הלשונית Link Tempo MIDI.", "ברשימה Control Surface בוחרים Molten. ב־Input וב־Output לא נוגעים." })
        { g.drawFittedText (he (t), c.removeFromTop (44), juce::Justification::centredRight, 2, 1.0f); }
        g.setColour (juce::Colour (0xff4a5250)); g.setFont (text (15.5f));
        g.drawFittedText (he ("אחרי זה קליפ שנחתך, הוזז או נמחק באבלטון משתנה כאן מיד. בלי החיבור זה קורה כשמנגנים את הקטע."), c, juce::Justification::centredRight, 3, 1.0f);
    }
}
