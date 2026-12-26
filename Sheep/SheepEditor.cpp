#include "SheepEditor.h"
#include <BinaryData.h>

namespace farm
{
    static juce::Typeface::Ptr typeface (int k)
    {
        static juce::Typeface::Ptr f[3] {
            juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_500Medium_ttf, BinaryData::IBMPlexSansHebrew_500Medium_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansHebrew_700Bold_ttf, BinaryData::IBMPlexSansHebrew_700Bold_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::SecularOne_400Regular_ttf, BinaryData::SecularOne_400Regular_ttfSize) };
        return f[k];
    }
    juce::Font text (float s, bool b) { return juce::Font (juce::FontOptions (typeface (b ? 1 : 0)).withHeight (s)); }
    juce::Font display (float s)      { return juce::Font (juce::FontOptions (typeface (2)).withHeight (s)); }
    juce::String kindName (int k)     { return k == kindS ? he ("ס, ש, צ") : k == kindHard ? he ("עיצורים קשים") : he ("נשימות"); }

    static juce::String dB (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }

    void sheep (juce::Graphics& g, float x, float ground, float size, int kind, const Pose& p)
    {
        const float u = size / 100.0f, dir = p.left ? -1.0f : 1.0f;
        const bool lying = kind == kindBreath, dark = kind == kindHard;
        const auto coat = dark ? black : wool, under = dark ? blackShade : shade;
        const auto head = dark ? juce::Colour (0xff8d979c) : face;
        const float a = 1.0f;
        struct Faded   // fades the whole animal at once, so its curls do not show through each other
        {
            Faded (juce::Graphics& gr, bool f) : g (gr), on (f) { if (on) g.beginTransparencyLayer (0.45f); }
            ~Faded() { if (on) g.endTransparencyLayer(); }
            juce::Graphics& g; const bool on;
        } faded (g, p.loose);
        const float bodyY = ground - (lying ? 24.0f : 42.0f) * u;
        auto px = [&] (float v) { return x + v * u * dir; };

        g.setColour (soil.withAlpha (0.28f * a));
        g.fillEllipse (x - 42 * u, ground - 4 * u, 84 * u, 9 * u);
        // wool that has already been shorn lies next to it
        if (p.wool < 0.72f && size > 26)
        {
            juce::Random r (p.seed + 5);
            const int bits = juce::jlimit (1, 5, (int) ((0.85f - p.wool) * 7));
            for (int i = 0; i < bits; ++i)
            {
                const float d = (9 + r.nextFloat() * 6) * u, bx = px (-50 - (float) i * 7 + r.nextFloat() * 5);
                g.setColour (under.withAlpha (a)); g.fillEllipse (bx - d / 2, ground - d * 0.7f + u, d, d * 0.8f);
                g.setColour (coat.withAlpha (a));  g.fillEllipse (bx - d / 2, ground - d * 0.85f, d, d * 0.8f);
            }
        }
        // legs
        g.setColour (head.withAlpha (a));
        if (! lying)
            for (float l : { -22.0f, -10.0f, 12.0f, 23.0f })
                g.fillRoundedRectangle (px (l) - 2.8f * u, bodyY + 10 * u, 5.6f * u, ground - bodyY - 9 * u, 2.4f * u);
        else
            for (float l : { -16.0f, 14.0f }) g.fillRoundedRectangle (juce::jmin (px (l), px (l + 18)), ground - 6 * u, 18 * u, 5.5f * u, 2.6f * u);

        // the shorn body
        g.setColour ((dark ? juce::Colour (0xff6d767c) : skin).withAlpha (a));
        g.fillEllipse (x - 30 * u, bodyY - 17 * u, 60 * u, 35 * u);
        // the wool, curl by curl
        const float w = juce::jlimit (0.0f, 1.25f, p.wool);
        if (w > 0.04f)
        {
            const float curl = (5 + 11 * w) * u, rx = (24 + 9 * w) * u, ry = (11 + 10 * w) * u, cy = bodyY - 3 * w * u;
            const int n = 11;
            for (int layer = 0; layer < 2; ++layer)
            {
                g.setColour ((layer == 0 ? under : coat).withAlpha (a));
                const float drop = layer == 0 ? 2.6f * u : 0.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float t = 6.2831853f * (float) i / (float) n + 0.2f;
                    g.fillEllipse (x + std::cos (t) * rx - curl, cy + std::sin (t) * ry - curl + drop, curl * 2, curl * 2);
                }
                g.fillEllipse (x - rx, cy - ry + drop, rx * 2, ry * 2);
            }
            if (size > 30)
            {
                g.setColour (under.withAlpha (0.9f * a));
                for (auto c : { juce::Point<float> (-14, -6), { 4, -11 }, { 12, 5 }, { -5, 7 } })
                {
                    juce::Path curlPath;
                    curlPath.addCentredArc (px (c.x * (0.6f + 0.5f * w)), cy + c.y * (0.6f + 0.5f * w) * u, 4.4f * u, 4.4f * u, 0, 0.6f, 4.3f, true);
                    g.strokePath (curlPath, juce::PathStrokeType (1.5f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
            }
        }
        // head
        const float hx = px (37), hy = bodyY - (lying ? 4.0f : 13.0f) * u;
        g.setColour (head.withAlpha (a));
        {
            juce::Path ear;
            ear.addEllipse (-10 * u, -3.2f * u, 12 * u, 6.4f * u);
            g.fillPath (ear, juce::AffineTransform::rotation (dir > 0 ? 0.45f : -0.45f + juce::MathConstants<float>::pi).translated (hx - 6 * u * dir, hy - 5 * u));
            juce::Path hd;
            hd.addEllipse (-9 * u, -12 * u, 18 * u, 25 * u);
            g.fillPath (hd, juce::AffineTransform::rotation (-0.42f * dir).translated (hx, hy));
        }
        if (w > 0.04f)   // the fringe goes last
        {
            g.setColour (coat.withAlpha (a));
            const float f = (3 + 4 * w) * u;
            for (float d : { -7.0f, -1.0f, 5.0f }) g.fillEllipse (hx - 3 * u * dir + d * u - f, hy - 12 * u - f, f * 2, f * 2);
        }
        if (size > 20)
        {
            const float ex = hx + 3.5f * u * dir, ey = hy - 1.5f * u;
            if (lying || p.lifted)
            {
                juce::Path lid;
                lid.addCentredArc (ex, ey, 2.8f * u, 2.2f * u, 0, 1.8f, 4.5f, true);
                g.setColour (wool.withAlpha (a)); g.strokePath (lid, juce::PathStrokeType (1.4f * u));
            }
            else
            {
                g.setColour (wool.withAlpha (a)); g.fillEllipse (ex - 2.9f * u, ey - 2.9f * u, 5.8f * u, 5.8f * u);
                g.setColour (ink.withAlpha (a));  g.fillEllipse (ex - 1.2f * u + 0.7f * u * dir, ey - 1.3f * u, 2.7f * u, 2.7f * u);
            }
        }
        if (p.chosen)   // a red collar
        {
            juce::Path c;
            c.addCentredArc (px (28), bodyY - (lying ? 1.0f : 7.0f) * u, 4.5f * u, 11 * u, dir * 0.45f, 0, 6.3f, true);
            g.setColour (poppy); g.strokePath (c, juce::PathStrokeType (juce::jmax (1.6f, 3.4f * u)));
        }
    }
}

// ================================================================= look

FarmLook::FarmLook()
{
    setColour (juce::TooltipWindow::backgroundColourId, farm::ink);
    setColour (juce::TooltipWindow::textColourId, farm::paper);
    setColour (juce::TooltipWindow::outlineColourId, juce::Colours::transparentBlack);
}
juce::Typeface::Ptr FarmLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return farm::typeface (f.isBold() ? 1 : 0);
    return LookAndFeel_V4::getTypefaceForFont (f);
}
void FarmLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1);
    const bool on = b.getToggleState();
    auto c = b.getComponentID() == "rec" ? (on ? farm::poppy : farm::ink) : on ? farm::sun : farm::deep;
    if (! b.isEnabled()) { g.setColour (farm::deep.withAlpha (0.28f)); g.fillRoundedRectangle (r, 6); return; }
    g.setColour (down ? c.darker (0.25f) : over ? c.brighter (0.15f) : c);
    g.fillRoundedRectangle (r, 6);
}
void FarmLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState(), isRec = b.getComponentID() == "rec";
    g.setColour (on && ! isRec ? farm::ink : farm::paper.withAlpha (b.isEnabled() ? 1.0f : 0.75f));
    g.setFont (farm::text (15.5f, true));
    auto r = b.getLocalBounds().reduced (7, 0);
    if (isRec)
    {
        auto dot = r.removeFromRight (18).toFloat().withSizeKeepingCentre (12, 12);
        juce::Graphics::ScopedSaveState s (g);
        g.setColour (on ? farm::paper : farm::poppy);
        if (on) g.fillRect (dot); else g.fillEllipse (dot);
    }
    g.drawFittedText (b.getButtonText(), r, juce::Justification::centred, 1);
}
void FarmLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    const float cy = (float) y + (float) h / 2, a = s.isEnabled() ? 1.0f : 0.35f;
    g.setColour (farm::deep.withAlpha (0.3f * a)); g.fillRoundedRectangle ((float) x, cy - 2.5f, (float) w, 5, 2.5f);
    const float zero = s.getMinimum() < 0 && s.getMaximum() > 0 ? (float) x + (float) w * (float) s.valueToProportionOfLength (0) : (float) x;
    g.setColour (farm::deep.withAlpha (a)); g.fillRoundedRectangle (juce::jmin (zero, pos), cy - 2.5f, std::abs (pos - zero), 5, 2.5f);
    // the handle is a ball of wool
    g.setColour (farm::deep.withAlpha (a)); g.fillEllipse (pos - 9, cy - 8, 18, 18);
    g.setColour (farm::wool.withAlpha (s.isEnabled() ? 1.0f : 0.6f)); g.fillEllipse (pos - 9, cy - 10, 18, 18);
    juce::Path p; p.addCentredArc (pos, cy - 1, 4.5f, 4.5f, 0, 0.5f, 4.6f, true);
    g.setColour (farm::shade.darker (0.2f).withAlpha (a)); g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ================================================================= meadow

