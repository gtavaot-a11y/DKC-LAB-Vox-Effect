#include "Processor.h"
#include "Updater.h"
#include "BinaryData.h"
using namespace brush;
using juce::Colour; using juce::Graphics; using juce::MouseEvent;
using RectF = juce::Rectangle<float>;

namespace theme
{
    const Colour forest { 0xff071a12 }, plum { 0xff1c0c30 }, panelG { 0xff0d271d }, panelP { 0xff241440 },
                 track { 0xff33405a }, text { 0xffeef6f1 }, dim { 0xffa9b3bd }, green { 0xff16d67c }, purple { 0xffa866ff }, ink { 0xff06110c };

    inline juce::ColourGradient mix (Colour a, Colour b, RectF r) { return { a, r.getX(), r.getY(), b, r.getRight(), r.getBottom(), false }; }
    inline juce::Font font (float h, bool bold = false) { return juce::Font (h, bold ? juce::Font::bold : juce::Font::plain); }
}
static Colour fxColour (int f) { return Colour (info (f).colour); }

// A value that eases towards its target. All motion in the window runs through these.
struct Ease
{
    float v = 0, target = 0, speed = 14;
    bool step (float dt)
    {
        if (std::abs (target - v) < 0.0015f) { const bool moved = v != target; v = target; return moved; }
        v += (target - v) * (1.0f - std::exp (-speed * dt)); return true;
    }
    void snap (float x) { v = target = x; }
};
struct Animated { virtual ~Animated() = default; virtual void tick (float dt) = 0; };

static void drawIcon (Graphics& g, int fx, RectF r, Colour c)
{
    g.setColour (c);
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight(), cy = r.getCentreY();
    juce::Path p;
    auto bar = [&] (float px, float bh) { g.fillRoundedRectangle (x + px * w - 1.3f, cy - bh * h * 0.5f, 2.6f, bh * h, 1.3f); };
    switch (fx)
    {
        case swell:   bar (0.08f, 0.12f); bar (0.29f, 0.25f); bar (0.5f, 0.45f); bar (0.71f, 0.7f); bar (0.92f, 1.0f); break;
        case stutter: for (int i = 0; i < 3; ++i) { g.setColour (c.withAlpha (0.4f + 0.3f * (float) i)); g.fillRoundedRectangle (x + w * 0.36f * (float) i, y + h * 0.12f, w * 0.24f, h * 0.76f, 2.0f); } break;
        case throwFx: for (int i = 0; i < 3; ++i) { const float s = h * (0.34f - 0.1f * (float) i); p.startNewSubPath (x + w * (0.1f + 0.3f * (float) i), cy - s); p.quadraticTo (x + w * (0.34f + 0.3f * (float) i), cy, x + w * (0.1f + 0.3f * (float) i), cy + s); } g.strokePath (p, juce::PathStrokeType (2.2f)); break;
        case deep:    p.startNewSubPath (x + w * 0.1f, y + h * 0.3f); p.lineTo (x + w * 0.5f, y + h * 0.75f); p.lineTo (x + w * 0.9f, y + h * 0.3f); g.strokePath (p, juce::PathStrokeType (2.6f)); break;
        case high:    p.startNewSubPath (x + w * 0.1f, y + h * 0.7f); p.lineTo (x + w * 0.5f, y + h * 0.25f); p.lineTo (x + w * 0.9f, y + h * 0.7f); g.strokePath (p, juce::PathStrokeType (2.6f)); break;
        case tape:    p.startNewSubPath (x, y + h * 0.15f); p.cubicTo (x + w * 0.6f, y + h * 0.15f, x + w * 0.75f, y + h * 0.4f, x + w * 0.85f, y + h * 0.9f); g.strokePath (p, juce::PathStrokeType (2.4f)); g.fillRect (x + w * 0.62f, y + h * 0.88f, w * 0.38f, 2.4f); break;
        case doubler: g.drawRoundedRectangle (x, y + h * 0.1f, w * 0.6f, h * 0.62f, 3.0f, 2.0f); g.drawRoundedRectangle (x + w * 0.38f, y + h * 0.28f, w * 0.6f, h * 0.62f, 3.0f, 2.0f); break;
        default: break;
    }
}

struct Look : juce::LookAndFeel_V4
{
    Look()
    {
       #if JUCE_WINDOWS
        setDefaultSansSerifTypefaceName ("Segoe UI");
       #endif
        setColour (juce::TooltipWindow::backgroundColourId, theme::plum); setColour (juce::TooltipWindow::textColourId, theme::text);
        setColour (juce::TooltipWindow::outlineColourId, theme::purple.withAlpha (0.5f));
    }
};

struct SoftButton : juce::Button, Animated
{
    Ease hover, lit, press, avail; bool primary = false;
    explicit SoftButton (const juce::String& t) : juce::Button (t) { setButtonText (t); setWantsKeyboardFocus (false); press.speed = 26; avail.snap (1); }
    void tick (float dt) override
    {
        hover.target = isOver() && isEnabled() ? 1.0f : 0.0f; press.target = isDown() ? 1.0f : 0.0f; lit.target = getToggleState() || primary ? 1.0f : 0.0f; avail.target = isEnabled() ? 1.0f : 0.0f;
        bool m = hover.step (dt); m |= press.step (dt); m |= lit.step (dt); m |= avail.step (dt); if (m) repaint();
    }
    void paintButton (Graphics& g, bool, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f + press.v * 1.4f); const float a = 0.35f + 0.65f * avail.v, rad = r.getHeight() * 0.5f, up = hover.v * 0.14f;
        g.setGradientFill (theme::mix (Colour (0xff153d2f).interpolatedWith (theme::green, lit.v).brighter (up).withMultipliedAlpha (a),
                                       Colour (0xff382059).interpolatedWith (theme::purple, lit.v).brighter (up).withMultipliedAlpha (a), r));
        g.fillRoundedRectangle (r, rad);
        g.setColour (theme::text.interpolatedWith (theme::ink, lit.v).withMultipliedAlpha (a)); g.setFont (theme::font (15.0f, true));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
    }
};

