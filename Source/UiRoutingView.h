// The wiring diagram of the page "Zerre + Wege" (included by PluginEditor.cpp outside its namespace, after UiOscPage.h).
// Left to right in ink on a sheet of paper: the sources, the buses of filter 1, filter 2 and "past both", the drive per note where it
// sits, the output. On top a lane of its own for the way back from filter 1 to oscillator 1, so it never crosses a forward wire.
// It only shows and sets existing parameters. The wires follow the engine (busesFor() and stepWays() in SynthEngine).

// The classes below keep external linkage, like the other pages. In a header GCC would warn that they build on types of the
// anonymous namespace; this header has one includer, so the warning does not apply.
#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif

namespace routing
{
// Places inside the view (888 x 134)
constexpr int kCols = 7, kColW = 62, kChipY = 36, kChipH = 22, kF1y = 76, kF2y = 100, kPastY = 122, kLaneY = 16;
constexpr int colX (int k) { return 8 + k * kColW; }
constexpr int colMid (int k) { return colX (k) + 29; }

inline void ink (Graphics& g, Point<float> a, Point<float> b, bool on, float width = 2.0f)      // a wire: solid while it carries, else faintly dotted
{
    if (on) { g.setColour (kInk); g.drawLine ({ a, b }, width); return; }
    const float dash[] { 2.0f, 4.0f }; g.setColour (kInk.withAlpha (0.35f)); g.drawDashedLine ({ a, b }, dash, 2, 1.2f);
}
inline void sketch (Graphics& g, Rectangle<float> r, bool on, const Assets& a, const String& text, float h)      // a box of the diagram
{
    g.setColour (kPaper); g.fillRoundedRectangle (r, 4.0f);
    if (on) { std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() }; pencilLine (g, box, kInk, 1.4f, 3.0f); }
    else { const float dash[] { 3.0f, 3.0f }; g.setColour (kInk.withAlpha (0.45f)); const Point<float> c[] { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft() }; for (int i = 0; i < 4; ++i) g.drawDashedLine ({ c[i], c[(i + 1) % 4] }, dash, 2, 1.0f); }
    g.setColour (on ? kInk : kInk.withAlpha (0.55f)); g.setFont (handFont (a, h)); g.drawText (text, r.getSmallestIntegerContainer(), Justification::centred, true);
}
inline void step (ParamWidget& w, int d, int count)      // the next of the real entries; the spare ones behind them are not offered
{
    const int now = roundToInt (w.param.convertFrom0to1 (w.norm));
    w.attachment->setValueAsCompleteGesture ((float) (((now < count ? now : 0) + d + count) % count));
}
inline int valueOf (const ParamWidget& w) { return roundToInt (w.param.convertFrom0to1 (w.norm)); }
}

// One source: a chip on top and the column below it, where its wire runs. A click takes the next way, the right button takes it out of
// the sound ("Nur Modulator") and brings it back.
struct RouteSource final : ParamWidget
{
    RouteSource (RangedAudioParameter& p, const Assets& a, String n) : ParamWidget (p, a), name (std::move (n)) { note = u8 ("Klick: n\xc3\xa4" "chster Weg \xc2\xb7 Mausrad: vor/zur\xc3\xbc" "ck \xc2\xb7 Rechtsklick: nur Modulator an/aus"); }
    void paint (Graphics& g) override { routing::sketch (g, { 1.0f, 2.0f, (float) getWidth() - 2.0f, (float) routing::kChipH }, routing::valueOf (*this) != wts::wyModOnly, assets, name, 14.0f); }
    void mouseDown (const MouseEvent& e) override
    {
        if (! e.mods.isRightButtonDown()) { routing::step (*this, 1, wts::kNumSourceWays); return; }
        const int now = routing::valueOf (*this);
        if (now != wts::wyModOnly) { before = now; attachment->setValueAsCompleteGesture ((float) wts::wyModOnly); }
        else attachment->setValueAsCompleteGesture ((float) (before >= 0 ? before : roundToInt (param.convertFrom0to1 (param.getDefaultValue()))));
    }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { if (! juce::exactlyEqual (w.deltaY, 0.0f)) routing::step (*this, w.deltaY > 0 ? -1 : 1, wts::kNumSourceWays); }
    String name; int before = -1;
};