float Meadow::ground (float x) const
{
    const auto& p = ed.proc.peaks();
    const float h = (float) getHeight() - 14, base = h - 26;
    if (p.empty()) return base - 14 - 10 * std::sin (x * 0.008f) - 5 * std::sin (x * 0.021f + 1);
    const double q0 = x2q (x - 5), q1 = x2q (x + 5);
    const int a = juce::jmax (0, (int) (q0 * SheepProcessor::peaksPerBeat)), b = juce::jmin ((int) p.size(), juce::jmax (a + 1, (int) (q1 * SheepProcessor::peaksPerBeat)));
    float m = 0;
    for (int i = a; i < b; ++i) m = juce::jmax (m, (float) p[(size_t) i]);
    return base - m / 255.0f * (h * 0.52f);
}

void Meadow::lay (double a, double len) { from = juce::jmax (0.0, a); to = from + juce::jlimit (1.0, 4000.0, len); repaint(); }
void Meadow::showStart() { lay (ed.proc.takeStart() - 0.3, juce::jmin (20.0, ed.proc.takeEnd() - ed.proc.takeStart() + 0.6)); }
void Meadow::showAll()   { lay (ed.proc.takeStart() - 0.3, ed.proc.takeEnd() - ed.proc.takeStart() + 0.6); }
void Meadow::reveal (int i)
{
    if (i < 0 || i >= (int) ed.proc.flock().size()) return;
    const auto& s = ed.proc.flock()[(size_t) i];
    if (s.start < from || s.end > to) lay ((s.start + s.end) / 2 - (to - from) / 2, to - from);
}
bool Meadow::follow (double q)
{
    if (mode != nothing || (q >= from && q <= to)) return false;
    lay (q - (to - from) * 0.05, to - from);
    return true;
}