struct Knob : juce::Component, Animated
{
    struct Dial : juce::Slider { void paint (Graphics&) override {} } s;
    juce::String name; std::function<juce::String (float)> fmt; std::function<void (float)> onChange; std::function<void()> onStart;
    Ease arc, hover; Colour colour = theme::green, shown = theme::green; bool first = true;
    Knob()
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); arc.speed = 20;
        s.onDragStart = [this] { if (onStart) onStart(); };
        s.onValueChange = [this] { if (onChange) onChange ((float) s.getValue()); repaint(); };
        addAndMakeVisible (s);
    }
    void setup (const juce::String& n, float v, float def, int steps, Colour c)
    {
        if (name != n) { name = n; repaint(); }
        s.setRange (0, 1, steps > 1 ? 1.0 / (steps - 1) : 0.0); if (std::abs ((float) s.getValue() - v) > 1.0e-6f) { s.setValue (v, juce::dontSendNotification); repaint(); }
        s.setDoubleClickReturnValue (true, def); colour = c;
        if (first) { first = false; shown = c; arc.snap ((float) s.getValue()); }
    }
    void tick (float dt) override
    {
        arc.target = (float) s.getValue(); hover.target = s.isMouseOverOrDragging() ? 1.0f : 0.0f;
        bool m = arc.step (dt); m |= hover.step (dt);
        if (shown != colour) { const auto n = shown.interpolatedWith (colour, juce::jmin (1.0f, dt * 12)); shown = n == shown ? colour : n; m = true; }
        if (m) repaint();
    }
    void resized() override { s.setBounds (getWidth() / 2 - 35, 0, 70, 70); }
    void paint (Graphics& g) override
    {
        const juce::Point<float> c ((float) getWidth() * 0.5f, 35.0f); const float rad = 28, a0 = -2.4f, a1 = 2.4f, ang = a0 + arc.v * (a1 - a0);
        juce::Path t, v; t.addCentredArc (c.x, c.y, rad, rad, 0, a0, a1, true); v.addCentredArc (c.x, c.y, rad, rad, 0, a0, ang, true);
        const auto stroke = [] (float w) { return juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };
        g.setColour (theme::track.withAlpha (0.6f)); g.strokePath (t, stroke (4));
        g.setColour (shown.withAlpha (0.10f + 0.12f * hover.v)); g.strokePath (v, stroke (10));
        g.setColour (shown); g.strokePath (v, stroke (4));
        const auto body = RectF (39, 39).withCentre (c);
        g.setGradientFill (theme::mix (Colour (0xff225c46).brighter (hover.v * 0.15f), Colour (0xff432470).brighter (hover.v * 0.15f), body)); g.fillEllipse (body);
        g.setColour (theme::text); g.fillEllipse (RectF (6, 6).withCentre (c.getPointOnCircumference (12.5f, ang)));
        g.setColour (theme::dim); g.setFont (theme::font (14.0f)); g.drawText (name, 0, 68, getWidth(), 18, juce::Justification::centred);
        g.setColour (theme::text); g.setFont (theme::font (15.0f, true)); g.drawText (fmt ? fmt ((float) s.getValue()) : juce::String(), 0, 86, getWidth(), 18, juce::Justification::centred);
    }
};

struct BrushButton : juce::Component, juce::SettableTooltipClient, Animated
{
    int fx = 0, count = 0; bool on = false; std::function<void()> onClick; Ease hover, lit, pop;
    void set (bool o, int n) { if (n > count) pop.v = 1; if (o != on || n != count) { on = o; count = n; repaint(); } }
    void tick (float dt) override { hover.target = isMouseOver() ? 1.0f : 0.0f; lit.target = on ? 1.0f : 0.0f; bool m = hover.step (dt); m |= lit.step (dt); m |= pop.step (dt); if (m) repaint(); }
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1); const auto c = fxColour (fx); const float rad = r.getHeight() * 0.5f;
        g.setGradientFill (theme::mix (theme::panelG.brighter (0.1f), theme::panelP.brighter (0.1f), r)); g.fillRoundedRectangle (r, rad);
        g.setColour (c.withAlpha (juce::jmax (lit.v, hover.v * 0.2f))); g.fillRoundedRectangle (r, rad);
        const auto ink = c.interpolatedWith (theme::ink, lit.v);
        drawIcon (g, fx, { 17, r.getCentreY() - 8, 18, 16 }, ink);
        g.setColour (theme::text.interpolatedWith (theme::ink, lit.v)); g.setFont (theme::font (15.5f, true)); g.drawText (info (fx).name, 43, 0, getWidth() - 46, getHeight(), juce::Justification::centredLeft);
        if (count > 0)
        {
            const auto b = RectF (18 + 6 * pop.v, 18 + 6 * pop.v).withCentre ({ r.getRight() - 18, r.getCentreY() });
            g.setColour (ink); g.fillEllipse (b); g.setColour (theme::ink.interpolatedWith (c, lit.v)); g.setFont (theme::font (12.0f, true)); g.drawText (juce::String (count), b, juce::Justification::centred);
        }
    }
    void mouseDown (const MouseEvent&) override { if (onClick) onClick(); }
};

struct DragChip : juce::Component, juce::SettableTooltipClient, Animated
{
    juce::String label; int fx = -2; std::function<void (DragChip&)> onDrag;   // fx: -2 all, -1 vocal, 0.. one effect
    bool started = false; Ease hover, avail;
    DragChip() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); avail.snap (1); }
    void tick (float dt) override { hover.target = isMouseOver() && isEnabled() ? 1.0f : 0.0f; avail.target = isEnabled() ? 1.0f : 0.0f; bool m = hover.step (dt); m |= avail.step (dt); if (m) repaint(); }
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1); const float rad = r.getHeight() * 0.5f;
        if (fx == -2)
        {
            const float a = 0.3f + 0.7f * avail.v;
            g.setGradientFill (theme::mix (theme::green.brighter (hover.v * 0.25f).withAlpha (a), theme::purple.brighter (hover.v * 0.25f).withAlpha (a), r)); g.fillRoundedRectangle (r, rad); g.setColour (theme::ink);
        }
        else { const auto c = fx < 0 ? theme::text : fxColour (fx); g.setColour (c.withAlpha (0.15f + 0.17f * hover.v)); g.fillRoundedRectangle (r, rad); g.setColour (c); }
        g.setFont (theme::font (14.5f, true)); g.drawText (label, getLocalBounds(), juce::Justification::centred, false);
    }
    void mouseDown (const MouseEvent&) override { started = false; }
    void mouseDrag (const MouseEvent& e) override { if (isEnabled() && ! started && e.getDistanceFromDragStart() > 6) { started = true; if (onDrag) onDrag (*this); } }
};