// "Reihe" or "Nebeneinander"
struct RouteOrder final : ParamWidget
{
    RouteOrder (RangedAudioParameter& p, const Assets& a) : ParamWidget (p, a) { note = u8 ("Klick: Filter in Reihe oder nebeneinander"); }
    void paint (Graphics& g) override { routing::sketch (g, getLocalBounds().toFloat().reduced (1.0f), true, assets, u8 (routing::valueOf (*this) == 1 ? "Nebeneinander" : "Reihe 1 \xe2\x86\x92 2"), 14.0f); }
    void mouseDown (const MouseEvent&) override { attachment->setValueAsCompleteGesture (routing::valueOf (*this) == 1 ? 0.0f : 1.0f); }
};

// Filter 2: the block and its switch. Off = neither an old kind (f2_type) nor a further one (f2_ext); on again = what it was before.
struct RouteFilter2 final : ParamWidget
{
    RouteFilter2 (RangedAudioParameter& p, RangedAudioParameter& kind, const Assets& a) : ParamWidget (p, a), ext (kind) { note = u8 ("Klick: Filter 2 aus oder wieder an"); }
    static bool isOn (int type, int kind) { return type > 0 || (kind > 0 && kind < wts::kNumFilterKinds); }
    bool on() const { return isOn (routing::valueOf (*this), roundToInt (ext.convertFrom0to1 (ext.getValue()))); }
    void paint (Graphics& g) override { routing::sketch (g, getLocalBounds().toFloat().reduced (1.0f), lit, assets, text, 14.0f); }
    void show (bool isLit, const String& t) { if (lit != isLit || text != t) { lit = isLit; text = t; repaint(); } }
    void mouseDown (const MouseEvent&) override
    {
        if (on()) { wasType = routing::valueOf (*this); wasKind = roundToInt (ext.convertFrom0to1 (ext.getValue())); attachment->setValueAsCompleteGesture (0.0f); if (wasKind != 0) setIntParam (ext, 0.0f); }
        else { if (wasKind > 0) setIntParam (ext, (float) wasKind); attachment->setValueAsCompleteGesture ((float) (wasType > 0 || wasKind > 0 ? wasType : 1)); }
    }
    RangedAudioParameter& ext; int wasType = 0, wasKind = 0; bool lit = false; String text = "F2";
};

// Drive per note where it sits; a click switches it off and on again.
struct RouteDrive final : ParamWidget
{
    RouteDrive (RangedAudioParameter& p, const Assets& a) : ParamWidget (p, a) { note = u8 ("Klick: Zerre aus oder wieder an \xc2\xb7 wo sie sitzt: Regler Ort"); }
    void paint (Graphics& g) override { routing::sketch (g, getLocalBounds().toFloat().reduced (1.0f), routing::valueOf (*this) > 0, assets, "Zerre", 13.0f); }
    void mouseDown (const MouseEvent&) override
    {
        const int now = routing::valueOf (*this);
        if (now > 0) { before = now; attachment->setValueAsCompleteGesture (0.0f); } else attachment->setValueAsCompleteGesture ((float) before);
    }
    int before = wts::vdTube;
};

// The pill on the way back: how much of filter 1 goes back into the phase of oscillator 1 (-100 to 100 %). Drag up and down.
struct RouteFeedback : ParamWidget
{
    RouteFeedback (RangedAudioParameter& p, const Assets& a) : ParamWidget (p, a) {}
    bool isContinuousControl() const noexcept override { return true; }
    void paint (Graphics& g) override
    {
        const auto mv = movement(); way.painted (mv);
        const int pc = roundToInt (100.0f * param.convertFrom0to1 (norm));
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (pc != 0 || mv.on ? kAmber : kPaper); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (kInk); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.3f);
        g.setFont (handFont (assets, 15.0f)); g.drawText ("FB " + String (pc > 0 ? "+" : "") + String (pc) + " %", getLocalBounds(), Justification::centred, false);
        if (mv.on) { const float w = r.getWidth() - 20.0f, x0 = r.getX() + 10.0f; g.fillRect (x0 + w * jmin (mv.a, mv.b), r.getBottom() - 3.5f, jmax (2.0f, w * std::abs (mv.b - mv.a)), 2.0f); }
    }
    void look() override { if (way.due (movement())) repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        if (entryDown (e)) return;
        if (e.mods.isRightButtonDown()) { rightDown = true; rightDragged = false; depthDown (e); return; }
        attachment->beginGesture(); dragNorm = norm; lastDy = 0;
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (entered) return;
        if (rightDown) { if (e.getDistanceFromDragStart() > 4) { rightDragged = true; depthDrag (e); } return; }
        dragNorm = jlimit (0.0f, 1.0f, dragNorm - (float) (e.getDistanceFromDragStartY() - lastDy) / (e.mods.isShiftDown() ? 1200.0f : 200.0f));
        lastDy = e.getDistanceFromDragStartY(); setNorm (dragNorm, true);
    }
    void mouseUp (const MouseEvent& e) override
    {
        if (entered) { entered = false; return; }
        if (rightDown)
        {
            const bool dragged = rightDragged || e.getDistanceFromDragStart() > 4;
            rightDown = false; rightDragged = false;
            if (depthSlot >= 0) { if (! dragged && view != nullptr) view->saidFor = 0; depthUp(); }
            if (! dragged && openMenu != nullptr) openMenu (*this);
            return;
        }
        attachment->endGesture();
    }
    void mouseDoubleClick (const MouseEvent& e) override { if (! e.mods.isCommandDown()) resetToDefault(); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { wheelBy (e, w); }
    float dragNorm = 0.0f; int lastDy = 0;
};

