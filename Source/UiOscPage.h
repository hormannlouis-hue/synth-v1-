// The oscillator hub of the detail pages (included by PluginEditor.cpp outside its namespace, after UiModStrip.h).

// The classes below keep external linkage, like the other pages. In a header GCC would warn that they build on types of the
// anonymous namespace; this header has one includer, so the warning does not apply.
#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif

// Where the copies of a unison lie (across) and how loud each one is (up), for oscillator 1 or 2. A sketch from the settings: what the matrix
// moves is not in it, and "Zufall" (new on every note) is drawn as evenly spread stretches.
struct UniPicture final : Display
{
    UniPicture (WTSynthProcessor& p, const Assets& a, int oscillator) : Display (p.apvts, a), osc (oscillator) {}
    std::vector<const char*> ids() const override
    {
        if (osc == 0) return { "unison", "o1_uni_crv", "o1_uni_blend", "uni_shape" };
        return { "osc2_unison", "o2_uni_crv", "o2_uni_blend" };
    }
    int copies() const { return jlimit (1, 7, roundToInt (v (osc == 0 ? "unison" : "osc2_unison")) + (osc == 0 ? 1 : 0)); }      // "unison" is a list from "1", "osc2_unison" a number
    void paint (Graphics& g) override
    {
        frame (g);
        const int n = copies(), curve = roundToInt (v (osc == 0 ? "o1_uni_crv" : "o2_uni_crv"));
        double place[7] {}; float base[7] {}, level[7] {};
        if (curve == wts::ucAsBefore) for (int u = 0; u < n; ++u) place[u] = wts::uni::evenly (u, n);
        else wts::uni::placesOf (curve, n, false, place, [] (int) { return 0.5; });
        const float shape = osc == 0 ? v ("uni_shape") : 0.0f;
        for (int u = 0; u < n; ++u) base[u] = 1.0f + 0.6f * shape * (1.0f - std::abs ((float) wts::uni::evenly (u, n)));
        wts::uni::blended (v (osc == 0 ? "o1_uni_blend" : "o2_uni_blend"), n, base, level);
        float top = 1.0e-3f; for (int u = 0; u < n; ++u) top = jmax (top, level[u]);
        const float w = (float) getWidth(), h = (float) getHeight(), floor = h - 12.0f, mid = w * 0.5f, half = w * 0.5f - 24.0f;
        pencilLine (g, { { 14.0f, floor }, { w - 14.0f, floor } }, kPaper.withAlpha (0.4f), 0.9f, 2.0f);
        pencilLine (g, { { mid, 9.0f }, { mid, floor } }, kPaper.withAlpha (0.18f), 0.8f, 7.0f);
        for (int u = 0; u < n; ++u)
        {
            const float x = mid + half * (float) place[u], y = floor - (floor - 14.0f) * level[u] / top;
            pencilLine (g, { { x, floor }, { x, y } }, kAmber, 2.4f, (float) u + 3.0f);
            g.setColour (kPaper); g.fillEllipse (x - 3.0f, y - 3.0f, 6.0f, 6.0f);
        }
    }
    const int osc;
};

// One page for all sources of the voice: a row of four switches, below it framed sections. Oscillator 1 and 2 have their wave, their unison and
// their phase tools side by side; "Mehr" puts the settings of the whole voice in place of the phase tools.
struct OscHub final : Component, Live
{
    enum Source { osc1 = 0, osc2, osc3, subNoise, kSources };
    static constexpr int kW = 288, kRowH = 48;
    static int sectionX (int s) { return 36 + s * 300; }