//==============================================================================
struct WaveView : juce::Component, Animated
{
    VoxProcessor& p; int brushFx = swell, selected = -1; double v0 = 0, v1 = 8, t0 = 0, t1 = 8;   // t0, t1: where the view is gliding to
    std::function<void()> onSelect;
    std::shared_ptr<const Capture> cap; std::vector<Region> regs; float loudest = 0.02f;
    enum Mode { none, painting, left, right, scrub } mode = none;
    double dragA = 0, dragB = 0; std::vector<Region> before; float hoverX = -1, hoverY = 0;
    std::map<int, float> wipe; Ease selGlow, hoverGlow, hA, hB, playGlow; double head = 0; float lastX = -2, lastY = 0, pulse = 0;
    juce::Image layer; bool stale = true;
    static constexpr int ruler = 28, lane = 17;
    explicit WaveView (VoxProcessor& pr) : p (pr) { setMouseCursor (juce::MouseCursor::NoCursor); hA.speed = hB.speed = 24; selGlow.target = 1; }

    RectF waveArea() const { return { 0, (float) ruler, (float) getWidth(), (float) (getHeight() - ruler - lane * 4 - 8) }; }
    float xOf (double t) const { return (float) ((t - v0) / (v1 - v0) * getWidth()); }
    double tOf (float x) const { return v0 + (v1 - v0) * x / getWidth(); }
    double len() const { return cap ? cap->seconds() : 8.0; }
    void redraw() { stale = true; repaint(); }

    void refresh()
    {
        auto c = p.capture();
        if (c != cap)
        {
            cap = c; selected = -1; wipe.clear();
            if (c) { loudest = 0.02f; for (auto k : c->peaks) loudest = juce::jmax (loudest, k); fit(); v0 = t0; v1 = t1; }
            if (onSelect) onSelect();
        }
        if (mode != left && mode != right) regs = p.regions();
        if (selected >= 0 && find (selected) == nullptr) { selected = -1; if (onSelect) onSelect(); }
        redraw();
    }
    void fit() { t0 = 0; t1 = juce::jmax (0.5, len()); }
    void zoom (double f, double at)
    {
        const double k = (at - v0) / (v1 - v0), w = juce::jlimit (0.15, juce::jmax (0.5, len()), (t1 - t0) * f);
        t0 = juce::jlimit (0.0, juce::jmax (0.0, len() - w), at - k * w); t1 = t0 + w;
    }
    Region* find (int id) { for (auto& r : regs) if (r.id == id) return &r; return nullptr; }

    void tick (float dt) override
    {
        bool move = false;
        if (std::abs (v0 - t0) + std::abs (v1 - t1) > (t1 - t0) * 1.0e-4) { const double k = 1 - std::exp (-15.0 * dt); v0 += (t0 - v0) * k; v1 += (t1 - v1) * k; stale = move = true; }
        else if (v0 != t0 || v1 != t1) { v0 = t0; v1 = t1; stale = move = true; }
        for (auto i = wipe.begin(); i != wipe.end();) { i->second += dt * 3.6f; stale = move = true; if (i->second >= 1) i = wipe.erase (i); else ++i; }

        const bool over = hoverX >= 0 && mode == none && cap && waveArea().contains (hoverX, hoverY) && ! edgeAt (hoverX);
        if (over) { const auto w = wordAt (tOf (hoverX)); hA.target = xOf (w.getStart()); hB.target = xOf (w.getEnd()); if (hoverGlow.v < 0.02f) { hA.snap (hA.target); hB.snap (hB.target); } }
        hoverGlow.target = over ? 1.0f : 0.0f; move |= hoverGlow.step (dt); move |= hA.step (dt); move |= hB.step (dt); move |= selGlow.step (dt);

        // Audio arrives in blocks; this glides the playhead between them.
        const bool song = ! p.isPlaying() && p.songHead() >= 0, run = p.isPlaying() || song; const double real = song ? p.songHead() : p.playhead();
        if (run) { head += dt; if (std::abs (real - head) > 0.12) head = real; else head += (real - head) * juce::jmin (1.0, 6.0 * dt); move = true; }
        else if (head != real) { head = real; move = true; }
        playGlow.target = run ? 1.0f : 0.0f; move |= playGlow.step (dt);
        if (p.getState() != VoxProcessor::idle) { pulse += dt; move = true; }
        if (hoverX != lastX || hoverY != lastY) { lastX = hoverX; lastY = hoverY; move = true; }
        if (move) repaint();
    }

    int laneOf (const Region& r) const               // stacks labels that overlap
    {
        std::vector<std::pair<const Region*, int>> placed;
        for (auto& o : regs)
        {
            int l = 0;
            for (bool hit = true; hit;)
            {
                hit = false;
                for (auto& q : placed) if (q.second == l && q.first->start < o.end - 0.001 && q.first->end > o.start + 0.001) { ++l; hit = true; break; }
            }
            if (o.id == r.id) return juce::jmin (l, 3);
            placed.push_back ({ &o, l });
        }
        return 0;
    }
    RectF tagOf (const Region& r) const
    {
        const float a = xOf (r.start), b = juce::jmax (xOf (r.end), a + 10);
        return { a + 1, waveArea().getBottom() + 6 + (float) (laneOf (r) * lane), b - a - 2, (float) lane - 4 };
    }

