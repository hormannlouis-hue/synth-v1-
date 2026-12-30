// The sources to drag onto a control and the overlay while one is dragged (included by PluginEditor.cpp outside its namespace, after UiDisplays.h).

// The classes below keep external linkage, as they had in PluginEditor.cpp. In a header GCC would warn that they build on types of the
// anonymous namespace; this header has one includer, so the warning does not apply.
#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif

// ---------------------------------------------------------------- sources to drag onto a control
struct SourceStrip final : Component, Live
{
    SourceStrip (MoveView& v, const Assets& a, std::function<void (Point<int>)> drop) : view (v), assets (a), onDrop (std::move (drop)) {}
    // Three pages: movement first, then what the hands do; the newer movements; the further macros. The last place turns the page.
    static constexpr int kCols = 9, kCount = 17, kPages = 3; int page_ = 0;
    int sourceAt (int i) const
    {
        static const int order[kPages][kCount] = { { 3, 4, 12, 15, 16, 17, 1, 2, 13, 14, 5, 6, 7, 11, 8, 9, 10 },
            { wts::srcChaos1X, wts::srcChaos1Y, wts::srcChaos2X, wts::srcChaos2Y, wts::srcPathX, wts::srcPathY, wts::srcLfo4, wts::srcLfo5, wts::srcLfo6, wts::srcAlternate, wts::srcDice, wts::srcVoice, wts::srcActive, wts::srcCard },
            { wts::srcMacro3, wts::srcMacro3 + 1, wts::srcMacro3 + 2, wts::srcMacro3 + 3, wts::srcMacro3 + 4, wts::srcMacro8 } };
        return order[page_][i];
    }
    Rectangle<int> cell (int i) const { const int w = getWidth() / kCols; return { (i % kCols) * w, (i / kCols) * 24, w - 4, 22 }; }
    int at (Point<int> p) const { for (int i = 0; i < kCount; ++i) if (sourceAt (i) > 0 && cell (i).contains (p)) return i; return -1; }
    // What one chip shows: whether the control under the mouse is fed by it, its connections, and where the source is now (in steps of 1/8)
    struct Chip { int source = 0, wires = 0, level = 0; bool lit = false; bool operator== (const Chip&) const = default; };
    static bool swings (int s) { return s == 3 || s == 4 || s == 12 || (s >= 15 && s <= 17) || (s >= wts::srcChaos1X && s <= wts::srcLfo6) || s == wts::srcPathX || s == wts::srcPathY; }      // a dot; all others a bar
    bool bipolar (int s) const { if (s >= wts::kOldModSources) return wts::kBipolar[s]; if (s >= 15) return true; float a, b; view.range (s, a, b); return a < 0.0f; }
    Chip chip (int i, std::uint64_t fed) const
    {
        Chip c; c.source = sourceAt (i); if (c.source == 0) return c;
        c.wires = view.used[c.source]; c.lit = ((fed >> c.source) & 1u) != 0;
        const bool two = bipolar (c.source);      // without a note every picture rests
        const float x = view.proc.uiSounding.load (std::memory_order_relaxed) ? view.proc.uiSources[c.source].load (std::memory_order_relaxed) : 0.0f;
        c.level = roundToInt (8.0f * jlimit (0.0f, 1.0f, two ? 0.5f + 0.5f * x : x));
        return c;
    }
    void look() override
    {
        const auto fed = view.hoveredFeeds();
        for (int i = 0; i < kCount; ++i) if (drawn[i].due (chip (i, fed))) repaint (cell (i).expanded (1));
    }
    void paint (Graphics& g) override
    {
        const auto fed = view.hoveredFeeds();
        for (int i = 0; i < kCount; ++i)
        {
            const Chip chipNow = chip (i, fed); if (g.clipRegionIntersects (cell (i))) drawn[i].painted (chipNow);
            if (chipNow.source == 0) continue; const auto c = cell (i); const bool on = view.dragged == chipNow.source || chipNow.lit;
            g.setColour (on ? kAmber.withAlpha (0.85f) : kInk.withAlpha (0.55f)); g.fillRoundedRectangle (c.toFloat(), 6.0f);
            g.setColour (on ? kInk : kAmber); g.drawRoundedRectangle (c.toFloat().reduced (0.6f), 6.0f, 1.0f);
            const Colour ink = on ? kInk : kPaper;
            const float x = (float) c.getX() + 4.0f, y = (float) c.getY() + 5.0f, h = 1.5f * (float) chipNow.level;      // the picture: 10 x 12
            if (swings (chipNow.source)) { g.setColour (ink.withAlpha (0.35f)); g.fillRect (x + 4.5f, y, 1.0f, 12.0f); g.setColour (ink); g.fillEllipse (x + 2.0f, y + 9.0f - 0.75f * (float) chipNow.level, 6.0f, 6.0f); }
            else { g.setColour (ink.withAlpha (0.35f)); g.fillRect (x + 3.0f, y, 4.0f, 12.0f); g.setColour (ink); g.fillRect (x + 3.0f, y + 12.0f - h, 4.0f, jmax (1.0f, h)); }
            g.setColour (ink); g.setFont (handFont (assets, 16.0f)); g.drawFittedText (view.sourceName (chipNow.source), c.withTrimmedLeft (15).withTrimmedRight (chipNow.wires > 0 ? 8 : 2), Justification::centred, 1, 0.7f);
            if (chipNow.wires > 0)
            {
                const Rectangle<float> r ((float) c.getRight() - 11.0f, (float) c.getY() + 1.0f, 10.0f, 10.0f);
                g.setColour (on ? kInk : kAmber); g.fillEllipse (r); g.setColour (on ? kAmber : kInk); g.setFont (handFont (assets, 10.0f)); g.drawText (String (chipNow.wires), r.expanded (3.0f, 1.0f), Justification::centred, false);
            }
        }
        const auto c = cell (kCount); g.setColour (kPaper); g.setFont (handFont (assets, 16.0f)); g.drawRoundedRectangle (c.toFloat().reduced (0.6f), 6.0f, 1.0f); g.drawText (u8 (page_ == kPages - 1 ? "\xe2\x86\x90 zur\xc3\xbc" "ck" : "mehr \xe2\x86\x92"), c, Justification::centred, false);
    }
    void hot (Point<int> p) { const int i = at (p); view.hotSource = i >= 0 ? sourceAt (i) : 0; }
    void mouseEnter (const MouseEvent& e) override { hot (e.getPosition()); }
    void mouseMove (const MouseEvent& e) override { hot (e.getPosition()); }
    void mouseExit (const MouseEvent&) override { view.hotSource = 0; }
    // The wheel over an LFO chip turns its speed, so that the page need not be left. Dragging stays the way to connect it.
    static int lfoOf (int source) { return source == 3 ? 1 : source == 4 ? 2 : source == 12 ? 3 : source >= wts::srcLfo4 && source <= wts::srcLfo6 ? 4 + source - wts::srcLfo4 : 0; }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const int i = at (e.getPosition()), lfo = i >= 0 ? lfoOf (sourceAt (i)) : 0; const float d = w.deltaY != 0.0f ? w.deltaY : w.deltaX;
        if (lfo == 0 || d == 0.0f) return;
        const String id ("lfo" + (lfo == 1 ? String() : String (lfo)));
        auto* rate = view.proc.apvts.getParameter (id + "_rate"); auto* sync = view.proc.apvts.getParameter (id + "_sync");
        if (rate == nullptr || sync == nullptr) return;
        const int step = MoveView::whole (sync); String said;
        if (step > 0)      // in step with the song: the wheel takes the next note value, up is faster
        {
            MoveView::put (sync, (float) jlimit (1, 10, step + (d > 0.0f ? -1 : 1))); said = sync->getCurrentValueAsText();
        }
        else
        {
            const float to = jlimit (0.0f, 1.0f, rate->getValue() + (d > 0.0f ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.005f : 0.03f));
            MoveView::put (rate, rate->convertFrom0to1 (to)); said = String (rate->convertFrom0to1 (rate->getValue()), 2) + " Hz";
        }
        view.say (view.sourceName (sourceAt (i)) + ": " + said, page (e) + Point<int> (0, -44)); getParentComponent()->repaint();
    }
    Point<int> page (const MouseEvent& e) const { return e.getPosition() + getPosition(); }
    void mouseDown (const MouseEvent& e) override { if (cell (kCount).contains (e.getPosition())) { page_ = (page_ + 1) % kPages; view.hotSource = 0; repaint(); return; } const int i = at (e.getPosition()); if (i >= 0) { view.dragged = sourceAt (i); view.dragFrom = cell (i).getCentre() + getPosition(); view.dragAt = page (e); getParentComponent()->repaint(); } }
    void mouseDrag (const MouseEvent& e) override { if (view.dragged > 0) { view.dragAt = page (e); getParentComponent()->repaint(); } }
    void mouseUp (const MouseEvent& e) override { if (view.dragged > 0) { view.dragAt = page (e); onDrop (view.dragAt); view.dragged = 0; getParentComponent()->repaint(); } }
    MoveView& view; const Assets& assets; std::function<void (Point<int>)> onDrop; Drawn<Chip> drawn[kCount];
};

