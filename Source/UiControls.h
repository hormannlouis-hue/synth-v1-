// The basic controls and the status bar (included by PluginEditor.cpp outside its namespace, after UiTheme.h and UiMoveView.h).

namespace
{
struct StatusBar;

bool shownInWindow (const Component* c) { for (; c != nullptr; c = c->getParentComponent()) if (! c->isVisible()) return false; return true; }

struct ParamWidget : Component, Live
{
    ParamWidget (RangedAudioParameter& prm, const Assets& as) : param (prm), assets (as)
    {
        attachment = std::make_unique<ParameterAttachment> (param, [this] (float v) { norm = param.convertTo0to1 (v); repaint(); }, nullptr);
        attachment->sendInitialUpdate();
        if (auto* q = dynamic_cast<AudioProcessorParameterWithID*> (&param)) setComponentID (q->paramID);
    }
    virtual bool isContinuousControl() const noexcept { return false; }
    void mouseEnter (const MouseEvent&) override;
    void mouseExit (const MouseEvent&) override;
    void setNorm (float n, bool part)
    {
        norm = jlimit (0.0f, 1.0f, n);
        const float plain = param.convertFrom0to1 (norm);
        if (part) attachment->setValueAsPartOfGesture (plain); else attachment->setValueAsCompleteGesture (plain);
        norm = param.getValue();                  // what the parameter made of it (whole numbers stop at their steps)
        repaint();
    }
    // --- hitting a value exactly: wheel (with shift fine) and Ctrl + click to type
    void wheelBy (const MouseEvent& e, const MouseWheelDetails& w)
    {
        const bool fine = e.mods.isShiftDown(); const float d = w.deltaY != 0.0f ? w.deltaY : fine ? w.deltaX : 0.0f;      // some systems turn shift + wheel sideways
        if (d == 0.0f) return;
        if (std::abs (param.getValue() - wheelLeft) > 1.0e-6f) wheelAt = param.getValue();      // something else has moved it
        wheelAt = jlimit (0.0f, 1.0f, wheelAt + d * (fine ? 0.01f : 0.1f));                     // added up, so that small steps of whole numbers are not lost
        setNorm (wheelAt, false); wheelLeft = param.getValue();
    }
    bool entryDown (const MouseEvent& e)
    {
        entered = typeIn != nullptr && e.mods.isCommandDown() && ! e.mods.isRightButtonDown();
        if (entered) typeIn (*this);
        return entered;
    }
    std::function<void (ParamWidget&)> typeIn, openMenu; StatusBar* statusBar = nullptr; String note; bool entered = false, percent = false, rightDown = false, rightDragged = false; float wheelAt = 0.0f, wheelLeft = -1.0f;      // percent: this place writes the value in percent; note: a short explanation for the status bar, in place of the gestures
    void resetToDefault() { setNorm (param.getDefaultValue(), false); }

    // --- movement by the matrix
    void watch (MoveView& v) { if (auto* q = dynamic_cast<AudioProcessorParameterWithID*> (&param)) for (auto& t : kMoveTargets) if (q->paramID == t.id) { view = &v; target = &t; } }
    bool isMoved() const { return view != nullptr && (view->hi[target->target] - view->lo[target->target] > 0.0005f || (target->also > 0 && view->hi[target->also] - view->lo[target->also] > 0.0005f)); }
    void moveNorms (float& a, float& b, float& at) const               // the way and the present place, in 0..1 of this control
    {
        const float plain = param.convertFrom0to1 (norm); const int t = target->target, u = target->also;
        auto where = [&] (const float* sums) { return param.convertTo0to1 (jlimit (param.getNormalisableRange().start, param.getNormalisableRange().end, MoveView::moved (t, plain, sums[t] + (u > 0 ? sums[u] : 0.0f)))); };
        a = where (view->lo); b = where (view->hi); at = where (view->now);
    }
    // At rest the way is drawn in muted ink; in amber only while the mouse is over the chip of a source that moves this control
    struct Way { bool on = false; float a = 0.0f, b = 0.0f, at = 0.0f; bool lit = false; int wires = 0; bool operator== (const Way&) const = default; };
    Way movement() const
    {
        Way w; w.on = isMoved(); if (! w.on) return w;
        moveNorms (w.a, w.b, w.at);
        const int t = target->target, u = target->also;
        w.lit = view->hotSource > 0 && (((view->feeds[t] | (u > 0 ? view->feeds[u] : 0)) >> view->hotSource) & 1u) != 0;
        w.wires = view->wires[t] + (u > 0 ? view->wires[u] : 0);
        return w;
    }
    void badge (Graphics& g, const Way& w, float x, float y) const      // how many connections move this control, from two on
    {
        if (w.wires < 2) return;
        const Rectangle<float> r (x - 6.0f, y - 6.0f, 12.0f, 12.0f);
        g.setColour (w.lit ? kAmber : kPaper); g.fillEllipse (r); g.setColour (kInk); g.drawEllipse (r, 1.0f);
        g.setFont (handFont (assets, 11.0f)); g.drawText (String (w.wires), r.expanded (3.0f, 1.0f), Justification::centred, false);
    }
    void look() override {}                                            // switches and lists do not show the movement
    template <typename Dot> void lookMoved (Dot dot)                   // dot: the place of the small circle for a value; while only that moves, only its two places are drawn again
    {
        const Way was = way.last, now = movement(); const bool only = way.sure && was.on && now.on && was.a == now.a && was.b == now.b && was.lit == now.lit && was.wires == now.wires && getAlpha() >= 1.0f;      // a faded control is drawn whole: the edge of a part of it would be rounded differently
        if (! way.due (now)) return;
        if (only) { repaint (dot (was.at)); repaint (dot (now.at)); } else repaint();
    }
    static Rectangle<int> around (float x, float y, float r) { return Rectangle<float> (x - r, y - r, 2.0f * r, 2.0f * r).getSmallestIntegerContainer(); }
    bool depthDown (const MouseEvent& e)                               // right mouse button on a moved control: depth of its connection
    {
        depthSlot = -1; if (view == nullptr || ! e.mods.isRightButtonDown()) return false;
        depthSlot = view->slotOf (target->target); if (depthSlot < 0) return false;
        auto* p = view->slot[depthSlot].amt; depth0 = p->convertFrom0to1 (p->getValue()); p->beginChangeGesture(); tell(); return true;
    }
    bool depthDrag (const MouseEvent& e)
    {
        if (depthSlot < 0) return false;
        auto* p = view->slot[depthSlot].amt; p->setValueNotifyingHost (p->convertTo0to1 (jlimit (-1.0f, 1.0f, depth0 - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 600.0f : 150.0f)))); tell(); return true;
    }
    bool depthUp() { if (depthSlot < 0) return false; view->slot[depthSlot].amt->endChangeGesture(); depthSlot = -1; return true; }
    void tell() { Component* top = this; Point<int> at (getWidth() / 2, getHeight()); while (top->getParentComponent() != nullptr && top->getComponentID() != "content") { at += top->getPosition(); top = top->getParentComponent(); } view->say (view->describe (depthSlot), at); }
    MoveView* view = nullptr; const MoveTarget* target = nullptr; Drawn<Way> way; int depthSlot = -1; float depth0 = 0.0f;