    void paint (Graphics& g) override
    {
        const auto full = getLocalBounds().toFloat(), w = waveArea(); const float cy = w.getCentreY(), hh = w.getHeight() * 0.45f;
        const auto st = p.getState();
        if (st != VoxProcessor::idle || ! cap)
        {
            backdrop (g, full);
            if (st == VoxProcessor::recording) paintRecording (g, w, cy, hh); else paintMessage (g, st == VoxProcessor::armed);
            stale = true; return;
        }
        const float sc = juce::jlimit (0.5f, 4.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
        const int iw = juce::roundToInt ((float) getWidth() * sc), ih = juce::roundToInt ((float) getHeight() * sc);
        if (stale || layer.getWidth() != iw || layer.getHeight() != ih)
        {
            if (layer.getWidth() != iw || layer.getHeight() != ih) layer = juce::Image (juce::Image::ARGB, iw, ih, true); else layer.clear (layer.getBounds());
            Graphics lg (layer); lg.addTransform (juce::AffineTransform::scale ((float) iw / (float) getWidth(), (float) ih / (float) getHeight())); paintLayer (lg, full, w, cy, hh); stale = false;
        }
        g.drawImage (layer, full);

        if (hoverGlow.v > 0.01f) { g.setColour (fxColour (brushFx).withAlpha (0.15f * hoverGlow.v)); g.fillRoundedRectangle (hA.v - 2, w.getY() + 4, hB.v - hA.v + 4, w.getHeight() - 8, 9); }
        if (auto* r = find (selected))
        {
            const auto c = fxColour (r->fx); const auto t = tagOf (*r); const float a = selGlow.v, grow = 6 * (1 - a);
            g.setColour (c.withAlpha (0.13f * a)); g.fillRoundedRectangle (t.getX(), w.getY() + 2, t.getWidth(), w.getHeight() - 4, 7);
            g.setColour (c.withAlpha (a));
            for (float x : { t.getX() - 1, t.getRight() + 1 }) { g.fillRoundedRectangle (x - 0.9f, w.getY() + 6 + grow, 1.8f, w.getHeight() - 12 - 2 * grow, 0.9f); g.fillRoundedRectangle (x - 3.5f, cy - 15, 7, 30, 3.5f); }
        }
        const float x = xOf (head);
        if (x >= -1 && x <= full.getWidth() + 1)
        {
            if (playGlow.v > 0.01f) { g.setGradientFill (juce::ColourGradient (theme::text.withAlpha (0.0f), x - 60, 0, theme::text.withAlpha (0.16f * playGlow.v), x, 0, false)); g.fillRect (x - 60, w.getY(), 60.0f, w.getHeight()); }
            g.setColour (theme::text); g.fillRoundedRectangle (x - 0.9f, (float) ruler - 4, 1.8f, w.getHeight() + 4, 0.9f); g.fillEllipse (x - 5, (float) ruler - 11, 10, 10);
        }
        if (hoverX >= 0 && w.contains (hoverX, hoverY) && ! edgeAt (hoverX) && mode != left && mode != right) paintBrush (g);
    }
    void backdrop (Graphics& g, RectF full) { g.setGradientFill (theme::mix (Colour (0xff05140d), Colour (0xff130823), full)); g.fillRoundedRectangle (full, 16); }

    float level (float x) const                      // eased between measurements, so the outline has no steps
    {
        const double b0 = tOf (x) * cap->sr / 256.0 - 0.5, span = (v1 - v0) * cap->sr / 256.0 / getWidth() * 2; const int n = (int) cap->peaks.size();
        auto at = [&] (int i) { return i >= 0 && i < n ? cap->peaks[(size_t) i] : 0.0f; };
        float m = 0;
        if (span > 1.5) for (int i = (int) std::floor (b0); i <= (int) (b0 + span); ++i) m = juce::jmax (m, at (i));
        else { const int i = (int) std::floor (b0); const float f = (float) (b0 - i), s = f * f * (3 - 2 * f); m = at (i) + s * (at (i + 1) - at (i)); }
        return std::pow (m / loudest, 0.8f);
    }
    void paintLayer (Graphics& g, RectF full, RectF w, float cy, float hh)
    {
        backdrop (g, full);
        const double beat = 60.0 / cap->bpm, barLen = beat * cap->beatsPerBarQ, firstBar = cap->ppq / cap->beatsPerBarQ, barPx = barLen / (v1 - v0) * getWidth();
        const int every = barPx > 44 ? 1 : barPx > 22 ? 2 : barPx > 11 ? 4 : 8;
        g.setFont (theme::font (13.0f));
        for (int b = (int) std::floor (firstBar + v0 / barLen); ; ++b)
        {
            const double t = (b - firstBar) * barLen; if (t > v1) break;
            if (((b % every) + every) % every != 0) continue;
            const float x = xOf (t); g.setColour (theme::purple.withAlpha (0.24f)); g.fillRect (x - 0.5f, (float) ruler, 1.0f, w.getHeight());
            if (t >= v0 - 1.0e-6 && x < (float) getWidth() - 20) { g.setColour (theme::dim); g.drawText (juce::String (b + 1), RectF (x + 7, 5, 60, 18), juce::Justification::centredLeft); }
            if (barPx > 120) for (int k = 1; k < cap->beatsPerBar; ++k) { g.setColour (theme::green.withAlpha (0.09f)); g.fillRect (xOf (t + barLen * k / cap->beatsPerBar) - 0.5f, (float) ruler, 1.0f, w.getHeight()); }
        }

        const int step = 2, cols = getWidth() / step + 2;
        std::vector<float> raw ((size_t) cols), h ((size_t) cols);
        for (int i = 0; i < cols; ++i) raw[(size_t) i] = level ((float) (i * step));
        for (int i = 0; i < cols; ++i) h[(size_t) i] = 1.0f + hh * (0.25f * raw[(size_t) juce::jmax (0, i - 1)] + 0.5f * raw[(size_t) i] + 0.25f * raw[(size_t) juce::jmin (cols - 1, i + 1)]);
        auto heightAt = [&] (float x) { const float q = juce::jlimit (0.0f, (float) cols - 1.001f, x / step); const int i = (int) q; return h[(size_t) i] + (q - (float) i) * (h[(size_t) i + 1] - h[(size_t) i]); };
        auto band = [&] (float a, float b, float top, float bottom)      // slice of the wave from a to b; top and bottom in -1..1
        {
            juce::Path s; s.startNewSubPath (a, cy + heightAt (a) * top);
            for (int i = (int) (a / step) + 1; (float) (i * step) < b; ++i) s.lineTo ((float) (i * step), cy + h[(size_t) i] * top);
            s.lineTo (b, cy + heightAt (b) * top); s.lineTo (b, cy + heightAt (b) * bottom);
            for (int i = (int) std::ceil (b / step) - 1; (float) (i * step) > a; --i) s.lineTo ((float) (i * step), cy + h[(size_t) i] * bottom);
            s.lineTo (a, cy + heightAt (a) * bottom); s.closeSubPath(); return s;
        };

        struct Stroke { float a, b; int fx; }; std::vector<Stroke> strokes; std::vector<float> cuts { 0.0f, (float) getWidth() };
        for (auto& r : regs)
        {
            float k = 1; if (auto i = wipe.find (r.id); i != wipe.end()) k = 1 - std::pow (1 - juce::jlimit (0.0f, 1.0f, i->second), 3.0f);
            strokes.push_back ({ xOf (r.start), xOf (r.start + (r.end - r.start) * k), r.fx });
        }
        if (mode == painting) strokes.push_back ({ xOf (juce::jmin (dragA, dragB)), xOf (juce::jmax (dragA, dragB)), brushFx });
        for (auto& s : strokes) for (float x : { s.a, s.b }) if (x > 0 && x < (float) getWidth()) cuts.push_back (x);
        std::sort (cuts.begin(), cuts.end());
        auto plain = theme::mix (Colour (0xff35d295), Colour (0xffa978f5), w); plain.addColour (0.5, Colour (0xff5fa6dc));
        for (size_t c = 0; c + 1 < cuts.size(); ++c)
        {
            const float a = cuts[c], b = cuts[c + 1], mid = (a + b) * 0.5f; if (b - a < 0.05f) continue;
            std::vector<int> f; for (auto& s : strokes) if (mid >= s.a && mid < s.b) f.push_back (s.fx);
            if (f.empty()) { g.setGradientFill (plain); g.fillPath (band (a, b, -1, 1)); }
            else for (size_t k = 0; k < f.size(); ++k) { g.setColour (fxColour (f[k])); g.fillPath (band (a, b, -1 + 2 * (float) k / (float) f.size(), -1 + 2 * (float) (k + 1) / (float) f.size())); }
        }
        g.setColour (juce::Colours::white.withAlpha (0.13f)); g.fillPath (band (0, (float) getWidth(), -0.55f, 0.55f));     // soft core

        for (auto& r : regs)
        {
            const auto t = tagOf (r); g.setColour (fxColour (r.fx).withAlpha (r.id == selected ? 1.0f : 0.7f)); g.fillRoundedRectangle (t, t.getHeight() * 0.5f);
            if (t.getWidth() > 58) { g.setColour (theme::ink); g.setFont (theme::font (12.0f, true)); g.drawText (info (r.fx).name, t.reduced (8, 0), juce::Justification::centredLeft, false); }
        }
    }
    void paintBrush (Graphics& g)
    {
        juce::Path tip, handle; tip.startNewSubPath (0, 0); tip.quadraticTo (1, -9, 8, -12); tip.lineTo (12, -8); tip.quadraticTo (9, -1, 0, 0); tip.closeSubPath();
        juce::Path line; line.startNewSubPath (11, -11); line.lineTo (25, -25); juce::PathStrokeType (4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (handle, line);
        const auto t = juce::AffineTransform::translation (hoverX, hoverY);
        g.setColour (theme::text); g.fillPath (handle, t); g.setColour (fxColour (brushFx)); g.fillPath (tip, t);
    }
    void paintRecording (Graphics& g, RectF w, float cy, float hh)
    {
        const int n = p.recPeakCount.load(); const double room = juce::jmax (260.0, n / 0.92), px = getWidth() / room;   // the view widens as the take grows
        juce::Path s; const int cols = juce::jmax (1, (int) (n * px / 2)); std::vector<float> h ((size_t) cols + 1, 1.0f);
        for (int i = 0; i < cols; ++i) { const int a = (int) (i * 2 / px), b = juce::jmax (a + 1, (int) ((i + 1) * 2 / px)); float m = 0; for (int k = a; k < b && k < n; ++k) m = juce::jmax (m, p.recPeaks[(size_t) k]); h[(size_t) i] = 1 + juce::jmin (1.0f, m) * hh; }
        s.startNewSubPath (0, cy); for (int i = 0; i <= cols; ++i) s.lineTo ((float) (i * 2), cy - h[(size_t) i]); for (int i = cols; i >= 0; --i) s.lineTo ((float) (i * 2), cy + h[(size_t) i]); s.closeSubPath();
        g.setGradientFill (theme::mix (theme::green, theme::purple, w)); g.fillPath (s);
        const float x = (float) (cols * 2), glow = 0.5f + 0.5f * std::sin (pulse * 5); const Colour red (0xffff5470);
        g.setColour (red.withAlpha (0.12f + 0.12f * glow)); g.fillRoundedRectangle (x - 7, w.getY() + 4, 14, w.getHeight() - 8, 7); g.setColour (red); g.fillRoundedRectangle (x - 1, w.getY() + 4, 2, w.getHeight() - 8, 1);
        g.setColour (theme::text); g.setFont (theme::font (19.0f, true)); g.drawText (juce::String (p.recordedSeconds(), 1) + " s   of 3 minutes", getLocalBounds().withTrimmedTop (getHeight() - 54), juce::Justification::centred);
    }
    void paintMessage (Graphics& g, bool armed)
    {
        g.setColour (theme::text.withAlpha (armed ? 0.75f + 0.25f * std::sin (pulse * 4) : 1.0f)); g.setFont (theme::font (26.0f, true));
        g.drawText (armed ? "Ready. Press play in FL Studio." : "Capture a vocal to start painting", getLocalBounds().withTrimmedBottom (40), juce::Justification::centred);
        g.setColour (theme::dim); g.setFont (theme::font (16.0f));
        g.drawText (armed ? "Capture starts and stops with your song." : "Press Capture, then play your song in FL Studio. You can also drop a WAV here.", getLocalBounds().withTrimmedTop (40), juce::Justification::centred);
    }

    juce::Range<double> wordAt (double t) const
    {
        if (cap) for (auto& w : cap->words) if (t >= w.getStart() - 0.03 && t <= w.getEnd() + 0.03) return w;
        return { juce::jlimit (0.0, len(), t - 0.12), juce::jlimit (0.0, len(), t + 0.12) };
    }
    void select (int id) { selected = id; selGlow.v = 0; if (onSelect) onSelect(); redraw(); }

    void mouseMove (const MouseEvent& e) override { hoverX = e.position.x; hoverY = e.position.y; updateCursor(); }
    void mouseExit (const MouseEvent&) override { hoverX = -1; }
    int edgeAt (float x) { if (auto* r = find (selected)) { if (std::abs (x - xOf (r->start)) < 7) return 1; if (std::abs (x - xOf (r->end)) < 7) return 2; } return 0; }
    void updateCursor()
    {
        const bool in = cap && p.getState() == VoxProcessor::idle && waveArea().contains (hoverX, hoverY);
        setMouseCursor (in ? (edgeAt (hoverX) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NoCursor) : juce::MouseCursor::NormalCursor);
    }
    void mouseDown (const MouseEvent& e) override
    {
        mode = none;
        if (! cap || p.getState() != VoxProcessor::idle) return;
        const auto pos = e.position; const double t = tOf (pos.x);
        if (pos.y < ruler) { mode = scrub; mouseDrag (e); return; }
        for (auto& r : regs) if (tagOf (r).expanded (0, 1).contains (pos)) { if (e.mods.isPopupMenu()) remove (r.id); else select (r.id); return; }
        if (! waveArea().contains (pos)) { select (-1); return; }
        if (const int ed = edgeAt (pos.x)) { mode = ed == 1 ? left : right; before = regs; return; }
        if (e.mods.isPopupMenu())
        {
            for (auto i = regs.rbegin(); i != regs.rend(); ++i) if (t >= i->start && t < i->end) { remove (i->id); return; }
            return;
        }
        mode = painting; dragA = dragB = t;
    }
    void mouseDrag (const MouseEvent& e) override
    {
        hoverX = e.position.x; hoverY = e.position.y;
        const double t = juce::jlimit (0.0, len(), tOf (e.position.x));
        if (mode == scrub) p.play (t);
        else if (mode == painting) dragB = t;
        else if (auto* r = find (selected))
        {
            if (mode == left) r->start = juce::jmin (t, r->end - 0.03);
            if (mode == right) r->end = juce::jmax (t, r->start + 0.03);
        }
        redraw();
    }
    void mouseUp (const MouseEvent& e) override
    {
        const auto m = mode; mode = none;
        if (m == left || m == right) { auto now = regs; p.setRegions (before, false); p.setRegions (now, true); }
        if (m == painting) stroke (dragA, dragB, e.getDistanceFromDragStartX());
        redraw();
    }
    void stroke (double a, double b, int px)
    {
        if (a > b) std::swap (a, b);
        const bool click = std::abs (px) < 5;
        if (click)
        {
            for (auto& r : regs) if (r.fx == brushFx && a >= r.start && a < r.end) { select (r.id); return; }
            const auto w = wordAt (a); a = w.getStart(); b = w.getEnd();
        }
        if (b - a < 0.03) return;
        Region n; n.id = p.nextId(); n.fx = brushFx; n.p = p.defaults[(size_t) brushFx]; n.replace = p.defaultReplace[(size_t) brushFx];
        std::vector<Region> out;
        for (auto& r : regs)                          // painting over the same colour extends it
            if (r.fx == brushFx && r.start < b - 0.02 && r.end > a + 0.02) { a = juce::jmin (a, r.start); b = juce::jmax (b, r.end); n.p = r.p; n.replace = r.replace; }
            else out.push_back (r);
        n.start = juce::jmax (0.0, a); n.end = juce::jmin (len(), b); out.push_back (n);
        if (click) wipe[n.id] = 0.0f;
        regs = out; p.setRegions (out, true); select (n.id);
    }
    void remove (int id)
    {
        auto r = regs; r.erase (std::remove_if (r.begin(), r.end(), [id] (const Region& x) { return x.id == id; }), r.end());
        regs = r; p.setRegions (r, true); if (selected == id) select (-1);
    }
    void mouseWheelMove (const MouseEvent& e, const juce::MouseWheelDetails& d) override
    {
        if (! cap) return;
        if (e.mods.isShiftDown() || std::abs (d.deltaX) > std::abs (d.deltaY))
        {
            const double w = t1 - t0, k = -(std::abs (d.deltaX) > std::abs (d.deltaY) ? d.deltaX : d.deltaY) * w * 0.5;
            t0 = juce::jlimit (0.0, juce::jmax (0.0, len() - w), t0 + k); t1 = t0 + w;
        }
        else zoom (std::pow (0.4, (double) d.deltaY), tOf (e.position.x));
    }
};

//==============================================================================
struct Panel : juce::Component, juce::FileDragAndDropTarget, private juce::ChangeListener, private juce::Timer
{
    static constexpr int W = 1080, H = 690;
    VoxProcessor& p; WaveView wave; BrushButton brushes[numFx]; Knob knobs[4];
    SoftButton capture { "Capture" }, play { "Play" }, zin { "+" }, zout { "-" }, fit { "Fit" }, undo { "Undo" }, redo { "Redo" }, clear { "Clear" }, live { "Live in song" },
                     replace { "Replace original" }, hear { "Hear it" }, del { "Delete" }, folder { "Open folder" }, update { "Update" };
    DragChip all, vocal, chips[numFx]; juce::File lastFolder; juce::String note; juce::uint32 noteUntil = 0; juce::Image logo, back; std::vector<Animated*> moving; double lastTick = 0; juce::SharedResourcePointer<Updater> updater;
    struct Frames : juce::Timer { std::function<void()> f; void timerCallback() override { f(); } } frames; bool editStarted = false;

    explicit Panel (VoxProcessor& pr) : p (pr), wave (pr)
    {
        setSize (W, H); setOpaque (true); addAndMakeVisible (wave); moving.push_back (&wave);
        logo = juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
        for (int f = 0; f < numFx; ++f)
        {
            brushes[f].fx = f; brushes[f].setTooltip (juce::String (info (f).name) + ": " + info (f).hint);
            brushes[f].onClick = [this, f] { wave.brushFx = f; wave.select (-1); };
            addAndMakeVisible (brushes[f]);
            chips[f].fx = f; chips[f].label = info (f).name; addChildComponent (chips[f]);
            chips[f].setTooltip ("Drag this effect alone into the Playlist"); chips[f].onDrag = [this] (DragChip& c) { drag (c); };
        }
        for (int i = 0; i < 4; ++i)
        {
            addAndMakeVisible (knobs[i]);
            knobs[i].onStart = [this] { editStarted = true; };
            knobs[i].onChange = [this, i] (float v) { edit ([&] (Region& r) { r.p[(size_t) i] = v; }); if (wave.selected < 0) p.defaults[(size_t) wave.brushFx][(size_t) i] = v; };
        }
        for (auto* b : { &capture, &play, &zin, &zout, &fit, &undo, &redo, &clear, &live, &replace, &hear, &del, &folder, &update }) { addAndMakeVisible (b); moving.push_back (b); }
        capture.primary = update.primary = true; update.setVisible (false); update.setBounds (W - 20 - 210, 54, 210, 34);
        update.setTooltip ("Downloads the new version from GitHub and opens its installer. Save your project first.");
        update.onClick = [this] { updater->install(); };
        for (auto& b : brushes) moving.push_back (&b); for (auto& k : knobs) moving.push_back (&k); for (auto& c : chips) moving.push_back (&c); moving.push_back (&all); moving.push_back (&vocal);
        capture.setTooltip ("Records the vocal on this mixer track while your song plays. Up to 3 minutes.");
        live.setTooltip ("Plays your painted effects in time with the song, without dragging them out. Turn it off once you drag the files in.");
        replace.setTooltip ("On: the effect takes the word's place. Off: it is layered on top.");
        capture.onClick = [this] { if (p.getState() == VoxProcessor::idle) p.arm(); else p.stopCapture(); sync(); };
        play.onClick = [this] { if (p.isPlaying()) p.stopPlay(); else { double t = p.playhead(); if (t >= wave.len() - 0.05) t = 0; p.play (t); } };
        zin.onClick = [this] { wave.zoom (0.6, (wave.v0 + wave.v1) / 2); }; zout.onClick = [this] { wave.zoom (1.7, (wave.v0 + wave.v1) / 2); }; fit.onClick = [this] { wave.fit(); };
        undo.onClick = [this] { p.undo(); }; redo.onClick = [this] { p.redo(); };
        clear.onClick = [this] { p.setRegions ({}, true); };
        live.onClick = [this] { p.live = ! p.live; sync(); };
        replace.onClick = [this]
        {
            const bool now = ! replace.getToggleState(); editStarted = true;
            edit ([now] (Region& r) { r.replace = now; }); if (wave.selected < 0) p.defaultReplace[(size_t) wave.brushFx] = now; sync();
        };
        hear.onClick = [this] { if (auto* r = wave.find (wave.selected)) { const double lead = r->fx == swell || r->fx == stutter ? 60.0 / juce::jmax (20.0, wave.cap->bpm) * (r->fx == swell ? swellLen (r->p[0]).beats : (1 + pick (r->p[0], 8)) * stutRate (r->p[1]).beats) : 0.0; p.play (juce::jmax (0.0, r->start - lead), r->id); } };
        del.onClick = [this] { wave.remove (wave.selected); };
        folder.onClick = [this] { auto d = lastFolder.exists() ? lastFolder : p.newExportFolder().getParentDirectory(); d.createDirectory(); d.startAsProcess(); };
        all.label = "Drag out all"; vocal.label = "Vocal"; vocal.fx = -1;
        all.setTooltip ("Drag every effect into the Playlist, one file each"); vocal.setTooltip ("Your captured vocal, with gaps where a word was replaced");
        all.onDrag = vocal.onDrag = [this] (DragChip& c) { drag (c); };
        addAndMakeVisible (all); addAndMakeVisible (vocal);
        wave.onSelect = [this] { sync(); };
        showUpdate(); layout(); p.addChangeListener (this); updater->addChangeListener (this);
       #ifndef VOX_TEST
        updater->check();
       #endif
        wave.refresh(); sync(); for (int i = 0; i < 40; ++i) for (auto* m : moving) m->tick (0.1f);
        startTimerHz (30); frames.f = [this] { frame(); }; frames.startTimer (15);
    }
    void frame()                                   // about 60 times a second; motion is timed, so an uneven frame does not show
    {
        const double now = juce::Time::getMillisecondCounterHiRes(); const float dt = (float) juce::jlimit (0.0, 0.05, (now - lastTick) * 0.001); lastTick = now;
        for (auto* m : moving) m->tick (dt);
    }
    ~Panel() override { p.removeChangeListener (this); updater->removeChangeListener (this); }

    void layout()
    {
        const int bw = (W - 40 - 6 * 8) / numFx;
        for (int f = 0; f < numFx; ++f) brushes[f].setBounds (20 + f * (bw + 8), 102, bw, 40);
        wave.setBounds (20, 154, W - 40, 292);
        int x = 20; auto put = [&x] (juce::Component& c, int w) { c.setBounds (x, 458, w, 38); x += w + 8; };
        put (capture, 128); put (play, 90); x += 10; put (zout, 38); put (zin, 38); put (fit, 54); x += 10; put (undo, 70); put (redo, 70); put (clear, 70);
        live.setBounds (W - 20 - 140, 458, 140, 38);
        for (int i = 0; i < 4; ++i) knobs[i].setBounds (270 + i * 118, 518, 110, 106);
        replace.setBounds (W - 40 - 280, 526, 280, 40); hear.setBounds (W - 40 - 280, 576, 136, 40); del.setBounds (W - 40 - 136, 576, 136, 40);
    }
    void edit (std::function<void (Region&)> fn)
    {
        auto r = p.regions(); bool hit = false;
        for (auto& x : r) if (x.id == wave.selected) { fn (x); hit = true; }
        if (hit) { p.setRegions (r, editStarted); editStarted = false; }
    }
    void sync()
    {
        const auto st = p.getState(); const bool has = wave.cap != nullptr && st == VoxProcessor::idle; int n[numFx] {};
        for (auto& r : wave.regs) ++n[r.fx];
        auto* sel = wave.find (wave.selected); const int f = sel ? sel->fx : wave.brushFx;
        for (int i = 0; i < numFx; ++i) { brushes[i].set (i == wave.brushFx, n[i]); }
        for (int i = 0; i < 4; ++i)
        {
            if (knobs[i].s.isMouseButtonDown()) continue;
            const float v = sel ? sel->p[(size_t) i] : p.defaults[(size_t) f][(size_t) i];
            knobs[i].fmt = [f, i] (float x) { return paramText (f, i, x); }; knobs[i].setup (info (f).p[i].name, v, info (f).p[i].def, numSteps (f, i), fxColour (f));
        }
        const bool rep = sel ? sel->replace : p.defaultReplace[(size_t) f];
        replace.setToggleState (rep, juce::dontSendNotification); replace.setButtonText (rep ? "Replaces the word" : "Layered on the word");
        hear.setEnabled (sel != nullptr && has); del.setEnabled (sel != nullptr && has);
        capture.setButtonText (st == VoxProcessor::idle ? "Capture" : st == VoxProcessor::armed ? "Cancel" : "Stop capture");
        play.setEnabled (has); zin.setEnabled (has); zout.setEnabled (has); fit.setEnabled (has); clear.setEnabled (has && ! wave.regs.empty());
        undo.setEnabled (has && p.canUndo()); redo.setEnabled (has && p.canRedo()); live.setToggleState (p.live, juce::dontSendNotification);
        const bool any = ! wave.regs.empty() && has; all.setEnabled (any); vocal.setEnabled (has); all.repaint(); vocal.setVisible (has);
        int x = W - 20 - 130; folder.setBounds (x, 644, 130, 32); x -= 138; all.setBounds (x, 644, 130, 32);
        int cx = 20; vocal.setBounds (cx, 644, 74, 32); cx += 80;
        for (int i = 0; i < numFx; ++i) { chips[i].setVisible (n[i] > 0 && has); if (n[i] > 0) { chips[i].setBounds (cx, 644, 88, 32); cx += 94; } }
        repaint (0, 0, W, 98); repaint (20, 508, 250, 122);
    }
    void drag (DragChip& c)
    {
        juce::StringArray files; const auto dir = p.newExportFolder();
        if (c.fx == -2) { for (int f = 0; f < numFx; ++f) { auto x = p.exportStem (f, dir); if (x != juce::File()) files.add (x.getFullPathName()); } }
        else { auto x = p.exportStem (c.fx, dir); if (x != juce::File()) files.add (x.getFullPathName()); }
        if (files.isEmpty()) { say ("Couldn't write the files. Check that your Documents folder has space."); return; }
        lastFolder = dir; say ("Drop at bar " + juce::String ((int) p.exportBar()) + " in the Playlist");
        juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, &c);
    }
    void say (const juce::String& s) { note = s; noteUntil = juce::Time::getMillisecondCounter() + 9000; repaint(); }

    bool isInterestedInFileDrag (const juce::StringArray& f) override { return f.size() == 1 && juce::File (f[0]).hasFileExtension ("wav;flac;aif;aiff"); }
    void filesDropped (const juce::StringArray& f, int, int) override { load (juce::File (f[0])); }
    void load (const juce::File& f)
    {
        juce::AudioFormatManager m; m.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (m.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples < 2048 || p.getState() != VoxProcessor::idle) { say ("That file couldn't be read as audio"); return; }
        const auto n = (int) juce::jmin (r->lengthInSamples, (juce::int64) (r->sampleRate * VoxProcessor::maxSeconds));
        auto c = std::make_shared<Capture>(); c->audio.setSize (2, n); r->read (&c->audio, 0, n, 0, true, true);
        c->sr = r->sampleRate; c->bpm = p.hostBpm(); c->analyse(); p.setCapture (c);
        if (std::abs (c->sr - p.currentRate()) > 0.5) p.prepareToPlay (p.currentRate(), 512);
    }

    void changeListenerCallback (juce::ChangeBroadcaster* b) override { if (b == &updater.get()) showUpdate(); else { wave.refresh(); sync(); } }
    void showUpdate()
    {
        const auto s = updater->state(); update.setVisible (s != Updater::idle); update.setEnabled (s == Updater::available || s == Updater::failed);
        update.setButtonText (s == Updater::downloading ? "Downloading " + juce::String (updater->percent()) + "%" : s == Updater::launched ? "Restart FL to finish" : s == Updater::failed ? "Update failed. Try again" : "Update to " + updater->version());
        repaint (0, 0, W, 98);
    }
    int lastState = 0; bool lastPlay = false; double lastBpm = 0;
    void timerCallback() override
    {
        p.poll();
        const int st = p.getState(); if (st != lastState) { lastState = st; wave.refresh(); sync(); }
        if (lastPlay != p.isPlaying()) { lastPlay = p.isPlaying(); play.setButtonText (lastPlay ? "Stop" : "Play"); }
        if (note.isNotEmpty() && juce::Time::getMillisecondCounter() > noteUntil) { note.clear(); repaint (0, 0, W, 98); }
        if (lastBpm != p.hostBpm()) { lastBpm = p.hostBpm(); repaint (0, 0, W, 98); }
    }

    void paint (Graphics& g) override
    {
        const float sc = juce::jlimit (0.5f, 4.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor()); const int iw = juce::roundToInt (W * sc), ih = juce::roundToInt (H * sc);
        if (back.getWidth() != iw || back.getHeight() != ih)
        {
            back = juce::Image (juce::Image::RGB, iw, ih, false); Graphics b (back); b.addTransform (juce::AffineTransform::scale ((float) iw / W, (float) ih / H)); paintBack (b);
        }
        g.drawImage (back, getLocalBounds().toFloat());

        g.setFont (theme::font (15)); g.setColour (note.isNotEmpty() ? theme::green : theme::dim);
        juce::String s = note;
        if (s.isEmpty())
        {
            if (p.getState() == VoxProcessor::armed) s = "Waiting for the song to play";
            else if (p.getState() == VoxProcessor::recording) s = "Capturing";
            else if (p.isRendering()) s = "Rendering";
            else if (wave.cap) s = "Click a word or drag across it to paint. Right-click removes.";
            s << (s.isEmpty() ? "" : "     ") << juce::String (p.hostBpm(), 1) << " BPM     v" VOX_VERSION;
        }
        g.drawText (s, 400, 12, W - 424, update.isVisible() ? 40 : 76, juce::Justification::centredRight);

        auto* sel = wave.find (wave.selected); const int f = sel ? sel->fx : wave.brushFx;
        drawIcon (g, f, { 44, 534, 28, 25 }, fxColour (f));
        g.setColour (theme::text); g.setFont (theme::font (22, true)); g.drawText (info (f).name, 86, 530, 170, 32, juce::Justification::centredLeft);
        g.setColour (theme::dim); g.setFont (theme::font (14)); g.drawFittedText (info (f).hint, 44, 566, 215, 20, juce::Justification::centredLeft, 1);
        g.setColour (sel ? fxColour (f) : theme::dim); g.drawText (sel ? "Editing the selected word" : "Settings for new strokes", 44, 588, 215, 20, juce::Justification::centredLeft);
    }
    void paintBack (Graphics& g)
    {
        const RectF full (0, 0, W, H);
        g.setGradientFill (theme::mix (theme::forest, theme::plum, full)); g.fillAll();
        g.setGradientFill (juce::ColourGradient (theme::green.withAlpha (0.16f), 60, H, theme::green.withAlpha (0.0f), 640, 400, true)); g.fillAll();
        g.setGradientFill (juce::ColourGradient (theme::purple.withAlpha (0.24f), W, 0, theme::purple.withAlpha (0.0f), 440, 300, true)); g.fillAll();
        const RectF card (20, 508, W - 40, 122); g.setGradientFill (theme::mix (theme::panelG, theme::panelP, card)); g.fillRoundedRectangle (card, 16);
        if (logo.isValid())                            // halved step by step first, which keeps the thin staff lines clean
        {
            const float h = 76, w = h * (float) logo.getWidth() / (float) logo.getHeight(); auto small = logo; const float want = w * (float) back.getWidth() / W;
            while ((float) small.getWidth() > want * 2.0f) small = small.rescaled (small.getWidth() / 2, small.getHeight() / 2, Graphics::highResamplingQuality);
            g.setImageResamplingQuality (Graphics::highResamplingQuality); g.drawImage (small, { 22, 12, w, h });
        }
    }
};

//==============================================================================
struct VoxEditor : juce::AudioProcessorEditor, juce::DragAndDropContainer
{
    Look look; Panel panel; juce::TooltipWindow tips { this, 600 };
    explicit VoxEditor (VoxProcessor& p) : AudioProcessorEditor (p), panel (p)
    {
        setLookAndFeel (&look); addAndMakeVisible (panel);
        setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) Panel::W / Panel::H);
        setResizeLimits (756, 483, 2160, 1380); setSize (Panel::W, Panel::H);
    }
    ~VoxEditor() override { setLookAndFeel (nullptr); }
    void paint (Graphics& g) override { g.fillAll (theme::forest); }
    void resized() override { panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / Panel::W)); }
};
juce::AudioProcessorEditor* VoxProcessor::createEditor() { return new VoxEditor (*this); }