// How much of each filter is heard when they stand side by side. Drag up and down, a double click puts it in the middle.
struct RouteBalance final : RouteFeedback
{
    using RouteFeedback::RouteFeedback;
    void paint (Graphics& g) override
    {
        const auto mv = movement(); way.painted (mv);
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (mv.on ? kAmber : kPaper); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (kInk); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.3f);
        g.setFont (handFont (assets, 13.0f)); g.drawText ("Balance " + String (roundToInt (100.0f * param.convertFrom0to1 (norm))) + " %", getLocalBounds(), Justification::centred, false);
        if (mv.on) { const float w = r.getWidth() - 20.0f, x0 = r.getX() + 10.0f; g.fillRect (x0 + w * jmin (mv.a, mv.b), r.getBottom() - 3.5f, jmax (2.0f, w * std::abs (mv.b - mv.a)), 2.0f); }
    }
};

struct RoutingView final : Component, Live
{
    static constexpr int kW = 888, kH = 134, kSources = 6;      // the sources with a way of their own; the sub has none
    RoutingView (WTSynthProcessor& p, const Assets& as) : assets (as)
    {
        setInterceptsMouseClicks (false, true);
        auto prm = [&] (const char* id) -> RangedAudioParameter& { return *p.apvts.getParameter (id); };
        auto raw = [&] (const char* id) { return p.apvts.getRawParameterValue (id); };
        static const char* const ids[kSources] = { "way_o1", "way_o2", "way_o3", "way_spc", "way_noise", "way_korn" };
        static const char* const names[kSources] = { "Osz 1", "Osz 2", "Osz 3", "Aufnahme", "Rauschen", "K\xc3\xb6rner" };
        for (int k = 0; k < kSources; ++k)
        {
            sources[k] = std::make_unique<RouteSource> (prm (ids[k]), as, u8 (names[k])); wayNow[k] = raw (ids[k]);
            addAndMakeVisible (*sources[k]); sources[k]->setBounds (routing::colX (k), routing::kChipY - 2, 58, kH - routing::kChipY + 2);
        }
        order = std::make_unique<RouteOrder> (prm ("flt_route"), as); addAndMakeVisible (*order); order->setBounds (558, routing::kChipY, 118, routing::kChipH);
        second = std::make_unique<RouteFilter2> (prm ("f2_type"), prm ("f2_ext"), as); addAndMakeVisible (*second); second->setBounds (644, routing::kF2y - 11, 68, 22);
        drive = std::make_unique<RouteDrive> (prm ("vs_type"), as); addAndMakeVisible (*drive);
        feedback = std::make_unique<RouteFeedback> (prm ("o1_fb"), as); addAndMakeVisible (*feedback); feedback->setBounds (222, routing::kLaneY - 12, 96, 24);
        balance = std::make_unique<RouteBalance> (prm ("flt_bal"), as); addChildComponent (*balance); balance->setBounds (749, 102, 88, 19);
        spcPost = raw ("spc_route"); noisePost = raw ("noise_post"); routeNow = raw ("flt_route"); balNow = raw ("flt_bal"); placeNow = raw ("vs_pos"); driveNow = raw ("vs_type");
        mode = raw ("filter_mode"); f1Ext = raw ("f1_ext"); f2Ext = raw ("f2_ext"); f2Type = raw ("f2_type"); fbNow = raw ("o1_fb");
        refresh();
    }

