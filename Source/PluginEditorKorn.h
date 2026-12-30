// Page "Körner" (included by PluginEditor.cpp inside its namespace, after the widgets it uses): the recordings of the two places as a wave, with the place of the grains, the ends of the tape
// or the cuts of the slices drawn into it, and all controls of the source below.
struct KornPicture final : ParamWidget, MultiParam
{
    KornPicture (RangedAudioParameter& pos, const Assets& a, WTSynthProcessor& p) : ParamWidget (pos, a), proc (p)
    {
        for (int k = 0; k < 2; ++k) { auto& q = *p.apvts.getParameter (k == 0 ? "band_a" : "band_b"); ends.prm.push_back (&q); }
    }
    StringArray paramIds() const override { return { "band_a", "band_b" }; }
    float v (wts::KoP k) const { return proc.apvts.getRawParameterValue (wts::kKoParams[k].id)->load(); }
    int choice (wts::KoP k, int count) const { const int x = roundToInt (v (k)); return x < count ? x : 0; }
    static constexpr float kPad = 14.0f;
    float X (double n) const { return kPad + (float) n * ((float) getWidth() - 2.0f * kPad); }
    float at (float x) const { return jlimit (0.0f, 1.0f, (x - kPad) / ((float) getWidth() - 2.0f * kPad)); }

    using Raw = std::shared_ptr<const wts::korn::RawSound>;
    struct Lane { int slot = 0; Raw raw; String name; bool model = false; std::vector<float> cuts; bool operator== (const Lane&) const = default; };
    struct State { std::vector<Lane> lanes; int mode = 0, parts = 0; float a = 0, b = 0, spray = 0; Way way; bool busy = false; bool operator== (const State&) const = default; };
    State state() const
    {
        State s; s.mode = choice (wts::koMode, wts::kNumKornModes); s.parts = wts::kSlicesOf[choice (wts::koSlices, (int) std::size (wts::kSlicesOf))]; s.a = v (wts::koBandA); s.b = v (wts::koBandB); s.spray = v (wts::koSpray); s.way = movement(); s.busy = proc.rawBusy();
        const int src = choice (wts::koSrc, wts::kNumKornSources);
        for (int k = 0; k < 2; ++k) if (src == wts::ksBoth || src == k)
        {
            Lane l; l.slot = k; l.raw = proc.rawSound (k); const auto q = proc.soundSlot (k); l.name = q.empty() ? String() : q.name; l.model = q.sound != nullptr && q.takes == nullptr;
            if (s.mode == wts::kmSlices) { if (s.parts > 0) for (int i = 0; i < s.parts; ++i) l.cuts.push_back ((float) i / (float) s.parts); else l.cuts = heldLane == k && ! moving.empty() ? moving : proc.sliceCuts (k); }
            s.lanes.push_back (std::move (l));
        }
        return s;
    }
    Rectangle<float> laneRect (int i, int n) const { const float h = ((float) getHeight() - 26.0f) / (float) jmax (1, n); return { kPad, 6.0f + (float) i * h, (float) getWidth() - 2.0f * kPad, h - 4.0f }; }