    RangedAudioParameter& param;
    const Assets& assets;
    std::unique_ptr<ParameterAttachment> attachment;
    float norm = 0.0f;
};

// Calm 1-line status bar at the bottom of the window showing hovered parameter info/gestures, current page name, or transient coral alerts.
struct StatusBar final : Component, Live
{
    explicit StatusBar (const Assets& a) : assets (a)
    {
        setComponentID ("statusBar");
        setInterceptsMouseClicks (false, false);
    }
    struct State { String text; bool alert = false; bool operator== (const State&) const = default; };

    void hover (ParamWidget* w) { hovered = w; const auto s = current(); if (shown.due (s)) { cur = s; repaint(); } }
    void unhover (ParamWidget* w) { if (hovered.getComponent() == w) { hovered = nullptr; const auto s = current(); if (shown.due (s)) { cur = s; repaint(); } } }
    void setPageName (const String& s) { pageName = s; const auto st = current(); if (shown.due (st)) { cur = st; repaint(); } }
    void alert (const String& msg) { alertText = msg; alertTicks = 90; const auto st = current(); shown.due (st); cur = st; repaint(); }

    State current() const
    {
        if (alertTicks > 0) return { alertText, true };
        if (auto* w = dynamic_cast<ParamWidget*> (hovered.getComponent()); w != nullptr && shownInWindow (w))
        {
            const String name = w->target != nullptr ? u8 (w->target->name) : w->param.getName (48);
            String val;
            if (dynamic_cast<AudioParameterChoice*> (&w->param) != nullptr || dynamic_cast<AudioParameterBool*> (&w->param) != nullptr)
                val = w->param.getCurrentValueAsText();
            else
                val = wts::entry::shown (w->param, w->percent).text;
            const String hint = w->note.isNotEmpty() ? u8 (" \xc2\xb7 ") + w->note : w->isContinuousControl()
                ? u8 (" \xc2\xb7 Shift: fein \xc2\xb7 Doppelklick: Standard \xc2\xb7 Rechtsklick: Men\xc3\xbc / Ziehen: Mod-Tiefe")
                : u8 (" \xc2\xb7 Klick: wechseln");
            return { name + u8 (" \xc2\xb7 ") + val + hint, false };
        }
        return { pageName, false };
    }

    void look() override
    {
        if (alertTicks > 0) --alertTicks;
        const auto s = current();
        cur = s;
        if (shown.due (s)) repaint();
    }

    void paint (Graphics& g) override
    {
        const auto s = cur; shown.painted (s);
        if (s.text.isEmpty()) return;
        const auto f = handFont (assets, 14.5f);
        g.setFont (f);
        if (s.alert)
        {
            const float w = jmin ((float) getWidth(), GlyphArrangement::getStringWidth (f, s.text) + 18.0f);
            const Rectangle<float> pill (0.0f, 0.5f, w, (float) getHeight() - 1.0f);
            g.setColour (kInk.withAlpha (0.86f)); g.fillRoundedRectangle (pill, 5.0f);
            g.setColour (Colour (0xffff7a5c)); g.drawRoundedRectangle (pill, 5.0f, 1.0f);
            g.drawText (s.text, pill.reduced (8.0f, 0.0f).getSmallestIntegerContainer(), Justification::centredLeft, true);
            return;
        }
        const float w = jmin ((float) getWidth(), GlyphArrangement::getStringWidth (f, s.text));
        if (w < 1.0f) return;
        const Rectangle<float> box (0.0f, 0.0f, w, (float) getHeight());
        const auto q = readingAt (assets, getBounds().withWidth (jmax (1, (int) std::ceil (w))));
        washBehind (g, q, box.expanded (4.0f, 0.0f));
        g.setColour (q.text);
        g.drawText (s.text, getLocalBounds().reduced (2, 0), Justification::centredLeft, true);
    }

    const Assets& assets;
    Component::SafePointer<Component> hovered;
    String pageName, alertText;
    int alertTicks = 0;
    State cur {}; Drawn<State> shown;
};

inline void ParamWidget::mouseEnter (const MouseEvent&) { if (statusBar != nullptr) statusBar->hover (this); if (view != nullptr) view->hovered = this; }
inline void ParamWidget::mouseExit (const MouseEvent&) { if (statusBar != nullptr) statusBar->unhover (this); if (view != nullptr && view->hovered.getComponent() == this) view->hovered = nullptr; }

std::uint64_t MoveView::hoveredFeeds() const
{
    auto* w = dynamic_cast<ParamWidget*> (hovered.getComponent());
    if (w == nullptr || w->target == nullptr || ! shownInWindow (w)) return 0;
    return feeds[w->target->target] | (w->target->also > 0 ? feeds[w->target->also] : 0);
}