float Meadow::sizeOf (int i) const
{
    const auto& f = ed.proc.flock();
    const auto& s = f[(size_t) i];
    const float x = q2x ((s.start + s.end) / 2);
    float room = 1000;   // half the way to each neighbour
    if (i > 0) room = juce::jmin (room, x - q2x ((f[(size_t) i - 1].start + f[(size_t) i - 1].end) / 2));
    if (i + 1 < (int) f.size()) room = juce::jmin (room, q2x ((f[(size_t) i + 1].start + f[(size_t) i + 1].end) / 2) - x);
    const float loudness = juce::jlimit (0.0f, 1.0f, (s.level + 45.0f) / 40.0f);
    return juce::jlimit (15.0f, 50.0f + 34.0f * loudness, room * 1.25f);
}

void Meadow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float h = r.getHeight() - 14, W = r.getWidth();
    g.setGradientFill (juce::ColourGradient (farm::sky, 0, 0, farm::haze, 0, h * 0.8f, false));
    g.fillRect (r);
    g.setColour (farm::sun); g.fillEllipse (W * 0.09f, 22, 46, 46);
    g.setColour (farm::wool.withAlpha (0.92f));
    for (auto c : { juce::Point<float> (0.30f, 40), { 0.63f, 24 }, { 0.86f, 52 } })
        for (auto d : { juce::Point<float> (-22, 4), { -6, -5 }, { 12, 0 }, { 26, 6 } }) g.fillEllipse (W * c.x + d.x - 14, c.y + d.y - 9, 34, 19);
    {
        juce::Path hills;
        hills.startNewSubPath (0, h);
        for (float x = 0; x <= W + 8; x += 8) hills.lineTo (x, h * 0.60f - 24 * std::sin (x * 0.0061f + 0.7f) - 11 * std::sin (x * 0.0157f));
        hills.lineTo (W + 8, h); hills.closeSubPath();
        g.setColour (farm::distant); g.fillPath (hills);
    }
    // the voice
    juce::Path hill, crest;
    hill.startNewSubPath (0, h);
    for (float x = 0; x <= W + 2; x += 2) { const float y = ground (x); hill.lineTo (x, y); if (x == 0) crest.startNewSubPath (x, y); else crest.lineTo (x, y); }
    hill.lineTo (W + 2, h); hill.closeSubPath();
    g.setColour (farm::grass); g.fillPath (hill);
    g.setColour (farm::deep); g.strokePath (crest, juce::PathStrokeType (2.0f));

    const auto& flock = ed.proc.flock();
    for (int i = 0; i < (int) flock.size(); ++i)       // the stretch of voice each one stands on
    {
        const float a = q2x (flock[(size_t) i].start), b = q2x (flock[(size_t) i].end);
        if (b < 0 || a > W) continue;
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (hill);
        const bool sel = ed.chosen.count (i) > 0;
        g.setColour (sel ? farm::sun : farm::deep.withAlpha (flock[(size_t) i].loose ? 0.25f : 0.75f));
        g.fillRect (a, 0.0f, juce::jmax (2.0f, b - a), h);
    }
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < (int) flock.size(); ++i)
        {
            const bool front = ed.chosen.count (i) > 0 || i == hover;
            if (front != (pass == 1)) continue;
            const auto& s = flock[(size_t) i];
            const float x = q2x ((s.start + s.end) / 2);
            if (x < -60 || x > W + 60) continue;
            const float size = sizeOf (i), total = ed.proc.totalDb (s);
            farm::Pose p;
            p.wool = juce::jlimit (0.0f, 1.25f, 1.0f + total / 18.0f);
            p.chosen = ed.chosen.count (i) > 0; p.loose = s.loose; p.lifted = mode == lift && p.chosen; p.seed = i * 31;
            p.left = (i * 7 % 5) < 2;
            farm::sheep (g, x, ground (x) + 3, size, s.kind, p);
            if (s.swapFrom >= 0)   // a borrowed sheep wears a bell
            {
                g.setColour (farm::sun);
                const float bx = x + (p.left ? -1.0f : 1.0f) * size * 0.27f, by = ground (x) + 3 - size * (s.kind == kindBreath ? 0.14f : 0.24f);
                g.fillEllipse (bx - size * 0.05f, by, size * 0.1f, size * 0.12f);
            }
            if (front && size > 24)
            {
                const auto label = s.loose ? he ("חופשייה") : farm::dB (total);
                const auto f = farm::text (14, true);
                const float w = juce::GlyphArrangement::getStringWidth (f, label) + 14, y = ground (x) - size * (s.kind == kindBreath ? 0.62f : 0.82f) - 20;
                juce::Rectangle<float> tag (juce::jlimit (2.0f, W - w - 2, x - w / 2), juce::jmax (2.0f, y), w, 20);
                g.setColour (farm::ink); g.fillRoundedRectangle (tag, 5);
                g.setColour (farm::paper); g.setFont (f); g.drawText (label, tag, juce::Justification::centred);
            }
        }

    if (mode == fresh)
    {
        const float a = q2x (juce::jmin (dragA, dragB)), b = q2x (juce::jmax (dragA, dragB));
        g.setColour (farm::sun.withAlpha (0.5f)); g.fillRect (a, 0.0f, b - a, h);
    }
    if (! ed.proc.hasTake() && flock.empty())
    {
        juce::Random rr (3);
        const float at[] { 0.2f, 0.5f, 0.78f };
        for (int k = 0; k < 3; ++k) { farm::Pose p; p.left = k == 2; p.seed = k; p.wool = k == 1 ? 0.4f : 1.0f; const float x = W * at[k]; farm::sheep (g, x, ground (x) + 3, k == 2 ? 74.0f : 88.0f, k, p); }
        g.setColour (farm::ink); g.setFont (farm::display (25));
        g.drawText (he ("כאן ירעו הכבשים שיימצאו בשירה"), r.withTrimmedTop (h * 0.14f).withHeight (36), juce::Justification::centred);
        g.setFont (farm::text (16.5f));
        g.drawText (he ("לוחצים על ״הקלטת השירה״ ומנגנים את הקטע ב־Live"), r.withTrimmedTop (h * 0.14f + 38).withHeight (24), juce::Justification::centred);
    }
    const float px = q2x (ed.proc.songPosition());
    if ((ed.proc.hostPlaying() || ed.proc.isPreviewing()) && px >= 0 && px <= W) { g.setColour (farm::poppy); g.fillRect (px - 1, 0.0f, 2.0f, h); }

    // the whole take in miniature
    auto s = strip().toFloat();
    g.setColour (farm::soil); g.fillRect (s);
    const double a = ed.proc.takeStart(), b = ed.proc.takeEnd();
    if (b > a)
    {
        auto X = [&] (double q) { return s.getX() + s.getWidth() * (float) juce::jlimit (0.0, 1.0, (q - a) / (b - a)); };
        g.setColour (farm::grass); g.fillRoundedRectangle (X (from), s.getY() + 2, juce::jmax (8.0f, X (to) - X (from)), s.getHeight() - 4, 4);
        for (auto& e : flock) { g.setColour (e.kind == kindHard ? farm::ink : e.kind == kindS ? farm::wool : farm::sky); g.fillEllipse (X (e.start) - 1.5f, s.getCentreY() - 1.5f, 3, 3); }
    }
}

