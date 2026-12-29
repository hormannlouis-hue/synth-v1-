// Pages of the order "Hybrid 4" (docs/Hybrid-Plan.md, section 7): chaos and LFO 4 to 6, the drawn path, the eight macros with the envelopes, zones, tuning, and the pattern of the arpeggiator.
// Part of PluginEditor.cpp, included there behind the tables page: it uses the widgets of that file.

// Where the sources of these pages go: the names of the targets, so that every heading says whether something is connected
static StringArray targetsOf (const WTSynthProcessor& proc, std::initializer_list<int> sources)
{
    StringArray names; for (int m = 0; m < wts::kNumModSlots; ++m)
    {
        const String n ("m" + String (m + 1)); auto value = [&] (const char* what) { return roundToInt (proc.apvts.getRawParameterValue (n + what)->load()); }; const int s = value ("_src"), v = value ("_via"); if (std::abs (proc.apvts.getRawParameterValue (n + "_amt")->load()) < 1.0e-4f) continue;
        if (value ("_dst") > 0) for (int k : sources) if (k == s || k == v) { if (auto* c = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (n + "_dst"))) names.addIfNotAlreadyThere (c->getCurrentChoiceName()); }
    }
    return names;
}
static String goesTo (const WTSynthProcessor& proc, std::initializer_list<int> sources) { const auto n = targetsOf (proc, sources); return n.isEmpty() ? u8 ("noch mit nichts verbunden") : u8 ("\xe2\x86\x92 ") + n.joinIntoString (", "); }

// Tiles, headings and a note: what all these pages are made of
struct TilePage : Component, Live
{
    struct SlotRef { std::atomic<float> *src = nullptr, *via = nullptr, *dst = nullptr, *amt = nullptr; AudioParameterChoice* dstChoice = nullptr; };
    TilePage (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as), choices (as)
    {
        setInterceptsMouseClicks (false, true); addChildComponent (choices); choices.setBounds (24, 58, 912, 484);
        for (int m = 0; m < wts::kNumModSlots; ++m)
        {
            const String n ("m" + String (m + 1));
            slotRefs[(size_t) m] = { proc.apvts.getRawParameterValue (n + "_src"), proc.apvts.getRawParameterValue (n + "_via"),
                                     proc.apvts.getRawParameterValue (n + "_dst"), proc.apvts.getRawParameterValue (n + "_amt"),
                                     dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (n + "_dst")) };
        }
    }
    bool sourceUsed (std::initializer_list<int> sources) const
    {
        for (const auto& r : slotRefs)
        {
            if (r.amt == nullptr || std::abs (r.amt->load (std::memory_order_relaxed)) < 1.0e-4f) continue;
            if (r.dst == nullptr || roundToInt (r.dst->load (std::memory_order_relaxed)) <= 0) continue;
            const int s = roundToInt (r.src->load (std::memory_order_relaxed)), v = roundToInt (r.via->load (std::memory_order_relaxed));
            for (int k : sources) if (k == s || k == v) return true;
        }
        return false;
    }
    String goesToCached (std::initializer_list<int> sources) const
    {
        StringArray names;
        for (const auto& r : slotRefs)
        {
            if (r.amt == nullptr || std::abs (r.amt->load (std::memory_order_relaxed)) < 1.0e-4f) continue;
            if (r.dst == nullptr || roundToInt (r.dst->load (std::memory_order_relaxed)) <= 0) continue;
            const int s = roundToInt (r.src->load (std::memory_order_relaxed)), v = roundToInt (r.via->load (std::memory_order_relaxed));
            for (int k : sources) if ((k == s || k == v) && r.dstChoice != nullptr) { names.addIfNotAlreadyThere (r.dstChoice->getCurrentChoiceName()); break; }
        }
        return names.isEmpty() ? u8 ("noch mit nichts verbunden") : u8 ("\xe2\x86\x92 ") + names.joinIntoString (", ");
    }
    struct Item { String label; int kind; Rectangle<int> r; ParamWidget* w; std::function<bool()> idle; };
    // kind as in DetailTile; 3: a list that opens as a sheet
    ParamWidget& tile (const char* id, const char* label, int kind, int x, int y, int width, std::function<bool()> idle = {})
    {
        auto& prm = *proc.apvts.getParameter (id); ParamWidget* w = nullptr;
        if (kind == 0) { w = new PebbleSlider (prm, assets, false); w->setBounds (x, y + 20, width - 46, 26); } else if (kind == 2) { w = new BudToggle (prm, assets); w->setBounds (x, y + 16, 34, 34); }
        else { auto* c = new ProfileButton (prm, assets); w = c; w->setBounds (x, y + 18, width - 10, 30); if (kind == 3) c->sheet = [this, t = u8 (label)] (ProfileButton& b) { choices.open (static_cast<AudioParameterChoice&> (b.param).choices, MoveView::whole (&b.param), t, [&b] (int k) { MoveView::put (&b.param, (float) k); }); }; }
        owned.add (w); addAndMakeVisible (w); items.push_back ({ u8 (label), kind, { x, y, width, 50 }, w, std::move (idle) }); return *w;
    }
    PencilButton& button (std::function<String()> text, std::function<void()> click, Rectangle<int> r, const String& id) { auto* b = new PencilButton (assets, std::move (text), std::move (click)); owned.add (b); addAndMakeVisible (b); b->setBounds (r); b->setComponentID (id); return *b; }
    float raw (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    static Colour inkAt (int y) { return y < 270 ? kPaper : kInk; }
    void stepBack() { for (auto& it : items) if (it.idle) { const float a = it.idle() ? 0.5f : 1.0f; if (it.w->getAlpha() != a) it.w->setAlpha (a); } }
    void visibilityChanged() override { if (isVisible()) { choices.setVisible (false); look(); } }
    void look() override { stepBack(); Pen pen { nullptr, assets, {} }; write (pen); list.look (*this, std::move (pen.list)); }
    void paint (Graphics& g) override { Pen pen { &g, assets, {} }; write (pen); list.painted (pen.list); }
    void write (Pen& pen) const
    {
        for (auto& it : items)
        {
            const Colour c = inkAt (it.r.getY()).withMultipliedAlpha (it.idle && it.idle() ? 0.55f : 1.0f); pen.text (it.label, { it.r.getX(), it.r.getY(), it.r.getWidth(), 20 }, 16.0f, c, Justification::centredLeft, true);
            if (it.kind == 0) pen.text (shortValue (it.w->param), { it.w->getRight() + 2, it.r.getY() + 20, 44, 26 }, 14.0f, c, Justification::centredLeft, true);
        }
        more (pen);
    }
    virtual void more (Pen&) const = 0;
    void heading (Pen& pen, const String& t, int x, int y, int w) const { pen.text (t, { x, y, w, 24 }, 19.0f, inkAt (y), Justification::centredLeft, true); }
    void note (Pen& pen, const char* t) const { pen.note (u8 (t), { 36, 492, 880, 48 }, 17.0f, 2); }
    WTSynthProcessor& proc; const Assets& assets; std::array<SlotRef, wts::kNumModSlots> slotRefs {}; std::vector<Item> items; OwnedArray<Component> owned; ChoiceSheet choices; PageList list;
};