    // What the picture is drawn from; where each source really goes ("Wie bisher" resolved as the engine does)
    struct State
    {
        int way[kSources] {}, place = 0, bal = 50, f1 = 0, mode = 0, f2 = 0, f2Old = 0; bool beside = false, driven = false, back = false;
        bool operator== (const State&) const = default;
    };
    State state() const
    {
        auto at = [] (const std::atomic<float>* v) { return roundToInt (v->load()); };
        State s; s.beside = at (routeNow) == 1; s.driven = at (driveNow) > 0;
        for (int k = 0; k < kSources; ++k)
        {
            int w = at (wayNow[k]); if (w >= wts::kNumSourceWays) w = 0;
            if (w == wts::wyAsBefore) w = (k == 3 && spcPost->load() > 0.5f) || (k == 4 && noisePost->load() > 0.5f) ? (int) wts::wyDirect : (int) wts::wyBoth;
            s.way[k] = w;
        }
        s.place = at (placeNow); if (s.place >= wts::kNumVoiceDrivePlaces) s.place = 0; if (s.beside && s.place == wts::vpBetween) s.place = wts::vpBehind;
        s.bal = roundToInt (100.0f * balNow->load()); s.f1 = at (f1Ext); s.mode = at (mode); s.f2 = at (f2Ext); s.f2Old = at (f2Type);
        s.back = roundToInt (100.0f * fbNow->load()) != 0 || feedback->isMoved();
        return s;
    }
    static bool intoFirst (const State& s, int k) { return s.way[k] == wts::wyFilter1 || s.way[k] == wts::wyBoth; }
    static bool intoSecond (const State& s, int k) { return s.way[k] == wts::wyFilter2 || (s.way[k] == wts::wyBoth && s.beside); }
    static bool past (const State& s, int k) { return s.way[k] == wts::wyDirect; }

    void refresh()
    {
        const State s = state(); if (! shown.due (s)) return;
        cur = s;
        const int x = s.place == wts::vpBefore ? 452 : s.place == wts::vpBetween ? 594 : 776;
        const int top = s.place == wts::vpBefore ? routing::kF1y - 10 : s.place == wts::vpBetween ? routing::kF2y - 12 : routing::kF1y - 2;
        const int h = s.place == wts::vpBefore ? routing::kF2y - routing::kF1y + 20 : s.place == wts::vpBetween ? 24 : 28;
        drive->setBounds (x, top, 34, h);
        const bool on = RouteFilter2::isOn (s.f2Old, s.f2);
        const bool further = s.f2 > 0 && s.f2 < wts::kNumFilterKinds;
        second->show (on, "F2 " + (! on ? String ("aus") : further ? u8 (wts::hyn::filter[s.f2]) : String (s.f2Old >= 3 ? (s.f2Old == 3 ? "Leiter 2" : "S-K 2") : s.f2Old == 1 ? "Leiter" : "S-K")));
        balance->setVisible (s.beside);
        repaint();
    }
    void look() override { refresh(); }