int Meadow::at (juce::Point<float> p) const
{
    int best = -1; float dist = 1.0e9f;
    const auto& f = ed.proc.flock();
    for (int i = 0; i < (int) f.size(); ++i)
    {
        const float x = q2x ((f[(size_t) i].start + f[(size_t) i].end) / 2), size = sizeOf (i);
        if (std::abs (x - p.x) > size * 0.55f && ! (p.x >= q2x (f[(size_t) i].start) && p.x <= q2x (f[(size_t) i].end))) continue;
        const float g = ground (x);
        if (p.y < g - size) continue;
        const float d = std::abs (x - p.x);
        if (d < dist) { dist = d; best = i; }
    }
    return best;
}

int Meadow::edge (float x, bool& isStart) const
{
    int best = -1; float dist = 5;
    for (int i : ed.chosen)
        if (i < (int) ed.proc.flock().size())
        {
            const auto& s = ed.proc.flock()[(size_t) i];
            const float a = std::abs (q2x (s.start) - x), b = std::abs (q2x (s.end) - x);
            if (a < dist) { dist = a; best = i; isStart = true; }
            if (b < dist) { dist = b; best = i; isStart = false; }
        }
    return best;
}

void Meadow::mouseMove (const juce::MouseEvent& e)
{
    bool s = false;
    const bool below = e.position.y > ground (e.position.x) + 8 && ! strip().contains (e.getPosition());
    const int was = hover;
    hover = at (e.position);
    setMouseCursor (below && edge (e.position.x, s) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : hover >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    if (was != hover) repaint();
}

void Meadow::mouseDown (const juce::MouseEvent& e)
{
    mode = nothing; pushed = false;
    if (strip().contains (e.getPosition())) { mode = scroll; mouseDrag (e); return; }
    if (e.position.y > ground (e.position.x) + 8 && (held = edge (e.position.x, heldStart)) >= 0) { mode = trim; return; }
    const int i = at (e.position);
    dragA = dragB = juce::jmax (0.0, x2q (e.position.x));
    if (i >= 0)
    {
        const bool add = e.mods.isCommandDown() || e.mods.isCtrlDown() || e.mods.isShiftDown();
        if (add || ! ed.chosen.count (i)) ed.choose (i, add);
        before.clear();
        for (auto& s : ed.proc.flock()) before.push_back (s.offset);
        mode = lift;
    }
    else ed.choose (-1, false);
}

void Meadow::mouseDrag (const juce::MouseEvent& e)
{
    if (mode == scroll)
    {
        const double a = ed.proc.takeStart(), b = ed.proc.takeEnd(), len = to - from;
        lay (a + (b - a) * juce::jlimit (0.0f, 1.0f, e.position.x / (float) getWidth()) - len / 2, len);
        return;
    }
    if (mode == lift)
    {
        if (std::abs (e.getDistanceFromDragStartY()) < 3 && ! pushed) return;
        const float d = (float) -e.getDistanceFromDragStartY() * (e.mods.isAltDown() ? 0.03f : 0.14f);
        ed.proc.edit ([&] (auto& l) { for (int i : ed.chosen) if (i < (int) l.size() && i < (int) before.size()) l[(size_t) i].offset = juce::jlimit (-40.0f, 24.0f, before[(size_t) i] + d); }, ! pushed);
        pushed = true;
        return;
    }
    const double q = juce::jmax (0.0, x2q (e.position.x));
    if (mode == trim)
    {
        const auto& all = ed.proc.flock();
        if (held >= (int) all.size()) return;
        const auto s = all[(size_t) held];
        const double lo = held > 0 ? all[(size_t) held - 1].end : 0.0, hi = held + 1 < (int) all.size() ? all[(size_t) held + 1].start : 1.0e9;
        ed.proc.edit ([&] (auto& l)
        {
            auto& m = l[(size_t) held];
            m.manual = true;
            if (heldStart) m.start = juce::jlimit (lo, s.end - 0.01, q); else m.end = juce::jlimit (s.start + 0.01, hi, q);
        }, ! pushed);
        pushed = true;
        return;
    }
    if (e.getDistanceFromDragStart() > 4 && ed.proc.hasTake()) { mode = fresh; dragB = q; repaint(); }
}

void Meadow::mouseUp (const juce::MouseEvent&)
{
    const auto was = mode;
    mode = nothing;
    if (was == fresh && std::abs (dragB - dragA) > 0.01)
    {
        const int i = ed.proc.addByHand (ed.lastKind, juce::jmin (dragA, dragB), juce::jmax (dragA, dragB));
        ed.choose (i, false);
    }
    if (was == trim && held >= 0) if (auto* s = ed.one()) if (s->swapFrom >= 0 || std::abs (s->shift) > 0.05f) ed.proc.setShift (ed.oneIndex(), s->shift);
    repaint();
}

void Meadow::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = at (e.position);
    if (i >= 0) ed.proc.edit ([&] (auto& l) { l[(size_t) i].offset = 0; });
}

