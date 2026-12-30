// The window that turns a recording into a wavetable (UI/UX order, stage 4B; included by PluginEditor.cpp inside its namespace, after PluginEditorTable.h).
// It covers the whole editor. Decoding and analysis run in threads of their own (TableMaker.h); nothing is remembered from one import to the next.

// A file that already is a wavetable goes in as it is, without this window: with a "clm " chunk always, without one only when it is short enough to be one (a multiple of 2048, at most 256 frames).
inline bool isWavetableFile (const File& f)
{
    if (! f.hasFileExtension ("wav") || f.getSize() > (int64) wts::own::kMostFileBytes) return false;
    MemoryBlock b; if (! f.loadFileAsData (b)) return false;
    wts::own::WaveFile w; std::string error;
    return wts::own::readWaveFile (static_cast<const uint8_t*> (b.getData()), b.getSize(), w, error) && (w.named || w.count <= 256);
}

#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wsubobject-linkage"      // as in the other headers of the editor
#endif
struct ImportOverlay final : Component, Live
{
    struct Loaded { std::shared_ptr<const wts::own::ImportClip> clip; bool cut = false; };
    struct Shown { wts::own::Imported r; std::vector<float> frames; };      // frames: 64 x 2048 as the table plays them

    static String german (double v, int places) { return String (v, places).replaceCharacter ('.', ','); }
    static String noteName (double hz)      // as FL counts: C5 = middle C
    {
        static const char* const nn[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" };
        const int m = roundToInt (69.0 + 12.0 * std::log2 (hz / 440.0)); return m >= 0 && m < 128 ? nn[m % 12] + String (m / 12) : String ("?");
    }
    // "A4", "f#3", "220", "220 Hz", "218,2 Smp": the period in samples of a recording at `rate`; 0 = not understood
    static double periodFrom (String s, double rate)
    {
        s = s.trim().toLowerCase().replaceCharacter (',', '.'); if (s.isEmpty()) return 0.0;
        double period = 0.0;
        if (const auto c = s[0]; c >= 'a' && c <= 'h')
        {
            static const int step[] { 9, 10, 0, 2, 4, 5, 7, 11 }; int semi = step[c - 'a']; int at = 1;      // German: h is the note below c, b the one below h
            if (s[at] == '#') { ++semi; ++at; }
            const auto rest = s.substring (at); if (rest.isEmpty() || ! rest.containsOnly ("-0123456789")) return 0.0;
            period = rate / (440.0 * std::exp2 ((semi + 12 * rest.getIntValue() - 69) / 12.0));
        }
        else
        {
            const bool samples = s.contains ("s"); const auto number = s.initialSectionContainingOnly ("0123456789."); const double v = number.getDoubleValue();
            const auto unit = s.substring (number.length()).trim(); if (v <= 0.0 || (unit.isNotEmpty() && unit != "hz" && ! unit.startsWith ("s"))) return 0.0;
            period = samples ? v : rate / v;
        }
        return period >= 4.0 && period <= rate / 20.0 ? period : 0.0;
    }

    // ------------------------------------------------ the recording with its cuts and the two grips
    struct Wave final : Component
    {
        explicit Wave (ImportOverlay& o) : over (o) {}
        float xOf (double sample) const { return (float) ((sample - from) / (to - from) * (getWidth() - 16) + 8.0); }
        double sampleAt (float x) const { return from + (to - from) * (x - 8.0f) / (getWidth() - 16); }
        void show (double n) { total = n; from = 0.0; to = jmax (1.0, n); peaks.clear(); }
        void paint (Graphics& g) override
        {
            const float w = (float) getWidth(), h = (float) getHeight(), mid = h * 0.5f; g.setColour (Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
            const auto clip = over.clip; if (clip == nullptr) return; const auto& x = clip->x; const int n = (int) x.size(); if (n < 2) return;
            float top = 1.0e-4f; for (float v : x) top = jmax (top, std::abs (v));
            const double step = (to - from) / (w - 16.0); g.setColour (kPaper.withAlpha (0.75f));
            for (int px = 8; px < getWidth() - 8; ++px)
            {
                const int a = jlimit (0, n - 1, (int) sampleAt ((float) px)), b = jlimit (a + 1, n, (int) (sampleAt ((float) px) + jmax (1.0, step)));
                float lo = x[(size_t) a], hi = lo; for (int i = a; i < b; ++i) { lo = jmin (lo, x[(size_t) i]); hi = jmax (hi, x[(size_t) i]); }
                g.drawVerticalLine (px, mid - hi / top * (mid - 14.0f), mid - lo / top * (mid - 14.0f) + 1.0f);
            }
            const auto v = over.view; if (v == nullptr) return;
            if (over.set.mode != wts::own::imSpectral)
                for (const auto& c : v->r.cuts)
                {
                    const float a = xOf (c.from), b = xOf (c.from + c.length);
                    if (a >= 8.0f && a <= w - 8.0f) { g.setColour (kAmber.withAlpha (0.85f)); g.drawLine (a, 10.0f, a, h - 10.0f, 1.0f); }
                    if (b >= 8.0f && b <= w - 8.0f && b - a > 6.0f) { g.setColour (kAmber.withAlpha (0.5f)); g.drawLine (b, h - 26.0f, b, h - 10.0f, 1.0f); }
                }
            for (const bool start : { true, false })
            {
                const float at = xOf (start ? (over.set.start >= 0.0 ? over.set.start : v->r.start) : (over.set.end >= 0.0 ? over.set.end : v->r.end));
                g.setColour (Colours::black.withAlpha (0.45f)); if (start) g.fillRect (8.0f, 2.0f, jmax (0.0f, jmin (at, w - 8.0f) - 8.0f), h - 4.0f); else g.fillRect (jmax (at, 8.0f), 2.0f, jmax (0.0f, w - 8.0f - jmax (at, 8.0f)), h - 4.0f);
                if (at < 4.0f || at > w - 4.0f) continue;
                g.setColour (kPaper); g.drawLine (at, 4.0f, at, h - 4.0f, 2.0f); g.fillRoundedRectangle (start ? at : at - 12.0f, 4.0f, 12.0f, 18.0f, 3.0f);
            }
        }
        void mouseDown (const MouseEvent& e) override
        {
            grip = 0; pressed = e.position.x; fromThen = from; const auto v = over.view; if (v == nullptr) return;
            const float a = xOf (over.set.start >= 0.0 ? over.set.start : v->r.start), b = xOf (over.set.end >= 0.0 ? over.set.end : v->r.end);
            if (std::abs (e.position.x - a) < 14.0f) grip = 1; else if (std::abs (e.position.x - b) < 14.0f) grip = 2;
        }
        void mouseDrag (const MouseEvent& e) override
        {
            const auto v = over.view;
            if (grip == 0) { const double span = to - from; from = jlimit (0.0, jmax (0.0, total - span), fromThen - (e.position.x - pressed) * span / (getWidth() - 16)); to = from + span; repaint(); return; }
            if (v == nullptr) return;
            const double at = jlimit (0.0, total, sampleAt (e.position.x)), a = over.set.start >= 0.0 ? over.set.start : v->r.start, b = over.set.end >= 0.0 ? over.set.end : v->r.end, least = jmax (64.0, v->r.period * 2.0);
            if (grip == 1) over.set.start = jlimit (0.0, jmax (0.0, b - least), at); else over.set.end = jlimit (jmin (total, a + least), total, at);
            over.work(); repaint();
        }
        void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& d) override
        {
            if (total < 2.0 || d.deltaY == 0.0f) return;
            const double anchor = sampleAt (e.position.x), span = jlimit (jmin (total, 64.0), total, (to - from) * (d.deltaY > 0 ? 0.75 : 1.0 / 0.75)), part = (anchor - from) / (to - from);
            from = jlimit (0.0, jmax (0.0, total - span), anchor - part * span); to = from + span; repaint();
        }
        void mouseDoubleClick (const MouseEvent&) override { show (total); repaint(); }
        ImportOverlay& over; double from = 0.0, to = 1.0, total = 0.0, fromThen = 0.0; float pressed = 0.0f; int grip = 0; std::vector<float> peaks;
    };

    // ------------------------------------------------ the seam of the chosen frame, and ten frames behind each other
    struct Preview final : Component
    {
        explicit Preview (ImportOverlay& o) : over (o) {}
        void paint (Graphics& g) override
        {
            const float w = (float) getWidth(), h = (float) getHeight(); g.setColour (Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
            const auto v = over.view; g.setFont (handFont (over.assets, 15.0f)); g.setColour (kPaper.withAlpha (0.8f));
            g.drawText (u8 ("Naht: Ende und Anfang"), 14, 6, 280, 18, Justification::centredLeft, false); g.drawText (u8 ("Bilder"), 330, 6, 200, 18, Justification::centredLeft, false);
            if (v == nullptr || v->frames.size() != (size_t) (wts::own::kFrames * 2048)) return;
            float top = 1.0e-4f; for (float s : v->frames) top = jmax (top, std::abs (s));
            const float* d = v->frames.data() + (size_t) over.frame * 2048;
            const float sw = 290.0f, sy = h * 0.57f, tall = h * 0.34f; g.setColour (kPaper.withAlpha (0.35f)); g.drawLine (14.0f, sy, 14.0f + sw, sy, 1.0f); g.setColour (kAmber.withAlpha (0.8f)); g.drawLine (14.0f + sw * 0.5f, 28.0f, 14.0f + sw * 0.5f, h - 8.0f, 1.0f);
            std::vector<Point<float>> pts; for (int i = 0; i <= 120; ++i) { const int k = (i < 60 ? 2048 - 512 + i * 512 / 60 : jmin (2047, (i - 60) * 512 / 60)); pts.push_back ({ 14.0f + sw * (float) i / 120.0f, sy - tall * d[k] / top }); }
            pencilLine (g, pts, kPaper, 1.5f, 3.0f);
            constexpr int kLines = 10; const float wide = w - 330.0f - 90.0f, high = h * 0.18f;
            auto line = [&] (int f, Colour c, float thick)
            {
                const float back = (float) f / 63.0f, x0 = 330.0f + 70.0f * back, y0 = h - 30.0f - (h - 76.0f) * back; std::vector<Point<float>> p; const float* s = v->frames.data() + (size_t) f * 2048;
                for (int i = 0; i < 110; ++i) p.push_back ({ x0 + wide * (float) i / 109.0f, y0 - high * s[jmin (2047, i * 2048 / 109)] / top });
                pencilLine (g, p, c, thick, 0.7f * (float) f);
            };
            for (int k = kLines; --k >= 0;) line (k * 63 / (kLines - 1), kPaper.withAlpha (0.9f - 0.6f * (float) k / (float) kLines), 1.1f);
            line (over.frame, kAmber, 2.0f);
        }
        ImportOverlay& over;
    };

    // ------------------------------------------------ held down: the chosen frame sounds
    struct Scrub final : Component
    {
        explicit Scrub (ImportOverlay& o) : over (o) {}
        void paint (Graphics& g) override
        {
            const float w = (float) getWidth(), cy = (float) getHeight() * 0.5f, x = 12.0f + (w - 24.0f) * (float) over.frame / 63.0f;
            pencilLine (g, { { 12.0f, cy }, { w * 0.5f, cy }, { w - 12.0f, cy } }, kPaper.withAlpha (0.7f), 2.0f, 4.0f);
            g.setColour (over.proc.uiAudition.held.load() ? kAmber : kPaper); g.fillEllipse (x - 9.0f, cy - 9.0f, 18.0f, 18.0f); g.setColour (kInk); g.drawEllipse (x - 9.0f, cy - 9.0f, 18.0f, 18.0f, 1.0f);
        }
        void set (const MouseEvent& e) { over.choose (roundToInt (63.0f * jlimit (0.0f, 1.0f, (e.position.x - 12.0f) / (float) (getWidth() - 24)))); }
        void mouseDown (const MouseEvent& e) override { set (e); if (over.view != nullptr) over.proc.uiAudition.held.store (true); repaint(); }
        void mouseDrag (const MouseEvent& e) override { set (e); }
        void mouseUp (const MouseEvent&) override { over.proc.uiAudition.held.store (false); repaint(); }
        ImportOverlay& over;
    };

    ImportOverlay (WTSynthProcessor& p, const Assets& a) : proc (p), assets (a), wave (*this), preview (*this), scrub (*this)
    {
        setVisible (false); setComponentID ("importOverlay");
        auto button = [this] (const String& id, Rectangle<int> r, std::function<String()> text, std::function<void()> click, float size = 18.0f)
        {
            auto* b = buttons.add (new PencilButton (assets, std::move (text), std::move (click), kPaper)); b->row = true; b->fontHeight = size; b->setComponentID (id); addAndMakeVisible (b); b->setBounds (r); return b;
        };
        auto marked = [] (bool on, const char* t) { return (on ? String ("* ") : String()) + u8 (t); };
        static const char* const modes[] { "Auto-Tonh\xc3\xb6he", "Feste Tonh\xc3\xb6he", "Spektral/Frei" };
        static const char* const modeIds[] { "impAuto", "impFixed", "impSpectral" };
        for (int k = 0; k < 3; ++k) button (modeIds[k], { 24 + 154 * k, 46, 152, 32 }, [this, k, marked] { return marked (set.mode == k, modes[k]); }, [this, k] { mode (k); });
        addAndMakeVisible (field); field.setBounds (548, 48, 188, 28); field.setComponentID ("impPitch"); field.setFont (handFont (a, 18.0f)); field.setJustification (Justification::centred);
        field.setColour (TextEditor::backgroundColourId, kInk); field.setColour (TextEditor::textColourId, kPaper); field.setColour (CaretComponent::caretColourId, kAmber); field.setColour (TextEditor::outlineColourId, kPaper.withAlpha (0.7f)); field.setColour (TextEditor::focusedOutlineColourId, kAmber);
        field.enter = [this] { typed(); };
        button ("impDown", { 742, 46, 56, 32 }, [] { return u8 ("\xc3\xb7" "2"); }, [this] { octave (2.0); });
        button ("impUp", { 800, 46, 56, 32 }, [] { return u8 ("\xc3\x97" "2"); }, [this] { octave (0.5); });
        button ("impMeasure", { 858, 46, 78, 32 }, [] { return String ("Messen"); }, [this] { set.period = 0.0; work(); }, 16.0f);
        static const char* const phases[] { "Phase: Auto", "Phase: Null", "Phase: Original" };
        cycleOnly.push_back (button ("impPhase", { 24, 82, 200, 30 }, [this] { return u8 (phases[set.phase]); }, [this] { if (set.mode != wts::own::imSpectral) { set.phase = (set.phase + 1) % 3; work(); } }, 17.0f));
        cycleOnly.push_back (button ("impNorm", { 228, 82, 236, 30 }, [this] { return u8 (set.perFrame ? "Pegel: jedes Bild gleich" : "Pegel: wie aufgenommen"); }, [this] { if (set.mode != wts::own::imSpectral) { set.perFrame = ! set.perFrame; work(); } }, 17.0f));
        addAndMakeVisible (wave); wave.setBounds (24, 118, 912, 172); wave.setComponentID ("impWave");
        addAndMakeVisible (preview); preview.setBounds (24, 298, 912, 148); preview.setComponentID ("impPreview");
        addAndMakeVisible (scrub); scrub.setBounds (24, 452, 912, 26); scrub.setComponentID ("impScrub");
        button ("impFine", { 24, 530, 150, 34 }, [this] { return u8 (fine ? "Feinschliff zu" : "Feinschliff"); }, [this] { fine = ! fine; arrange(); });
        auto step = [&] (const char* id, int x, int way, std::function<void (int)> turn) { drawer.push_back (button (String (id) + (way < 0 ? "Less" : "More"), { x, 488, 30, 30 }, [way] { return String (way < 0 ? "-" : "+"); }, [this, way, turn] { if (set.mode != wts::own::imSpectral) { turn (way); work(); repaint(); } })); };
        for (int way : { -1, 1 })
        {
            step ("impFrames", way < 0 ? 24 : 204, way, [this] (int d) { set.frames = jlimit (1, wts::own::kFrames, d > 0 ? set.frames * 2 : set.frames / 2); });
            step ("impSeam", way < 0 ? 252 : 432, way, [this] (int d) { set.seam = jlimit (0, 10, roundToInt (set.seam * 200.0) + d) / 200.0; });
            step ("impSnap", way < 0 ? 480 : 700, way, [this] (int d) { set.snap = jlimit (1, 10, roundToInt (set.snap * 20.0) + d) / 20.0; });
        }
        button ("impCancel", { 640, 530, 140, 34 }, [] { return String ("Abbrechen"); }, [this] { close(); });
        button ("impTake", { 790, 530, 146, 34 }, [] { return String ("Importieren"); }, [this] { take(); });
    }
    ~ImportOverlay() override { proc.uiAudition.held.store (false); }

    void open (const File& f, int to)      // everything starts anew: nothing carries over from the import before
    {
        set = {}; clip = nullptr; view = nullptr; place = to; frame = 0; fine = false; problem = {}; file = f; name = f.getFileNameWithoutExtension().substring (0, 80);
        field.setText ({}, false); wave.show (1.0); shownPeriod = -1.0;
        const auto key = "datei:" + std::to_string (++asked); loading = key;
        loader.ask (0, key, [f] (std::string& error) -> std::shared_ptr<const Loaded>
        {
            wts::AudioClip c; String why; if (! wts::readAudioFile (f, c, why, (double) wts::own::kImportMostSeconds + 0.5)) { error = why.toStdString(); return {}; }
            auto out = std::make_shared<Loaded>(); auto x = std::make_shared<wts::own::ImportClip>(); x->rate = c.rate; const size_t most = (size_t) (wts::own::kImportMostSeconds * c.rate);
            out->cut = c.mono.size() > most; if (out->cut) c.mono.resize (most); x->x = std::move (c.mono); out->clip = x; return out;
        });
        arrange(); setVisible (true); toFront (false); repaint();
    }
    void close()
    {
        if (! isVisible()) return;
        proc.uiAudition.held.store (false); if (field.hasKeyboardFocus (true)) field.away();
        loader.drop (0); maker.drop (0); loading.clear(); working.clear(); setVisible (false); clip = nullptr; view = nullptr;
    }
    void mode (int k) { set.mode = k; if (k == wts::own::imFixedPitch && set.period <= 0.0 && view != nullptr) set.period = view->r.period; if (k == wts::own::imAutoPitch) set.period = 0.0; work(); arrange(); }
    void arrange()
    {
        const bool cycles = set.mode != wts::own::imSpectral;
        for (auto* b : cycleOnly) b->setAlpha (cycles ? 1.0f : 0.35f);
        for (auto* b : drawer) { b->setVisible (fine); b->setAlpha (cycles ? 1.0f : 0.35f); }
        repaint();
    }
    void typed()
    {
        if (clip == nullptr) return;
        const double p = periodFrom (field.getText(), clip->rate);
        if (p <= 0.0) { problem = u8 ("Grundton nicht verstanden: A4, 220 Hz oder 218 Smp."); shownPeriod = -1.0; repaint(); return; }
        set.period = p; work();
    }
    void octave (double times)
    {
        if (clip == nullptr || view == nullptr) return;
        set.period = jlimit (4.0, clip->rate / 20.0, (set.period > 0.0 ? set.period : view->r.period) * times); work();
    }
    void work()      // the newest settings replace whatever still waits
    {
        if (clip == nullptr) return;
        const auto key = "neu:" + std::to_string (++asked); working = key; problem = {};
        maker.ask (0, key, [c = clip, s = set] (std::string&) -> std::shared_ptr<const Shown>
        {
            auto out = std::make_shared<Shown>(); out->r = wts::own::importTable (*c, s); if (out->r.table != nullptr) wts::own::toFrames (*out->r.table, out->frames); return out;
        });
        repaint();
    }
    void choose (int f) { frame = jlimit (0, wts::own::kFrames - 1, f); sound(); preview.repaint(); scrub.repaint(); }
    void sound()      // the chosen frame, without the partials that would fold at 110 Hz
    {
        if (view == nullptr || view->frames.size() != (size_t) (wts::own::kFrames * 2048)) return;
        constexpr int N = 2048, H = 180; std::vector<std::complex<double>> s ((size_t) N); for (int i = 0; i < N; ++i) s[(size_t) i] = { (double) view->frames[(size_t) (frame * N + i)], 0.0 };
        wts::fft (s, false); for (int i = 0; i < N; ++i) if (i == 0 || (i > H && i < N - H)) s[(size_t) i] = {}; wts::fft (s, true);
        double top = 1.0e-9; for (auto& c : s) top = jmax (top, std::abs (c.real()));
        for (int i = 0; i < N; ++i) proc.uiAudition.wave[i].store ((float) (s[(size_t) i].real() / top), std::memory_order_relaxed);
    }
    bool busy() const { return loading.size() > 0 || working.size() > 0; }
    void take()
    {
        if (view == nullptr || view->r.table == nullptr || busy()) return;
        auto t = std::make_shared<wts::own::OwnTable> (*view->r.table); t->name = name.toStdString(); const int to = place; close(); proc.ownTableImported (to, std::move (t));
    }
    void look() override
    {
        if (! isVisible()) return;
        if (! loading.empty())
            if (const auto d = loader.fetch (0, loading, false); d.here)
            {
                loading.clear();
                if (d.table == nullptr) problem = u8 (d.error.c_str());
                else { clip = d.table->clip; cutNote = d.table->cut; wave.show ((double) clip->x.size()); work(); }
                repaint();
            }
        if (! working.empty())
            if (const auto d = maker.fetch (0, working, false); d.here)
            {
                working.clear(); if (d.table != nullptr) { view = d.table; problem = u8 (view->r.error.c_str()); } else problem = u8 (d.error.c_str());
                sound(); repaint();
            }
        if (view != nullptr && clip != nullptr && view->r.period > 0.0 && view->r.period != shownPeriod && ! field.hasKeyboardFocus (true))
        {
            shownPeriod = view->r.period; const double hz = clip->rate / shownPeriod;
            field.setText (noteName (hz) + "  " + german (hz, 1) + " Hz  " + String (roundToInt (shownPeriod)) + " Smp", false);
        }
    }
    String about() const
    {
        if (problem.isNotEmpty()) return problem;
        if (clip == nullptr) return u8 ("Die Datei wird gelesen \xe2\x80\xa6");
        if (view == nullptr) return u8 ("Wird gerechnet \xe2\x80\xa6");
        String s = german ((view->r.end - view->r.start) / clip->rate, 2) + " s von " + german ((double) clip->x.size() / clip->rate, 2) + " s";
        if (set.period <= 0.0 || set.mode == wts::own::imSpectral) s << u8 (view->r.sure < 0.5 ? "   Tonh\xc3\xb6he unsicher (" : "   Tonh\xc3\xb6he sicher (") << german (view->r.sure, 2) << (view->r.sure < 0.5 ? u8 ("): Grundton pr\xc3\xbc" "fen.") : String (")"));
        if (cutNote) s << u8 ("   Nur die ersten 30 s.");
        if (busy()) s << u8 ("   rechnet \xe2\x80\xa6");
        return s;
    }
    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff1d2b23));
        g.setColour (kPaper); g.setFont (handFont (assets, 30.0f)); g.drawText (u8 ("Aufnahme als Wavetable"), 24, 6, 420, 36, Justification::centredLeft, false);
        g.setFont (handFont (assets, 17.0f)); g.drawText (name, 460, 10, 476, 28, Justification::centredRight, true);
        g.drawText (u8 ("Grundton"), 490, 48, 56, 28, Justification::centredLeft, false);
        g.drawText (about(), 476, 82, 460, 30, Justification::centredRight, true);
        g.setColour (kPaper.withAlpha (0.7f)); g.setFont (handFont (assets, 14.0f));
        g.drawText (u8 ("Griffe: Anfang und Ende. Mausrad: zoomen, ziehen: verschieben, Doppelklick: alles. Unterer Regler: gedr\xc3\xbc" "ckt halten zum Vorh\xc3\xb6ren."), 24, 568, 912, 20, Justification::centredLeft, true);
        if (! fine) return;
        g.setColour (set.mode != wts::own::imSpectral ? kPaper : kPaper.withAlpha (0.35f)); g.setFont (handFont (assets, 17.0f));
        g.drawText ("Bilder: " + String (set.frames), 56, 488, 146, 30, Justification::centred, false);
        g.drawText ("Naht: " + german (set.seam * 100.0, 1) + " %", 284, 488, 146, 30, Justification::centred, false);
        g.drawText ("Nulldurchgang: " + String (roundToInt (set.snap * 100.0)) + " %", 512, 488, 186, 30, Justification::centred, false);
        g.drawText (u8 ("Gleichanteil: immer entfernt"), 740, 488, 196, 30, Justification::centredRight, false);
    }

    WTSynthProcessor& proc; const Assets& assets; wts::own::ImportSettings set; std::shared_ptr<const wts::own::ImportClip> clip; std::shared_ptr<const Shown> view;
    wts::own::Maker<const Loaded> loader; wts::own::Maker<const Shown> maker; std::string loading, working; int asked = 0, place = 0, frame = 0; bool fine = false, cutNote = false; double shownPeriod = -1.0;
    File file; String name, problem; TableTab::Field field; Wave wave; Preview preview; Scrub scrub; OwnedArray<PencilButton> buttons; std::vector<PencilButton*> cycleOnly, drawer;
};
#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic pop
#endif