struct MoveOverlay final : Component, Live
{
    MoveOverlay (MoveView& v, const Assets& a, std::function<std::vector<std::pair<Rectangle<int>, String>>()> places) : view (v), assets (a), dropPlaces (std::move (places)) { setInterceptsMouseClicks (false, false); }
    Rectangle<int> labelPlace (const String& t, Point<int> at) const
    {
        const int w = (int) std::ceil (GlyphArrangement::getStringWidth (handFont (assets, 18.0f), t)) + 20, h = 26;
        return { jlimit (6, getWidth() - w - 6, at.x - w / 2), jlimit (6, getHeight() - h - 6, at.y + 2), w, h };
    }
    void label (Graphics& g, const String& t, Point<int> at) const
    {
        const auto f = handFont (assets, 18.0f); const auto r = labelPlace (t, at);
        g.setColour (kInk.withAlpha (0.9f)); g.fillRoundedRectangle (r.toFloat(), 7.0f); g.setColour (kAmber); g.drawRoundedRectangle (r.toFloat().reduced (0.7f), 7.0f, 1.2f); g.setColour (kPaper); g.setFont (f); g.drawText (t, r, Justification::centred, false);
    }
    void paint (Graphics& g) override
    {
        if (view.flashTicks > 0 && ! view.flashRect.isEmpty())
        {
            const auto r = view.flashRect.toFloat().expanded (3.0f);
            g.setColour (Colour (0xffff7a5c).withAlpha (0.24f)); g.fillRoundedRectangle (r, 8.0f);
            g.setColour (Colour (0xffff7a5c)); g.drawRoundedRectangle (r, 8.0f, 2.4f);
        }
        if (view.dragged > 0)
        {
            const auto places = dropPlaces(); String under;
            for (auto& p : places) { const bool in = p.first.contains (view.dragAt); const auto r = p.first.toFloat().expanded (3.0f); if (in) { under = p.second; g.setColour (kAmber.withAlpha (0.3f)); g.fillRoundedRectangle (r, 9.0f); } g.setColour (kAmber.withAlpha (in ? 1.0f : 0.75f)); g.drawRoundedRectangle (r, 9.0f, in ? 2.4f : 1.3f); }
            const auto a = view.dragFrom.toFloat(), b = view.dragAt.toFloat(); pencilLine (g, { a, a + (b - a) * 0.33f, a + (b - a) * 0.66f, b }, kAmber, 2.2f, 4.0f);
            label (g, view.sourceName (view.dragged) + u8 (" \xe2\x86\x92 ") + (under.isEmpty() ? String ("auf einen umrandeten Regler ziehen") : under), view.dragAt + Point<int> (0, view.dragAt.y > 90 ? -44 : 20));
        }
        else if (view.saidFor > 0) label (g, view.said, view.saidAt);
        said.painted (current());
    }
    struct Saying { String t; Point<int> at; bool operator== (const Saying& o) const { return t == o.t && at == o.at; } };
    struct OverlayState { Saying s; Rectangle<int> flash; bool operator== (const OverlayState& o) const { return s == o.s && flash == o.flash; } };
    OverlayState current() const { return { view.dragged > 0 || view.saidFor <= 0 ? Saying {} : Saying { view.said, view.saidAt }, view.flashTicks > 0 ? view.flashRect : Rectangle<int> {} }; }
    void look() override                                               // the label and flash come, change and go; while a source is carried, the mouse repaints everything
    {
        const bool known = said.sure; const auto was = said.last, now = current(); if (! said.due (now)) return;
        if (! known) { repaint(); return; }
        for (auto* x : { &was.s, &now.s }) if (x->t.isNotEmpty()) repaint (labelPlace (x->t, x->at).expanded (2));
        for (auto* f : { &was.flash, &now.flash }) if (! f->isEmpty()) repaint (f->expanded (6));
    }
    MoveView& view; const Assets& assets; std::function<std::vector<std::pair<Rectangle<int>, String>>()> dropPlaces; Drawn<OverlayState> said;
};

#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic pop
#endif