struct Knob final : ParamWidget
{
    using ParamWidget::ParamWidget;
    void paint (Graphics& g) override
    {
        const float s = (float) jmin (getWidth(), getHeight());
        const float angle = degreesToRadians (-135.0f + 270.0f * norm);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        const float k = s / (float) assets.knob.getWidth();
        g.drawImageTransformed (assets.knob, AffineTransform::scale (k).rotated (angle, s * 0.5f, s * 0.5f)
                                                .translated ((getWidth() - s) * 0.5f, (getHeight() - s) * 0.5f));
        const auto mv = movement(); way.painted (mv); if (! mv.on) return;
        const float a = mv.a, b = mv.b, r = s * 0.5f - 3.0f, cx = (float) getWidth() * 0.5f, cy = (float) getHeight() * 0.5f;
        std::vector<Point<float>> arc; const int n = 2 + (int) (40.0f * std::abs (b - a)); for (int i = 0; i <= n; ++i) { const float w = turn (a + (b - a) * (float) i / (float) n); arc.push_back ({ cx + r * std::sin (w), cy - r * std::cos (w) }); }
        { Path p; p.startNewSubPath (arc[0]); for (auto& q : arc) p.lineTo (q);
          auto stroke = [&] (Colour c, float width) { g.setColour (c); g.strokePath (p, PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded)); };
          if (mv.lit) stroke (kInk.withAlpha (0.55f), 6.0f); else { stroke (kPaper.withAlpha (0.7f), 6.0f); stroke (kInk.withAlpha (0.75f), 3.0f); } }
        if (mv.lit) pencilLine (g, arc, kAmber, 3.2f, 6.0f);
        const float w = turn (mv.at); g.setColour (kPaper); g.fillEllipse (cx + r * std::sin (w) - 4.0f, cy - r * std::cos (w) - 4.0f, 8.0f, 8.0f); g.setColour (kInk); g.drawEllipse (cx + r * std::sin (w) - 4.0f, cy - r * std::cos (w) - 4.0f, 8.0f, 8.0f, 1.0f);
        badge (g, mv, cx + s * 0.5f - 7.0f, cy - s * 0.5f + 7.0f);
    }
    static float turn (float n) { return degreesToRadians (-135.0f + 270.0f * n); }
    void look() override { lookMoved ([this] (float at) { const float r = (float) jmin (getWidth(), getHeight()) * 0.5f - 3.0f; return around ((float) getWidth() * 0.5f + r * std::sin (turn (at)), (float) getHeight() * 0.5f - r * std::cos (turn (at)), 6.0f); }); }
    bool isContinuousControl() const noexcept override { return true; }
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
        dragNorm = jlimit (0.0f, 1.0f, dragNorm + (float) (e.getDistanceFromDragStartY() * -1 - lastDy * -1) / (e.mods.isShiftDown() ? 1200.0f : 200.0f));
        lastDy = e.getDistanceFromDragStartY();
        setNorm (dragNorm, true);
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
        lastDy = 0; attachment->endGesture();
    }
    void mouseDoubleClick (const MouseEvent& e) override { if (! e.mods.isCommandDown()) resetToDefault(); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { wheelBy (e, w); }
    float dragNorm = 0.0f; int lastDy = 0;
};