    OscHub (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as)
    {
        setInterceptsMouseClicks (false, true);
        for (int i = 0; i < 2; ++i)
        {
            waves[i] = std::make_unique<WaveDisplay> (p, as, i); addChildComponent (*waves[i]); waves[i]->setBounds (sectionX (0) + 8, 118, kW - 16, 108); waves[i]->setComponentID ("oscWave" + String (i + 1));
            unis[i] = std::make_unique<UniPicture> (p, as, i); addChildComponent (*unis[i]); unis[i]->setBounds (sectionX (1) + 8, 118, kW - 16, 90); unis[i]->setComponentID ("uniPicture" + String (i + 1));
        }
        static const char* const names[kSources] = { "Osz 1", "Osz 2", "Osz 3", "Sub & Rauschen" };
        for (int i = 0; i < kSources; ++i)
        {
            bar[i] = std::make_unique<PencilButton> (as, [this, i] { return String (i == source ? "* " : "") + names[i]; }, [this, i] { show (i); }, kPaper);
            addAndMakeVisible (*bar[i]); bar[i]->setBounds (36 + i * 160, 60, i == subNoise ? 200 : 156, 32); bar[i]->setComponentID ("oscSrc" + String (i));
        }
        moreBtn = std::make_unique<PencilButton> (as, [this] { return String (more ? "Weniger" : "Mehr"); }, [this] { setMore (! more); }, kPaper);
        addChildComponent (*moreBtn); moreBtn->setBounds (sectionX (2) + kW - 96, 96, 92, 26); moreBtn->setComponentID ("oscMore"); moreBtn->fontHeight = 18.0f;

        constexpr int one = 1 << osc1, two = 1 << osc2, three = 1 << osc3, sub = 1 << subNoise;
        // oscillator 1
        add (one, anyView, "wt_table", "Wavetable", 1, 0, 0, 234, true);
        add (one, anyView, "wt_pos", "Position", 0, 0, 0, 282);            add (one, anyView, "osc1_level", "Pegel", 0, 0, 1, 282);
        add (one, anyView, "way_o1", "Weg", 1, 0, 0, 330);                 add (one, anyView, "wt_smooth", "Tabellen weich lesen", 2, 0, 1, 330);
        add (one, anyView, "unison", "Kopien", 1, 1, 0, 216);              add (one, anyView, "detune", "Verstimmung", 0, 1, 1, 216);
        add (one, anyView, "spread", "Breite", 0, 1, 0, 264);              add (one, anyView, "o1_uni_crv", "Verteilung", 1, 1, 1, 264);
        add (one, anyView, "o1_uni_blend", "Au\xc3\x9f" "enkopien", 0, 1, 0, 312); add (one, anyView, "uni_shape", "Unisono-Form", 0, 1, 1, 312);
        add (one, anyView, "uni_wt_spread", "WT-Streuung", 0, 1, 0, 360);  add (one, anyView, "uni_rand_phase", "Zufallsphase", 2, 1, 1, 360);
        add (one, anyView, "uni_sym", "Seiten ausgeglichen", 2, 1, 0, 408);
        add (one, plainView, "osc_warp", "Phasen-Warp", 0, 2, 0, 132);     add (one, plainView, "sync_ratio", "Hard Sync", 0, 2, 1, 132);
        add (one, plainView, "pm_depth", "PM-Tiefe", 0, 2, 0, 180);        add (one, plainView, "pm_ratio", "PM-Verh\xc3\xa4" "ltnis", 1, 2, 1, 180);
        add (one, plainView, "ring_mix", "Ringmod", 0, 2, 0, 228);         add (one, plainView, "ring_ratio", "Ring-Verh\xc3\xa4" "ltnis", 1, 2, 1, 228);
        add (one, plainView, "pm_env_amt", "PM-H\xc3\xbc" "llkurve", 0, 2, 0, 300);
        add (one, plainView, "pm_env_a", "PM: Anstieg (ms)", 0, 2, 0, 348); add (one, plainView, "pm_env_d", "PM: Abklingen (ms)", 0, 2, 1, 348);
        // oscillator 2
        add (two, anyView, "osc2_table", "Tabelle", 1, 0, 0, 234);         add (two, anyView, "osc2_route", "Art", 1, 0, 1, 234);
        add (two, anyView, "osc2_semi", "Halbt\xc3\xb6ne", 0, 0, 0, 282);  add (two, anyView, "osc2_fine", "Fein (ct)", 0, 0, 1, 282);
        add (two, anyView, "osc2_pos", "Position", 0, 0, 0, 330);          add (two, anyView, "osc2_level", "Pegel", 0, 0, 1, 330);
        add (two, anyView, "osc2_pan", "Panorama", 0, 0, 0, 378);          add (two, anyView, "way_o2", "Weg", 1, 0, 1, 378);
        add (two, anyView, "wt_smooth", "Tabellen weich lesen", 2, 0, 0, 426);
        add (two, anyView, "osc2_unison", "Kopien", 0, 1, 0, 216);         add (two, anyView, "osc2_detune", "Verstimmung (ct)", 0, 1, 1, 216);
        add (two, anyView, "osc2_spread", "Breite", 0, 1, 0, 264);         add (two, anyView, "o2_uni_crv", "Verteilung", 1, 1, 1, 264);
        add (two, anyView, "o2_uni_blend", "Au\xc3\x9f" "enkopien", 0, 1, 0, 312); add (two, anyView, "uni_rand_phase", "Zufallsphase", 2, 1, 1, 312);
        add (two, anyView, "uni_sym", "Seiten ausgeglichen", 2, 1, 0, 360);
        add (two, plainView, "osc2_pw", "Pulsbreite", 0, 2, 0, 132);       add (two, plainView, "osc2_phase", "Startphase", 0, 2, 1, 132);
        add (two, plainView, "o2_w1", "Verformer 1", 1, 2, 0, 180);        add (two, plainView, "o2_w1a", "St\xc3\xa4rke 1", 0, 2, 1, 180, false, "o2_w1");
        add (two, plainView, "o2_w2", "Verformer 2", 1, 2, 0, 228);        add (two, plainView, "o2_w2a", "St\xc3\xa4rke 2", 0, 2, 1, 228, false, "o2_w2");
        // the whole voice, behind "Mehr" of oscillator 1 and 2
        add (one | two, moreView, "drift_cents", "Drift", 0, 2, 0, 132);   add (one | two, moreView, "drift_mode", "Drift-Art", 1, 2, 1, 132);
        add (one | two, moreView, "var_amt", "Varianz", 0, 2, 0, 180);     add (one | two, moreView, "voice_var", "Varianz: Klang/Raum", 0, 2, 1, 180);
        add (one | two, moreView, "timbre_drift", "Lebendig", 0, 2, 0, 228); add (one | two, moreView, "timbre_rate", "Lebendig: Tempo", 0, 2, 1, 228);
        add (one | two, moreView, "voice_width", "Breite (Stimme)", 0, 2, 0, 276); add (one | two, moreView, "voice_spread", "Akkord auff\xc3\xa4" "chern", 0, 2, 1, 276);
        add (one | two, moreView, "uni_low", "Unten schmaler", 0, 2, 0, 324); add (one | two, moreView, "osc_os", "2x Oversampling", 2, 2, 1, 324);
        add (one | two, moreView, "fund_remove", "Fundament entfernen", 2, 2, 0, 372);
        // oscillator 3
        add (three, anyView, "osc3_table", "Tabelle", 1, 0, 0, 132, true);
        add (three, anyView, "osc3_route", "Art", 1, 0, 0, 180);           add (three, anyView, "way_o3", "Weg", 1, 0, 1, 180);
        add (three, anyView, "o3_own", "Eigene Tabelle", 1, 0, 0, 228, true);
        add (three, anyView, "osc3_level", "Pegel", 0, 1, 0, 132);         add (three, anyView, "osc3_pos", "Position/Farbe", 0, 1, 1, 132);
        add (three, anyView, "osc3_semi", "Halbt\xc3\xb6ne", 0, 1, 0, 180); add (three, anyView, "osc3_fine", "Fein (ct)", 0, 1, 1, 180);
        // sub oscillator, noise, click
        add (sub, anyView, "sub_level", "Pegel", 0, 0, 0, 132);            add (sub, anyView, "sub_wave", "Welle", 1, 0, 1, 132);
        add (sub, anyView, "sub_oct", "Oktave", 1, 0, 0, 180);             add (sub, anyView, "sub_ext", "Sub-Form", 1, 0, 1, 180);
        add (sub, anyView, "sub_bypass", "Verzerrung", 1, 0, 0, 228);      add (sub, anyView, "sub_phase", "Sub-Phase", 0, 0, 1, 228);
        add (sub, anyView, "noise_level", "Rauschen", 0, 1, 0, 132);       add (sub, anyView, "noise_color", "Rauschfarbe", 0, 1, 1, 132);
        add (sub, anyView, "noise_hp", "Rausch-Hochpass", 0, 1, 0, 180);   add (sub, anyView, "way_noise", "Weg", 1, 1, 1, 180);
        add (sub, anyView, "noise_post", "Rauschen nach Filter", 2, 1, 0, 228);
        add (sub, anyView, "click_level", "Rausch-Klick", 0, 2, 0, 132);   add (sub, anyView, "click_ms", "Klick-Zeit", 0, 2, 1, 132);
        add (sub, anyView, "click_color", "Klick-Farbe", 1, 2, 0, 180);    add (sub, anyView, "click_pre_flt", "Klick vor Filter", 2, 2, 1, 180);
        show (osc1);
    }

