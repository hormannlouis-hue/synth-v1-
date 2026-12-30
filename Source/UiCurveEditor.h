// The canvas of one drawn curve (included by PluginEditor.cpp outside its namespace, after DrawnValues and MultiParam).
// Points are parameters of the plugin; what modulates a single point is kept beside them in the project (WTSynthProcessor::PointBinding), not in the matrix.
// Dragging a source chip onto a point fans out X, Y and "Kurve"; a bound point shows a double ring, and its depth whiskers while selected or under the mouse.

struct CurveEditor final : Component, MultiParam, Live
{
    using Binding = WTSynthProcessor::PointBinding;
    static constexpr int kNx = wts::kCurvePoints - 2, kY = kNx, kB = kNx + wts::kCurvePoints, kN = WTSynthProcessor::kCurveData;      // places in `data`
    static constexpr float kHit = 12.0f, kMargin = 16.0f, kFanOut = 40.0f;      // a point is grabbed within a 24 x 24 box
    static constexpr int kGridX = 16, kGridY = 8;                               // what a dragged point catches on (Alt: not)
    static const char* axisName (int a) { return a == wts::moves::paX ? "X" : a == wts::moves::paY ? "Y" : "Kurve"; }

    CurveEditor (WTSynthProcessor& p, const Assets& a, MoveView& v, int index) : proc (p), assets (a), view (v), c (index), pop (*this)
    {
        for (int i = 0; i < WTSynthProcessor::kCurveData; ++i) data.prm.push_back (p.apvts.getParameter (WTSynthProcessor::moveDataId (c * WTSynthProcessor::kCurveData + i)));
        data.prm.push_back (p.apvts.getParameter ("curve" + String (c + 1) + "_n"));
        addChildComponent (pop); setWantsKeyboardFocus (false);
    }
    ~CurveEditor() override { hold = nullptr; }
    StringArray paramIds() const override { StringArray ids; for (int i = 0; i < kN; ++i) ids.add (WTSynthProcessor::moveDataId (c * WTSynthProcessor::kCurveData + i)); return ids; }

    // ------------------------------------------------ the curve and its bindings
    wts::CurveShape shape() const
    {
        wts::CurveShape s; s.n = roundToInt (data.get (kN));
        for (int i = 0; i < kNx; ++i) s.x[1 + i] = data.get (i);
        for (int i = 0; i < wts::kCurvePoints; ++i) s.y[i] = data.get (kY + i);
        for (int i = 0; i < wts::kCurvePoints - 1; ++i) s.bend[i] = data.get (kB + i);
        return s;
    }
    void store (const wts::CurveShape& s)
    {
        const int n = s.count(); data.set (kN, (float) n);
        for (int i = 0; i < n; ++i) { if (i > 0 && i < n - 1) data.set (i - 1, s.x[i]); data.set (kY + i, s.y[i]); if (i < n - 1) data.set (kB + i, s.bend[i]); }
    }
    const Binding& binding (int point) const { return proc.pointBinding (c, point); }
    bool allows (int point, int axis, int n) const { return point >= 0 && point < n && (axis != wts::moves::paX || (point > 0 && point < n - 1)) && (axis != wts::moves::paBend || point < n - 1); }      // the ends only move up and down, the last one starts no piece
    bool bipolar (int source) const { if (source >= wts::kOldModSources) return wts::kBipolar[source]; float a, b; view.range (source, a, b); return a < 0.0f; }
    static float reachOf (int axis) { return axis == wts::moves::paX ? wts::moves::kPointX : axis == wts::moves::paY ? wts::moves::kPointY : wts::moves::kPointBend; }

