// The page "Morph-Filter" of the filter kind "Pol/Nullstelle" (included by PluginEditor.cpp outside its namespace, after UiRoutingView.h).
// Left the curve with the two points of the corner being edited, below it that corner's five values. Right the square between the four corners
// (x = Var, y = Y of the filter shown) and what can be done with a corner. All of it sets parameters only.

// The classes below keep external linkage, like the other pages. In a header GCC would warn that they build on types of the
// anonymous namespace; this header has one includer, so the warning does not apply.
#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif

namespace morph
{
inline const char* letter (int c) { static const char* const n[] { "A", "B", "C", "D" }; return n[c & 3]; }

// What the parts of the page share: which corner is edited, which filter is shown, and how values are written
struct Shared
{
    Shared (WTSynthProcessor& p, MoveView& m) : proc (p), moves (m) {}
    RangedAudioParameter& prm (const String& id) const { return *proc.apvts.getParameter (id); }
    float v (const String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    float corner (int c, int q) const { return v (wts::kPzParams[c * wts::kNumPzValues + q].id); }
    RangedAudioParameter& param (int c, int q) const { return prm (wts::kPzParams[c * wts::kNumPzValues + q].id); }
    String own (const char* one, const char* two) const { return slot == 0 ? one : two; }
    // As it sounds: with what the matrix adds while a note is held
    float live (const String& id, int target) const
    {
        const float plain = v (id); if (! proc.uiSounding.load (std::memory_order_relaxed)) return plain;
        const auto range = prm (id).getNormalisableRange(); return jlimit (range.start, range.end, MoveView::moved (target, plain, proc.uiMoves[target].load (std::memory_order_relaxed)));
    }
    int xTarget() const { return slot == 0 ? wts::htF1Var : wts::htF2Var; }
    int yTarget() const { return slot == 0 ? wts::ctF1Y : wts::ctF2Y; }
    float cutoff (bool heard) const { const String id (own ("cutoff", "f2_cutoff")); return heard ? live (id, slot == 0 ? 7 : 14) : v (id); }
    float resonance (bool heard) const { const String id (own ("resonance", "f2_res")); return heard ? live (id, slot == 0 ? 8 : 15) : v (id); }
    float x() const { return live (own ("f1_var", "f2_var"), xTarget()); }
    float y() const { return live (own ("f1_y", "f2_y"), yTarget()); }
    bool on() const { return roundToInt (v (own ("f1_ext", "f2_ext"))) == wts::fkPz; }
    bool modulated() const { return (moves.feeds[xTarget()] | moves.feeds[yTarget()]) != 0; }
    float shift() const { return std::log2 (cutoff (false) / wts::kPzHomeHz[slot]); }      // octaves the cutoff knob moves the drawn corners
    // With "Morph-Lock" the same step (in octaves, or in dB) goes to all four corners
    void set (int c, int q, float plain)
    {
        const auto& d = wts::kPzParams[c * wts::kNumPzValues + q]; plain = jlimit (d.lo, d.hi, plain);
        if (! lock) { MoveView::put (&param (c, q), plain); return; }
        const double step = wts::ext::pzTarget (q, plain) - wts::ext::pzTarget (q, corner (c, q));
        for (int k = 0; k < wts::kNumPzCorners; ++k)
        {
            const double at = wts::ext::pzTarget (q, corner (k, q)) + step;
            MoveView::put (&param (k, q), k == c ? plain : jlimit (d.lo, d.hi, (float) (q == wts::pzGain ? at : std::exp2 (at))));
        }
    }
    void place (float x0, float y0) { MoveView::put (&prm (own ("f1_var", "f2_var")), x0); MoveView::put (&prm (own ("f1_y", "f2_y")), y0); }
    void choose (int c)
    {
        edit = c; if (follow && ! modulated()) { const auto one = proc.beginEdit(); place ((float) (c & 1), (float) (c >> 1)); }
    }
    void copy (int from, int to, bool swap)
    {
        if (from == to) return; const auto one = proc.beginEdit();
        for (int q = 0; q < wts::kNumPzValues; ++q) { const float a = corner (from, q), b = corner (to, q); MoveView::put (&param (to, q), a); if (swap) MoveView::put (&param (from, q), b); }
    }
    void toAll() { const auto one = proc.beginEdit(); for (int c = 0; c < wts::kNumPzCorners; ++c) if (c != edit) for (int q = 0; q < wts::kNumPzValues; ++q) MoveView::put (&param (c, q), corner (edit, q)); }
    void reset() { const auto one = proc.beginEdit(); for (int q = 0; q < wts::kNumPzValues; ++q) MoveView::put (&param (edit, q), wts::kPzParams[edit * wts::kNumPzValues + q].def); }
    void capture()      // what sounds now becomes the edited corner
    {
        wts::PzValues all; for (int i = 0; i < wts::kNumPzParams; ++i) all[(size_t) i] = v (wts::kPzParams[i].id);
        double at[wts::kNumPzValues]; wts::ext::pzAt (wts::ext::pzSet (all, slot), x(), y(), at);
        const auto one = proc.beginEdit(); for (int q = 0; q < wts::kNumPzValues; ++q) MoveView::put (&param (edit, q), (float) (q == wts::pzGain ? at[q] : std::exp2 (at[q])));
    }
    void roll()
    {
        const auto one = proc.beginEdit(); auto span = [this] (float lo, float hi) { return lo * std::pow (hi / lo, rng.nextFloat()); };
        MoveView::put (&param (edit, wts::pzPoleHz), span (80.0f, 8000.0f)); MoveView::put (&param (edit, wts::pzPoleQ), span (0.7f, 12.0f));
        MoveView::put (&param (edit, wts::pzZeroHz), span (80.0f, 12000.0f)); MoveView::put (&param (edit, wts::pzZeroQ), span (0.5f, 8.0f));
    }
    WTSynthProcessor& proc; MoveView& moves; int edit = 0, slot = 0; bool follow = true, lock = false; Random rng;
};

// The curve: amber what sounds, ink the edited corner with its two points, faint the other three
struct Graph final : Component, Live, SettableTooltipClient
{
    static constexpr double kSr = 48000.0, kLow = -48.0, kHigh = 36.0;
    Graph (Shared& s, const Assets& a) : shared (s), assets (a) { setComponentID ("morphGraph"); }
    float X (double hz) const { return 14.0f + ((float) getWidth() - 28.0f) * (float) (std::log10 (jlimit (20.0, 20000.0, hz) / 20.0) / 3.0); }
    float Y (double db) const { return 12.0f + ((float) getHeight() - 36.0f) * (float) ((kHigh - jlimit (kLow, kHigh, db)) / (kHigh - kLow)); }
    double hzAt (float x) const { return 20.0 * std::pow (1000.0, jlimit (0.0, 1.0, (double) ((x - 14.0f) / ((float) getWidth() - 28.0f)))); }
    double dbAt (float y) const { return kHigh - (kHigh - kLow) * (double) ((y - 12.0f) / ((float) getHeight() - 36.0f)); }
    Point<float> node (bool zero) const
    {
        const double hz = (double) shared.corner (shared.edit, zero ? wts::pzZeroHz : wts::pzPoleHz) * std::exp2 ((double) shared.shift()), q = (double) shared.corner (shared.edit, zero ? wts::pzZeroQ : wts::pzPoleQ);
        return { X (hz), Y ((zero ? -20.0 : 20.0) * std::log10 (q)) };
    }
    std::vector<float> values() const
    {
        std::vector<float> now { (float) shared.edit, (float) shared.slot, shared.on() ? 1.0f : 0.0f, std::round (shared.cutoff (false)), std::round (shared.cutoff (true)),
                                 std::round (1000.0f * shared.resonance (true)), std::round (1000.0f * shared.x()), std::round (1000.0f * shared.y()) };
        for (const auto& d : wts::kPzParams) now.push_back (shared.v (d.id));
        return now;
    }
    void look() override { if (shown.due (values())) repaint(); }
    std::vector<Point<float>> curve (double x, double y, double cutoff, double res) const
    {
        wts::PzValues all; for (int i = 0; i < wts::kNumPzParams; ++i) all[(size_t) i] = shared.v (wts::kPzParams[i].id);
        const auto set = wts::ext::pzSet (all, shared.slot); wts::ext::Coefs c; wts::ext::make (c, wts::fkPz, std::log2 (cutoff), res, x, 60.0, kSr, y, nullptr, &set);
        std::vector<Point<float>> pts; for (int i = 0; i <= 200; ++i) { const double hz = 20.0 * std::pow (1000.0, i / 200.0); pts.push_back ({ X (hz), Y (20.0 * std::log10 (std::abs (wts::ext::answer (wts::fkPz, c, hz, kSr)) + 1.0e-9)) }); }
        return pts;
    }
    void paint (Graphics& g) override
    {
        shown.painted (values()); const auto r = getLocalBounds().toFloat();
        g.setColour (kPaper.withAlpha (0.94f)); g.fillRoundedRectangle (r, 10.0f);
        g.setColour (kInk.withAlpha (0.18f));
        for (double hz : { 100.0, 1000.0, 10000.0 }) g.drawVerticalLine (roundToInt (X (hz)), 12.0f, r.getHeight() - 22.0f);
        g.setColour (kInk.withAlpha (0.35f)); g.drawHorizontalLine (roundToInt (Y (0.0)), 14.0f, r.getWidth() - 14.0f);
        g.setFont (handFont (assets, 13.0f)); g.setColour (kInk.withAlpha (0.6f));
        for (auto [hz, name] : { std::pair { 100.0, "100" }, std::pair { 1000.0, "1 k" }, std::pair { 10000.0, "10 k" } }) g.drawText (name, (int) X (hz) + 3, getHeight() - 38, 40, 16, Justification::centredLeft, false);
        const double cut = shared.cutoff (false), res = shared.resonance (false);
        for (int c = 0; c < wts::kNumPzCorners; ++c) if (c != shared.edit)      // faint and plain: the pencil stroke lays three passes of its own strength
        {
            const auto pts = curve (c & 1, c >> 1, cut, res); Path ghost; ghost.startNewSubPath (pts.front()); for (const auto& at : pts) ghost.lineTo (at);
            g.setColour (kInk.withAlpha (0.16f)); g.strokePath (ghost, PathStrokeType (1.4f));
        }
        pencilLine (g, curve (shared.edit & 1, shared.edit >> 1, cut, res), kInk, 1.7f, 9.0f);
        pencilLine (g, curve (shared.x(), shared.y(), shared.cutoff (true), shared.resonance (true)), kAmber.darker (0.15f), 3.0f, 13.0f);
        for (bool zero : { false, true })
        {
            const auto p = node (zero); const Rectangle<float> dot (p.x - 9.0f, p.y - 9.0f, 18.0f, 18.0f);
            g.setColour (zero ? kPaper : kInk); g.fillEllipse (dot); g.setColour (kInk); g.drawEllipse (dot, 2.0f);
            g.setColour (zero ? kInk : kPaper); g.setFont (handFont (assets, 13.0f)); g.drawText (zero ? "N" : "P", dot, Justification::centred, false);
        }
        g.setColour (kInk.withAlpha (0.75f)); g.setFont (handFont (assets, 14.0f));
        g.drawText (u8 ("P Pol und N Nullstelle ziehen \xc2\xb7 Mausrad: G\xc3\xbcte \xc2\xb7 Alt halten: Ecke ") + String (letter (shared.edit)) + u8 (" allein h\xc3\xb6ren"), 14, getHeight() - 20, getWidth() - 28, 16, Justification::centredLeft, false);
    }
    bool nearZero (Point<float> at) const { return node (true).getDistanceFrom (at) < node (false).getDistanceFrom (at); }
    void mouseDown (const MouseEvent& e) override
    {
        held = shared.proc.beginEdit();
        if (e.mods.isAltDown()) { solo = true; x0 = shared.v (shared.own ("f1_var", "f2_var")); y0 = shared.v (shared.own ("f1_y", "f2_y")); shared.place ((float) (shared.edit & 1), (float) (shared.edit >> 1)); return; }
        const bool zero = nearZero (e.position); drag = node (zero).getDistanceFrom (e.position) <= 18.0f ? (zero ? 1 : 0) : -1;
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (solo || drag < 0) return;
        const bool zero = drag == 1; const double q = std::pow (10.0, (zero ? -1.0 : 1.0) * dbAt (e.position.y) / 20.0);
        shared.set (shared.edit, zero ? wts::pzZeroHz : wts::pzPoleHz, (float) (hzAt (e.position.x) / std::exp2 ((double) shared.shift())));
        shared.set (shared.edit, zero ? wts::pzZeroQ : wts::pzPoleQ, (float) q);
    }
    void mouseUp (const MouseEvent&) override { if (solo) shared.place (x0, y0); solo = false; drag = -1; held.reset(); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (w.deltaY == 0.0f) return; const int q = nearZero (e.position) ? wts::pzZeroQ : wts::pzPoleQ; const auto one = shared.proc.beginEdit();
        shared.set (shared.edit, q, shared.corner (shared.edit, q) * std::pow (2.0f, w.deltaY * (e.mods.isShiftDown() ? 0.25f : 2.0f)));
    }
    Shared& shared; const Assets& assets; int drag = -1; bool solo = false; float x0 = 0.0f, y0 = 0.0f; std::shared_ptr<void> held; Drawn<std::vector<float>> shown;
};

// The square: x = Var, y = Y (A bottom left is x 0 y 0, as the corners are numbered, drawn top left so the letters read in order)
struct Pad final : Component, Live
{
    Pad (Shared& s, const Assets& a) : shared (s), assets (a) { setComponentID ("morphPad"); }
    Point<float> at (float x, float y) const { return { 26.0f + x * ((float) getWidth() - 52.0f), 26.0f + y * ((float) getHeight() - 52.0f) }; }
    Rectangle<float> tab (int c) const { return { (c & 1) != 0 ? (float) getWidth() - 28.0f : 2.0f, (c >> 1) != 0 ? (float) getHeight() - 28.0f : 2.0f, 26.0f, 26.0f }; }
    std::vector<float> values() const { return { (float) shared.edit, (float) shared.slot, std::round (1000.0f * shared.x()), std::round (1000.0f * shared.y()) }; }
    void look() override { if (shown.due (values())) repaint(); }
    void paint (Graphics& g) override
    {
        shown.painted (values()); const auto r = getLocalBounds().toFloat();
        g.setColour (kPaper.withAlpha (0.94f)); g.fillRoundedRectangle (r, 10.0f);
        const float x = shared.x(), y = shared.y(); const auto puck = at (x, y);
        const float w[] { (1.0f - x) * (1.0f - y), x * (1.0f - y), (1.0f - x) * y, x * y };
        for (int c = 0; c < wts::kNumPzCorners; ++c) { g.setColour (kInk.withAlpha (0.2f + 0.6f * w[c])); g.drawLine ({ tab (c).getCentre(), puck }, 0.6f + 5.0f * w[c]); }
        for (int c = 0; c < wts::kNumPzCorners; ++c)
        {
            const auto t = tab (c); const bool on = c == shared.edit; g.setColour (on ? kInk : kPaper); g.fillRoundedRectangle (t, 6.0f); g.setColour (kInk); g.drawRoundedRectangle (t, 6.0f, 1.4f);
            g.setColour (on ? kPaper : kInk); g.setFont (handFont (assets, 18.0f)); g.drawText (letter (c), t, Justification::centred, false);
        }
        g.setColour (kAmber); g.fillEllipse (puck.x - 9.0f, puck.y - 9.0f, 18.0f, 18.0f); g.setColour (kInk); g.drawEllipse (puck.x - 9.0f, puck.y - 9.0f, 18.0f, 18.0f, 1.8f);
    }
    void mouseDown (const MouseEvent& e) override
    {
        for (int c = 0; c < wts::kNumPzCorners; ++c) if (tab (c).contains (e.position)) { shared.choose (c); return; }
        held = shared.proc.beginEdit(); mouseDrag (e);
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (held == nullptr) return;
        shared.place (jlimit (0.0f, 1.0f, (e.position.x - 26.0f) / ((float) getWidth() - 52.0f)), jlimit (0.0f, 1.0f, (e.position.y - 26.0f) / ((float) getHeight() - 52.0f)));
    }
    void mouseUp (const MouseEvent&) override { held.reset(); }
    void mouseDoubleClick (const MouseEvent& e) override { for (int c = 0; c < wts::kNumPzCorners; ++c) if (tab (c).contains (e.position)) return; shared.place (0.5f, 0.5f); }
    Shared& shared; const Assets& assets; std::shared_ptr<void> held; Drawn<std::vector<float>> shown;
};

// A corner as a chip: click edits it, dragged onto another one it is copied there, with shift the two change places
struct Chip final : Component, Live
{
    Chip (Shared& s, const Assets& a, int c) : shared (s), assets (a), corner (c) { setComponentID ("morphChip" + String (letter (c))); }
    void look() override { if (shown.due (shared.edit == corner)) repaint(); }
    void paint (Graphics& g) override
    {
        const bool on = shared.edit == corner; shown.painted (on); const auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (on ? kInk : kPaper); g.fillRoundedRectangle (r, 8.0f); g.setColour (kInk); g.drawRoundedRectangle (r, 8.0f, 1.4f);
        g.setColour (on ? kPaper : kInk); g.setFont (handFont (assets, 19.0f)); g.drawText (letter (corner), r, Justification::centred, false);
    }
    void mouseDown (const MouseEvent&) override {}
    void mouseUp (const MouseEvent& e) override
    {
        const auto at = e.getEventRelativeTo (getParentComponent()).getPosition();
        for (auto* c : getParentComponent()->getChildren())
            if (auto* other = dynamic_cast<Chip*> (c); other != nullptr && other->getBounds().contains (at))
            {
                if (other == this) shared.choose (corner); else shared.copy (corner, other->corner, e.mods.isShiftDown());
                return;
            }
    }
    Shared& shared; const Assets& assets; int corner; Drawn<bool> shown;
};

// A slider of one corner value: with "Morph-Lock" the other three corners take the same step
struct CornerSlider final : PebbleSlider
{
    CornerSlider (Shared& s, const Assets& a, int c, int q) : PebbleSlider (s.param (c, q), a, false), shared (s), corner (c), value (q) {}
    template <typename Fn> void along (Fn move)
    {
        const float was = shared.corner (corner, value); move(); const float is = shared.corner (corner, value);
        if (! shared.lock || is == was) return;
        const double step = wts::ext::pzTarget (value, is) - wts::ext::pzTarget (value, was); const auto& d = wts::kPzParams[corner * wts::kNumPzValues + value];
        for (int k = 0; k < wts::kNumPzCorners; ++k) if (k != corner)
        {
            const double at = wts::ext::pzTarget (value, shared.corner (k, value)) + step;
            MoveView::put (&shared.param (k, value), jlimit (d.lo, d.hi, (float) (value == wts::pzGain ? at : std::exp2 (at))));
        }
    }
    void mouseDown (const MouseEvent& e) override { held = shared.proc.beginEdit(); along ([&] { PebbleSlider::mouseDown (e); }); }
    void mouseDrag (const MouseEvent& e) override { along ([&] { PebbleSlider::mouseDrag (e); }); }
    void mouseUp (const MouseEvent& e) override { PebbleSlider::mouseUp (e); held.reset(); }
    void mouseDoubleClick (const MouseEvent& e) override { along ([&] { PebbleSlider::mouseDoubleClick (e); }); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { const auto one = shared.proc.beginEdit(); along ([&] { PebbleSlider::mouseWheelMove (e, w); }); }
    Shared& shared; int corner, value; std::shared_ptr<void> held;
};
}

struct MorphPage final : Component, Live
{
    MorphPage (WTSynthProcessor& p, const Assets& as, MoveView& mv) : assets (as), shared (p, mv), graph (shared, as), pad (shared, as)
    {
        setInterceptsMouseClicks (false, true);
        auto put = [this] (Component& c, Rectangle<int> r) { addAndMakeVisible (c); c.setBounds (r); };
        put (graph, { 36, 96, 628, 298 }); put (pad, { 704, 62, 220, 220 });
        for (int c = 0; c < wts::kNumPzCorners; ++c)
        {
            for (int q = 0; q < wts::kNumPzValues; ++q) { auto& s = sliders[c][q]; s = std::make_unique<morph::CornerSlider> (shared, as, c, q); addChildComponent (*s); s->setBounds (36 + q * 127, 422, 116, 26); }
            chips[c] = std::make_unique<morph::Chip> (shared, as, c); put (*chips[c], { 704 + c * 56, 318, 52, 32 });
        }
        for (int s = 0; s < 2; ++s) for (int k = 0; k < 2; ++k)
        {
            static const char* const ids[2][2] { { "f1_var", "f1_y" }, { "f2_var", "f2_y" } };
            auto& m = axis[s][k]; m = std::make_unique<PebbleSlider> (shared.prm (ids[s][k]), as, false); addChildComponent (*m); m->setBounds (732, 430 + k * 36, 150, 26);
        }
        auto button = [&] (std::unique_ptr<PencilButton>& b, std::function<String()> text, std::function<void()> click, Rectangle<int> r, const char* id, Colour c)
        {
            b = std::make_unique<PencilButton> (as, std::move (text), std::move (click), c); put (*b, r); b->fontHeight = 17.0f; b->setComponentID (id);
        };
        button (which, [this] { return String ("Filter ") + String (shared.slot + 1); }, [this] { shared.slot ^= 1; show(); }, { 36, 62, 100, 30 }, "morphSlot", kInk);
        button (engage, [this] { return "Filter " + String (shared.slot + 1) + u8 (" auf Pol/Nullstelle stellen"); }, [this] { setIntParam (shared.prm (shared.own ("f1_ext", "f2_ext")), (float) wts::fkPz); show(); }, { 142, 62, 270, 30 }, "morphOn", kInk);
        button (badge, [this] { return u8 ("Bearbeite: ") + String (morph::letter (shared.edit)); }, [] {}, { 704, 288, 106, 28 }, "morphBadge", kInk);
        button (follow, [this] { return String (shared.follow ? "* Puck folgt" : "Puck folgt nicht"); }, [this] { shared.follow = ! shared.follow; }, { 812, 288, 112, 28 }, "morphFollow", kInk);
        button (capture, [] { return String ("Einfrieren"); }, [this] { shared.capture(); }, { 704, 352, 108, 30 }, "morphCapture", kInk);
        button (all, [] { return u8 ("\xe2\x86\x92 Alle"); }, [this] { shared.toAll(); }, { 814, 352, 110, 30 }, "morphAll", kInk);
        button (back, [] { return u8 ("Zur\xc3\xbc" "cksetzen"); }, [this] { shared.reset(); }, { 704, 384, 108, 30 }, "morphReset", kInk);
        button (dice, [] { return String ("Zufall"); }, [this] { shared.roll(); }, { 814, 384, 110, 30 }, "morphRoll", kInk);
        button (lock, [this] { return String (shared.lock ? "* " : "") + u8 ("Morph-Lock: alle Ecken mitziehen") + (shared.lock ? " (an)" : " (aus)"); }, [this] { shared.lock = ! shared.lock; }, { 36, 474, 360, 30 }, "morphLock", kInk);
        show();
    }
    void show()
    {
        for (int c = 0; c < wts::kNumPzCorners; ++c) for (auto& s : sliders[c]) s->setVisible (c == shared.edit);
        for (int s = 0; s < 2; ++s) for (auto& m : axis[s]) m->setVisible (s == shared.slot);
        engage->setVisible (! shared.on());
        shownCorner = shared.edit;
    }
    std::vector<float> values() const
    {
        std::vector<float> now { (float) shared.edit, (float) shared.slot, shared.on() ? 1.0f : 0.0f, shared.v (shared.own ("f1_var", "f2_var")), shared.v (shared.own ("f1_y", "f2_y")) };
        for (int q = 0; q < wts::kNumPzValues; ++q) now.push_back (shared.corner (shared.edit, q));
        return now;
    }
    void look() override
    {
        if (shownCorner != shared.edit || engage->isVisible() == shared.on()) show();
        if (shown.due (values())) repaint (textArea());
    }
    static Rectangle<int> textArea() { return { 30, 396, 900, 108 }; }
    void paint (Graphics& g) override
    {
        shown.painted (values());
        static const char* const names[] { "Pol (Hz)", "Pol: G\xc3\xbcte", "Nullstelle (Hz)", "Nullstelle: G\xc3\xbcte", "Pegel (dB)" };
        for (int q = 0; q < wts::kNumPzValues; ++q)
        {
            const float v = shared.corner (shared.edit, q);
            const String value = q == wts::pzPoleHz || q == wts::pzZeroHz ? String (roundToInt (v)) : q == wts::pzGain ? String (v, 1) : String (v, 2);
            pageText (g, assets, u8 (names[q]), { 36 + q * 127, 400, 122, 20 }, 16.0f, kInk, Justification::centredLeft, true);
            pageText (g, assets, value, { 36 + q * 127, 450, 116, 18 }, 15.0f, kInk, Justification::centred, true);
        }
        const bool two = shared.slot == 1;
        pageText (g, assets, "X", { 704, 430, 26, 26 }, 18.0f, kInk, Justification::centredLeft, true); pageText (g, assets, "Y", { 704, 466, 26, 26 }, 18.0f, kInk, Justification::centredLeft, true);
        pageText (g, assets, String (roundToInt (100.0f * shared.v (two ? "f2_var" : "f1_var"))), { 886, 430, 40, 26 }, 15.0f, kInk, Justification::centredLeft, true);
        pageText (g, assets, String (roundToInt (100.0f * shared.v (two ? "f2_y" : "f1_y"))), { 886, 466, 40, 26 }, 15.0f, kInk, Justification::centredLeft, true);
        pageText (g, assets, u8 ("Wie gezeichnet bei Cutoff ") + String (roundToInt (wts::kPzHomeHz[shared.slot])) + " Hz, Resonanz " + String (wts::kPzHomeRes[shared.slot], 2), { 406, 478, 290, 22 }, 14.0f, kInk, Justification::centredLeft, true);
    }
    const Assets& assets; morph::Shared shared; morph::Graph graph; morph::Pad pad; std::unique_ptr<morph::Chip> chips[4];
    std::unique_ptr<morph::CornerSlider> sliders[4][wts::kNumPzValues]; std::unique_ptr<PebbleSlider> axis[2][2];
    std::unique_ptr<PencilButton> which, engage, badge, follow, capture, all, back, dice, lock; int shownCorner = -1; Drawn<std::vector<float>> shown;
};

#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic pop
#endif