    enum View { anyView = 0, plainView, moreView };
    struct Tile { int sources = 0, view = anyView, kind = 0; String label; Rectangle<int> r; ParamWidget* w = nullptr; std::atomic<float>* sw = nullptr; };

    void add (int sources, int view, const char* id, const char* label, int kind, int section, int col, int y, bool wide = false, const char* switchId = nullptr)
    {
        auto& prm = *proc.apvts.getParameter (id);
        const Rectangle<int> r (sectionX (section) + 8 + col * 140, y, wide ? 272 : 132, 46);
        ParamWidget* w = nullptr;
        if (kind == 0) { w = new PebbleSlider (prm, assets, false); w->setBounds (r.getX(), y + 19, 88, 26); }
        else if (kind == 1) { w = new ProfileButton (prm, assets); w->setBounds (r.getX(), y + 17, r.getWidth(), 30); }
        else { w = new BudToggle (prm, assets); w->setBounds (r.getX(), y + 15, 32, 32); }
        w->note = noteFor (id);
        owned.add (w); addChildComponent (w);
        tiles.push_back ({ sources, view, kind, u8 (label), r, w, switchId != nullptr ? proc.apvts.getRawParameterValue (switchId) : nullptr });
    }
    static String noteFor (const String& id)      // what the two former tabs explained at the foot of the page, shown in the status bar
    {
        if (id == "pm_depth" || id == "pm_ratio") return u8 ("PM: ein Oszillator verbiegt den anderen (Glocken, Tasten)");
        if (id.startsWith ("pm_env")) return u8 ("Die PM-H\xc3\xbc" "llkurve macht den Anschlag hell");
        if (id == "spread" || id == "osc2_spread") return u8 ("Osz 1 und 2 wandern gegenl\xc3\xa4" "ufig nach au\xc3\x9f" "en, der Bass bleibt mittig");
        if (id == "voice_spread") return u8 ("Jede weitere Taste bekommt einen eigenen Platz");
        if (id == "o1_uni_crv" || id == "o2_uni_crv") return u8 ("Wo die inneren Kopien sitzen; Zufall w\xc3\xbcrfelt bei jeder Note neu");
        if (id == "o1_uni_blend" || id == "o2_uni_blend") return u8 ("Bei 0 bleibt nur die Mitte");
        if (id == "uni_sym") return u8 ("Links und rechts gleich viel Hohes und Tiefes");
        if (id == "wt_smooth") return u8 ("Kein Knick zwischen zwei Bildern");
        return {};
    }
    bool shows (const Tile& t) const { return (t.sources >> source & 1) != 0 && (t.view == anyView || (t.view == moreView) == more); }
    void arrange()
    {
        for (auto& t : tiles) t.w->setVisible (shows (t));
        for (int i = 0; i < 2; ++i) { waves[i]->setVisible (source == i); unis[i]->setVisible (source == i); }
        moreBtn->setVisible (source == osc1 || source == osc2);
        dim(); repaint();
    }
    void show (int s) { source = s; arrange(); }
    void setMore (bool on) { more = on; arrange(); }
    void dim() { for (auto& t : tiles) if (t.sw != nullptr && shows (t)) { const float a = t.sw->load() < 0.5f ? 0.5f : 1.0f; if (! juce::exactlyEqual (t.w->getAlpha(), a)) t.w->setAlpha (a); } }      // its function is off