    // ------------------------------------------------ places
    float X (float x) const { return kMargin + x * ((float) getWidth() - 2.0f * kMargin); }
    float Y (float y) const { return (float) getHeight() * 0.5f - y * ((float) getHeight() * 0.5f - kMargin); }
    float toX (float px) const { return jlimit (0.0f, 1.0f, (px - kMargin) / ((float) getWidth() - 2.0f * kMargin)); }
    float toY (float py) const { return jlimit (-1.0f, 1.0f, ((float) getHeight() * 0.5f - py) / ((float) getHeight() * 0.5f - kMargin)); }
    Point<float> at (const wts::CurveShape& s, int i) const { return { X (s.xAt (i)), Y (s.y[i]) }; }
    int pointAt (Point<float> m) const
    {
        const auto s = shape(); int best = -1; float d = 1.0e9f;
        for (int i = 0; i < s.count(); ++i) { const auto q = at (s, i); if (std::abs (m.x - q.x) > kHit || std::abs (m.y - q.y) > kHit) continue; const float e = m.getDistanceFrom (q); if (e < d) { d = e; best = i; } }
        return best;
    }
    int pieceAt (float px) const { const auto s = shape(); const float x = toX (px); for (int i = 0; i < s.count() - 1; ++i) if (x < s.xAt (i + 1)) return i; return s.count() - 2; }
    bool onLine (Point<float> m) const { const auto s = shape(); return std::abs (m.y - Y (s.at (toX (m.x)))) <= 9.0f; }
    // Above, right and below; at an edge a place moves to the free side of the point.
    Rectangle<float> pill (int axis, Point<float> node) const      // the three places around a point that a chip can be dropped on
    {
        const float w = axis == wts::moves::paBend ? 52.0f : 30.0f, far = kFanOut + 14.0f;
        const float side = node.x > (float) getWidth() - far - 16.0f ? -1.0f : 1.0f, other = node.x < far + 16.0f ? 1.0f : -side;
        Point<float> to;
        if (axis == wts::moves::paX) to = { side * kFanOut, 0.0f };
        else if (axis == wts::moves::paY) to = node.y < far ? Point<float> (other * kFanOut, 0.0f) : Point<float> (0.0f, -kFanOut);
        else to = node.y > (float) getHeight() - far ? Point<float> (other * kFanOut, 0.0f) : Point<float> (0.0f, kFanOut);
        return Rectangle<float> (w, 24.0f).withCentre (node + to).constrainedWithin (getLocalBounds().toFloat().reduced (2.0f));
    }
    int pillAt (Point<float> m, int point) const
    {
        const auto s = shape(); if (point < 0 || point >= s.count()) return -1;
        for (int a = 0; a < 3; ++a) if (allows (point, a, s.count()) && pill (a, at (s, point)).expanded (3.0f).contains (m)) return a;
        return -1;
    }
    // where a dragged chip is, in this component's coordinates (the drag runs in the coordinates of the page "content")
    Point<float> dragHere() const
    {
        Point<int> o; for (const Component* p = this; p != nullptr && p->getComponentID() != "content"; p = p->getParentComponent()) o += p->getPosition();
        return (view.dragAt - o).toFloat();
    }
    int fanNow() const      // the point whose places are fanned out: under the chip, kept while the chip is near it
    {
        if (view.dragged <= 0) return pending > 0 ? fan : -1;
        const auto m = dragHere(); const auto s = shape();
        if (fan >= 0 && fan < s.count() && m.getDistanceFrom (at (s, fan)) <= kFanOut + 28.0f) return fan;
        return pointAt (m);
    }