// ---------------------------------------------------------------- chaos and LFO 4 to 6
// The line a chaos runs along, and where it is now
struct OrbitView final : Component, Live
{
    OrbitView (WTSynthProcessor& p, const Assets& as, int which) : proc (p), assets (as), k (which) {}
    int kind() const { return roundToInt (proc.apvts.getRawParameterValue (k == 0 ? "cha1_type" : "cha2_type")->load()) == wts::ckRoessler ? wts::ckRoessler : wts::ckLorenz; }
    Point<float> place (float x, float y) const { return { (0.5f + 0.44f * x) * (float) getWidth(), (0.5f - 0.44f * y) * (float) getHeight() }; }
    struct State { int kind = -1; float x = 0, y = 0; bool operator== (const State&) const = default; };
    State now() const { return { kind(), std::round (200.0f * proc.uiMore[(size_t) (2 * k)].load()) / 200.0f, std::round (200.0f * proc.uiMore[(size_t) (2 * k + 1)].load()) / 200.0f }; }
    void look() override { if (seen.due (now())) repaint(); }
    void paint (Graphics& g) override
    {
        const auto s = now(); seen.painted (s); g.setColour (Colours::black.withAlpha (0.24f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
        if (s.kind != made) { made = s.kind; line.clear(); wts::moves::Orbit o { 1.0, 1.0, s.kind == wts::ckLorenz ? 20.0 : 0.5 }; o.run (s.kind, 10.0 * wts::moves::kTurn[s.kind]); for (int i = 0; i < 700; ++i) { o.run (s.kind, wts::moves::kTurn[s.kind] / 28.0); const auto q = place (o.outX (s.kind), o.outY (s.kind)); if (i == 0) line.startNewSubPath (q); else line.lineTo (q); } }
        g.setColour (kPaper.withAlpha (0.5f)); g.strokePath (line, PathStrokeType (0.8f)); const auto q = place (s.x, s.y); g.setColour (kAmber); g.fillEllipse (q.x - 4, q.y - 4, 8, 8);
    }
    WTSynthProcessor& proc; const Assets& assets; int k, made = -1; Path line; Drawn<State> seen;
};
struct ChaosTab final : TilePage
{
    ChaosTab (WTSynthProcessor& p, const Assets& as) : TilePage (p, as)
    {
        for (int k = 0; k < 2; ++k)
        {
            static const char* const ids[2][3] { { "cha1_type", "cha1_rate", "cha1_voice" }, { "cha2_type", "cha2_rate", "cha2_voice" } }; const int x = 36 + k * 454; auto off = [this, k] { return ! sourceUsed ({ wts::srcChaos1X + 2 * k, wts::srcChaos1Y + 2 * k }); };
            orbits[k] = std::make_unique<OrbitView> (p, as, k); addAndMakeVisible (*orbits[k]); orbits[k]->setBounds (x, 86, 130, 98); orbits[k]->setComponentID ("orbit" + String (k + 1));
            tile (ids[k][0], "Art", 1, x + 142, 82, 140, off); tile (ids[k][2], "L\xc3\xa4uft", 1, x + 290, 82, 140, off); tile (ids[k][1], "Uml\xc3\xa4ufe je Sekunde", 0, x + 142, 134, 200, off);
        }
        static const char* const ids[3][6] { { "lfo4_shape", "lfo4_sync", "lfo4_rate", "lfo4_mode", "lfo4_phase", "lfo4_fade" }, { "lfo5_shape", "lfo5_sync", "lfo5_rate", "lfo5_mode", "lfo5_phase", "lfo5_fade" }, { "lfo6_shape", "lfo6_sync", "lfo6_rate", "lfo6_mode", "lfo6_phase", "lfo6_fade" } };
        static const char* const names[6] { "Form", "Takt", "Tempo frei (Hz)", "Ablauf", "Startphase", "Einblenden (ms)" }; static constexpr int kinds[6] { 3, 1, 0, 1, 0, 0 };
        for (int k = 0; k < 3; ++k) for (int i = 0; i < 6; ++i)
        {
            auto off = [this, k] { return ! sourceUsed ({ wts::srcLfo4 + k }); }; const char* const sync = ids[k][1];
            tile (ids[k][i], names[i], kinds[i], 36 + i * 148, 224 + k * 88, 144, i == 2 ? std::function<bool()> ([off, sync, this] { return off() || raw (sync) > 0.5f; }) : std::function<bool()> (off));
        }
    }
    void more (Pen& pen) const override
    {
        heading (pen, "Chaos 1  " + goesToCached ({ wts::srcChaos1X, wts::srcChaos1Y }), 36, 60, 430); heading (pen, "Chaos 2  " + goesToCached ({ wts::srcChaos2X, wts::srcChaos2Y }), 490, 60, 430);
        for (int k = 0; k < 3; ++k) heading (pen, "LFO " + String (k + 4) + "  " + goesToCached ({ wts::srcLfo4 + k }), 36, 200 + k * 88, 880);
        note (pen, "Chaos kreist, ohne sich zu wiederholen. Zum H\xc3\xb6ren unten eine Quelle auf einen Regler ziehen. Form \"Eigene 1-4\": Der LFO spielt die Tabelle aus dem Reiter Tabelle, je Umlauf ein Bild.");
    }
    std::unique_ptr<OrbitView> orbits[2];
};

// ---------------------------------------------------------------- the drawn path
struct PathPad final : Component, MultiParam, Live
{
    static constexpr int kP = wts::kPathPoints;
    PathPad (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as) { for (auto& id : paramIds()) data.prm.push_back (p.apvts.getParameter (id)); data.prm.push_back (p.apvts.getParameter ("path_n")); data.prm.push_back (p.apvts.getParameter ("path_closed")); data.prm.push_back (p.apvts.getParameter ("path_form")); }
    StringArray paramIds() const override { StringArray ids; for (const char* c : { "path_x", "path_y", "path_b" }) for (int i = 1; i <= kP; ++i) ids.add (c + String (i)); return ids; }
    int form() const { const int f = roundToInt (data.get (3 * kP + 2)); return f < wts::kNumPathForms ? f : 0; }
    wts::moves::Drawing own() const { wts::moves::Drawing d; d.n = jlimit (2, kP, roundToInt (data.get (3 * kP))); d.closed = data.get (3 * kP + 1) > 0.5f; for (int i = 0; i < kP; ++i) { d.x[i] = data.get (i); d.y[i] = data.get (kP + i); d.b[i] = data.get (2 * kP + i); } return d; }
    // A form of the house as points that can be moved on: its corners, or places along the round line with the bend that meets it halfway
    static wts::moves::Drawing traced (int form)
    {
        using namespace wts::moves; if (form == wts::pfTriangle || form == wts::pfStar || form == wts::pfZigzag) return Drawing::work (form); Drawing d; const auto line = wts::moves::Path::of (form, {}); d.closed = line.closed; d.n = form == wts::pfCircle ? 8 : kP; const int pieces = d.closed ? d.n : d.n - 1; auto at = [&] (double u, float& x, float& y) { line.at (u, true, x, y); };
        for (int i = 0; i < d.n; ++i) at ((double) i / pieces, d.x[i], d.y[i]);
        for (int i = 0; i < pieces; ++i) { const int j = (i + 1) % d.n; float mx, my; at ((i + 0.5) / pieces, mx, my); const float px = -(d.y[j] - d.y[i]), py = d.x[j] - d.x[i], q = px * px + py * py; d.b[i] = q > 1.0e-6f ? jlimit (-1.0f, 1.0f, 2.0f * ((mx - 0.5f * (d.x[i] + d.x[j])) * px + (my - 0.5f * (d.y[i] + d.y[j])) * py) / q) : 0.0f; }
        return d;
    }
    void store (const wts::moves::Drawing& d) { data.set (3 * kP, (float) d.n); data.set (3 * kP + 1, d.closed ? 1.0f : 0.0f); for (int i = 0; i < d.n; ++i) { data.set (i, d.x[i]); data.set (kP + i, d.y[i]); data.set (2 * kP + i, d.b[i]); } }
    void takeOver() { if (form() == wts::pfOwn) return; store (traced (form())); data.set (3 * kP + 2, (float) wts::pfOwn); }      // drawing in a form of the house goes on from it as the own line
    float half() const { return 0.5f * (float) getWidth() - 14.0f; }
    Point<float> place (float x, float y) const { return { 0.5f * (float) getWidth() + x * half(), 0.5f * (float) getHeight() - y * half() }; }
    float toX (float px) const { return jlimit (-1.0f, 1.0f, (px - 0.5f * (float) getWidth()) / half()); }
    float toY (float py) const { return jlimit (-1.0f, 1.0f, (0.5f * (float) getHeight() - py) / half()); }
    struct State { std::vector<float> v; float x = 0, y = 0; bool operator== (const State&) const = default; };
    State now() const { State s; for (int i = 0; i < (int) data.prm.size(); ++i) s.v.push_back (data.get (i)); s.x = std::round (300.0f * proc.uiMore[7].load()) / 300.0f; s.y = std::round (300.0f * proc.uiMore[8].load()) / 300.0f; return s; }
    void look() override { if (seen.due (now())) repaint(); }
    void paint (Graphics& g) override
    {
        const auto s = now(); seen.painted (s); const float w = (float) getWidth(), h = (float) getHeight(); g.setColour (Colours::black.withAlpha (0.26f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        pencilLine (g, { place (-1, 0), place (1, 0) }, kPaper.withAlpha (0.3f), 0.8f, 2.0f); pencilLine (g, { place (0, -1), place (0, 1) }, kPaper.withAlpha (0.3f), 0.8f, 3.0f); g.setFont (handFont (assets, 15.0f)); g.setColour (kPaper.withAlpha (0.8f)); g.drawText ("X", Rectangle<float> (w - 24, h * 0.5f + 2, 16, 16), Justification::centred); g.drawText ("Y", Rectangle<float> (w * 0.5f + 4, 6, 16, 16), Justification::centred);
        const auto d = own(); const auto line = wts::moves::Path::of (form(), d); std::vector<Point<float>> pts; for (int i = 0; i <= wts::moves::Path::kPieces; i += 4) pts.push_back (place (line.x[(size_t) i], line.y[(size_t) i])); pencilLine (g, pts, kAmber, 2.0f, 11.0f);
        if (form() == wts::pfOwn) for (int i = 0; i < d.n; ++i) { const auto q = place (d.x[i], d.y[i]); const float r = i == held ? 7.0f : 5.0f; g.setColour (i == 0 ? kAmber : kPaper); g.fillEllipse (q.x - r, q.y - r, 2 * r, 2 * r); g.setColour (kInk); g.drawEllipse (q.x - r, q.y - r, 2 * r, 2 * r, 1.2f); }
        if (s.x != 0.0f || s.y != 0.0f) { const auto q = place (s.x, s.y); g.setColour (Colours::white); g.fillEllipse (q.x - 4.5f, q.y - 4.5f, 9, 9); }
    }
    static Point<float> onPiece (const wts::moves::Drawing& d, int i, float t) { const int j = (i + 1) % d.n; const float s = 1.0f - t, mx = 0.5f * (d.x[i] + d.x[j]) - d.b[i] * (d.y[j] - d.y[i]), my = 0.5f * (d.y[i] + d.y[j]) + d.b[i] * (d.x[j] - d.x[i]); return { s * s * d.x[i] + 2 * s * t * mx + t * t * d.x[j], s * s * d.y[i] + 2 * s * t * my + t * t * d.y[j] }; }
    int pointAt (Point<float> m) const { const auto d = own(); int best = -1; float most = 13.0f; for (int i = 0; i < d.n; ++i) if (const float e = m.getDistanceFrom (place (d.x[i], d.y[i])); e < most) { most = e; best = i; } return best; }
    int pieceAt (Point<float> m) const { const auto d = own(); int best = -1; float most = 1.0e9f; for (int i = 0; i < (d.closed ? d.n : d.n - 1); ++i) for (int k = 1; k < 24; ++k) { const auto q = onPiece (d, i, (float) k / 24.0f); if (const float e = m.getDistanceFrom (place (q.x, q.y)); e < most) { most = e; best = i; } } return best; }
    void mouseDown (const MouseEvent& e) override { if (form() != wts::pfOwn) { held = piece = -1; return; } held = pointAt (e.position); piece = held < 0 ? pieceAt (e.position) : -1; if (piece >= 0) bend0 = own().b[piece]; repaint(); }
    void mouseDrag (const MouseEvent& e) override
    {
        if (form() != wts::pfOwn) { if (e.getDistanceFromDragStart() < 4) return; takeOver(); held = pointAt (e.getMouseDownPosition().toFloat()); piece = held < 0 ? pieceAt (e.getMouseDownPosition().toFloat()) : -1; if (piece >= 0) bend0 = own().b[piece]; }
        if (held >= 0) { auto snap = [] (float v) { return std::abs (v) < 0.025f ? 0.0f : v; }; data.set (held, snap (toX (e.position.x))); data.set (kP + held, snap (toY (e.position.y))); }
        else if (piece >= 0) { const auto d = own(); const int j = (piece + 1) % d.n; const float px = -(d.y[j] - d.y[piece]), py = d.x[j] - d.x[piece], len = std::sqrt (px * px + py * py), dx = (e.position.x - e.mouseDownPosition.x) / half(), dy = -(e.position.y - e.mouseDownPosition.y) / half(); if (len > 0.01f) data.set (2 * kP + piece, jlimit (-1.0f, 1.0f, bend0 + 2.0f * (dx * px + dy * py) / (len * len))); }      // the middle of the line follows the mouse
        repaint();
    }
    void mouseUp (const MouseEvent&) override { data.done(); held = piece = -1; repaint(); }
    void mouseDoubleClick (const MouseEvent& e) override      // on a point: it goes, elsewhere: a new one into the nearest piece
    {
        takeOver(); auto d = own(); const int at = pointAt (e.position); if (at >= 0) { if (d.n > 2) { for (int i = at; i < d.n - 1; ++i) { d.x[i] = d.x[i + 1]; d.y[i] = d.y[i + 1]; d.b[i] = d.b[i + 1]; } --d.n; } }
        else if (d.n < kP) { const int i = pieceAt (e.position); for (int k = d.n; k > i + 1; --k) { d.x[k] = d.x[k - 1]; d.y[k] = d.y[k - 1]; d.b[k] = d.b[k - 1]; } d.x[i + 1] = toX (e.position.x); d.y[i + 1] = toY (e.position.y); d.b[i + 1] = d.b[i] = 0.0f; ++d.n; }
        store (d); data.done(); held = piece = -1; repaint();
    }
    WTSynthProcessor& proc; const Assets& assets; DrawnValues data; int held = -1, piece = -1; float bend0 = 0; Drawn<State> seen;
};
struct PathTab final : TilePage
{
    PathTab (WTSynthProcessor& p, const Assets& as) : TilePage (p, as), pad (p, as)
    {
        addAndMakeVisible (pad); pad.setBounds (36, 88, 392, 392); pad.setComponentID ("pathPad"); auto off = [this] { return ! sourceUsed ({ wts::srcPathX, wts::srcPathY }); }; auto notOwn = [this] { return raw ("path_form") != (float) wts::pfOwn; };
        tile ("path_form", "Form", 1, 456, 98, 210); tile ("path_mode", "Ablauf", 1, 690, 98, 210, off); tile ("path_sync", "Takt (eine Runde)", 1, 456, 158, 210, off); tile ("path_rate", "Tempo frei (Hz)", 0, 690, 158, 210, [this, off] { return off() || raw ("path_sync") > 0.5f; });
        tile ("path_n", "Punkte der eigenen Linie", 0, 456, 218, 210, notOwn); tile ("path_closed", "Eigene Linie geschlossen", 2, 690, 218, 210, notOwn);
    }
    void more (Pen& pen) const override
    {
        heading (pen, u8 ("Ein Punkt f\xc3\xa4hrt die Linie gleichm\xc3\xa4\xc3\x9fig ab"), 36, 60, 420); auto way = [this] (int s) { return goesToCached ({ s }); };
        pen.text ("Weg X (links, rechts)  " + way (wts::srcPathX), { 456, 290, 470, 24 }, 17.0f, kInk, Justification::centredLeft, true); pen.text ("Weg Y (unten, oben)  " + way (wts::srcPathY), { 456, 316, 470, 24 }, 17.0f, kInk, Justification::centredLeft, true);
        pen.note (u8 ("Zeichnen: Punkt ziehen. An der Linie ziehen = biegen. Doppelklick = Punkt setzen oder entfernen. In einer Werkform gezeichnet wird daraus deine eigene Linie. Eine offene Linie l\xc3\xa4uft hin und zur\xc3\xbc" "ck."), { 456, 352, 464, 96 }, 17.0f, 4);
        note (pen, "Zum H\xc3\xb6ren unten \"Weg X\" oder \"Weg Y\" auf einen Regler ziehen, zum Beispiel X auf die Position der Welle und Y auf den Cutoff.");
    }
    PathPad pad;
};

// ---------------------------------------------------------------- macros and envelopes
struct NameLabel final : Component, Live      // the name of a macro: a click opens it for typing
{
    NameLabel (WTSynthProcessor& p, const Assets& as, int which) : proc (p), assets (as), k (which) {}
    ~NameLabel() override { if (box != nullptr) { box->onReturnKey = box->onFocusLost = box->onEscapeKey = nullptr; } }
    String name() const { const auto& n = proc.playState().macroNames[(size_t) k]; return n.isNotEmpty() ? n : "Makro " + String (k + 3); }
    void look() override { if (seen.due (name())) repaint(); }
    void paint (Graphics& g) override { const auto t = name(); seen.painted (t); pageText (g, assets, t, getLocalBounds(), 19.0f, TilePage::inkAt (getY()), Justification::centredLeft, true); }
    void mouseDown (const MouseEvent&) override
    {
        if (box != nullptr) return; before = wts::keyboardFocusNow(); box = std::make_unique<TextEditor>(); box->setBounds (getLocalBounds()); addAndMakeVisible (*box); box->setFont (handFont (assets, 18.0f)); box->setInputRestrictions (24); box->setText (proc.playState().macroNames[(size_t) k], false); box->selectAll(); box->grabKeyboardFocus();
        box->onReturnKey = box->onFocusLost = [this] { finish (true); }; box->onEscapeKey = [this] { finish (false); };
    }
    void finish (bool take) { if (box == nullptr || leaving) return; leaving = true; const auto t = box->getText().trim(); if (take) proc.changePlay ([&] (WTSynthProcessor::Play& p) { p.macroNames[(size_t) k] = t; }); wts::giveKeyboardFocusBack (before); MessageManager::callAsync ([safe = SafePointer<NameLabel> (this)] { if (safe != nullptr) { safe->box = nullptr; safe->leaving = false; safe->repaint(); } }); repaint(); }
    WTSynthProcessor& proc; const Assets& assets; int k; std::unique_ptr<TextEditor> box; void* before = nullptr; bool leaving = false; Drawn<String> seen;
};
struct MacroTab final : TilePage
{
    MacroTab (WTSynthProcessor& p, const Assets& as) : TilePage (p, as)
    {
        static const char* const ids[8] { "macro_grit", "macro_motion", "macro3", "macro4", "macro5", "macro6", "macro7", "macro8" };
        for (int k = 0; k < 8; ++k) { const auto r = at (k); tile (ids[k], k == 0 ? "Grit" : k == 1 ? "Motion" : "", 0, r.getX(), r.getY(), 206); if (k >= 2) { names[k - 2] = std::make_unique<NameLabel> (p, as, k - 2); addAndMakeVisible (*names[k - 2]); names[k - 2]->setBounds (r.getX(), r.getY() - 2, 190, 22); names[k - 2]->setComponentID ("macroName" + String (k + 1)); } }
        struct T { const char *id, *label; int kind; }; static const T env[] { { "env_rate", "Alle H\xc3\xbcllkurven: Tempo", 0 }, { "env_tempo", "Zeiten folgen dem Songtempo", 2 }, { "amp_hold", "Lautst\xc3\xa4rke: Halten (s)", 0 }, { "amp_rel_crv", "Lautst\xc3\xa4rke: Ausklangform", 0 }, { "karten", "Klangkarten", 0 }, { "flt_leg", "Filter startet auch gebunden neu", 2 }, { "flt_hold", "Filter: Halten (s)", 0 }, { "flt_rel_crv", "Filter: Ausklangform", 0 } };
        for (int i = 0; i < 8; ++i) tile (env[i].id, env[i].label, env[i].kind, 36 + (i % 4) * 225, 336 + (i / 4) * 62, 206);
    }
    static Rectangle<int> at (int k) { return { 36 + (k % 4) * 225, 92 + (k / 4) * 96, 206, 50 }; }
    void more (Pen& pen) const override
    {
        heading (pen, "Acht Makros: ein Regler bewegt viele", 36, 60, 600);
        for (int k = 0; k < 8; ++k) { const auto r = at (k); pen.text (goesToCached ({ k < 2 ? 9 + k : wts::srcMacro3 + k - 2 }), { r.getX(), r.getY() + 46, 212, 20 }, 15.0f, inkAt (r.getY() + 46), Justification::centredLeft, true); }
        heading (pen, u8 ("H\xc3\xbcllkurven und kleine Unterschiede je Stimme"), 36, 306, 600);
        note (pen, "Auf den Namen klicken = umbenennen. Zum Verbinden unten ein Makro auf einen Regler ziehen. Klangkarten geben jeder Stimme eine feste kleine Abweichung in Stimmung, Klang und Abklingen, wie bei alten Synthesizern.");
    }
    std::unique_ptr<NameLabel> names[6];
};

// ---------------------------------------------------------------- zones
struct ZonePad final : Component, MultiParam, Live
{
    ZonePad (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as) { for (auto& id : paramIds()) data.prm.push_back (p.apvts.getParameter (id)); }
    StringArray paramIds() const override { StringArray ids; for (int k = wts::plZone; k <= wts::plZoneEnd; ++k) ids.add (wts::kPlParams[k].id); return ids; }
    static constexpr int kTop = 26, kKeys = 128; static constexpr float kKeyX = 122.0f, kKeyW = 520.0f, kVelX = 676.0f, kVelW = 196.0f;
    float rowH() const { return ((float) getHeight() - kTop - 6.0f) / (float) wts::kNumZones; }
    static String nameOf (int note) { return MidiMessage::getMidiNoteName (note, true, true, 5); }      // C5 = 60, as FL counts
    static bool silent (const WTSynthProcessor& p, int k) { static const char* const level[] { "osc1_level", "osc2_level", "osc3_level", "spc_level", "korn_level", "sub_level" }; return p.apvts.getRawParameterValue (level[k])->load() <= 0.0f; }
    std::vector<float> values() const { std::vector<float> v; for (int i = 0; i < (int) data.prm.size(); ++i) v.push_back (data.get (i)); for (int k = 0; k < wts::kNumZones; ++k) v.push_back (silent (proc, k) ? 1.0f : 0.0f); return v; }
    void look() override { if (seen.due (values())) repaint(); }
    static float side (int which) { return which < 2 ? kKeyX : kVelX; } static float width (int which) { return which < 2 ? kKeyW : kVelW; }
    float X (int which, float v) const { return side (which) + width (which) * (v + (which % 2 == 1 ? 1.0f : 0.0f)) / 128.0f; }
    void paint (Graphics& g) override
    {
        seen.painted (values()); g.setColour (Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f); g.setFont (handFont (assets, 15.0f)); g.setColour (kPaper);
        for (int n = 0; n <= 120; n += 12) { const float x = X (0, (float) n); g.setColour (kPaper.withAlpha (0.25f)); g.fillRect (x, (float) kTop, 1.0f, (float) getHeight() - kTop - 6.0f); g.setColour (kPaper); g.drawText (nameOf (n), Rectangle<float> (x - 2, 4, 40, 18), Justification::centredLeft); } g.drawText ("leise", Rectangle<float> (kVelX, 4, 60, 18), Justification::centredLeft); g.drawText (u8 ("fest gespielt"), Rectangle<float> (kVelX + kVelW - 100, 4, 100, 18), Justification::centredRight);
        static const char* const names[] { "Oszillator 1", "Oszillator 2", "Oszillator 3", "Aufnahme", "K\xc3\xb6rner", "Sub" };
        for (int k = 0; k < wts::kNumZones; ++k)
        {
            const bool off = silent (proc, k); const float y = kTop + (float) k * rowH(), a = off ? 0.45f : 1.0f; g.setColour (kPaper.withAlpha (a)); g.setFont (handFont (assets, 17.0f)); g.drawText (u8 (names[k]) + (off ? " (aus)" : ""), Rectangle<float> (12, y, 108, rowH()), Justification::centredLeft, true);
            for (int s : { 0, 2 })
            {
                float lo = data.get (4 * k + s), hi = data.get (4 * k + s + 1); if (lo > hi) std::swap (lo, hi); const auto all = Rectangle<float> (side (s), y + 6, width (s), rowH() - 12), bar = Rectangle<float>::leftTopRightBottom (X (s, lo), y + 6, X (s + 1, hi), y + rowH() - 6); const bool whole = lo <= 0.0f && hi >= 127.0f;
                g.setColour (kPaper.withAlpha (0.1f * a)); g.fillRoundedRectangle (all, 4.0f); g.setColour (kAmber.withAlpha ((whole ? 0.32f : 0.75f) * a)); g.fillRoundedRectangle (bar, 4.0f); g.setColour (kPaper.withAlpha (a)); g.fillRect (bar.withWidth (3.0f)); g.fillRect (bar.withLeft (bar.getRight() - 3.0f));
                if (! whole) { g.setColour (bar.getWidth() > 90.0f ? kInk : kPaper); g.setFont (handFont (assets, 15.0f)); const String t = s == 0 ? nameOf ((int) lo) + " - " + nameOf ((int) hi) : String ((int) lo) + " - " + String ((int) hi); g.drawText (t, bar.getWidth() > 90.0f ? bar : Rectangle<float> (bar.getRight() + 100 < side (s) + width (s) ? bar.getRight() + 6 : bar.getX() - 96, bar.getY(), 90, bar.getHeight()), bar.getWidth() > 90.0f ? Justification::centred : bar.getRight() + 100 < side (s) + width (s) ? Justification::centredLeft : Justification::centredRight); }
            }
        }
    }
    void mouseDown (const MouseEvent& e) override
    {
        held = -1; const int k = (int) ((e.position.y - kTop) / rowH()); if (e.position.y < kTop || k >= wts::kNumZones) return; const int s = e.position.x < kVelX - 18.0f ? 0 : 2; if (s == 0 && e.position.x < kKeyX - 8.0f) return; row = 4 * k + s;
        if (data.get (row) > data.get (row + 1)) { const float a = data.get (row); data.set (row, data.get (row + 1)); data.set (row + 1, a); } lo0 = data.get (row); hi0 = data.get (row + 1); const float a = X (s, lo0), b = X (s + 1, hi0); held = e.position.x < a + 0.3f * (b - a) ? 0 : e.position.x > b - 0.3f * (b - a) ? 1 : 2; if (held == 2 && lo0 <= 0.0f && hi0 >= 127.0f) held = e.position.x < 0.5f * (a + b) ? 0 : 1;
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (held < 0) return; const float d = std::round ((float) e.getDistanceFromDragStartX() * 128.0f / width (row % 4));
        if (held == 0) data.set (row, jlimit (0.0f, hi0, lo0 + d)); else if (held == 1) data.set (row + 1, jlimit (lo0, 127.0f, hi0 + d)); else { const float m = jlimit (-lo0, 127.0f - hi0, d); data.set (row, lo0 + m); data.set (row + 1, hi0 + m); } repaint();
    }
    void mouseUp (const MouseEvent&) override { data.done(); held = -1; }
    void mouseDoubleClick (const MouseEvent& e) override { const int k = (int) ((e.position.y - kTop) / rowH()); if (e.position.y < kTop || k >= wts::kNumZones) return; const int r = 4 * k + (e.position.x < kVelX - 18.0f ? 0 : 2); data.set (r, 0.0f); data.set (r + 1, 127.0f); data.done(); repaint(); }
    WTSynthProcessor& proc; const Assets& assets; DrawnValues data; int held = -1, row = 0; float lo0 = 0, hi0 = 127; Drawn<std::vector<float>> seen;
};
struct ZoneTab final : TilePage
{
    ZoneTab (WTSynthProcessor& p, const Assets& as) : TilePage (p, as), pad (p, as) { addAndMakeVisible (pad); pad.setBounds (36, 90, 888, 380); pad.setComponentID ("zonePad"); }
    void more (Pen& pen) const override { heading (pen, "Welche Quelle auf welchen Tasten klingt", 36, 60, 560); heading (pen, "und bei welchem Anschlag", 712, 60, 220); note (pen, "Am Ende eines Balkens ziehen = Grenze, in der Mitte = verschieben, Doppelklick = alles. Tasten trennen hart, der Anschlag blendet \xc3\xbc" "ber acht Stufen. So liegt zum Beispiel links der Bass und rechts die Fl\xc3\xa4" "che."); }
    ZonePad pad;
};

// ---------------------------------------------------------------- tuning and playing
struct TuningTab final : TilePage
{
    TuningTab (WTSynthProcessor& p, const Assets& as) : TilePage (p, as)
    {
        tile ("tuning", "Stimmung", 1, 36, 92, 206); tile ("tuning_root", "Grundton", 1, 261, 92, 120, [this] { return raw ("tuning") < 0.5f; });
        button ([] { return u8 ("Scala-Datei laden (.scl)"); }, [this] { browse(); }, { 486, 108, 240, 34 }, "loadScale");
        tile ("play_scale", "In der Tonleiter spielen", 2, 36, 232, 206); tile ("bend_dn", "Beugen nach unten (Halbt\xc3\xb6ne)", 3, 36, 340, 206); tile ("poly_max", "H\xc3\xb6" "chstens so viele Stimmen", 0, 261, 340, 206); tile ("steal", "Wer weicht, wenn es voll ist", 1, 486, 340, 206);
    }
    void browse()
    {
        chooser = std::make_unique<FileChooser> ("Scala-Datei laden", File::getSpecialLocation (File::userDocumentsDirectory), "*.scl");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<TuningTab> (this)] (const FileChooser& c) { if (safe != nullptr && c.getResult().existsAsFile()) safe->take (c.getResult()); });
    }
    void take (const File& f)
    {
        wts::tuning::Scale s; const auto wrong = f.getSize() > (int64) wts::tuning::kMostText ? std::string ("Die Datei ist zu gro\xc3\x9f.") : wts::tuning::read (f.loadFileAsString().toStdString(), s); told = u8 (wrong.c_str()); if (! wrong.empty()) { look(); return; }
        if (s.name.empty()) s.name = f.getFileNameWithoutExtension().toStdString(); proc.takeScale (s); look();
    }
    void more (Pen& pen) const override
    {
        heading (pen, "Stimmung: wie weit jede Taste vom Klavier abweicht", 36, 60, 600); const int t = roundToInt (raw ("tuning")), root = roundToInt (raw ("tuning_root")); const auto& own = proc.playState().scale;
        if (told.isNotEmpty()) pen.text (told, { 486, 146, 430, 22 }, 16.0f, kAmber, Justification::centredLeft, true); else pen.text (own.empty() ? u8 ("Noch keine eigene Stimmung geladen") : "Eigene: " + String::fromUTF8 (own.name.c_str()) + ", " + String (own.cents.size()) + u8 (" T\xc3\xb6ne"), { 486, 146, 430, 22 }, 16.0f, kPaper, Justification::centredLeft, true);
        static const char* const nn[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" }; std::array<float, 128> table {}; if (t == wts::tnOwn) table = wts::tuning::keys (own, root);
        for (int k = 0; k < 12; ++k) { const int key = 60 + k; const float ct = 100.0f * ((t == wts::tnOwn ? table[(size_t) key] : wts::moves::tuned (key, t, root)) - (float) key); pen.text (nn[k], { 36 + k * 74, 172, 30, 22 }, 17.0f, kPaper, Justification::centredLeft, false); pen.text ((ct > 0.05f ? "+" : "") + String (std::abs (ct) < 0.05f ? 0.0f : ct, std::abs (ct) < 0.05f || std::abs (ct) >= 99.95f ? 0 : 1), { 62 + k * 74, 172, 48, 22 }, 15.0f, kPaper.withAlpha (0.85f), Justification::centredLeft, false); }
        const auto& pat = proc.displayPatternRef(); pen.text ("Jede Taste geht auf den " + u8 ("n\xc3\xa4" "chsten Ton von ") + nn[jlimit (0, 11, pat.root % 12)] + " " + String::fromUTF8 (wts::scaleName (pat.scaleIdx)) + " (Tonart und Skala der Melodie-Seite)", { 84, 252, 780, 26 }, 17.0f, inkAt (252), Justification::centredLeft, true);
        heading (pen, "Spielweise", 36, 308, 400);
        note (pen, "Eigene Stimmungen gibt es als Scala-Dateien im Netz. Die Stimmung geh\xc3\xb6rt zum Klang und wird mit dem Preset gewechselt, \"In der Tonleiter spielen\" bleibt stehen.");
    }
    std::unique_ptr<FileChooser> chooser; String told;
};

// ---------------------------------------------------------------- the pattern of the arpeggiator
struct ArpPad final : Component, Live
{
    enum Lane { laVel, laLen, laRoll, laProb, laOct, laChord, laStrum, kLanes };
    ArpPad (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as) {}
    int which() const { return roundToInt (proc.apvts.getRawParameterValue ("arp_pat")->load()); }
    wts::ArpPattern pattern() const { const int w = which(); return w <= 0 ? wts::ArpPattern() : w <= wts::kNumArpWorks ? wts::kArpWorks[(size_t) w - 1] : proc.playState().arp[(size_t) (jmin (w, wts::kNumArpWorks + wts::kNumArpOwn) - wts::kNumArpWorks - 1)]; }
    int steps() const { const int n = roundToInt (proc.apvts.getRawParameterValue ("arp_plen")->load()); return n > 0 ? n : pattern().n; }
    struct State { int which = 0, n = 0, lane = 0, at = -1; bool full = false; wts::ArpPattern p; bool operator== (const State&) const = default; };
    State now() const { return { which(), steps(), lane, proc.uiArpStep.load(), full, pattern() }; }
    void look() override { if (seen.due (now())) repaint(); }
    static constexpr float kLeft = 78.0f, kGridH = 128.0f, kLaneTop = 140.0f; float cell (int n) const { return ((float) getWidth() - kLeft - 10.0f) / (float) n; } float laneH() const { return (float) getHeight() - kLaneTop - 8.0f; }
    static float level (const wts::ArpStep& s, int lane) { switch (lane) { case laVel: return (float) s.vel / 127.0f; case laLen: return (float) s.len / (float) wts::ArpStep::kTie; case laRoll: return (float) s.roll / 4.0f; case laProb: return (float) s.prob / 100.0f; case laOct: return ((float) s.oct + 2.5f) / 5.0f; case laChord: return ((float) s.chord + 1.0f) / 3.0f; default: return (float) s.strum / 60.0f; } }
    static void setLevel (wts::ArpStep& s, int lane, float v) { v = jlimit (0.0f, 1.0f, v); switch (lane) { case laVel: s.vel = jlimit (1, 127, roundToInt (v * 127.0f)); break; case laLen: s.len = jlimit (1, (int) wts::ArpStep::kTie, roundToInt (v * (float) wts::ArpStep::kTie)); break; case laRoll: s.roll = jlimit (1, 4, (int) std::ceil (v * 4.0f)); break; case laProb: s.prob = roundToInt (v * 20.0f) * 5; break; case laOct: s.oct = jlimit (-2, 2, (int) (v * 5.0f) - 2); break; case laChord: s.chord = jlimit (0, 2, (int) (v * 3.0f)); break; default: s.strum = jlimit (0, 60, roundToInt (v * 60.0f)); } }
    static String word (const wts::ArpStep& s, int lane) { switch (lane) { case laVel: return String (s.vel); case laLen: return s.len >= wts::ArpStep::kTie ? "Bindung" : String (5 * s.len) + " %"; case laRoll: return String (s.roll) + "x"; case laProb: return String (s.prob) + " %"; case laOct: return s.oct > 0 ? "+" + String (s.oct) : String (s.oct); case laChord: return s.chord == 0 ? "Ton" : s.chord == 1 ? "auf" : "ab"; default: return String (s.strum) + " ms"; } }
    void paint (Graphics& g) override
    {
        const auto s = now(); seen.painted (s); const float w = (float) getWidth(), c = cell (s.n), row = kGridH / 8.0f; g.setColour (Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f); g.setFont (handFont (assets, 14.0f)); g.setColour (kPaper);
        if (s.which <= 0) { g.setFont (handFont (assets, 20.0f)); g.drawFittedText (u8 ("Kein Muster: Der Arpeggiator spielt einfach nach \"Richtung\".\nOben ein Muster w\xc3\xa4hlen, oder hier hineinzeichnen f\xc3\xbcr ein eigenes."), getLocalBounds().reduced (20), Justification::centred, 3); return; }
        g.drawText (u8 ("h\xc3\xb6" "chster"), Rectangle<float> (8, 6, kLeft - 12, 16), Justification::centredLeft); g.drawText ("tiefste", Rectangle<float> (8, kGridH - 8, kLeft - 12, 16), Justification::centredLeft); g.drawText ("Taste", Rectangle<float> (8, 0.5f * kGridH - 4, kLeft - 12, 16), Justification::centredLeft); g.setColour (kAmber); static const char* const names[] { "St\xc3\xa4rke", "L\xc3\xa4nge", "Wirbel", "Zufall", "Oktave", "Akkord", "F\xc3\xa4" "chern" }; g.drawText (u8 (names[s.lane]), Rectangle<float> (8, kLaneTop, kLeft - 12, 18), Justification::centredLeft);
        for (int r = 0; r <= 8; ++r) { g.setColour (kPaper.withAlpha (0.12f)); g.fillRect (kLeft, 6.0f + (float) r * row, w - kLeft - 10.0f, 1.0f); }
        for (int i = 0; i < s.n; ++i)
        {
            const auto st = wts::ArpStep::from (s.p.s[(size_t) i]); const float x = kLeft + (float) i * c; if (i == s.at) { g.setColour (kPaper.withAlpha (0.16f)); g.fillRect (x, 6.0f, c, (float) getHeight() - 14.0f); } g.setColour (kPaper.withAlpha (i % 4 == 0 ? 0.35f : 0.12f)); g.fillRect (x, 6.0f, 1.0f, (float) getHeight() - 14.0f);
            if (! st.on) continue; const float lasts = jmin (1.0f, 0.05f * (float) st.len) * c - (st.len >= wts::ArpStep::kTie ? 0.0f : 2.0f); const int from = st.chord == 0 ? st.tone : 0, to = st.chord == 0 ? st.tone : 3;
            for (int tone = from; tone <= to; ++tone) { const float y = 6.0f + (7.0f - (float) tone) * row; for (int q = 0; q < st.roll; ++q) { g.setColour (kAmber.withAlpha (0.3f + 0.7f * (float) st.vel / 127.0f)); g.fillRoundedRectangle (x + 1.0f + lasts * (float) q / (float) st.roll, y + 1.5f, jmax (2.0f, lasts / (float) st.roll - (st.roll > 1 ? 1.5f : 0.0f)), row - 2.0f, 2.0f); } }
            const float v = level (st, s.lane), h = laneH(); g.setColour (kAmber.withAlpha (0.75f)); g.fillRect (x + 2.0f, kLaneTop + (1.0f - v) * h, c - 4.0f, jmax (2.0f, v * h));
        }
        if (hint.isNotEmpty()) { g.setColour (kInk.withAlpha (0.85f)); const auto b = Rectangle<float> (jlimit (kLeft, w - 74.0f, hintX), kLaneTop - 20.0f, 64, 20); g.fillRoundedRectangle (b, 4.0f); g.setColour (kPaper); g.setFont (handFont (assets, 15.0f)); g.drawText (hint, b, Justification::centred); }
        if (s.full) { g.setColour (kInk.withAlpha (0.9f)); g.fillRoundedRectangle (Rectangle<float> (w * 0.5f - 250, 40, 500, 50), 6.0f); g.setColour (kPaper); g.setFont (handFont (assets, 17.0f)); g.drawFittedText (u8 ("Alle vier eigenen Muster sind belegt. Erst eins davon w\xc3\xa4hlen und \xc3\xa4ndern oder leeren."), Rectangle<int> (getWidth() / 2 - 240, 40, 480, 50), Justification::centred, 2); }
    }
    bool ready() { place = proc.arpToDraw(); full = place < 0; repaint(); return place >= 0; }
    void mouseDown (const MouseEvent& e) override
    {
        edit.reset(); full = false; if (e.position.x < kLeft) { place = -1; return; } edit = proc.beginEdit(); if (! ready()) { edit.reset(); return; } inLane = e.position.y >= kLaneTop - 4.0f; empties = e.mods.isRightButtonDown(); const int i = stepAt (e.position.x); auto st = step (i); const int tone = toneAt (e.position.y); if (! inLane && ! empties && st.on && st.tone == tone && st.chord == 0) empties = true; last = i; put (i, e.position.y);
    }
    void mouseDrag (const MouseEvent& e) override { if (edit == nullptr || place < 0) return; const int i = stepAt (e.position.x); for (int k = last; ; k += i > last ? 1 : -1) { put (k, e.position.y); if (k == i) break; } last = i; }
    void mouseUp (const MouseEvent&) override { edit.reset(); hint.clear(); repaint(); }
    int stepAt (float x) const { return jlimit (0, steps() - 1, (int) ((x - kLeft) / cell (steps()))); }
    static int toneAt (float y) { return jlimit (0, 7, 7 - (int) ((y - 6.0f) * 8.0f / kGridH)); }
    wts::ArpStep step (int i) const { return wts::ArpStep::from (proc.playState().arp[(size_t) place].s[(size_t) i]); }
    void put (int i, float y)
    {
        auto st = step (i); if (inLane) { if (! st.on) return; setLevel (st, lane, 1.0f - (y - kLaneTop) / laneH()); hint = word (st, lane); hintX = kLeft + (float) i * cell (steps()) - 20.0f; } else if (empties) st.on = false; else { st.on = true; st.tone = toneAt (y); st.chord = 0; }
        proc.changePlay ([&] (WTSynthProcessor::Play& p) { p.arp[(size_t) place].s[(size_t) i] = st.packed(); }); repaint();
    }
    void fill (const wts::ArpPattern& p) { const auto one = proc.beginEdit(); if (ready()) proc.changePlay ([&] (WTSynthProcessor::Play& s) { s.arp[(size_t) place] = p; }); }
    void clear() { if (which() > wts::kNumArpWorks) fill ({}); }
    WTSynthProcessor& proc; const Assets& assets; int lane = laVel, place = -1, last = 0; bool inLane = false, empties = false, full = false; std::shared_ptr<void> edit; String hint; float hintX = 0; Drawn<State> seen;
};
struct ArpTab final : TilePage
{
    ArpTab (WTSynthProcessor& p, const Assets& as) : TilePage (p, as), pad (p, as)
    {
        struct T { const char *id, *label; int kind; bool plain, pattern; }; static const T tiles[] { { "arp_on", "Arpeggiator an", 2, false, false }, { "arp_latch", "Halten (Latch)", 2, false, false }, { "arp_pat", "Muster", 3, false, false }, { "arp_rate", "Schrittweite", 1, false, false }, { "arp_mode", "Richtung", 1, true, false }, { "arp_gate", "Notenl\xc3\xa4nge", 0, true, false },
            { "arp_oct", "Durchg\xc3\xa4nge", 1, false, false }, { "arp_shift", "H\xc3\xb6her je Durchgang", 0, false, false }, { "arp_swing", "Swing (%)", 0, false, false }, { "arp_plen", "L\xc3\xa4nge (0 = Muster)", 0, false, true }, { "arp_prob", "Wahrscheinlichkeit", 0, false, true }, { "arp_pmode", "Ausgelassen", 1, false, true } };
        for (int i = 0; i < 12; ++i) { const auto t = tiles[i]; tile (t.id, t.label, t.kind, 36 + (i % 6) * 149, 62 + (i / 6) * 52, 145, [this, t] { const bool on = raw ("arp_pat") > 0.5f; return (raw ("arp_on") < 0.5f && String (t.id) != "arp_on") || (t.plain && on) || (t.pattern && ! on); }); }
        addAndMakeVisible (pad); pad.setBounds (36, 170, 888, 256); pad.setComponentID ("arpPad");
        static const char* const names[] { "St\xc3\xa4rke", "L\xc3\xa4nge", "Wirbel", "Zufall", "Oktave", "Akkord", "F\xc3\xa4" "chern" };
        for (int k = 0; k < ArpPad::kLanes; ++k) button ([this, k] { return (pad.lane == k ? "* " : "") + u8 (names[k]); }, [this, k] { pad.lane = k; pad.look(); }, { 36 + k * 84, 432, 84, 34 }, "arpLane" + String (k)).fontHeight = 17.0f;
        static const char* const sequences[] { "Euklid", "Fibonacci", "Collatz", "Pi" };
        button ([this] { return "Zahlen: " + String (sequences[seq]); }, [this] { seq = (seq + 1) % wts::kNumStepSequences; variant = 0; }, { 632, 432, 130, 34 }, "arpNumbers").fontHeight = 17.0f; button ([] { return String ("Vorschlagen"); }, [this] { pad.fill (wts::suggestArp (seq, variant++, pad.steps())); }, { 762, 432, 100, 34 }, "arpSuggest").fontHeight = 17.0f; button ([] { return String ("Leer"); }, [this] { pad.clear(); }, { 862, 432, 62, 34 }, "arpClear").fontHeight = 17.0f;
    }
    void more (Pen& pen) const override { note (pen, "Oben im Bild: welche der gehaltenen Tasten spielt. Ziehen = setzen, Klick auf einen Ton = weg. Unten: der gew\xc3\xa4hlte Wert je Schritt. Ein Werkmuster wird beim Zeichnen nach \"Eigene\" kopiert."); }
    ArpPad pad; int seq = 0, variant = 0;
};