    void look() override { dim(); Pen pen { nullptr, assets, {} }; write (pen); list.look (*this, std::move (pen.list)); }
    void paint (Graphics& g) override
    {
        for (int s = 0; s < 3; ++s)
        {
            if (source == osc3 && s == 2) continue;
            const float x0 = (float) sectionX (s), x1 = x0 + (float) kW, y0 = 96.0f, y1 = 528.0f;
            pencilLine (g, { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 }, { x0, y0 } }, kPaper.withAlpha (0.5f), 1.1f, 5.0f + (float) s);
        }
        Pen pen { &g, assets, {} }; write (pen); list.painted (pen.list);
    }
    void write (Pen& pen) const
    {
        static const char* const heads[kSources][3] = {
            { "Welle und Klang", "Unisono", "Phase, PM, Ring" },
            { "Welle, Stimmung, Weg", "Unisono", "Phase und Form" },
            { "Tabelle und Weg", "Pegel und Stimmung", "" },
            { "Sub", "Rauschen", "Klick" } };
        for (int s = 0; s < 3; ++s)
        {
            const bool voice = more && s == 2 && (source == osc1 || source == osc2);
            const String head = u8 (voice ? "Ganze Stimme" : heads[source][s]);
            if (head.isNotEmpty()) pen.text (head, { sectionX (s) + 8, 99, 180, 20 }, 18.0f, kPaper, Justification::centredLeft, true);
        }
        for (auto& t : tiles)
        {
            if (! shows (t)) continue;
            const bool off = t.sw != nullptr && t.sw->load() < 0.5f;
            pen.text (t.label, t.r.withHeight (18), 16.0f, off ? kPaper.withMultipliedAlpha (0.55f) : kPaper, Justification::centredLeft, true);
            if (t.kind == 0) pen.text (shortValue (t.w->param), { t.r.getX() + 90, t.r.getY() + 19, 44, 26 }, 14.0f, kPaper, Justification::centredLeft, true);
        }
        if (source == osc1 && ! more) pen.text (u8 ("Helligkeit im Anschlag"), { sectionX (2) + 8, 276, 272, 20 }, 16.0f, kPaper, Justification::centredLeft, true);
    }

    WTSynthProcessor& proc; const Assets& assets; int source = osc1; bool more = false;
    std::vector<Tile> tiles; OwnedArray<Component> owned; std::unique_ptr<WaveDisplay> waves[2]; std::unique_ptr<UniPicture> unis[2];
    std::unique_ptr<PencilButton> bar[kSources], moreBtn; PageList list;
};

#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic pop
#endif