    // A chip lands. True: it was for this canvas.
    bool drop (Point<int> local, int source)
    {
        if (! getLocalBounds().contains (local)) return false;
        const auto m = local.toFloat(); const int node = fan >= 0 && pillAt (m, fan) >= 0 ? fan : pointAt (m);
        if (node < 0) { proc.soundMessage = {}; view.say (u8 ("Auf einen Punkt ziehen"), view.dragAt); fan = -1; repaint(); return true; }
        const int axis = pillAt (m, node);
        fan = node; selected = node;
        if (axis >= 0) bind (node, axis, source); else { pending = source; }      // let go on the point itself: the places stay open for a click
        repaint(); return true;
    }
    void bind (int point, int axis, int source)
    {
        pending = 0; fan = -1;
        if (! allows (point, axis, shape().count())) return;
        const float depth = binding (point).bound (axis) ? binding (point).depthOf (axis) : 0.3f;
        if (! proc.bindPoint (c, point, axis, source, depth)) { view.alert (u8 ("Alle 32 Punkt-Verbindungen sind belegt")); return; }
        selected = point; openPopover (point, axis);
    }
    void openPopover (int point, int axis)
    {
        const auto s = shape(); const auto node = at (s, point);
        pop.point = point; pop.axis = axis;
        const int y = node.y + 24.0f + (float) Popover::kH <= (float) getHeight() ? (int) node.y + 24 : (int) node.y - 24 - Popover::kH;
        pop.setBounds (jlimit (4, getWidth() - Popover::kW - 4, (int) node.x - Popover::kW / 2), jlimit (4, getHeight() - Popover::kH - 4, y), Popover::kW, Popover::kH);
        pop.setVisible (true); pop.toFront (false); repaint();
    }
    void closePopover() { pop.setVisible (false); pop.point = -1; }

    // ------------------------------------------------ what moves while a note sounds
    struct Live_ { wts::CurveShape shape; bool moves = false; bool held[wts::kCurvePoints] {}; };      // held: a point whose x is stopped by a neighbour
    Live_ liveNow() const
    {
        Live_ l; l.shape = shape(); if (! proc.uiSounding.load (std::memory_order_relaxed)) return l;
        wts::moves::PointShift shift; int k = 0; float asked[wts::kCurvePoints] {};
        for (int cur = 0; cur < 2; ++cur) for (int i = 0; i < wts::kCurvePoints; ++i) for (int a = 0; a < 3; ++a)      // the order of the engine's list
        {
            const auto& b = proc.pointBinding (cur, i); if (! b.bound (a) || k >= wts::moves::kMaxPointMods) continue;
            const float v = std::round (proc.uiPointMods[k++].load (std::memory_order_relaxed) * 200.0f) / 200.0f;
            if (cur != c || v == 0.0f) continue;
            const float d = reachOf (a) * v; l.moves = true;
            if (a == wts::moves::paX) shift.x[i] += d; else if (a == wts::moves::paY) shift.y[i] += d; else shift.bend[i] += d;
        }
        if (! l.moves) return l;
        const auto s = l.shape; l.shape = wts::moves::shifted (s, shift);
        for (int i = 1; i < s.count() - 1; ++i) { asked[i] = jlimit (0.0f, 1.0f, s.xAt (i) + shift.x[i]); l.held[i] = std::abs (l.shape.x[i] - asked[i]) > 1.0e-4f; }
        return l;
    }