struct PebbleSlider : ParamWidget
{
    PebbleSlider (RangedAudioParameter& p, const Assets& a, bool longTrack) : ParamWidget (p, a), isLong (longTrack) {}
    bool isContinuousControl() const noexcept override { return true; }
    float xFor (float n) const { const float pad = 15.0f; return pad + n * ((float) getWidth() - 2 * pad); }
    void paint (Graphics& g) override
    {
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (isLong ? assets.trackL : assets.trackS, getLocalBounds().toFloat(), RectanglePlacement::stretchToFit);
        const float d = 26.0f, cy = (float) getHeight() * 0.5f; const auto w = movement(); way.painted (w); const bool mv = w.on; const float at = w.at;
        if (mv)       // the way of the movement on the track, the pebble stays where the hand put it
        {
            const float x0 = xFor (jmin (w.a, w.b)), x1 = jmax (x0 + 3.0f, xFor (jmax (w.a, w.b)));
            if (w.lit)
            {
                g.setColour (kInk.withAlpha (0.55f)); g.fillRoundedRectangle (x0 - 1.5f, cy - 4.0f, x1 - x0 + 3.0f, 8.0f, 4.0f);
                pencilLine (g, { { x0, cy }, { (x0 + x1) * 0.5f, cy }, { x1, cy } }, kAmber, 4.0f, 6.0f);
            }
            else
            {
                g.setColour (kPaper.withAlpha (0.35f)); g.fillRoundedRectangle (x0 - 1.5f, cy - 4.0f, x1 - x0 + 3.0f, 8.0f, 4.0f);
                g.setColour (kInk.withAlpha (0.7f)); g.fillRoundedRectangle (x0, cy - 2.5f, x1 - x0, 5.0f, 2.5f);
            }
        }
        g.setOpacity (1.0f); g.drawImage (assets.pebble, Rectangle<float> (xFor (norm) - d * 0.5f, ((float) getHeight() - d) * 0.5f, d, d), RectanglePlacement::stretchToFit);
        if (mv) { g.setColour (kPaper); g.fillEllipse (xFor (at) - 3.5f, cy - 3.5f, 7.0f, 7.0f); g.setColour (kInk); g.drawEllipse (xFor (at) - 3.5f, cy - 3.5f, 7.0f, 7.0f, 1.0f); badge (g, w, (float) getWidth() - 6.0f, 6.0f); }
    }
    void look() override { lookMoved ([this] (float at) { return around (xFor (at), (float) getHeight() * 0.5f, 6.0f); }); }
    void setFromX (float x) { setNorm ((x - 15.0f) / ((float) getWidth() - 30.0f), true); }
    // Without shift the pebble goes where the mouse is. With shift it stays where it was and follows the mouse at an eighth: no jump when grabbed.
    void mouseDown (const MouseEvent& e) override
    {
        if (entryDown (e)) return;
        if (e.mods.isRightButtonDown()) { rightDown = true; rightDragged = false; depthDown (e); return; }
        attachment->beginGesture(); fine = e.mods.isShiftDown(); lastX = (float) e.x; dragNorm = norm; if (! fine) setFromX ((float) e.x);
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (entered) return;
        if (rightDown) { if (e.getDistanceFromDragStart() > 4) { rightDragged = true; depthDrag (e); } return; }
        if (! fine && e.mods.isShiftDown()) { fine = true; dragNorm = norm; }
        if (! fine) setFromX ((float) e.x);
        else            // once fine, the gesture stays relative: letting go of shift does not make the pebble jump
        {
            dragNorm = jlimit (0.0f, 1.0f, dragNorm + ((float) e.x - lastX) / ((float) getWidth() - 30.0f) * (e.mods.isShiftDown() ? 0.125f : 1.0f));
            setNorm (dragNorm, true);
        }
        lastX = (float) e.x;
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
    bool fine = false; float lastX = 0.0f, dragNorm = 0.0f;
    bool isLong;
};

// One flower of a three-way choice: blooming = selected.
struct FlowerSwitch final : ParamWidget
{
    FlowerSwitch (RangedAudioParameter& p, const Assets& a, int idx, int count, std::function<void()> onClick)
        : ParamWidget (p, a), index (idx), numChoices (count), clicked (std::move (onClick)) {}
    int selected() const { return roundToInt (norm * (float) (numChoices - 1)); }
    void paint (Graphics& g) override
    {
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        const bool on = selected() == index;
        g.drawImage (on ? assets.flower : assets.bud, getLocalBounds().toFloat(), RectanglePlacement::centred);
    }
    void mouseDown (const MouseEvent&) override { attachment->setValueAsCompleteGesture ((float) index); }
    int index, numChoices; std::function<void()> clicked;
};


// The field for typing a value, under its control. Enter takes it, Escape or a click elsewhere leaves the value alone.
// Afterwards the keyboard goes back to where it was (the host), so that space starts playing again.
struct ValueEntry final : Component
{
    struct Box final : TextEditor
    {
        std::function<void()> enter, escape;
        bool keyPressed (const KeyPress& k) override
        {
            if (k == KeyPress::returnKey) { if (enter) enter(); return true; }
            if (k == KeyPress::escapeKey) { if (escape) escape(); return true; }
            return TextEditor::keyPressed (k);
        }
    };
    explicit ValueEntry (const Assets& a) : assets (a)
    {
        addAndMakeVisible (box); box.setBounds (0, 0, kW, 30); box.setFont (handFont (a, 19.0f)); box.setJustification (Justification::centred);
        box.setColour (TextEditor::backgroundColourId, kInk.withAlpha (0.92f)); box.setColour (TextEditor::textColourId, kPaper); box.setColour (CaretComponent::caretColourId, kAmber);
        box.enter = [this] { take(); }; box.escape = [this] { close(); }; box.onFocusLost = [this] { close(); };
        box.onTextChange = [this] { if (wrong) { wrong = false; mark(); } };
        setVisible (false);
    }
    ~ValueEntry() override { box.onFocusLost = nullptr; box.enter = box.escape = nullptr; }
    static constexpr int kW = 150, kH = 50;
    void open (ParamWidget& w, Rectangle<int> control, Rectangle<int> page)
    {
        if (! isVisible()) before = wts::keyboardFocusNow();
        target = &w; shown = wts::entry::shown (w.param, w.percent); wrong = false; mark();
        box.setText (shown.text, false); box.selectAll();
        const int y = control.getBottom() + kH <= page.getBottom() ? control.getBottom() : control.getY() - kH;
        setBounds (jlimit (page.getX() + 4, page.getRight() - kW - 4, control.getCentreX() - kW / 2), y, kW, kH);
        setVisible (true); toFront (false); if (box.isShowing()) box.grabKeyboardFocus();
    }
    void take()
    {
        auto* w = dynamic_cast<ParamWidget*> (target.getComponent()); if (w == nullptr) { close(); return; }
        float plain = 0.0f;
        if (! wts::entry::parse (box.getText(), w->param, shown.unit, plain)) { wrong = true; mark(); return; }
        w->attachment->setValueAsCompleteGesture (plain); w->norm = w->param.getValue(); w->repaint(); close();
    }
    void close()
    {
        if (! isVisible()) return;
        target = nullptr; setVisible (false); box.giveAwayKeyboardFocus(); wts::giveKeyboardFocusBack (before); before = nullptr;
    }
    void mark() { box.setColour (TextEditor::outlineColourId, wrong ? Colour (0xffff7a5c) : kPaper.withAlpha (0.8f)); box.setColour (TextEditor::focusedOutlineColourId, wrong ? Colour (0xffff7a5c) : kAmber); box.repaint(); repaint(); }
    String range() const
    {
        auto* w = dynamic_cast<ParamWidget*> (target.getComponent()); if (w == nullptr) return {};
        const auto r = w->param.getNormalisableRange(); const bool pc = shown.unit == "%"; const String unit = pc ? String ("%") : w->param.getLabel() == "oct" ? String ("Okt.") : w->param.getLabel();
        return wts::entry::number ((double) r.start * (pc ? 100 : 1)) + " bis " + wts::entry::number ((double) r.end * (pc ? 100 : 1)) + " " + unit;
    }
    void paint (Graphics& g) override
    {
        if (! wrong) return;
        g.setColour (kInk.withAlpha (0.92f)); g.fillRoundedRectangle (0.0f, 31.0f, (float) kW, 19.0f, 5.0f);
        g.setColour (kPaper); g.setFont (handFont (assets, 14.0f)); g.drawText (range(), 4, 31, kW - 8, 19, Justification::centred, true);
    }
    const Assets& assets; Box box; Component::SafePointer<Component> target; wts::entry::Shown shown; void* before = nullptr; bool wrong = false;
};

// Compact 2x/1x oversampling badge bound to the existing osc_os parameter.
struct QualityBadge final : ParamWidget
{
    QualityBadge (RangedAudioParameter& p, const Assets& a) : ParamWidget (p, a) { setComponentID ("qualityBadge"); }
    void paint (Graphics& g) override
    {
        const bool hi = norm > 0.5f;
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (hi ? kAmber : kInk.withAlpha (0.42f));
        g.fillRoundedRectangle (r, 4.0f);
        std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() };
        pencilLine (g, box, hi ? kInk : kPaper, 1.1f, 8.0f);
        g.setFont (handFont (assets, 14.0f));
        g.setColour (hi ? kInk : kPaper);
        g.drawText (hi ? "2x" : "1x", getLocalBounds(), Justification::centred, false);
    }
    void mouseDown (const MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown()) return;
        attachment->setValueAsCompleteGesture (norm > 0.5f ? 0.0f : 1.0f);
    }
};

// Short right-click popover menu for knobs and sliders: value entry, reset to default, and active mod removal.
struct ParamMenu final : Component
{
    ParamMenu (WTSynthProcessor& p, const Assets& a, std::function<void (ParamWidget&)> enterFn)
        : proc (p), assets (a), onEnterValue (std::move (enterFn))
    {
        setComponentID ("paramMenu");
        setVisible (false);
        setWantsKeyboardFocus (false);
    }
    struct Row { String text; bool hasRemove = false; int slot = -1; int action = 0; };
    static constexpr int kW = 240, kRowH = 26, kWireH = 48, kPad = 5;      // a connection has a second line: depth and polarity
    int rowH (size_t i) const { return rows[i].hasRemove ? kWireH : kRowH; }
    int rowTop (size_t i) const { int y = kPad; for (size_t k = 0; k < i; ++k) y += rowH (k); return y; }
    int fullH() const { return kPad + rowTop (rows.size()); }
    Rectangle<int> track (size_t i) const { return { kPad + 10, rowTop (i) + kRowH, getWidth() - 2 * kPad - 56, 18 }; }
    Rectangle<int> flip (size_t i) const { return { getWidth() - kPad - 32, rowTop (i) + kRowH - 1, 26, 20 }; }
    float depthOf (int slot) const { auto* a = moveView->slot[slot].amt; return a->convertFrom0to1 (a->getValue()); }
    String wireText (int src, int slot) const { const float amt = depthOf (slot); return moveView->sourceName (src) + " " + (amt >= 0.0f ? "+" : "") + String (amt, 2) + " (Pl. " + String (slot + 1) + ")"; }
    void setDepth (int slot, float amt)
    {
        MoveView::put (moveView->slot[slot].amt, jlimit (-1.0f, 1.0f, amt)); moveView->update();
        for (auto& r : rows) if (r.slot == slot) r.text = wireText (MoveView::whole (moveView->slot[slot].src), slot);
        repaint();
    }

