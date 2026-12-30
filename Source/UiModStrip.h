// The sources to drag onto a control and the overlay while one is dragged (included by PluginEditor.cpp outside its namespace, after UiDisplays.h).

// The classes below keep external linkage, as they had in PluginEditor.cpp. In a header GCC would warn that they build on types of the
// anonymous namespace; this header has one includer, so the warning does not apply.
#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif

// ---------------------------------------------------------------- sources to drag onto a control
struct SourceStrip final : Component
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
    void paint (Graphics& g) override
    {
        for (int i = 0; i < kCount; ++i)
        {
            if (sourceAt (i) == 0) continue; const auto c = cell (i); const bool on = view.dragged == sourceAt (i);
            g.setColour (on ? kAmber.withAlpha (0.85f) : kInk.withAlpha (0.55f)); g.fillRoundedRectangle (c.toFloat(), 6.0f);
            g.setColour (on ? kInk : kAmber); g.drawRoundedRectangle (c.toFloat().reduced (0.6f), 6.0f, 1.0f);
            g.setColour (on ? kInk : kPaper); g.setFont (handFont (assets, 16.0f)); g.drawFittedText (view.sourceName (sourceAt (i)), c.reduced (2, 0), Justification::centred, 1, 0.7f);
        }
        const auto c = cell (kCount); g.setColour (kPaper); g.setFont (handFont (assets, 16.0f)); g.drawRoundedRectangle (c.toFloat().reduced (0.6f), 6.0f, 1.0f); g.drawText (u8 (page_ == kPages - 1 ? "\xe2\x86\x90 zur\xc3\xbc" "ck" : "mehr \xe2\x86\x92"), c, Justification::centred, false);
    }
    Point<int> page (const MouseEvent& e) const { return e.getPosition() + getPosition(); }
    void mouseDown (const MouseEvent& e) override { if (cell (kCount).contains (e.getPosition())) { page_ = (page_ + 1) % kPages; repaint(); return; } const int i = at (e.getPosition()); if (i >= 0) { view.dragged = sourceAt (i); view.dragFrom = cell (i).getCentre() + getPosition(); view.dragAt = page (e); getParentComponent()->repaint(); } }
    void mouseDrag (const MouseEvent& e) override { if (view.dragged > 0) { view.dragAt = page (e); getParentComponent()->repaint(); } }
    void mouseUp (const MouseEvent& e) override { if (view.dragged > 0) { view.dragAt = page (e); onDrop (view.dragAt); view.dragged = 0; getParentComponent()->repaint(); } }
    MoveView& view; const Assets& assets; std::function<void (Point<int>)> onDrop;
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