    // ------------------------------------------------ painting
    std::vector<float> values() const                                  // everything that paint() reads
    {
        std::vector<float> now; for (int i = 0; i <= kN; ++i) now.push_back (data.get (i));
        const String id ("curve" + String (c + 1)); for (const char* end : { "_loop", "_mode", "_pt" }) now.push_back (proc.apvts.getRawParameterValue (id + end)->load()); now.push_back (matrixMoves() ? 1.0f : 0.0f);
        for (int i = 0; i < wts::kCurvePoints; ++i) { const auto& b = binding (i); for (int a = 0; a < 3; ++a) { now.push_back ((float) b.src[(size_t) a]); now.push_back ((float) b.depth[(size_t) a]); } }
        const auto l = liveNow(); now.push_back (l.moves ? 1.0f : 0.0f);
        if (l.moves) for (int i = 0; i < l.shape.count(); ++i) { now.push_back (l.shape.x[i]); now.push_back (l.shape.y[i]); now.push_back (l.shape.bend[i]); now.push_back (l.held[i] ? 1.0f : 0.0f); }
        const int f = fanNow(); for (int v : { held, selected, over, f, pending, pop.isVisible() ? pop.point : -1, view.dragged }) now.push_back ((float) v);
        if (view.dragged > 0) { const auto m = dragHere(); now.push_back ((float) pillAt (m, f)); }
        return now;
    }
    void look() override
    {
        if (view.dragged > 0) fan = fanNow();
        if (selected >= shape().count()) selected = -1;
        if (pop.isVisible() && (pop.point >= shape().count() || ! binding (pop.point).bound (pop.axis))) closePopover();
        if (pop.isVisible()) pop.look();
        if (shown.due (values())) repaint();
    }
    void paint (Graphics& g) override
    {
        if (view.dragged > 0) fan = fanNow();
        shown.painted (values()); const float w = (float) getWidth(), h = (float) getHeight(); const auto s = shape(); const auto live = liveNow();
        g.setColour (kInk.withAlpha (0.86f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        pencilLine (g, { { 4, 4 }, { w - 4, 4 }, { w - 4, h - 4 }, { 4, h - 4 }, { 4, 4 } }, kPaper.withAlpha (0.45f), 1.1f, 5.0f);
        for (int q = 1; q < kGridX; ++q) pencilLine (g, { { X ((float) q / kGridX), 12.0f }, { X ((float) q / kGridX), h - 12.0f } }, kPaper.withAlpha (q == kGridX / 2 ? 0.3f : q % 4 == 0 ? 0.2f : 0.07f), 0.8f, 2.0f + (float) q);
        for (int q = 1; q < kGridY; ++q) if (q != kGridY / 2) pencilLine (g, { { 12.0f, Y (-1.0f + 2.0f * (float) q / kGridY) }, { w - 12.0f, Y (-1.0f + 2.0f * (float) q / kGridY) } }, kPaper.withAlpha (0.07f), 0.8f, 20.0f + (float) q);
        pencilLine (g, { { X (0), Y (0) }, { X (1), Y (0) } }, kPaper.withAlpha (0.3f), 0.8f, 7.0f);
        const String id ("curve" + String (c + 1)); const float loop = proc.apvts.getRawParameterValue (id + "_loop")->load();
        if ((int) proc.apvts.getRawParameterValue (id + "_mode")->load() == 1 && loop > 0.0f)
        {
            pencilLine (g, { { X (loop), 10.0f }, { X (loop), h - 10.0f } }, kAmber.withAlpha (0.8f), 1.4f, 3.0f);
            g.setFont (handFont (assets, 14.0f)); g.setColour (kAmber); g.drawText ("Schleife", roundToInt (X (loop)) + (loop > 0.75f ? -60 : 4), 8, 56, 16, loop > 0.75f ? Justification::centredRight : Justification::centredLeft);
        }
        auto trace = [this] (const wts::CurveShape& of) { std::vector<Point<float>> pts; for (int i = 0; i <= 400; ++i) { const float x = (float) i / 400.0f; pts.push_back ({ X (x), Y (of.at (x)) }); } return pts; };
        if (live.moves) { pencilLine (g, trace (s), kPaper.withAlpha (0.45f), 1.4f, 11.0f + (float) c); pencilLine (g, trace (live.shape), kAmber, 2.4f, 31.0f + (float) c); }
        else pencilLine (g, trace (s), kAmber, 2.2f, 11.0f + (float) c);
        const bool matrix = matrixMoves(); const int own = roundToInt (proc.apvts.getRawParameterValue (id + "_pt")->load()) - 1;
        for (int i = 0; i < s.count(); ++i)
        {
            const auto q = at (s, i); const auto& b = binding (i); const bool focus = i == selected || i == over || i == held;
            if (b.any() && focus && view.dragged <= 0 && pending <= 0) whiskers (g, s, i);      // not under the fan
            const float r = i == held ? 7.0f : 5.0f;
            if (b.any())
            {
                g.setColour (kAmber); g.drawEllipse (q.x - 9, q.y - 9, 18, 18, 1.2f); g.drawEllipse (q.x - 12, q.y - 12, 24, 24, 1.0f);
                if (live.moves) { g.setColour (kInk); g.drawEllipse (q.x - r, q.y - r, 2 * r, 2 * r, 3.0f); g.setColour (kPaper); g.drawEllipse (q.x - r, q.y - r, 2 * r, 2 * r, 1.2f); }      // hollow anchor: the point itself stays where it was drawn, and can be grabbed
                else { g.setColour (kPaper); g.fillEllipse (q.x - r, q.y - r, 2 * r, 2 * r); g.setColour (kInk); g.drawEllipse (q.x - r, q.y - r, 2 * r, 2 * r, 1.2f); }
            }
            else { g.setColour (kPaper); g.fillEllipse (q.x - r, q.y - r, 2 * r, 2 * r); g.setColour (kInk); g.drawEllipse (q.x - r, q.y - r, 2 * r, 2 * r, 1.2f); }
            if (matrix && i == own) { g.setColour (kPaper); g.drawEllipse (q.x - 15, q.y - 15, 30, 30, 1.0f); }
            if (live.moves)
            {
                const Point<float> l (X (live.shape.x[i]), Y (live.shape.y[i]));
                if (l.getDistanceFrom (q) > 1.0f) { g.setColour (kAmber); g.fillEllipse (l.x - 3.5f, l.y - 3.5f, 7.0f, 7.0f); }
                if (live.held[i])      // the neighbour stops it: a hard bracket
                {
                    g.setColour (Colour (0xffff7a5c));
                    for (int side : { -1, 1 }) { const float x = l.x + (float) side * 8.0f; g.drawLine (x, l.y - 9.0f, x, l.y + 9.0f, 2.2f); g.drawLine (x, l.y - 9.0f, x - (float) side * 4.0f, l.y - 9.0f, 2.2f); g.drawLine (x, l.y + 9.0f, x - (float) side * 4.0f, l.y + 9.0f, 2.2f); }
                }
            }
        }
        fanPaint (g, s);
    }
    Point<float> capAt (const wts::CurveShape& s, int point, int axis, float depth) const      // the end of a whisker; X and Y only
    {
        const auto q = at (s, point);
        if (axis == wts::moves::paX) return { jlimit (4.0f, (float) getWidth() - 4.0f, q.x + depth * wts::moves::kPointX * ((float) getWidth() - 2.0f * kMargin)), q.y };      // inside the canvas
        return { q.x, jlimit (4.0f, (float) getHeight() - 4.0f, q.y - depth * wts::moves::kPointY * ((float) getHeight() * 0.5f - kMargin)) };
    }
    void whiskers (Graphics& g, const wts::CurveShape& s, int i) const
    {
        const auto& b = binding (i); const auto q = at (s, i); String tags;
        for (int a = 0; a < 3; ++a) if (b.bound (a))
        {
            tags << (tags.isEmpty() ? "" : "  ") << axisName (a) << " " << view.sourceName (b.src[(size_t) a]);
            if (a == wts::moves::paBend) continue;
            const auto end = capAt (s, i, a, b.depthOf (a)); const auto both = bipolar (b.src[(size_t) a]) ? Point<float> (2.0f * q.x - end.x, 2.0f * q.y - end.y) : q;
            g.setColour (kAmber); g.drawLine (both.x, both.y, end.x, end.y, 1.6f); g.fillEllipse (end.x - 5.0f, end.y - 5.0f, 10.0f, 10.0f); g.setColour (kInk); g.drawEllipse (end.x - 5.0f, end.y - 5.0f, 10.0f, 10.0f, 1.2f);
            if (both != q) { g.setColour (kAmber); g.drawLine (both.x - (a == 1 ? 4.0f : 0.0f), both.y - (a == 0 ? 4.0f : 0.0f), both.x + (a == 1 ? 4.0f : 0.0f), both.y + (a == 0 ? 4.0f : 0.0f), 1.6f); }
        }
        const auto f = handFont (assets, 14.0f); const float tw = GlyphArrangement::getStringWidth (f, tags) + 12.0f;
        const Rectangle<float> box (jlimit (4.0f, (float) getWidth() - tw - 4.0f, q.x - tw * 0.5f), q.y > 44.0f ? q.y - 34.0f : q.y + 18.0f, tw, 17.0f);
        g.setColour (kInk); g.fillRoundedRectangle (box, 5.0f); g.setColour (kAmber); g.drawRoundedRectangle (box, 5.0f, 1.0f); g.setFont (f); g.drawText (tags, box, Justification::centred, false);
    }
    void fanPaint (Graphics& g, const wts::CurveShape& s) const
    {
        const int f = fanNow(); if (f < 0 || f >= s.count()) return;
        const auto node = at (s, f); const int under = view.dragged > 0 ? pillAt (dragHere(), f) : -1;
        for (int a = 0; a < 3; ++a) if (allows (f, a, s.count()))
        {
            const auto r = pill (a, node);
            g.setColour (a == under ? kAmber : kInk); g.fillRoundedRectangle (r, 8.0f); g.setColour (kAmber); g.drawRoundedRectangle (r, 8.0f, 1.6f);
            g.setFont (handFont (assets, 16.0f)); g.setColour (a == under ? kInk : kPaper); g.drawText (axisName (a), r, Justification::centred, false);
        }
    }
    bool matrixMoves() const { for (int m = wts::kOldModSlots + 1; m <= wts::kNumModSlots; ++m) { const int t = (int) proc.apvts.getRawParameterValue ("m" + String (m) + "_dst")->load() - wts::ptCurve1X - 2 * c; if (t == 0 || t == 1) return true; } return false; }      // something is connected with the moving point

    // ------------------------------------------------ the mouse
    int capAtMouse (Point<float> m) const      // the axis whose whisker end of the selected point is here
    {
        const auto s = shape(); const int i = selected; if (i < 0 || i >= s.count()) return -1;
        const auto& b = binding (i); for (int a = 0; a < 2; ++a) if (b.bound (a) && m.getDistanceFrom (capAt (s, i, a, b.depthOf (a))) <= 9.0f) return a;
        return -1;
    }
    void mouseDown (const MouseEvent& e) override
    {
        if (pending > 0)
        {
            const int axis = pillAt (e.position, fan), source = pending; if (axis >= 0) { bind (fan, axis, source); return; }
            pending = 0; fan = -1; repaint(); return;
        }
        closePopover();
        if (e.mods.isRightButtonDown())
        {
            const int i = pointAt (e.position); if (i < 0) return; selected = i;
            for (int a = 0; a < 3; ++a) if (binding (i).bound (a)) { openPopover (i, a); return; }
            view.say (u8 ("Eine Quelle aus der Leiste auf den Punkt ziehen"), view.dragAt); repaint(); return;
        }
        cap = capAtMouse (e.position);
        if (cap >= 0) { hold = proc.beginEdit(); repaint(); return; }
        held = pointAt (e.position); piece = held < 0 ? pieceAt (e.position.x) : -1; if (held >= 0) selected = held; else selected = -1;
        if (held >= 0) { const auto s = shape(); grabbed = { s.xAt (held), s.y[held] }; grabAt = e.position; }
        if (piece >= 0) bend0 = shape().bend[piece];
        repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        const auto s = shape();
        if (cap >= 0)
        {
            const auto q = at (s, selected); const float px = cap == 0 ? (e.position.x - q.x) / (wts::moves::kPointX * ((float) getWidth() - 2.0f * kMargin)) : (q.y - e.position.y) / (wts::moves::kPointY * ((float) getHeight() * 0.5f - kMargin));
            proc.bindPoint (c, selected, cap, binding (selected).src[(size_t) cap], jlimit (-1.0f, 1.0f, px)); repaint(); return;
        }
        if (held >= 0)
        {
            const float fine = e.mods.isShiftDown() ? 0.125f : 1.0f;
            const auto to = e.position - grabAt;
            float x = grabbed.x + fine * to.x / ((float) getWidth() - 2.0f * kMargin), y = grabbed.y - fine * to.y / ((float) getHeight() * 0.5f - kMargin);
            if (! e.mods.isAltDown() && ! e.mods.isShiftDown())      // catches on the grid within 5 pixels
            {
                const float gx = std::round (x * kGridX) / kGridX, gy = std::round (y * kGridY / 2.0f) * 2.0f / kGridY;
                if (std::abs (X (gx) - X (x)) < 5.0f) x = gx; if (std::abs (Y (gy) - Y (y)) < 5.0f) y = gy;
            }
            if (held > 0 && held < s.count() - 1) data.set (held - 1, jlimit (s.xAt (held - 1), s.xAt (held + 1), x));
            data.set (kY + held, jlimit (-1.0f, 1.0f, y));
        }
        else if (piece >= 0) data.set (kB + piece, jlimit (-1.0f, 1.0f, bend0 + (s.y[piece + 1] >= s.y[piece] ? 1.0f : -1.0f) * (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 720.0f : 90.0f)));      // pull the line down: it bends down
        repaint();
    }
    void mouseUp (const MouseEvent&) override { data.done(); hold = nullptr; held = -1; piece = -1; cap = -1; repaint(); }
    void mouseMove (const MouseEvent& e) override { const int i = pointAt (e.position); if (i != over) { over = i; repaint(); } }
    void mouseExit (const MouseEvent&) override { if (over != -1) { over = -1; repaint(); } }
    void mouseDoubleClick (const MouseEvent& e) override       // on a point: remove it, on a bent piece: straight again, elsewhere: a new point
    {
        closePopover(); pending = 0; fan = -1;
        auto s = shape(); const int n = s.count(), where = pointAt (e.position);
        if (where > 0 && where < n - 1)
        {
            const auto one = proc.beginEdit();
            for (int i = where; i < n - 1; ++i) { s.x[i] = s.x[i + 1]; s.y[i] = s.y[i + 1]; s.bend[i] = s.bend[jmin (i + 1, wts::kCurvePoints - 1)]; }
            s.n = n - 1; store (s); proc.pointRemoved (c, where); data.done(); selected = -1;
        }
        else if (where < 0)
        {
            const int i = pieceAt (e.position.x);
            if (onLine (e.position) && std::abs (s.bend[i]) > 1.0e-3f) { data.set (kB + i, 0.0f); data.done(); }
            else if (n < wts::kCurvePoints)
            {
                const auto one = proc.beginEdit();
                for (int k = n; k > i + 1; --k) { s.x[k] = k == n ? 1.0f : s.x[k - 1]; s.y[k] = s.y[k - 1]; s.bend[k] = s.bend[k - 1]; }
                s.x[i + 1] = toX (e.position.x); s.y[i + 1] = toY (e.position.y); s.bend[i + 1] = 0.0f; s.bend[i] = 0.0f; s.n = n + 1;
                store (s); proc.pointInserted (c, i + 1); data.done(); selected = i + 1;
            }
            else return;
        }
        else return;
        held = -1; repaint();
    }

    // ------------------------------------------------ depth, polarity, delete: right beside the point
    struct Popover final : Component
    {
        static constexpr int kW = 212, kH = 56;
        explicit Popover (CurveEditor& o) : owner (o) {}
        Rectangle<int> track() const { return { 10, 30, 130, 18 }; }
        Rectangle<int> sign() const { return { 148, 27, 24, 24 }; }
        Rectangle<int> trash() const { return { 180, 27, 24, 24 }; }
        Rectangle<int> next() const { return { kW - 92, 4, 84, 20 }; }
        void look() { const auto now = state(); if (shown.due (now)) repaint(); }
        std::vector<int> state() const { const auto& b = owner.binding (point); return { point, axis, b.src[(size_t) axis], b.depth[(size_t) axis], (int) b.id }; }
        void paint (Graphics& g) override
        {
            if (point < 0) return; shown.painted (state()); const auto& b = owner.binding (point);
            const auto box = getLocalBounds().toFloat().reduced (1.0f); g.setColour (kInk); g.fillRoundedRectangle (box, 7.0f); g.setColour (kAmber); g.drawRoundedRectangle (box, 7.0f, 1.3f);
            g.setFont (handFont (owner.assets, 16.0f)); g.setColour (kPaper);
            const float d = b.depthOf (axis);
            g.drawFittedText ("Punkt " + String (point + 1) + " " + axisName (axis) + ": " + owner.view.sourceName (b.src[(size_t) axis]) + " " + (d >= 0.0f ? "+" : "") + String (d, 2), { 10, 4, kW - 20, 20 }, Justification::centredLeft, 1, 0.7f);
            const auto t = track().toFloat(); g.setColour (kPaper.withAlpha (0.3f)); g.fillRoundedRectangle (t.getX(), t.getCentreY() - 2.0f, t.getWidth(), 4.0f, 2.0f);
            g.setColour (kAmber); const float mid = t.getCentreX(), x = mid + 0.5f * t.getWidth() * d; g.fillRect (jmin (mid, x), t.getCentreY() - 2.0f, std::abs (x - mid), 4.0f); g.fillEllipse (x - 6.0f, t.getCentreY() - 6.0f, 12.0f, 12.0f);
            for (auto [r, text] : { std::pair { sign(), u8 ("\xc2\xb1") }, std::pair { trash(), u8 ("\xc3\x97") } }) { g.setColour (kPaper); g.drawRoundedRectangle (r.toFloat(), 5.0f, 1.2f); g.setFont (handFont (owner.assets, 18.0f)); g.drawText (text, r, Justification::centred, false); }
        }
        void set (float depth) { const auto& b = owner.binding (point); owner.proc.bindPoint (owner.c, point, axis, b.src[(size_t) axis], depth); repaint(); owner.repaint(); }
        void fromX (int x) { set (jlimit (-1.0f, 1.0f, 2.0f * (float) (x - track().getCentreX()) / (float) track().getWidth())); }
        void mouseDown (const MouseEvent& e) override
        {
            if (point < 0) return; const auto& b = owner.binding (point);
            if (trash().contains (e.getPosition())) { owner.proc.unbindPoint (owner.c, point, axis); owner.closePopover(); owner.repaint(); return; }
            if (sign().contains (e.getPosition())) { set (-b.depthOf (axis)); return; }
            if (e.y >= track().getY() - 4 && e.x <= track().getRight() + 4) { sliding = true; hold = owner.proc.beginEdit(); fromX (e.x); return; }
            for (int k = 1; k < 3; ++k) { const int a = (axis + k) % 3; if (e.y < 26 && owner.binding (point).bound (a)) { owner.openPopover (point, a); return; } }      // the title: the next axis of this point
        }
        void mouseDrag (const MouseEvent& e) override { if (sliding) fromX (e.x); }
        void mouseUp (const MouseEvent&) override { sliding = false; hold = nullptr; }
        void mouseDoubleClick (const MouseEvent& e) override { if (point >= 0 && track().expanded (0, 4).contains (e.getPosition())) set (0.0f); }
        CurveEditor& owner; int point = -1, axis = 0; bool sliding = false; std::shared_ptr<void> hold; Drawn<std::vector<int>> shown;
    };

    WTSynthProcessor& proc; const Assets& assets; MoveView& view; int c; DrawnValues data; int held = -1, piece = -1, selected = -1, over = -1, fan = -1, pending = 0, cap = -1;
    float bend0 = 0.0f; Point<float> grabbed, grabAt; std::shared_ptr<void> hold; Drawn<std::vector<float>> shown; Popover pop;
};