    void rebuildRows (ParamWidget& w)
    {
        rows.clear();
        rows.push_back ({ u8 ("Wert eingeben\xe2\x80\xa6"), false, -1, 1 });
        rows.push_back ({ u8 ("Auf Standard setzen"), false, -1, 2 });
        if (moveView != nullptr && w.target != nullptr)
        {
            const int t1 = w.target->target, t2 = w.target->also;
            for (int k = 0; k < wts::kNumModSlots; ++k)
            {
                const int src = MoveView::whole (moveView->slot[k].src);
                const int dst = MoveView::whole (moveView->slot[k].dst);
                if (src > 0 && (dst == t1 || (t2 > 0 && dst == t2)))
                {
                    rows.push_back ({ wireText (src, k), true, k, 3 });
                }
            }
        }
    }

    void open (ParamWidget& w, Rectangle<int> control, Rectangle<int> page, MoveView* mv)
    {
        target = &w;
        moveView = mv;
        hoverRow = -1;
        rebuildRows (w);
        const int h = fullH();
        const int y = control.getBottom() + h + 2 <= page.getBottom() - 20 ? control.getBottom() + 2 : jmax (4, control.getY() - h - 2);
        const int x = jlimit (page.getX() + 4, page.getRight() - kW - 4, control.getCentreX() - kW / 2);
        setBounds (x, y, kW, h);
        setVisible (true);
        toFront (false);
        repaint();
    }

    void close()
    {
        if (! isVisible()) return;
        target = nullptr;
        moveView = nullptr;
        hoverRow = -1;
        drag = -1; hold.reset();
        setVisible (false);
    }

    int rowAt (Point<int> p) const
    {
        for (size_t i = 0; i < rows.size(); ++i) if (p.y >= rowTop (i) && p.y < rowTop (i) + rowH (i)) return (int) i;
        return -1;
    }

    void paint (Graphics& g) override
    {
        const auto box = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (kInk.withAlpha (0.95f)); g.fillRoundedRectangle (box, 7.0f);
        std::vector<Point<float>> border { box.getTopLeft(), box.getTopRight(), box.getBottomRight(), box.getBottomLeft(), box.getTopLeft() };
        pencilLine (g, border, kAmber, 1.3f, 11.0f);
        g.setFont (handFont (assets, 16.0f));
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const Rectangle<int> all (kPad, rowTop (i), getWidth() - 2 * kPad, rowH (i));
            const auto rr = all.withHeight (kRowH);
            if ((int) i == hoverRow)
            {
                g.setColour (kAmber.withAlpha (0.22f));
                g.fillRoundedRectangle (all.toFloat(), 4.0f);
            }
            if (rows[i].hasRemove && i == 2)
            {
                g.setColour (kPaper.withAlpha (0.25f));
                g.fillRect ((float) rr.getX() + 4.0f, (float) rr.getY(), (float) rr.getWidth() - 8.0f, 1.0f);
            }
            g.setColour (kPaper);
            g.drawText (rows[i].text, rr.reduced (8, 0).withTrimmedRight (rows[i].hasRemove ? 24 : 0), Justification::centredLeft, true);
            if (rows[i].hasRemove)
            {
                g.setColour (Colour (0xffff7a5c));
                g.drawText (u8 ("\xc3\x97"), rr.withLeft (rr.getRight() - 24), Justification::centred, false);
                const auto t = track (i).toFloat(); const float mid = t.getCentreX(), x = mid + 0.5f * t.getWidth() * depthOf (rows[i].slot);
                g.setColour (kPaper.withAlpha (0.3f)); g.fillRoundedRectangle (t.getX(), t.getCentreY() - 2.0f, t.getWidth(), 4.0f, 2.0f);
                g.setColour (kAmber); g.fillRect (jmin (mid, x), t.getCentreY() - 2.0f, std::abs (x - mid), 4.0f); g.fillEllipse (x - 6.0f, t.getCentreY() - 6.0f, 12.0f, 12.0f);
                g.setColour (kPaper); g.drawRoundedRectangle (flip (i).toFloat(), 4.0f, 1.0f); g.drawText (u8 ("\xc2\xb1"), flip (i), Justification::centred, false);
            }
        }
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int r = rowAt (e.getPosition());
        if (r != hoverRow) { hoverRow = r; repaint(); }
    }
    void mouseExit (const MouseEvent&) override
    {
        if (hoverRow != -1) { hoverRow = -1; repaint(); }
    }
    void mouseDown (const MouseEvent& e) override
    {
        auto* w = dynamic_cast<ParamWidget*> (target.getComponent());
        const int r = rowAt (e.getPosition());
        drag = -1;
        if (w == nullptr || r < 0) { close(); return; }
        const auto row = rows[(size_t) r];
        if (row.hasRemove && moveView != nullptr && e.y >= rowTop ((size_t) r) + kRowH - 2)      // the second line of a connection
        {
            if (flip ((size_t) r).contains (e.getPosition())) { setDepth (row.slot, -depthOf (row.slot)); proc.commitEdit (false); }
            else if (track ((size_t) r).expanded (6, 4).contains (e.getPosition())) { drag = r; hold = proc.beginEdit(); mouseDrag (e); }
            return;
        }
        if (row.action == 1)
        {
            close();
            if (onEnterValue) onEnterValue (*w);
        }
        else if (row.action == 2)
        {
            close();
            w->resetToDefault();
            proc.commitEdit (false);
        }
        else if (row.action == 3 && moveView != nullptr && row.slot >= 0 && row.slot < wts::kNumModSlots && e.x >= getWidth() - kPad - 28)      // the cross
        {
            for (auto* prm : { moveView->slot[row.slot].src, moveView->slot[row.slot].dst, moveView->slot[row.slot].via, moveView->slot[row.slot].amt })
                MoveView::put (prm, 0.0f);
            proc.commitEdit (false);
            moveView->update();
            rebuildRows (*w);
            if (rows.size() <= 2) close();
            else
            {
                const int h = fullH();
                setSize (kW, h);
                repaint();
            }
        }
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (drag < 0 || drag >= (int) rows.size() || moveView == nullptr) return;
        const auto t = track ((size_t) drag).toFloat(); const float amt = 2.0f * ((float) e.x - t.getCentreX()) / t.getWidth();
        setDepth (rows[(size_t) drag].slot, std::abs (amt) < 0.04f ? 0.0f : amt);      // the middle catches
    }
    void mouseUp (const MouseEvent&) override { drag = -1; hold.reset(); }

    int drag = -1; std::shared_ptr<void> hold;
    WTSynthProcessor& proc; const Assets& assets;
    std::function<void (ParamWidget&)> onEnterValue;
    Component::SafePointer<Component> target;
    MoveView* moveView = nullptr;
    std::vector<Row> rows;
    int hoverRow = -1;
};