void Meadow::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d)
{
    const double len = to - from;
    if (e.mods.isShiftDown() || std::abs (d.deltaX) > std::abs (d.deltaY)) { lay (from - (std::abs (d.deltaX) > 0 ? d.deltaX : d.deltaY) * len * 0.5, len); return; }
    const double at0 = x2q (e.position.x), next = juce::jlimit (1.0, 4000.0, len * std::pow (0.4, (double) d.deltaY));
    lay (at0 - next * (at0 - from) / len, next);
}

// ================================================================= flock cards

FlockCard::FlockCard (SheepEditor& e, int k) : ed (e), kind (k)
{
    on.setClickingTogglesState (true);
    tame.setClickingTogglesState (true);
    tame.setButtonText (he ("גילוח פסגות"));
    tame.setTooltip (he ("מיישר רק את השיאים החדים בתוך כל כבשה, ביחס לשירה שסביבה"));
    sense.setTooltip (he ("כמה כבשים כאלה לחפש. מה שכבר שינית ביד נשמר"));
    for (auto* s : { &gain, &sense, &amount }) { s->setSliderStyle (juce::Slider::LinearHorizontal); s->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); addAndMakeVisible (s); }
    gain.onValueChange = [this] { repaint(); };
    amount.onValueChange = [this] { repaint(); };
    addAndMakeVisible (on); addAndMakeVisible (tame);
    auto& p = ed.proc.params;
    onA = std::make_unique<APVTS::ButtonAttachment> (p, SheepProcessor::id ("on", k), on);
    tameA = std::make_unique<APVTS::ButtonAttachment> (p, SheepProcessor::id ("tame", k), tame);
    gainA = std::make_unique<APVTS::SliderAttachment> (p, SheepProcessor::id ("gain", k), gain);
    senseA = std::make_unique<APVTS::SliderAttachment> (p, SheepProcessor::id ("sense", k), sense);
    amountA = std::make_unique<APVTS::SliderAttachment> (p, SheepProcessor::id ("amount", k), amount);
}
void FlockCard::refresh()
{
    count = 0;
    for (auto& s : ed.proc.flock()) if (s.kind == kind) ++count;
    const bool active = on.getToggleState();
    on.setButtonText (active ? he ("פעיל") : he ("כבוי"));
    gain.setEnabled (active); tame.setEnabled (active); amount.setEnabled (active && tame.getToggleState());
    repaint();
}
void FlockCard::resized()
{
    auto r = getLocalBounds().reduced (14, 0);
    on.setBounds (r.removeFromTop (62).removeFromLeft (66).withSizeKeepingCentre (66, 30));
    r.removeFromTop (18); gain.setBounds (r.removeFromTop (28));
    r.removeFromTop (18); sense.setBounds (r.removeFromTop (28));
    r.removeFromTop (6);
    auto row = r.removeFromTop (32);
    tame.setBounds (row.removeFromRight (juce::jmin (112, row.getWidth() / 2))); row.removeFromRight (10);
    amount.setBounds (row.withTrimmedTop (2));
}
void FlockCard::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (14, 0);
    farm::Pose p;
    p.wool = on.getToggleState() ? juce::jlimit (0.0f, 1.25f, 1.0f + (float) gain.getValue() / 18.0f) : 1.0f;
    p.left = true; p.loose = ! on.getToggleState();
    auto top = r.removeFromTop (62);
    farm::sheep (g, (float) top.getRight() - 34, (float) top.getBottom() - 6, 58, kind, p);
    top.removeFromRight (78);
    g.setColour (farm::ink); g.setFont (farm::display (21));
    g.drawFittedText (farm::kindName (kind), top.withTrimmedLeft (72).withHeight (36).translated (0, 5), juce::Justification::centredRight, 1);
    g.setFont (farm::text (14));
    g.drawText (count == 0 ? he ("אין כבשים") : count == 1 ? he ("כבשה אחת") : juce::String (count) + he (" כבשים"), top.withTrimmedLeft (72).withTop (top.getY() + 38).withHeight (18), juce::Justification::centredRight);
    auto label = [&] (const juce::Slider& s, const juce::String& name, const juce::String& val)
    {
        auto b = s.getBounds().translated (0, -18).withHeight (18);
        g.setFont (farm::text (14.5f, true)); g.drawText (name, b, juce::Justification::centredRight);
        g.setFont (farm::text (14.5f)); g.drawText (val, b, juce::Justification::centredLeft);
    };
    label (gain, he ("עוצמה"), farm::dB ((float) gain.getValue()));
    label (sense, he ("רגישות החיפוש"), juce::String (juce::roundToInt (sense.getValue() * 100)) + "%");
}