    // Loudest and lowest value per column, both sides together
    static Image draw (const wts::korn::RawSound& r, int w, int h)
    {
        Image im (Image::ARGB, 2 * w, 2 * h, true); Graphics g (im); g.addTransform (AffineTransform::scale (2.0f)); const auto& z = r.zones[r.zones.size() / 2]; const int last = z.level[0].last, cols = w / 2; if (last < 2) return im;
        float top = 1.0e-4f; std::vector<Point<float>> col ((size_t) cols); for (int c = 0; c < cols; ++c)
        {
            const int a = (int) ((int64) last * c / cols), b = jmax (a + 1, (int) ((int64) last * (c + 1) / cols)); float lo = 0, hi = 0; for (int ch = 0; ch < (z.stereo ? 2 : 1); ++ch) { const float* d = z.data (0, ch); for (int i = a; i < b; i += 2) { lo = jmin (lo, d[i]); hi = jmax (hi, d[i]); } }
            col[(size_t) c] = { lo, hi }; top = jmax (top, hi, -lo);
        }
        const float mid = 0.5f * (float) h, k = 0.47f * (float) h / top; for (int c = 0; c < cols; ++c)
        {
            const float x = 2.0f * (float) c + 1.0f + 0.5f * smoothNoise (0.31f * (float) c, 3.0f); g.setColour (kPaper.withAlpha (c % 3 == 0 ? 0.95f : 0.62f)); g.drawLine (x, mid - k * col[(size_t) c].y - 0.5f, x, mid - k * col[(size_t) c].x + 0.5f, 1.3f);
        }
        return im;
    }
    void look() override
    {
        const auto now = state(); dotsWere = dots; dots.clear(); float p[24], l[24]; for (auto& q : now.lanes) { const int n = proc.kornPlaces (q.slot, p, l, 24); for (int i = 0; i < n; ++i) dots.push_back ({ (float) q.slot, roundToInt (X (p[i]) * 2.0f) * 0.5f, roundToInt (l[i] * 8.0f) / 8.0f }); }
        if (seen.due (now)) { repaint(); return; }
        if (dots != dotsWere) for (auto* set : { &dots, &dotsWere }) for (auto& d : *set) repaint (dotRect (d, now).expanded (2.0f).getSmallestIntegerContainer());
    }
    struct Dot { float slot, x, loud; bool operator== (const Dot&) const = default; };
    Rectangle<float> dotRect (const Dot& d, const State& s) const
    {
        for (size_t i = 0; i < s.lanes.size(); ++i) if (s.lanes[i].slot == (int) d.slot) { const auto r = laneRect ((int) i, (int) s.lanes.size()); return { d.x - 4.0f, r.getBottom() - 9.0f, 8.0f, 8.0f }; }
        return {};
    }
    void paint (Graphics& g) override
    {
        const auto s = state(); seen.painted (s); const float w = (float) getWidth(), h = (float) getHeight(); g.setColour (Colours::black.withAlpha (0.24f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        pencilLine (g, { { 4, 4 }, { w - 4, 4 }, { w - 4, h - 4 }, { 4, h - 4 }, { 4, 4 } }, kPaper.withAlpha (0.45f), 1.1f, 5.0f);
        for (size_t i = 0; i < s.lanes.size(); ++i)
        {
            const auto& l = s.lanes[i]; const auto r = laneRect ((int) i, (int) s.lanes.size()); g.setColour (kPaper);
            if (l.raw == nullptr)
            {
                g.setFont (handFont (assets, 22.0f)); g.drawFittedText (l.name.isEmpty() ? (l.slot == 0 ? u8 ("Klang A ist leer: auf der Seite Aufnahme einen Klang w\xc3\xa4hlen oder eine Datei laden") : u8 ("Klang B ist leer: auf der Seite Aufnahme einen Klang w\xc3\xa4hlen oder eine Datei laden")) : l.name + u8 (" wird vorbereitet \xe2\x80\xa6"), r.toNearestInt(), Justification::centred, 1, 0.8f);
                continue;
            }
            auto& c = cache[l.slot]; if (c.raw != l.raw || c.h != (int) r.getHeight()) { c.raw = l.raw; c.h = (int) r.getHeight(); c.image = draw (*l.raw, (int) r.getWidth(), c.h); }
            g.drawImage (c.image, r);
            if (s.mode == wts::kmTape) { const float a = X (jmin (s.a, s.b)), b = X (jmax (s.a, s.b)); g.setColour (kInk.withAlpha (0.55f)); g.fillRect (kPad, r.getY(), a - kPad, r.getHeight()); g.fillRect (b, r.getY(), w - kPad - b, r.getHeight()); }
            if (s.mode == wts::kmSlices)
            {
                g.setFont (handFont (assets, 14.0f)); for (size_t k = 0; k < l.cuts.size(); ++k)
                {
                    const float x = X (l.cuts[k]), nextX = k + 1 < l.cuts.size() ? X (l.cuts[k + 1]) : w - kPad; const bool mine = heldLane == l.slot && held == (int) k; g.setColour (mine ? kAmber : kPaper);
                    pencilLine (g, { { x, r.getY() }, { x, r.getCentreY() }, { x, r.getBottom() } }, mine ? kAmber : kPaper, 1.6f, 3.0f + (float) k); if (nextX - x > 16.0f) { g.setColour (kAmber); g.drawText (String ((int) k + 1), Rectangle<float> (x + 4.0f, r.getY(), 24.0f, 16.0f), Justification::centredLeft, false); }
                }
            }
            if (s.mode == wts::kmGrains)       // where grains can begin: the spray around the position
            {
                const double secs = l.raw->zones[l.raw->zones.size() / 2].seconds, reach = (0.004 + 0.5 * (double) s.spray) / jmax (0.05, secs); const float a = X (jlimit (0.0, 1.0, (double) norm - reach)), b = X (jlimit (0.0, 1.0, (double) norm + reach)); g.setColour (kAmber.withAlpha (0.18f)); g.fillRect (a, r.getY(), b - a, r.getHeight());
            }
            g.setFont (handFont (assets, 15.0f)); g.setColour (kPaper.withAlpha (0.9f)); g.drawText ((l.slot == 0 ? "A: " : "B: ") + l.name + (l.model ? u8 ("  (nur Nachbau, kein Original im Projekt)") : String()), Rectangle<float> (w - 420.0f, r.getY(), 400.0f, 18.0f), Justification::centredRight, true);
        }
        for (auto& d : dots) if (d.loud > 0.0f) { g.setColour (kAmber.withAlpha (0.25f + 0.75f * jmin (1.0f, d.loud))); g.fillEllipse (dotRect (d, s).reduced (1.0f)); }
        auto pebble = [&] (float x) { g.setOpacity (1.0f); g.drawImage (assets.pebble, Rectangle<float> (x - 11.0f, h - 25.0f, 22.0f, 22.0f), RectanglePlacement::stretchToFit); };
        if (s.mode == wts::kmGrains)
        {
            if (s.way.on) { g.setColour (kAmber.withAlpha (0.35f)); g.fillRect (X (jmin (s.way.a, s.way.b)), h - 18.0f, X (jmax (s.way.a, s.way.b)) - X (jmin (s.way.a, s.way.b)), 6.0f); }
            const float x = X (norm); pencilLine (g, { { x, 8.0f }, { x, h * 0.5f }, { x, h - 22.0f } }, kPaper, 1.6f, 9.0f); pebble (x);
        }
        if (s.mode == wts::kmTape) for (float n : { s.a, s.b }) { const float x = X (n); pencilLine (g, { { x, 8.0f }, { x, h * 0.5f }, { x, h - 22.0f } }, kPaper, 1.6f, 9.0f); pebble (x); }
    }
    // --- the mouse: position (grains), the nearer end (tape), a cut (slices)
    int laneAt (float y, const State& s) const { for (size_t i = 0; i < s.lanes.size(); ++i) if (y < laneRect ((int) i, (int) s.lanes.size()).getBottom() + 2.0f) return (int) i; return (int) s.lanes.size() - 1; }
    static int cutNear (const Lane& l, float n, float reach) { int best = -1; for (size_t k = 1; k < l.cuts.size(); ++k) if (std::abs (l.cuts[k] - n) < reach) { reach = std::abs (l.cuts[k] - n); best = (int) k; } return best; }      // the first cut is the beginning and stays
    void mouseDown (const MouseEvent& e) override
    {
        held = -1; heldLane = -1; dragged = false; mode = choice (wts::koMode, wts::kNumKornModes); if (mode == wts::kmGrains && depthDown (e)) return; const auto s = state(); const float n = at (e.position.x);
        if (mode == wts::kmGrains) { held = 0; attachment->beginGesture(); setNorm (n, true); }
        else if (mode == wts::kmTape) { held = std::abs (n - s.a) < std::abs (n - s.b) || (s.a == s.b && n < s.a) ? 0 : 1; ends.set (held, n); }
        else if (! s.lanes.empty() && s.parts == 0) { const auto& l = s.lanes[(size_t) laneAt (e.position.y, s)]; held = cutNear (l, n, 8.0f / ((float) getWidth() - 2.0f * kPad)); if (held > 0) { heldLane = l.slot; moving = l.cuts; } }
        repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (depthDrag (e) || held < 0) return; const float n = at (e.position.x); dragged = true;
        if (mode == wts::kmGrains) setNorm (n, true); else if (mode == wts::kmTape) ends.set (held, n);
        else { const float lo = moving[(size_t) held - 1] + 0.003f, hi = held + 1 < (int) moving.size() ? moving[(size_t) held + 1] - 0.003f : 0.997f; if (lo < hi) moving[(size_t) held] = jlimit (lo, hi, n); }
        repaint();
    }
    void mouseUp (const MouseEvent&) override
    {
        if (depthUp()) return; if (held >= 0) { if (mode == wts::kmGrains) attachment->endGesture(); else if (mode == wts::kmTape) ends.done(); else if (dragged && heldLane >= 0) proc.setSliceCuts (heldLane, moving); }
        held = heldLane = -1; moving.clear(); repaint();
    }
    void mouseDoubleClick (const MouseEvent& e) override      // grains: back to the default; slices: a cut more, or one less
    {
        const auto s = state(); if (s.mode == wts::kmGrains) { resetToDefault(); return; } if (s.mode != wts::kmSlices || s.parts > 0 || s.lanes.empty()) return;
        auto l = s.lanes[(size_t) laneAt (e.position.y, s)]; if (l.raw == nullptr) return; const float n = at (e.position.x); const int k = cutNear (l, n, 8.0f / ((float) getWidth() - 2.0f * kPad));
        if (k > 0) l.cuts.erase (l.cuts.begin() + k); else l.cuts.push_back (n); if (l.cuts.empty() || l.cuts.front() > 0.0f) l.cuts.push_back (0.0f); proc.setSliceCuts (l.slot, l.cuts); repaint();
    }
    WTSynthProcessor& proc; DrawnValues ends; Drawn<State> seen; std::vector<Dot> dots, dotsWere; std::vector<float> moving; int held = -1, heldLane = -1, mode = 0; bool dragged = false;
    struct Cached { Raw raw; int h = 0; Image image; } cache[2];
};

// The slices as notes in their order, to drag into the piano roll of the host
struct SliceDragButton final : Component
{
    SliceDragButton (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as) {}
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (3.0f); const auto q = readingAt (assets, getBounds()); washBehind (g, q, r);
        pencilLine (g, { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() }, q.text, 1.4f, 7.0f); g.setFont (handFont (assets, 19.0f)); g.setColour (q.text); g.drawText (failed ? u8 ("keine Schnitte") : u8 ("Als Melodie \xe2\x86\x97"), getLocalBounds().reduced (6, 0), Justification::centred, true);
    }
    void mouseDown (const MouseEvent&) override { dragged = false; if (failed) repaint(); failed = false; }
    void mouseDrag (const MouseEvent& e) override
    {
        if (dragged || e.getDistanceFromDragStart() < 8) return; dragged = true; const auto f = proc.writeSliceExport(); failed = ! f.existsAsFile();
        if (! failed) DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
        repaint();
    }
    WTSynthProcessor& proc; const Assets& assets; bool dragged = false, failed = false;
};

struct KornTab final : Component, Live
{
    struct Tile { const char* id; const char* label; int kind, modes; };      // kind as in DetailTile; modes: bit 0 grains, 1 tape, 2 slices
    static constexpr Tile kTiles[] = {
        { "korn_level", "Pegel", 0, 7 }, { "korn_mode", "Art", 1, 7 }, { "korn_src", "Klang", 1, 7 }, { "way_korn", "Weg", 1, 7 }, { "korn_semi", "Halbt\xc3\xb6ne", 0, 7 }, { "korn_fine", "Fein (ct)", 0, 7 },
        { "korn_pos", "Position", 0, 1 }, { "korn_scan", "Wandern (s je s)", 0, 1 }, { "korn_size", "Korngr\xc3\xb6\xc3\x9f" "e (ms)", 0, 1 }, { "korn_dens", "K\xc3\xb6rner je Sekunde", 0, 1 }, { "korn_sync", "Im Takt", 1, 1 }, { "korn_spray", "Streuung", 0, 1 },
        { "korn_ptch", "Tonh\xc3\xb6he streuen", 0, 1 }, { "korn_oct", "Oktave dazu", 0, 1 }, { "korn_rev", "R\xc3\xbc" "ckw\xc3\xa4rts", 0, 1 }, { "korn_shape", "Weich / hart", 0, 1 }, { "korn_width", "Breite", 0, 7 }, { nullptr, "", 0, 0 },
        { "band_a", "Band: Anfang", 0, 2 }, { "band_b", "Band: Ende", 0, 2 }, { "band_loop", "Schleife", 1, 2 }, { "band_xf", "\xc3\x9c" "berblenden (ms)", 0, 2 }, { "sch_n", "Scheiben", 1, 4 } };
    KornTab (WTSynthProcessor& p, const Assets& as, std::function<void()> sounds) : proc (p), assets (as)
    {
        auto prm = [&] (const char* id) -> RangedAudioParameter& { return *p.apvts.getParameter (id); };
        picture = std::make_unique<KornPicture> (prm ("korn_pos"), as, p); add (*picture, { 36, 56, 888, 166 }, "kornPicture");
        for (size_t i = 0; i < std::size (kTiles); ++i)
        {
            const auto& t = kTiles[i]; if (t.id == nullptr) continue; const Rectangle<int> r = cell ((int) i); ParamWidget* w = nullptr;
            if (t.kind == 0) { w = new PebbleSlider (prm (t.id), as, false); w->setBounds (r.getX(), r.getY() + 18, 100, 26); } else { w = new ProfileButton (prm (t.id), as); w->setBounds (r.getX(), r.getY() + 16, 140, 30); }
            owned.add (w); addAndMakeVisible (w); items.push_back ({ &t, r, w });
        }
        melody = std::make_unique<SliceDragButton> (p, as); add (*melody, { cell (23).getX(), cell (23).getY() + 14, 140, 34 }, "sliceMidi");
        toSounds = std::make_unique<PencilButton> (as, [] { return u8 ("Kl\xc3\xa4nge w\xc3\xa4hlen \xe2\x86\x92"); }, std::move (sounds)); add (*toSounds, { 36, 452, 170, 34 }, "toSounds");
        find = std::make_unique<PencilButton> (as, [] { return u8 ("Anschl\xc3\xa4ge neu suchen"); }, [this] { for (int k = 0; k < 2; ++k) if (proc.soundSlot (k).cuts.size() > 0) proc.setSliceCuts (k, {}); }); add (*find, { 212, 452, 200, 34 }, "findCuts");
        setInterceptsMouseClicks (false, true);
    }
    ~KornTab() override { proc.uiWantsRaw = false; }
    static Rectangle<int> cell (int i) { return { 36 + (i % 6) * 150, 234 + (i / 6) * 53, 144, 48 }; }
    void add (Component& c, Rectangle<int> r, const String& id) { addAndMakeVisible (c); c.setBounds (r); c.setComponentID (id); }
    void visibilityChanged() override { proc.uiWantsRaw = isVisible(); if (isVisible()) { stepBack(); picture->look(); } }      // the wave is shown before the source is turned up
    int mode() const { const int m = roundToInt (proc.apvts.getRawParameterValue ("korn_mode")->load()); return m < wts::kNumKornModes ? m : 0; }
    bool idle (const Tile& t) const { return (t.modes & (1 << mode())) == 0 || (String (t.id) == "korn_dens" && proc.apvts.getRawParameterValue ("korn_sync")->load() > 0.5f) || (String (t.id) == "band_xf" && proc.apvts.getRawParameterValue ("band_loop")->load() < 0.5f); }
    void stepBack()
    {
        for (auto& it : items) { const float a = idle (*it.t) ? 0.5f : 1.0f; if (it.w->getAlpha() != a) it.w->setAlpha (a); }
        const bool slices = mode() == wts::kmSlices; if (melody->isVisible() != slices) melody->setVisible (slices); const bool own = slices && proc.apvts.getRawParameterValue ("sch_n")->load() < 0.5f && (proc.soundSlot (0).cuts.size() > 0 || proc.soundSlot (1).cuts.size() > 0); if (find->isVisible() != own) find->setVisible (own);
    }
    void look() override { stepBack(); Pen pen { nullptr, assets, {} }; write (pen); list.look (*this, std::move (pen.list)); }
    void paint (Graphics& g) override { Pen pen { &g, assets, {} }; write (pen); list.painted (pen.list); }
    void write (Pen& pen) const
    {
        for (auto& it : items)
        {
            const Colour c = kInk.withMultipliedAlpha (idle (*it.t) ? 0.55f : 1.0f); pen.text (u8 (it.t->label), { it.r.getX(), it.r.getY(), 146, 18 }, 15.0f, c, Justification::centredLeft, true);
            if (it.t->kind == 0) pen.text (shortValue (it.w->param), { it.r.getX() + 102, it.r.getY() + 18, 44, 26 }, 14.0f, c, Justification::centredLeft, true);
        }
        static const char* const notes[] = {
            "Der Klang wird in kurze K\xc3\xb6rner zerlegt und auf der Taste neu gespielt. Im Bild ziehen = Position, der helle Streifen zeigt die Streuung. Pegel 0 = aus.",
            "Der Klang l\xc3\xa4uft wie ein Tonband, h\xc3\xb6her = schneller. Im Bild Anfang und Ende ziehen; die Schleife h\xc3\xa4lt den Ton. Schwanz = am Ende einmal zur\xc3\xbc" "ck und ausklingen. Ungeh\xc3\xb6rt.",
            "Jede Taste ab MIDI-Note 36 spielt eine Scheibe in Originalh\xc3\xb6he. Schnitt ziehen; Doppelklick setzt oder l\xc3\xb6scht einen. \"Als Melodie\" zieht die Reihenfolge als Noten nach FL. Ungeh\xc3\xb6rt." };
        pen.note (u8 (notes[mode()]), { 36, 492, 880, 48 }, 17.0f, 2);
    }
    struct Item { const Tile* t; Rectangle<int> r; ParamWidget* w; };
    WTSynthProcessor& proc; const Assets& assets; std::unique_ptr<KornPicture> picture; std::vector<Item> items; OwnedArray<Component> owned; std::unique_ptr<SliceDragButton> melody; std::unique_ptr<PencilButton> toSounds, find; PageList list;
};