// ---------------------------------------------------------------- melody generator controls (Stage 3c)
// Bud/flower as on-off switch for a bool parameter.
struct BudToggle final : ParamWidget
{
    using ParamWidget::ParamWidget;
    void paint (Graphics& g) override
    {
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (norm > 0.5f ? assets.flower : assets.bud, getLocalBounds().toFloat(), RectanglePlacement::centred);
    }
    void mouseDown (const MouseEvent&) override { attachment->setValueAsCompleteGesture (norm > 0.5f ? 0.0f : 1.0f); }
};

// Pencil box showing the chosen profile; click = next, right click = previous.
struct ProfileButton final : ParamWidget
{
    using ParamWidget::ParamWidget;
    Colour ink = kInk; bool onDark = false;
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (3.0f); const auto q = onDark ? Reading { kPaper, kInk.withAlpha (0.0f) } : readingAt (assets, getBounds()); const auto ink = q.text;
        washBehind (g, q, r);
        std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() };
        pencilLine (g, box, ink, 1.4f, 2.0f);
        g.setFont (handFont (assets, 20.0f)); g.setColour (ink);
        const auto& names = static_cast<AudioParameterChoice&> (param).choices;
        g.drawText (names[roundToInt (norm * (float) (names.size() - 1))], getLocalBounds().reduced (8, 0), Justification::centred, true);
    }
    void step (int d)
    {
        const int n = static_cast<AudioParameterChoice&> (param).choices.size();
        const int cur = roundToInt (norm * (float) (n - 1));
        const auto& names = static_cast<AudioParameterChoice&> (param).choices; int to = (cur + d + n) % n;
        while (to != cur && names[to].startsWith ("(frei")) to = (to + d + n) % n;            // spare entries for later are not offered
        attachment->setValueAsCompleteGesture ((float) to);
    }
    void mouseDown (const MouseEvent& e) override { if (sheet) sheet (*this); else step (e.mods.isRightButtonDown() ? -1 : 1); }
    std::function<void (ProfileButton&)> sheet;                       // long lists: a click opens all entries at once
};

// All entries of a long list side by side, over the page. A click takes one, a click beside them or on the open entry closes it.
struct ChoiceSheet final : Component
{
    explicit ChoiceSheet (const Assets& a) : assets (a) { setVisible (false); setWantsKeyboardFocus (false); }
    void open (const StringArray& all, int current, const String& heading, std::function<void (int)> take)
    {
        names.clear(); entry.clear(); for (int k = 0; k < all.size(); ++k) if (! all[k].startsWith ("(frei")) { names.add (all[k]); entry.push_back (k); }
        chosen = current; title = heading; onTake = std::move (take); cols = names.size() > 60 ? 6 : names.size() > 20 ? 5 : 4; rows = (names.size() + cols - 1) / cols; setVisible (true); toFront (false); repaint();
    }
    Rectangle<int> cell (int i) const { const int w = (getWidth() - 24) / cols, h = jmin (30, (getHeight() - 46) / jmax (1, rows)); return { 12 + (i / rows) * w, 38 + (i % rows) * h, w - 4, h - 2 }; }
    void paint (Graphics& g) override
    {
        g.setColour (kInk.withAlpha (0.95f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f); g.setColour (kAmber); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 10.0f, 1.4f);
        g.setFont (handFont (assets, 20.0f)); g.setColour (kAmber); g.drawText (title, 16, 6, getWidth() - 32, 28, Justification::centredLeft, true);
        for (int i = 0; i < names.size(); ++i)
        {
            const auto c = cell (i); const bool on = entry[(size_t) i] == chosen; if (on) { g.setColour (kAmber.withAlpha (0.85f)); g.fillRoundedRectangle (c.toFloat(), 5.0f); }
            g.setFont (handFont (assets, (float) jmin (18, c.getHeight() - 2))); g.setColour (on ? kInk : kPaper); g.drawText (names[i], c.reduced (6, 0), Justification::centredLeft, true);
        }
    }
    void mouseDown (const MouseEvent& e) override { for (int i = 0; i < names.size(); ++i) if (cell (i).contains (e.getPosition())) { setVisible (false); if (entry[(size_t) i] != chosen && onTake) onTake (entry[(size_t) i]); return; } setVisible (false); }
    const Assets& assets; StringArray names; std::vector<int> entry; String title; int chosen = 0, cols = 5, rows = 1; std::function<void (int)> onTake;
};

// Pencil-drawn die: click = new melody (both seeds re-rolled). Does not touch any sound parameter.
struct DiceButton final : Component
{
    explicit DiceButton (std::function<void()> cb) : onRoll (std::move (cb)) {}
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (5.0f);
        std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() };
        pencilLine (g, box, kInk, 1.6f, 4.0f);
        const float cx = r.getCentreX(), cy = r.getCentreY(), d = r.getWidth() * 0.26f;
        g.setColour (kInk);
        for (auto o : { Point<float> (-d, -d), Point<float> (d, -d), Point<float> (0, 0), Point<float> (-d, d), Point<float> (d, d) })
            g.fillEllipse (cx + o.x - 2.6f, cy + o.y - 2.6f, 5.2f, 5.2f);
    }
    void mouseDown (const MouseEvent&) override { onRoll(); }
    std::function<void()> onRoll;
};
} // namespace

// The classes below keep external linkage, as they had in PluginEditor.cpp. In a header GCC would warn that they build on types of the
// anonymous namespace; this header has one includer, so the warning does not apply.
#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif

void setIntParam (RangedAudioParameter& prm, float plain)
{
    prm.beginChangeGesture(); prm.setValueNotifyingHost (prm.convertTo0to1 (plain)); prm.endChangeGesture();
}