// ================================================================= tone

juce::Point<float> ToneView::place (float hz, float dB) const
{
    return { (float) getWidth() * std::log (hz / 700.0f) / std::log (18000.0f / 700.0f), (float) getHeight() * (0.5f - dB / 40.0f) };
}
int ToneView::hit (juce::Point<float> p) const
{
    auto* s = ed.one(); if (s == nullptr) return -1;
    int best = -1; float d = 1.0e9f;
    for (int i = 0; i < 4; ++i) { const float x = place (s->eqHz[i], s->eqDb[i]).getDistanceFrom (p); if (x < d) { d = x; best = i; } }
    return best;
}
void ToneView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto* s = ed.one();
    const float a = s != nullptr ? 1.0f : 0.4f;
    g.setColour (farm::haze); g.fillRoundedRectangle (r, 6);
    g.setColour (farm::deep.withAlpha (0.25f)); g.drawHorizontalLine ((int) r.getCentreY(), 4, r.getRight() - 4);
    juce::Path line;
    for (float x = 0; x <= r.getWidth(); x += 3)
    {
        const double hz = 700.0 * std::pow (18000.0 / 700.0, x / r.getWidth()), w = 6.283185307 * hz / 48000.0;
        double dB = 0;
        if (s != nullptr)
            for (int i = 0; i < 4; ++i)
            {
                const auto f = BandFilter::bell (48000, s->eqHz[i], s->eqDb[i]);
                const std::complex<double> z = std::polar (1.0, -w);
                dB += 20.0 * std::log10 (std::abs ((std::complex<double> (f.b0) + (double) f.b1 * z + (double) f.b2 * z * z) / (1.0 + (double) f.a1 * z + (double) f.a2 * z * z)) + 1.0e-9);
            }
        const float y = juce::jlimit (3.0f, r.getHeight() - 3, r.getHeight() * (0.5f - (float) dB / 40.0f));
        if (x == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
    }
    g.setColour (farm::deep.withAlpha (a)); g.strokePath (line, juce::PathStrokeType (2.4f));
    if (s != nullptr)
        for (int i = 0; i < 4; ++i)
        {
            const auto p = place (s->eqHz[i], s->eqDb[i]);
            g.setColour (farm::deep); g.fillEllipse (p.x - 7, p.y - 6, 14, 14);
            g.setColour (i == held ? farm::sun : farm::wool); g.fillEllipse (p.x - 7, p.y - 7, 14, 14);
        }
}
void ToneView::mouseDown (const juce::MouseEvent& e) { held = hit (e.position); pushed = false; repaint(); }
void ToneView::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0 || ed.one() == nullptr) return;
    const float hz = juce::jlimit (800.0f, 16000.0f, 700.0f * std::pow (18000.0f / 700.0f, e.position.x / (float) getWidth()));
    const float dB = juce::jlimit (-18.0f, 12.0f, (0.5f - e.position.y / (float) getHeight()) * 40.0f);
    ed.proc.edit ([&] (auto& l) { for (int i : ed.chosen) { l[(size_t) i].eqHz[held] = hz; l[(size_t) i].eqDb[held] = dB; } }, ! pushed);
    pushed = true;
}
void ToneView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = hit (e.position);
    if (i >= 0) ed.proc.edit ([&] (auto& l) { for (int k : ed.chosen) l[(size_t) k].eqDb[i] = 0; });
}

// ================================================================= window

SheepEditor::SheepEditor (SheepProcessor& p) : AudioProcessorEditor (p), proc (p), meadow (*this), tone (*this)
{
    setLookAndFeel (&style);
    record.setComponentID ("rec");
    record.onClick = [this] { if (proc.recState() == SheepProcessor::Rec::off) proc.arm(); else proc.stop(); };
    undo.setButtonText (he ("ביטול פעולה"));        undo.onClick = [this] { chosen.clear(); proc.undo(); };
    whole.setButtonText (he ("כל האחו"));            whole.onClick = [this] { meadow.showAll(); };
    whole.setTooltip (he ("גלגלת העכבר מקרבת ומרחיקה. עם Shift היא מזיזה"));
    removedButton.setButtonText (he ("רק הצמר"));    removedButton.setClickingTogglesState (true);
    removedButton.setTooltip (he ("משמיע רק את מה שנגזז, כדי לוודא שלא נגענו בשירה עצמה"));
    bypassButton.setButtonText (he ("בלי גיזה"));    bypassButton.setClickingTogglesState (true);
    bypassButton.setTooltip (he ("השירה המקורית, להשוואה"));
    play.onClick = [this] { if (proc.isPreviewing()) proc.stopPreview(); else listenHere(); refresh(); };
    swap.setButtonText (he ("כבשה אחרת"));
    swap.setTooltip (he ("מחליף בצליל רך יותר מאותו סוג, ממקום אחר בהקלטה. לחיצה נוספת מנסה את הבא"));
    swap.onClick = [this] { if (proc.swapNext (oneIndex())) listenHere(); else { status = he ("אין בהקלטה כבשה דומה להחלפה"); repaint(); } };
    original.setButtonText (he ("המקורית"));         original.onClick = [this] { proc.swapBack (oneIndex()); listenHere(); };
    loose.setButtonText (he ("לא לגעת בה"));
    loose.onClick = [this] { const bool v = ! (one() != nullptr && one()->loose); proc.edit ([&] (auto& l) { for (int i : chosen) l[(size_t) i].loose = v; }); };
    remove.setButtonText (he ("הסרה"));              remove.onClick = [this] { removeChosen(); };
    remove.setTooltip (he ("מסיר את הסימון. ההקלטה ב־Live לא משתנה"));

    for (auto* s : { &own, &shift, &fade }) { s->setSliderStyle (juce::Slider::LinearHorizontal); s->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); addAndMakeVisible (s); }
    own.setRange (-40, 24, 0.1); own.setSkewFactorFromMidPoint (-6);
    own.setDoubleClickReturnValue (true, 0);
    own.onDragStart = [this] { proc.edit ([] (auto&) {}); };
    own.onValueChange = [this] { const float v = (float) own.getValue(); proc.edit ([&] (auto& l) { for (int i : chosen) if (i < (int) l.size()) l[(size_t) i].offset = v; }, false); };
    shift.setRange (-7, 7, 0.1); shift.setDoubleClickReturnValue (true, 0);
    shift.onDragStart = [this] { proc.edit ([] (auto&) {}); };
    shift.onValueChange = [this] { proc.setShift (oneIndex(), (float) shift.getValue()); };
    fade.onValueChange = [this] { repaint(); };
    tone.setTooltip (he ("גוררים כדור צמר כדי לשנות את הצליל. לחיצה כפולה מאפסת"));

    for (int k = 0; k < kinds; ++k) addAndMakeVisible (cards.add (new FlockCard (*this, k)));
    for (auto* c : std::initializer_list<juce::Component*> { &record, &undo, &whole, &removedButton, &bypassButton, &play, &swap, &original, &loose, &remove, &meadow, &tone }) addAndMakeVisible (c);
    using APVTS = juce::AudioProcessorValueTreeState;
    removedA = std::make_unique<APVTS::ButtonAttachment> (proc.params, "removed", removedButton);
    bypassA = std::make_unique<APVTS::ButtonAttachment> (proc.params, "bypass", bypassButton);
    fadeA = std::make_unique<APVTS::SliderAttachment> (proc.params, "fade", fade);
    setWantsKeyboardFocus (true);
    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (1040, 660, 1800, 1200);
    setSize (1060, 700);
    seenCount = proc.flock().size();
    if (proc.hasTake() || ! proc.flock().empty()) meadow.showStart();
    refresh();
    startTimerHz (30);
}

