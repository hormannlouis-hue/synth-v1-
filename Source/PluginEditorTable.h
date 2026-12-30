// Page "Tabelle" (included by PluginEditor.cpp inside its namespace, after the widgets it uses): the own wavetables. Four places of the user and the one of the preset, three ways in:
// a sound (or the sound of the oscillators, frozen), a formula, the bars of the first 64 partials drawn by hand.
struct TableWaves final : Component, Live      // the frames behind each other
{
    TableWaves (WTSynthProcessor& p, const Assets& a, const int& chosen) : proc (p), assets (a), place (chosen) {}
    struct State { wts::own::OwnTablePtr table; bool waits = false; int at = -1; bool operator== (const State&) const = default; };
    State state() const
    {
        const auto p = proc.ownPlace (place); State s { p.table, p.next.isNotEmpty(), -1 }; if (roundToInt (proc.apvts.getRawParameterValue ("o1_own")->load()) != place + 1 || s.table == nullptr) return s;
        const float v = proc.apvts.getRawParameterValue ("wt_pos")->load(); s.at = roundToInt ((proc.uiSounding.load() ? jlimit (0.0f, 1.0f, MoveView::moved (2, v, proc.uiMoves[2].load())) : v) * 63.0f); return s;
    }
    void look() override { if (seen.due (state())) repaint(); }
    void paint (Graphics& g) override
    {
        const auto s = state(); seen.painted (s); const float w = (float) getWidth(), h = (float) getHeight(); g.setColour (Colours::black.withAlpha (0.24f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        pencilLine (g, { { 4, 4 }, { w - 4, 4 }, { w - 4, h - 4 }, { 4, h - 4 }, { 4, 4 } }, kPaper.withAlpha (0.45f), 1.1f, 5.0f); g.setColour (kPaper); g.setFont (handFont (assets, 19.0f));
        if (s.table == nullptr) { g.drawFittedText (s.waits ? u8 ("wird gerechnet \xe2\x80\xa6") : u8 ("Dieser Platz ist leer: Klang, Formel oder Balken"), getLocalBounds().reduced (20), Justification::centred, 2, 0.9f); return; }
        if (s.table != drawn) { drawn = s.table; wts::own::toFrames (*drawn, frames); top = 1.0e-4f; for (float v : frames) top = jmax (top, std::abs (v)); }
        constexpr int kLines = 14, kPoints = 150; const float wide = w - 100.0f, tall = 0.24f * h; auto line = [&] (int f, Colour c, float thick)
        {
            const float back = (float) f / 63.0f, x0 = 16.0f + 66.0f * back, y0 = h - 34.0f - (h - 74.0f) * back; std::vector<Point<float>> pts; const float* d = frames.data() + (size_t) f * 2048;
            for (int i = 0; i < kPoints; ++i) pts.push_back ({ x0 + wide * (float) i / (float) (kPoints - 1), y0 - tall * d[jmin (2047, i * 2048 / (kPoints - 1))] / top }); pencilLine (g, pts, c, thick, 0.7f * (float) f);
        };
        for (int k = kLines; --k >= 0;) line (k * 63 / (kLines - 1), kPaper.withAlpha (0.92f - 0.6f * (float) k / (float) kLines), 1.2f); if (s.at >= 0) line (s.at, kAmber, 2.0f);
        if (s.waits) { g.setColour (kAmber); g.drawText (u8 ("neue wird gerechnet \xe2\x80\xa6"), getLocalBounds().reduced (14, 8), Justification::topRight, false); }
    }
    WTSynthProcessor& proc; const Assets& assets; const int& place; Drawn<State> seen; wts::own::OwnTablePtr drawn; std::vector<float> frames; float top = 1.0f;
};

struct TableBars final : Component, Live      // the partials 1 to 64 of one picture; drawing in it makes the table one drawn by hand
{
    TableBars (WTSynthProcessor& p, const Assets& a, const int& chosen, std::function<int()> writable) : proc (p), assets (a), place (chosen), target (std::move (writable)) {}
    static constexpr float kPad = 12.0f, kTop = 28.0f; using Keys = std::vector<wts::own::Bars>;
    Keys keys() const      // as they stand: drawn ones, else read from the table, else from what oscillator 1 plays
    {
        if (holding) return moving; const auto p = proc.ownPlace (place); if (p.table != nullptr) { if (p.table != keptFor) { keptFor = p.table; kept = wts::own::barsFrom (*p.table, 8); } return kept; }
        const auto version = proc.displayTableVersion(); if (keptFor != nullptr || kept.empty() || version != keptVersion) { keptFor = nullptr; keptVersion = version; kept = proc.barsOfOscillator (0, 4); } return kept;
    }
    struct State { Keys k; int key = 0; bool empty = false; bool operator== (const State&) const = default; };
    State state() const { State s { keys(), 0, proc.ownPlace (place).table == nullptr }; s.key = jlimit (0, jmax (0, (int) s.k.size() - 1), key); return s; }
    void look() override { if (seen.due (state())) repaint(); }
    static float heightOf (uint8_t b) { return b == 0 ? 0.0f : jlimit (0.02f, 1.0f, ((float) b - 105.0f) / 150.0f); }      // 60 dB
    static uint8_t byteAt (float v) { return v < 0.02f ? (uint8_t) 0 : (uint8_t) roundToInt (105.0f + 150.0f * jmin (1.0f, v)); }
    Rectangle<float> tab (int i) const { return { 14.0f + 26.0f * (float) i, 5.0f, 24.0f, 21.0f }; }      // 1 .. n, then + and -
    void paint (Graphics& g) override
    {
        const auto s = state(); seen.painted (s); const float w = (float) getWidth(), h = (float) getHeight(); g.setColour (Colours::black.withAlpha (0.24f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        pencilLine (g, { { 4, 4 }, { w - 4, 4 }, { w - 4, h - 4 }, { 4, h - 4 }, { 4, 4 } }, kPaper.withAlpha (0.45f), 1.1f, 5.0f); const int n = (int) s.k.size(); if (n == 0) return;
        g.setFont (handFont (assets, 17.0f)); for (int i = 0; i < n + 2; ++i) { g.setColour (i == s.key ? kAmber : i < n ? kPaper : kPaper.withAlpha ((i == n ? n < wts::own::kMaxKeys : n > 1) ? 0.9f : 0.3f)); g.drawText (i < n ? String (i + 1) : i == n ? "+" : u8 ("\xe2\x88\x92"), tab (i), Justification::centred, false); }
        g.setColour (kPaper.withAlpha (0.8f)); g.setFont (handFont (assets, 14.0f)); g.drawText (s.empty ? u8 ("Balken von Osz 1: zeichnen legt eine Tabelle an") : u8 ("Bilder, darunter die Teilt\xc3\xb6ne 1 bis 64"), Rectangle<float> (w - 214.0f, 5.0f, 202.0f, 21.0f), Justification::centredRight, true);
        const auto& b = s.k[(size_t) s.key]; const float step = (w - 2.0f * kPad) / (float) wts::own::kBars, tall = h - kTop - 12.0f;
        for (int i = 0; i < wts::own::kBars; ++i) { const float x = kPad + ((float) i + 0.5f) * step, y = tall * heightOf (b[(size_t) i]); g.setColour ((i % 8 == 0 ? kAmber : kPaper).withAlpha (0.85f)); g.drawLine (x, h - 10.0f, x, h - 10.0f - jmax (1.0f, y), step * 0.6f); }
    }
    void set (const MouseEvent& e)
    {
        const float step = ((float) getWidth() - 2.0f * kPad) / (float) wts::own::kBars, tall = (float) getHeight() - kTop - 12.0f; auto at = [&] (Point<float> p) { return jlimit (0, wts::own::kBars - 1, (int) ((p.x - kPad) / step)); }; auto v = [&] (Point<float> p) { return ((float) getHeight() - 10.0f - p.y) / tall; };
        const int a = at (last), b = at (e.position); auto& k = moving[(size_t) jlimit (0, (int) moving.size() - 1, key)]; for (int i = jmin (a, b); i <= jmax (a, b); ++i) { const float t = a == b ? 1.0f : (float) (i - a) / (float) (b - a); k[(size_t) i] = byteAt (v (last) + (v (e.position) - v (last)) * t); }
        last = e.position; repaint();
    }
    void mouseDown (const MouseEvent& e) override
    {
        holding = false; moving = keys(); if (moving.empty()) return; key = jlimit (0, (int) moving.size() - 1, key); const int n = (int) moving.size();
        if (e.position.y < kTop) { for (int i = 0; i < n + 2; ++i) if (tab (i).contains (e.position)) { if (i < n) { key = i; repaint(); } else if (i == n && n < wts::own::kMaxKeys) { moving.insert (moving.begin() + key + 1, moving[(size_t) key]); ++key; give (moving); } else if (i == n + 1 && n > 1) { moving.erase (moving.begin() + key); key = jmin (key, n - 2); give (moving); } } return; }
        holding = true; last = e.position; set (e);
    }
    void mouseDrag (const MouseEvent& e) override { if (holding) set (e); }
    void mouseUp (const MouseEvent&) override { if (holding) { const auto k = moving; holding = false; give (k); } }
    void give (const Keys& k) { const int t = target(); if (t >= 0) proc.ownTableFromBars (t, k); repaint(); }
    void change (const std::function<void (wts::own::Bars&)>& f) { auto k = keys(); if (k.empty()) return; for (auto& b : k) f (b); give (k); }      // in every picture
    WTSynthProcessor& proc; const Assets& assets; const int& place; std::function<int()> target; Drawn<State> seen; Keys moving; mutable Keys kept; mutable wts::own::OwnTablePtr keptFor; mutable std::uint32_t keptVersion = 0; Point<float> last; int key = 0; bool holding = false;
};

struct TableTab final : Component, Live
{
    struct Field final : TextEditor      // the keyboard goes back to the host with Enter, Escape or a click elsewhere
    {
        std::function<void()> enter; void* before = nullptr;
        void mouseDown (const MouseEvent& e) override { if (! hasKeyboardFocus (true)) before = wts::keyboardFocusNow(); TextEditor::mouseDown (e); }
        bool keyPressed (const KeyPress& k) override { if (k == KeyPress::returnKey) { if (enter) enter(); away(); return true; } if (k == KeyPress::escapeKey) { away(); return true; } return TextEditor::keyPressed (k); }
        void away() { giveAwayKeyboardFocus(); if (before != nullptr) { wts::giveKeyboardFocusBack (before); before = nullptr; } }
    };
    TableTab (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as)
    {
        auto button = [&] (const String& id, Rectangle<int> r, std::function<String()> text, std::function<void()> click, float size = 18.0f) { auto* b = new PencilButton (as, std::move (text), std::move (click)); b->fontHeight = size; buttons.add (b); add (*b, r, id); };
        auto fixed = [] (const char* t) { return [s = u8 (t)] { return s; }; };
        for (int k = 0; k < WTSynthProcessor::kOwnPlaces; ++k) button ("tblPlace" + String (k), { 36 + 178 * k, 54, 176, 30 }, [this, k] { return placeName (k); }, [this, k] { choose (k); }, 17.0f);
        waves = std::make_unique<TableWaves> (p, as, place); add (*waves, { 36, 88, 424, 117 }, "tblWaves"); bars = std::make_unique<TableBars> (p, as, place, [this] { return target(); }); add (*bars, { 468, 88, 456, 150 }, "tblBars");
        static const char* const ways[] { "tblFromA", "tblFromB", "tblOrigA", "tblOrigB" }, * const names[] { "Aus Klang A", "Aus Klang B", "Original A", "Original B" };
        for (int k = 0; k < 4; ++k) button (ways[k], { 36 + 107 * k, 209, k == 3 ? 103 : 105, 31 }, fixed (names[k]), [this, k] { if (const int t = target(); t >= 0 && ! proc.ownTableFromSound (t, k % 2, k > 1)) say (k % 2 == 0 ? u8 ("Klang A ist leer: erst auf der Seite Aufnahme einen w\xc3\xa4hlen.") : u8 ("Klang B ist leer: erst auf der Seite Aufnahme einen w\xc3\xa4hlen.")); }, 17.0f);
        button ("tblFreeze", { 36, 242, 105, 31 }, fixed ("Einfrieren"), [this] { if (const int t = target(); t >= 0) proc.freezeSound (t); }); button ("tblClear", { 143, 242, 105, 31 }, fixed ("Leeren"), [this] { if (place < WTSynthProcessor::kPresetPlace) proc.clearOwnTable (place); });
        button ("tblLoad", { 250, 242, 105, 31 }, fixed ("Datei laden"), [this] { browse (false); }, 17.0f); button ("tblSave", { 357, 242, 103, 31 }, fixed ("WAV sichern"), [this] { if (proc.ownPlace (place).table == nullptr) say (u8 ("Dieser Platz ist leer, es gibt nichts zu speichern.")); else browse (true); }, 17.0f);
        button ("tblNoFund", { 468, 242, 113, 31 }, fixed ("Grundton weg"), [this] { bars->change ([] (wts::own::Bars& b) { b[0] = 0; }); }, 17.0f); button ("tblOdd", { 583, 242, 113, 31 }, fixed ("Nur ungerade"), [this] { bars->change ([] (wts::own::Bars& b) { for (size_t i = 1; i < b.size(); i += 2) b[i] = 0; }); }, 17.0f);
        for (int way : { -1, 1 }) button (way < 0 ? "tblDark" : "tblLight", { way < 0 ? 698 : 812, 242, 112, 31 }, fixed (way < 0 ? "Dunkler" : "Heller"), [this, way] { bars->change ([way] (wts::own::Bars& b) { for (size_t i = 1; i < b.size(); ++i) if (b[i] > 0) b[i] = (uint8_t) jlimit (1, 255, (int) b[i] + roundToInt (3.0 * way * std::log2 ((double) i + 1.0) / 0.4)); }); }, 17.0f);      // 3 dB per octave
        addAndMakeVisible (field); field.setBounds (100, 295, 716, 28); field.setComponentID ("tblFormula"); field.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 15.0f, Font::plain))); field.setInputRestrictions (wts::formula::kMaxText);
        field.setColour (TextEditor::backgroundColourId, kInk.withAlpha (0.85f)); field.setColour (TextEditor::textColourId, kPaper); field.setColour (CaretComponent::caretColourId, kAmber); field.setColour (TextEditor::outlineColourId, kPaper.withAlpha (0.7f)); field.setColour (TextEditor::focusedOutlineColourId, kAmber);
        field.enter = [this] { compute(); }; field.setText (wts::formula::kExamples[0].text, false); button ("tblCompute", { 822, 293, 102, 32 }, fixed ("Rechnen"), [this] { compute(); });
        for (int k = 0; k < wts::formula::kNumExamples && k < 15; ++k) button ("tblExample" + String (k), { 36 + 178 * (k % 5), 350 + 31 * (k / 5), 176, 29 }, [k] { return u8 (wts::formula::kExamples[k].name); }, [this, k] { field.setText (wts::formula::kExamples[k].text, false); compute(); }, 15.0f);
        static const char* const own[] { "o1_own", "o2_own", "o3_own" }; for (int k = 0; k < 3; ++k) { auto* w = new ProfileButton (*p.apvts.getParameter (own[k]), as); choices.add (w); addAndMakeVisible (w); w->setBounds (112 + 296 * k, 450, 200, 32); }
        setInterceptsMouseClicks (false, true); choose (0);
    }
    void browse (bool save)
    {
        const auto name = File::createLegalFileName (u8 (proc.ownPlace (place).table != nullptr ? proc.ownPlace (place).table->name.c_str() : "Tabelle")); chooser = std::make_unique<FileChooser> (u8 (save ? "Tabelle als WAV speichern" : "Wavetable oder Aufnahme laden"), File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (save ? name + ".wav" : String()), save ? "*.wav" : "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a");
        chooser->launchAsync (save ? FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting : FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<TableTab> (this), save, from = place] (const FileChooser& c) { if (safe != nullptr && c.getResult() != File()) safe->take (c.getResult(), save, from); });
    }
    void take (const File& f, bool save, int from)
    {
        if (save) { say (proc.saveOwnTable (from, f.withFileExtension ("wav")) ? u8 ("wird gespeichert \xe2\x80\xa6") : u8 ("Dieser Platz ist leer, es gibt nichts zu speichern.")); return; }
        if (const int t = target(); t >= 0) { if (importFile != nullptr && ! isTable (f)) importFile (f, t); else proc.ownTableFromFile (t, f); }      // a recording goes through the import window
    }
    std::function<bool (const File&)> isTable; std::function<void (const File&, int)> importFile;
    void add (Component& c, Rectangle<int> r, const String& id) { addAndMakeVisible (c); c.setBounds (r); c.setComponentID (id); }
    String placeName (int k) const { const auto p = proc.ownPlace (k); return (k == place ? "* " : "") + (k == WTSynthProcessor::kPresetPlace ? String ("Preset") : String (k + 1)) + ": " + (p.table != nullptr ? u8 (p.table->name.c_str()) : p.next.isNotEmpty() ? u8 ("\xe2\x80\xa6") : String ("leer")); }
    void choose (int k) { place = k; if (const auto t = proc.ownPlace (k).table; t != nullptr && t->kind == wts::own::kFormula) field.setText (u8 (t->text.c_str()), false); say ({}); waves->look(); bars->key = 0; bars->look(); }
    int target()      // the place a new table goes to: the chosen one; from the place of the preset to the first empty one of the user
    {
        if (place < WTSynthProcessor::kPresetPlace) { say ({}); return place; }
        for (int k = 0; k < WTSynthProcessor::kPresetPlace; ++k) if (const auto p = proc.ownPlace (k); p.table == nullptr && p.next.isEmpty()) { place = k; say ({}); return k; }
        say (u8 ("Alle vier Pl\xc3\xa4tze sind belegt: erst einen w\xc3\xa4hlen, er wird ersetzt.")); return -1;
    }
    void compute()
    {
        const int t = target(); if (t < 0) return; String error; int at = 0; if (! proc.ownTableFromFormula (t, field.getText(), error, at, chosenFrame())) { say ("Zeichen " + String (at + 1) + ": " + error); field.setHighlightedRegion ({ at, jmin (at + 1, field.getTotalNumChars()) }); }
    }
    int chosenFrame() const { const int n = (int) bars->state().k.size(); return n > 1 ? roundToInt (63.0f * (float) bars->state().key / (float) (n - 1)) : 0; }      // the picture chosen among the bars: `sel`
    void say (const String& s) { notice = s; }
    void look() override
    {
        if (const auto e = proc.takeTableProblem(); e.isNotEmpty()) say (e); Pen pen { nullptr, assets, {} }; write (pen); list.look (*this, std::move (pen.list));
    }
    void paint (Graphics& g) override { Pen pen { &g, assets, {} }; write (pen); list.painted (pen.list); }
    String about() const
    {
        if (field.hasKeyboardFocus (true)) return u8 ("rand w\xc3\xbcrfelt in jedem Bild neu (anderswo hei\xc3\x9ft das rrnd, geht auch), rfix in allen gleich; in = was der Platz jetzt enth\xc3\xa4lt, sel = davon das an den Balken gew\xc3\xa4hlte Bild.");
        const auto p = proc.ownPlace (place); if (p.next.isNotEmpty()) return u8 ("Die neue Tabelle wird gerechnet; bis dahin klingt weiter, was vorher da war."); if (p.table == nullptr) return u8 ("x \xe2\x88\x92" "1 bis 1 und w 0 bis 1 im Zyklus, y 0 bis 1 und z \xe2\x88\x92" "1 bis 1 \xc3\xbc" "ber die 64 Bilder; mit q beschreibt die Formel Teilt\xc3\xb6ne.");
        const auto& t = *p.table; if (t.kind == wts::own::kFile) { const int n = String (t.text).getIntValue(); return u8 ("Aus einer WAV-Datei mit ") + String (n) + (n == 1 ? " Bild" : " Bildern") + (n > 64 ? u8 (", davon 64 gleichm\xc3\xa4\xc3\x9fig ausgew\xc3\xa4hlt.") : n < 64 ? u8 (", dazwischen gleichm\xc3\xa4\xc3\x9fig \xc3\xbc" "bergeblendet.") : String (".")); }
        if (t.kind == wts::own::kOriginal) return u8 ("Echte Wellenz\xc3\xbcge der Aufnahme mit ihren Phasen") + (t.sure < 0.5f ? u8 (". Die Tonh\xc3\xb6he war unsicher (") + String (t.sure, 2) + u8 ("): ein einzelner, gehaltener Ton geht besser.") : u8 (", Tonh\xc3\xb6he sicher erkannt (") + String (t.sure, 2) + ").");
        if (t.kind == wts::own::kSound) return t.sure < 0.5f ? u8 ("Aus einem Klang. Seine Tonh\xc3\xb6he war unsicher (") + String (t.sure, 2) + u8 ("): ein einzelner, gehaltener Ton geht besser.") : u8 ("Aus einem Klang, Tonh\xc3\xb6he sicher erkannt (") + String (t.sure, 2) + ").";
        if (t.kind == wts::own::kFrozen) return u8 ("Eingefroren: Oszillatoren und Verformer, Position 0 bis 1 von Osz 1, ohne Filter und Bewegung. Verformer jetzt ausschalten, sie sind schon darin."); if (t.kind == wts::own::kFormula) return u8 ("Aus einer Formel. Ungeh\xc3\xb6rt."); return u8 ("Von Hand gezeichnet. Ungeh\xc3\xb6rt.");
    }
    void write (Pen& pen) const
    {
        pen.text ("Formel", { 36, 295, 62, 28 }, 18.0f, kInk, Justification::centredLeft, true); pen.text (notice.isNotEmpty() ? notice : about(), { 36, 326, 888, 22 }, 16.0f, kInk, Justification::centredLeft, true);
        for (int k = 0; k < 3; ++k) pen.text ("Osz " + String (k + 1), { 40 + 296 * k, 450, 70, 32 }, 18.0f, kInk, Justification::centredLeft, true);
        pen.note (u8 ("Hier w\xc3\xa4hlen, welcher Oszillator eine eigene Tabelle spielt; Aus = die Tabelle aus der Liste. Einfrieren macht aus dem jetzigen Klang der Oszillatoren eine Tabelle. Balken ziehen oder Bilder dazunehmen (+) zeichnet von Hand weiter."), { 36, 492, 880, 48 }, 17.0f, 2);
    }
    WTSynthProcessor& proc; const Assets& assets; int place = 0; String notice; std::unique_ptr<TableWaves> waves; std::unique_ptr<TableBars> bars; OwnedArray<PencilButton> buttons; OwnedArray<ProfileButton> choices; Field field; PageList list; std::unique_ptr<FileChooser> chooser;
};