// Pencil box with a caption, click runs a callback (page switch, band/ring switch).
struct PencilButton final : Component, Live
{
    PencilButton (const Assets& as, std::function<String()> txt, std::function<void()> cb, Colour c = kInk) : assets (as), text (std::move (txt)), onClick (std::move (cb)), ink (c) {}
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (3.0f); const auto q = readingAt (assets, getBounds()); const auto ink = row ? kPaper : q.text;
        if (row) { g.setColour (Colours::black.withAlpha (0.28f)); g.fillRoundedRectangle (r, 4.0f); } else washBehind (g, q, r);
        std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() };
        pencilLine (g, box, ink, 1.4f, 5.0f);
        g.setFont (handFont (assets, fontHeight)); g.setColour (ink);
        const auto t = text(); shown.painted (t); g.drawText (t, getLocalBounds().reduced (6, 0), Justification::centred, true);
    }
    void look() override { if (shown.due (text())) repaint(); }
    void mouseDown (const MouseEvent&) override { onClick(); repaint(); }
    const Assets& assets; std::function<String()> text; std::function<void()> onClick; Colour ink;
    Drawn<String> shown;
    bool row = false;            // one of several equal buttons: all in the same colours, whatever lies behind
    float fontHeight = 20.0f;
};

// "Mono" in the header: listen to the middle alone, and what that costs in level. Only for listening, so it is no parameter.
struct MonoButton final : Component, Live
{
    MonoButton (wts::MonoListen& m, const Assets& a) : mono (m), assets (a) { setComponentID ("mono"); }
    static constexpr int kW = 56, kH = 46;                               // above each other; twice as wide and half as high where the header is low
    struct State { bool on = false; int half = 0; bool some = false; bool operator== (const State&) const = default; };
    State state() const { const float x = mono.loss.load(); return { mono.on.load(), x < 50.0f ? roundToInt (2.0f * x) : 0, x < 50.0f }; }      // in halves of a dB
    void paint (Graphics& g) override
    {
        const auto s = state(); shown.painted (s); const bool low = getWidth() > kW; auto r = getLocalBounds(); const auto button = (low ? r.removeFromLeft (kW) : r.removeFromTop (kH / 2)).toFloat().reduced (2.0f);
        g.setColour (s.on ? kAmber : Colours::black.withAlpha (0.28f)); g.fillRoundedRectangle (button, 4.0f); std::vector<Point<float>> box { button.getTopLeft(), button.getTopRight(), button.getBottomRight(), button.getBottomLeft(), button.getTopLeft() }; pencilLine (g, box, s.on ? kInk : kPaper, 1.3f, 9.0f);
        g.setFont (handFont (assets, 16.0f)); g.setColour (s.on ? kInk : kPaper); g.drawText ("Mono", button, Justification::centred, false);
        if (s.some) { g.setColour (s.half <= -12 ? Colour (0xffff6a55) : s.half <= -6 ? kAmber : kPaper); g.drawText (String (0.5f * (float) s.half, 1).replaceCharacter ('.', ',') + " dB", r, Justification::centred, false); }
    }
    void look() override { if (shown.due (state())) repaint(); }
    void mouseDown (const MouseEvent&) override { mono.on.store (! mono.on.load()); repaint(); }
    wts::MonoListen& mono; const Assets& assets; Drawn<State> shown;
};

// Compact stereo peak meter with peak-hold ticks and limiter indicator dot (reads relaxed atomics at 30 Hz only in look()).
struct OutputMeter final : Component, Live
{
    OutputMeter (WTSynthProcessor& p, const Assets& a) : proc (p), assets (a)
    {
        setComponentID ("outputMeter");
        setInterceptsMouseClicks (false, false);
    }
    static constexpr int kW = 18, kH = 46;
    struct State
    {
        int l = 0, r = 0, hl = 0, hr = 0;
        bool clipL = false, clipR = false, lim = false;
        bool operator== (const State&) const = default;
    };
    static int toPx (float lin, int trackH) noexcept
    {
        if (lin <= 0.003981f) return 0; // <= -48 dB
        const float db = juce::jlimit (-48.0f, 0.0f, 20.0f * std::log10 (lin));
        return juce::jlimit (1, trackH, juce::roundToInt ((db + 48.0f) / 48.0f * (float) trackH));
    }
    void look() override
    {
        const float pL = proc.uiPeakL.exchange (0.0f, std::memory_order_relaxed);
        const float pR = proc.uiPeakR.exchange (0.0f, std::memory_order_relaxed);
        const float gr = proc.uiLimiterGr.exchange (0.0f, std::memory_order_relaxed);
        envL = std::max (pL, envL * 0.72f); if (envL < 1.0e-4f) envL = 0.0f;
        envR = std::max (pR, envR * 0.72f); if (envR < 1.0e-4f) envR = 0.0f;
        if (envL >= holdL) { holdL = envL; holdCntL = 12; }
        else if (holdCntL > 0) --holdCntL;
        else { holdL *= 0.88f; if (holdL < 1.0e-4f) holdL = 0.0f; }
        if (envR >= holdR) { holdR = envR; holdCntR = 12; }
        else if (holdCntR > 0) --holdCntR;
        else { holdR *= 0.88f; if (holdR < 1.0e-4f) holdR = 0.0f; }
        if (gr > 0.05f) limTicks = 10;
        else if (limTicks > 0) --limTicks;
        const int trackH = jmax (8, getHeight() - 12);
        const State s { toPx (envL, trackH), toPx (envR, trackH), toPx (holdL, trackH), toPx (holdR, trackH), envL >= 0.966f, envR >= 0.966f, limTicks > 0 };
        cur = s;
        if (shown.due (s)) repaint();
    }
    void paint (Graphics& g) override
    {
        const auto s = cur; shown.painted (s);
        const auto frame = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (kInk.withAlpha (0.45f)); g.fillRoundedRectangle (frame, 3.0f);
        std::vector<Point<float>> box { frame.getTopLeft(), frame.getTopRight(), frame.getBottomRight(), frame.getBottomLeft(), frame.getTopLeft() };
        pencilLine (g, box, kPaper.withAlpha (0.85f), 1.1f, 5.0f);
        // Top limiter indicator dot
        const Colour limCol = s.lim ? Colour (0xffff6a55) : kPaper.withAlpha (0.25f);
        g.setColour (limCol); g.fillEllipse (frame.getCentreX() - 2.0f, frame.getY() + 2.5f, 4.0f, 4.0f);
        const int top = 9, bottom = getHeight() - 3, trackH = jmax (1, bottom - top);
        const int px6 = toPx (0.501187f, trackH); // -6 dB
        auto drawBar = [&] (int x, int h, int hold, bool clip)
        {
            const float bw = 5.0f;
            g.setColour (kPaper.withAlpha (0.12f)); g.fillRect ((float) x, (float) top, bw, (float) trackH);
            if (h > 0)
            {
                const int loH = jmin (h, px6);
                if (loH > 0) { g.setColour (kPaper.withAlpha (0.88f)); g.fillRect ((float) x, (float) (bottom - loH), bw, (float) loH); }
                if (h > px6)
                {
                    const int hiH = h - px6;
                    g.setColour ((clip || s.lim) ? Colour (0xffff6a55) : kAmber);
                    g.fillRect ((float) x, (float) (bottom - h), bw, (float) hiH);
                }
                if (clip || s.lim)
                {
                    const int capH = jmin (h, 3);
                    g.setColour (Colour (0xffff6a55)); g.fillRect ((float) x, (float) (bottom - h), bw, (float) capH);
                }
            }
            if (hold > 0)
            {
                g.setColour ((clip || s.lim) ? Colour (0xffff6a55) : kAmber);
                g.fillRect ((float) x, (float) (bottom - hold), bw, 1.5f);
            }
        };
        drawBar (3, s.l, s.hl, s.clipL);
        drawBar (10, s.r, s.hr, s.clipR);
    }
    WTSynthProcessor& proc; const Assets& assets;
    float envL = 0.0f, envR = 0.0f, holdL = 0.0f, holdR = 0.0f;
    int holdCntL = 0, holdCntR = 0, limTicks = 0;
    State cur {}; Drawn<State> shown;
};