SheepEditor::~SheepEditor() { proc.stopPreview(); proc.removeChangeListener (this); setLookAndFeel (nullptr); }

const Sheep* SheepEditor::one() const
{
    const int i = oneIndex();
    return i >= 0 && i < (int) proc.flock().size() ? &proc.flock()[(size_t) i] : nullptr;
}

void SheepEditor::listenHere()
{
    if (auto* s = one()) proc.preview (s->start - 1.6, s->end + 1.6);
    else proc.preview (proc.takeStart(), proc.takeEnd());
}

juce::String SheepEditor::statusLine() const
{
    using R = SheepProcessor::Rec;
    if (proc.recState() == R::armed) return he ("מוכן. לחצו Play ב־Live, וההקלטה תתחיל");
    if (proc.recState() == R::running) { const int s = (int) proc.recordedSeconds(); return he ("מקליט ") + juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2) + he (". לסיום עצרו את Live או לחצו שוב"); }
    if (proc.flock().empty()) return proc.hasTake() ? he ("לא נמצאו כבשים. הגבירו את הרגישות, או גררו על הגבעה כדי לסמן ביד") : juce::String();
    if (chosen.empty()) return he ("גררו כבשה למטה כדי לגזוז אותה, או למעלה כדי להחזיר לה צמר");
    if (chosen.size() == 1) return he ("הכפתורים משמאל פועלים על הכבשה הזאת. את הגבולות שלה גוררים על הגבעה");
    return juce::String ((int) chosen.size()) + he (" כבשים נבחרו");
}

void SheepEditor::choose (int i, bool add)
{
    if (i < 0) { if (! add) chosen.clear(); }
    else if (add) { if (! chosen.erase (i)) chosen.insert (i); }
    else chosen = { i };
    if (auto* s = one()) lastKind = s->kind;
    refresh();
}

void SheepEditor::removeChosen()
{
    if (chosen.empty()) return;
    const auto gone = chosen;
    chosen.clear();
    proc.edit ([&] (auto& l) { for (auto it = gone.rbegin(); it != gone.rend(); ++it) l.erase (l.begin() + *it); });
}

void SheepEditor::refresh()
{
    const int n = (int) proc.flock().size();
    for (auto it = chosen.begin(); it != chosen.end();) it = *it >= n ? chosen.erase (it) : std::next (it);
    const bool rolling = proc.recState() != SheepProcessor::Rec::off;
    record.setToggleState (rolling, juce::dontSendNotification);
    record.setButtonText (rolling ? he ("סיום הקלטה") : he ("הקלטת השירה"));
    undo.setEnabled (proc.canUndo());
    if (seenCount == 0 && n > 0) meadow.showStart();
    seenCount = (size_t) n;
    auto* s = one();
    for (auto* c : std::initializer_list<juce::Component*> { &own, &tone, &loose, &remove }) c->setEnabled (s != nullptr);
    const bool single = s != nullptr && chosen.size() == 1 && proc.hasTake();
    shift.setEnabled (single); swap.setEnabled (single); original.setEnabled (single && s->swapFrom >= 0);
    play.setEnabled (proc.hasTake() && ! proc.hostPlaying());
    play.setButtonText (proc.isPreviewing() ? he ("עצירה") : s != nullptr ? he ("השמעת הקטע") : he ("השמעת ההקלטה"));
    if (s != nullptr)
    {
        if (! own.isMouseButtonDown()) own.setValue (s->offset, juce::dontSendNotification);
        if (! shift.isMouseButtonDown()) shift.setValue (s->shift, juce::dontSendNotification);
        loose.setToggleState (s->loose, juce::dontSendNotification);
    }
    else loose.setToggleState (false, juce::dontSendNotification);
    for (auto* c : cards) c->refresh();
    status = statusLine();
    repaint();
}