    void paint (Graphics& g) override
    {
        using namespace routing;
        const State s = cur; shown.painted (s);
        g.setColour (kPaper.withAlpha (0.9f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
        auto at = [] (int x, int y) { return Point<float> ((float) x, (float) y); };
        const bool subOn = true;                                        // the sub always goes past both filters and past the drive
        int first = kCols, secnd = kCols, dir = subOn ? kSources : kCols;
        for (int k = kSources - 1; k >= 0; --k) { if (intoFirst (s, k)) first = k; if (intoSecond (s, k)) secnd = k; if (past (s, k)) dir = k; }
        // the columns: solid down to the deepest bus the source feeds, a dot where it does
        for (int k = 0; k < kCols; ++k)
        {
            const bool sub = k == kSources, a = ! sub && intoFirst (s, k), b = ! sub && intoSecond (s, k), c = sub || past (s, k);
            const int deep = c ? kPastY : b ? kF2y : a ? kF1y : 0, x = colMid (k), from = kChipY + kChipH;
            if (deep > 0) ink (g, at (x, from), at (x, deep), true);
            if (deep < kPastY) ink (g, at (x, jmax (from, deep)), at (x, kPastY), false);
            const std::pair<int, bool> buses[] { { kF1y, a }, { kF2y, b }, { kPastY, c } };
            for (const auto& [y, feeds] : buses)
                if (feeds) { g.setColour (kInk); g.fillEllipse ((float) x - 4.0f, (float) y - 4.0f, 8.0f, 8.0f); }
                else { g.setColour (kInk.withAlpha (0.3f)); g.drawEllipse ((float) x - 2.5f, (float) y - 2.5f, 5.0f, 5.0f, 1.0f); }
        }
        sketch (g, { colX (kSources) + 1.0f, (float) kChipY, 56.0f, (float) kChipH }, true, assets, "Sub", 14.0f);
        g.setColour (kInk); g.setFont (handFont (assets, 12.0f));
        g.drawText (u8 ("fest vorbei"), colMid (kSources) + 8, kPastY - 16, 68, 14, Justification::centredLeft, false);
        // the buses and what follows them
        const bool f1 = first < kCols, f2Fed = secnd < kCols || (! s.beside && f1);
        const float g1 = s.beside ? 1.2f + 2.4f * std::cos (1.5708f * (float) s.bal / 100.0f) : 2.0f, g2 = s.beside ? 1.2f + 2.4f * std::sin (1.5708f * (float) s.bal / 100.0f) : 2.0f;
        if (f1) ink (g, at (colMid (first), kF1y), at (490, kF1y), true); else ink (g, at (colMid (0), kF1y), at (490, kF1y), false);
        if (secnd < kCols) ink (g, at (colMid (secnd), kF2y), at (644, kF2y), true);
        else ink (g, at (s.beside ? colMid (0) : 576, kF2y), at (644, kF2y), f2Fed);
        if (s.beside) { ink (g, at (554, kF1y), at (744, kF1y), f1, g1); ink (g, at (744, kF1y), at (744, 88), f1, g1); }
        else { ink (g, at (554, kF1y), at (576, kF1y), f1); ink (g, at (576, kF1y), at (576, kF2y), f1); if (secnd < kCols) ink (g, at (576, kF2y), at (644, kF2y), true); }
        ink (g, at (712, kF2y), at (744, kF2y), f2Fed, g2); ink (g, at (744, kF2y), at (744, 88), f2Fed, g2);
        const bool wet = f1 || f2Fed;
        ink (g, at (744, 88), at (854, 88), wet);
        if (dir < kCols) { ink (g, at (colMid (dir), kPastY), at (840, kPastY), true); ink (g, at (840, kPastY), at (840, 88), true); ink (g, at (840, 88), at (854, 88), true); }
        g.setColour (kInk); g.fillEllipse (741.0f, 85.0f, 6.0f, 6.0f);
        static const char* const modes[] = { "Tief", "Hoch", "Band" };
        const bool further = s.f1 > 0 && s.f1 < wts::kNumFilterKinds;
        sketch (g, { 490.0f, kF1y - 11.0f, 64.0f, 22.0f }, true, assets, "F1 " + u8 (further ? wts::hyn::filter[s.f1] : modes[jlimit (0, 2, s.mode)]), 14.0f);
        sketch (g, { 854.0f, 77.0f, 30.0f, 22.0f }, true, assets, "Aus", 13.0f);
        g.setColour (kInk); g.setFont (handFont (assets, 13.0f));
        // the way back: from the output of filter 1 over everything to oscillator 1
        const float mid = 522.0f, to = (float) colMid (0), y = (float) kLaneY;
        if (s.back)
        {
            std::vector<Point<float>> wave { { mid, kF1y - 11.0f }, { mid, y + 4.0f } };
            for (float x = mid - 8.0f; x > to + 6.0f; x -= 4.0f) wave.push_back ({ x, y + 3.0f * std::sin (x * 0.22f) });
            wave.push_back ({ to, y + 4.0f }); wave.push_back ({ to, (float) kChipY - 1.0f });
            Path p; p.startNewSubPath (wave.front()); for (const auto& q : wave) p.lineTo (q);
            g.setColour (kInk.withAlpha (0.65f)); g.strokePath (p, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (kAmber); g.strokePath (p, PathStrokeType (2.8f, PathStrokeType::curved, PathStrokeType::rounded));
            Path head; head.addTriangle (to - 5.0f, kChipY - 8.0f, to + 5.0f, kChipY - 8.0f, to, (float) kChipY); g.setColour (kInk); g.fillPath (head);
        }
        else
        {
            ink (g, { mid, kF1y - 11.0f }, { mid, y }, false); ink (g, { mid, y }, { to, y }, false); ink (g, { to, y }, { to, (float) kChipY }, false);
        }
    }

    const Assets& assets;
    std::unique_ptr<RouteSource> sources[kSources]; std::unique_ptr<RouteOrder> order; std::unique_ptr<RouteFilter2> second; std::unique_ptr<RouteDrive> drive; std::unique_ptr<RouteFeedback> feedback; std::unique_ptr<RouteBalance> balance;
    std::atomic<float>* wayNow[kSources] {}; std::atomic<float> *spcPost = nullptr, *noisePost = nullptr, *routeNow = nullptr, *balNow = nullptr, *placeNow = nullptr, *driveNow = nullptr, *mode = nullptr, *f1Ext = nullptr, *f2Ext = nullptr, *f2Type = nullptr, *fbNow = nullptr;
    State cur {}; Drawn<State> shown;
};

#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic pop
#endif