// "Zurück" above "Wieder", on every page. Faint while there is nothing to take back or bring again.
struct HistoryButtons final : Component, Live
{
    HistoryButtons (WTSynthProcessor& p, const Assets& a) : proc (p),
        back (a, [] { return u8 ("Zur\xc3\xbc" "ck"); }, [this] { proc.undo(); proc.soundMessage = {}; }),
        again (a, [] { return String ("Wieder"); }, [this] { proc.redo(); proc.soundMessage = {}; })
    {
        int y = 0;
        for (auto* b : { &back, &again }) { b->row = true; b->fontHeight = 16.0f; addAndMakeVisible (*b); b->setBounds (0, y, kW, 22); y += 22; }
        back.setComponentID ("undo"); again.setComponentID ("redo"); look();
    }
    static constexpr int kW = 80, kH = 44;
    void look() override { back.setAlpha (proc.undoDepth() > 0 ? 1.0f : 0.65f); again.setAlpha (proc.redoDepth() > 0 ? 1.0f : 0.65f); }
    void paint (Graphics&) override {}
    WTSynthProcessor& proc; PencilButton back, again;
};

// A and B next to the history: two states to compare. The row below copies the one that sounds onto the other.
struct AbButtons final : Component, Live
{
    AbButtons (WTSynthProcessor& p, const Assets& a) : proc (p), assets (a) { setComponentID ("abSwitch"); }
    static constexpr int kW = 44, kH = 44;
    void paint (Graphics& g) override
    {
        const int side = proc.abSide(); shown.painted (side);
        auto button = [&] (Rectangle<int> at, const String& t, bool on, float seed)
        {
            const auto r = at.toFloat().reduced (2.0f);
            g.setColour (on ? kAmber : Colours::black.withAlpha (0.28f)); g.fillRoundedRectangle (r, 4.0f);
            std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() };
            pencilLine (g, box, on ? kInk : kPaper, 1.3f, seed);
            g.setFont (handFont (assets, 16.0f)); g.setColour (on ? kInk : kPaper); g.drawText (t, at, Justification::centred, false);
        };
        button ({ 0, 0, kW / 2, kH / 2 }, "A", side == 0, 3.0f); button ({ kW / 2, 0, kW / 2, kH / 2 }, "B", side == 1, 7.0f);
        button ({ 0, kH / 2, kW, kH / 2 }, u8 (side == 0 ? "A\xe2\x86\x92" "B" : "B\xe2\x86\x92" "A"), false, 11.0f);
    }
    void look() override { if (shown.due (proc.abSide())) repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        if (e.y >= kH / 2) proc.abCopy(); else proc.abSwitch (e.x < kW / 2 ? 0 : 1);
        proc.soundMessage = {}; repaint();
    }
    WTSynthProcessor& proc; const Assets& assets; Drawn<int> shown;
};

// Start/Stop of the generator (parameter gen_on): play / stop picture from the browser tool.
struct PlayButton final : ParamWidget
{
    using ParamWidget::ParamWidget;
    void paint (Graphics& g) override
    {
        const bool on = norm > 0.5f;
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (on ? assets.stop : assets.play, Rectangle<float> (0.0f, 0.0f, 56.0f, (float) getHeight()), RectanglePlacement::centred);
        g.setFont (handFont (assets, 24.0f)); g.setColour (kInk);
        g.drawText (on ? "Stopp" : "Start", Rectangle<int> (60, 0, getWidth() - 60, getHeight()), Justification::centredLeft, false);
    }
    void mouseDown (const MouseEvent&) override { attachment->setValueAsCompleteGesture (norm > 0.5f ? 0.0f : 1.0f); }
};

// Seed field: shows "caption number"; click = new random seed (1..9999), wheel = +-1. Only the melody changes, never the sound.
struct SeedBox final : ParamWidget
{
    SeedBox (RangedAudioParameter& p, const Assets& a, String cap) : ParamWidget (p, a), caption (std::move (cap)) {}
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (3.0f);
        std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() };
        pencilLine (g, box, kInk, 1.4f, 6.0f);
        const float d = 12.0f, cx = (float) getWidth() - 22.0f, cy = (float) getHeight() * 0.5f;   // small die
        g.setColour (kInk); g.drawRoundedRectangle (cx - d * 0.5f, cy - d * 0.5f, d, d, 2.0f, 1.2f);
        for (auto o : { Point<float> (-3, -3), Point<float> (3, 3), Point<float> (0, 0) }) g.fillEllipse (cx + o.x - 1.2f, cy + o.y - 1.2f, 2.4f, 2.4f);
        g.setFont (handFont (assets, 20.0f));
        g.drawText (caption + "  " + String (roundToInt (param.convertFrom0to1 (norm))), getLocalBounds().reduced (10, 0).withTrimmedRight (26), Justification::centredLeft, false);
    }
    void mouseDown (const MouseEvent&) override { setIntParam (param, (float) (1 + rng.nextInt (9999))); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        const int v = roundToInt (param.convertFrom0to1 (norm)) + (w.deltaY > 0 ? 1 : -1);
        setIntParam (param, (float) jlimit (1, 9999, v));
    }
    String caption; Random rng;
};

#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic pop
#endif