bool SheepEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { if (chosen.empty()) return false; removeChosen(); return true; }
    if ((k == juce::KeyPress::leftKey || k == juce::KeyPress::rightKey) && ! proc.flock().empty())
    {
        const int n = (int) proc.flock().size(), i = chosen.empty() ? 0 : juce::jlimit (0, n - 1, oneIndex() + (k == juce::KeyPress::rightKey ? 1 : -1));
        choose (i, false); meadow.reveal (i);
        return true;
    }
    return false;
}

void SheepEditor::timerCallback()
{
    const auto s = statusLine();
    const bool playingLabel = play.getButtonText() == he ("עצירה");
    if (proc.recState() != SheepProcessor::Rec::off ? s != status : playingLabel != proc.isPreviewing() || play.isEnabled() != (proc.hasTake() && ! proc.hostPlaying())) refresh();
    if (proc.hostPlaying() || proc.isPreviewing())
    {
        const double q = proc.songPosition();
        if (proc.hasTake() && q > proc.takeStart() - 1 && q < proc.takeEnd() + 1) meadow.follow (q);
        meadow.repaint();
    }
}

void SheepEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (58).reduced (16, 11);
    top.removeFromRight (160);
    record.setBounds (top.removeFromRight (146)); top.removeFromRight (8);
    play.setBounds (top.removeFromRight (132));
    undo.setBounds (top.removeFromLeft (112)); top.removeFromLeft (8);
    whole.setBounds (top.removeFromLeft (88)); top.removeFromLeft (8);
    bypassButton.setBounds (top.removeFromLeft (92)); top.removeFromLeft (8);
    removedButton.setBounds (top.removeFromLeft (92));

    auto low = r.removeFromBottom (268);
    statusArea = r.removeFromBottom (32).reduced (18, 0);
    meadow.setBounds (r);

    pen = low.removeFromLeft (juce::jlimit (300, 420, getWidth() * 32 / 100));
    auto p = pen.reduced (16, 12);
    p.removeFromTop (28);
    tone.setBounds (p.removeFromTop (78));
    p.removeFromTop (20);
    auto sliders = p.removeFromTop (26);
    own.setBounds (sliders.removeFromRight (sliders.getWidth() / 2).withTrimmedLeft (7));
    shift.setBounds (sliders.withTrimmedRight (7));
    p.removeFromTop (8);
    auto b1 = p.removeFromTop (34);
    swap.setBounds (b1.removeFromRight (b1.getWidth() / 2).withTrimmedLeft (4)); original.setBounds (b1.withTrimmedRight (4));
    p.removeFromTop (6);
    auto b2 = p.removeFromTop (34);
    loose.setBounds (b2.removeFromRight (b2.getWidth() / 2).withTrimmedLeft (4)); remove.setBounds (b2.withTrimmedRight (4));

    auto c = low.withTrimmedTop (8);
    auto foot = c.removeFromBottom (44);
    fade.setBounds (foot.reduced (14, 8).removeFromRight (juce::jmin (330, foot.getWidth() / 2)).withTrimmedRight (128));
    const int w = c.getWidth() / 3;
    for (auto* card : cards) card->setBounds (c.removeFromRight (w));
}

void SheepEditor::paint (juce::Graphics& g)
{
    g.fillAll (farm::paper);
    g.setColour (farm::ink); g.setFont (farm::display (25));
    g.drawText ("Sheep Shears", getWidth() - 176, 6, 160, 30, juce::Justification::centredRight);
    g.setFont (farm::text (12)); g.drawText (juce::String::fromUTF8 ("© Bareket Studio"), getWidth() - 176, 35, 160, 16, juce::Justification::centredRight);
    g.setFont (farm::text (16)); g.drawText (status, statusArea, juce::Justification::centredRight);

    // the pen: whatever is chosen stands here
    g.setColour (farm::distant.withAlpha (0.45f)); g.fillRect (pen);
    g.setColour (farm::ink); g.setFont (farm::display (20));
    auto head = pen.reduced (16, 10).withHeight (26);
    auto* s = one();
    g.drawText (s == nullptr ? he ("בחרו כבשה מהאחו") : chosen.size() > 1 ? he ("כמה כבשים יחד") : farm::kindName (s->kind) + he (", כבשה ") + juce::String (oneIndex() + 1), head, juce::Justification::centredRight);
    auto label = [&] (const juce::Slider& sl, const juce::String& name, const juce::String& val)
    {
        auto b = sl.getBounds().translated (0, -18).withHeight (18);
        g.setColour (farm::ink.withAlpha (sl.isEnabled() ? 1.0f : 0.6f));
        g.setFont (farm::text (14, true)); g.drawText (name, b, juce::Justification::centredRight);
        g.setFont (farm::text (14)); g.drawText (val, b, juce::Justification::centredLeft);
    };
    label (own, he ("רק שלה"), farm::dB ((float) own.getValue()));
    label (shift, he ("גובה הצליל"), juce::String (shift.getValue(), 1));
    g.setColour (farm::ink);
    g.setFont (farm::text (14, true)); g.drawText (he ("רכות המעבר"), fade.getRight() + 6, fade.getY(), 120, fade.getHeight(), juce::Justification::centredRight);
    g.setFont (farm::text (14)); g.drawText (juce::String (fade.getValue(), 1) + " ms", fade.getX() - 74, fade.getY(), 66, fade.getHeight(), juce::Justification::centredRight);
    g.setColour (farm::deep.withAlpha (0.25f));
    for (int k = 0; k < 2; ++k) g.drawVerticalLine (cards[k]->getX(), (float) cards[k]->getY() + 14, (float) cards[k]->getBottom() - 6);
}
