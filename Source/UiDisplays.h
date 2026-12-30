// The pictures drawn in code (included by PluginEditor.cpp outside its namespace, after UiControls.h).

namespace
{
// ---------------------------------------------------------------- displays (drawn in code)
struct Display : Component, Live
{
    Display (AudioProcessorValueTreeState& s, const Assets& a) : state (s), assets (a) {}
    float v (const char* id) const { return state.getRawParameterValue (id)->load(); }
    virtual std::vector<const char*> ids() const = 0;                 // every parameter that paint() reads
    virtual std::vector<float> values() const { std::vector<float> now; for (auto* id : ids()) now.push_back (v (id)); return now; }
    void look() override { if (shown.due (values())) repaint(); }
    AudioProcessorValueTreeState& state; const Assets& assets; Drawn<std::vector<float>> shown;
    void frame (Graphics& g)
    {
        shown.painted (values());
        g.setColour (Colours::black.withAlpha (0.18f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        std::vector<Point<float>> box { { 4, 4 }, { (float) getWidth() - 4, 4 }, { (float) getWidth() - 4, (float) getHeight() - 4 }, { 4, (float) getHeight() - 4 }, { 4, 4 } };
        pencilLine (g, box, kPaper.withAlpha (0.45f), 1.1f, 5.0f);
    }
};

// The wave of oscillator 1 or 2: the chosen table (from a copy of the processor's own) at the position that sounds now, bent and folded by its two shapers with the amounts the
// matrix gives them. Without a note: the knobs. Single voices and the spread of unison are not shown.
struct WaveDisplay final : Display
{
    WaveDisplay (WTSynthProcessor& p, const Assets& a, int oscillator = 0, bool onPaper = false) : Display (p.apvts, a), proc (p), osc (oscillator), line (onPaper ? kInk : kPaper) {}
    std::vector<const char*> ids() const override
    {
        if (osc == 0) return { "wt_pos", "o1_w1", "o1_w1a", "o1_w2", "o1_w2a", "o1_morph", "o1_tbl_b", "o_fund" };
        return { "osc2_pos", "osc2_table", "osc2_pw", "o2_w1", "o2_w1a", "o2_w2", "o2_w2a", "o_fund", "osc2_route" };
    }
    float live (const char* id, int target) const
    {
        const float x = proc.uiSounding.load (std::memory_order_relaxed) ? MoveView::moved (target, v (id), proc.uiMoves[target].load (std::memory_order_relaxed)) : v (id); return std::round (jlimit (0.0f, 1.0f, x) * 1000.0f) / 1000.0f;
    }
    std::vector<float> values() const override
    {
        if (osc == 0) return { live ("wt_pos", 2), (float) proc.displayTableVersion(), v ("o1_w1"), live ("o1_w1a", wts::htO1W1), v ("o1_w2"), live ("o1_w2a", wts::htO1W2), v ("o1_tbl_b") > 0.5f ? live ("o1_morph", wts::htMorph) : 0.0f, drawn(), bare() };
        return { live ("osc2_pos", 24), (float) proc.displayTableVersion(), v ("o2_w1"), live ("o2_w1a", wts::htO2W1), v ("o2_w2"), live ("o2_w2a", wts::htO2W2), proc.ownTablePlays (1) ? 1.0f : v ("osc2_table"), v ("osc2_pw"), drawn(), bare() };
    }
    float drawn() const      // another number when a curve that shapes this oscillator is drawn anew
    {
        float sum = 0.0f; for (const char* id : { osc == 0 ? "o1_w1" : "o2_w1", osc == 0 ? "o1_w2" : "o2_w2" }) if (const int k = roundToInt (v (id)); wts::shaper::isDrawn (k))
        {
            const auto c = proc.drawnCurve (k - wts::wkCurve1); for (int i = 0; i < wts::kCurvePoints; ++i) sum = sum * 1.37f + c.x[i] + 3.1f * c.y[i] + 7.3f * c.bend[i]; sum = std::fmod (sum + (float) c.n, 9973.0f);
        }
        return sum;
    }
    float bare() const { const int k = roundToInt (v ("o_fund")), route = roundToInt (v ("osc2_route")); return k < wts::kNumFundOff && (k & (1 << osc)) != 0 && (osc == 0 || (route != 1 && route != 2)) ? 1.0f : 0.0f; }      // the wave without its fundamental
    void paint (Graphics& g) override
    {
        frame (g);
        const auto now = values(); const float w = (float) getWidth(), h = (float) getHeight();
        if (now != cachedNow || getWidth() != cachedW || getHeight() != cachedH)
        {
            cachedNow = now; cachedW = getWidth(); cachedH = getHeight(); cachedPts.clear();
            const float pos = now[0], between = osc == 0 ? now[6] : 0.0f;
            if (now[1] != copied || between != copiedAt) { proc.copyDisplayTable (points, frames, osc, between); copied = now[1]; copiedAt = between; }
            constexpr int N = WTSynthProcessor::kDisplayPoints;
            const float fp = pos * (float) (frames - 1); const int f0 = jlimit (0, jmax (0, frames - 2), (int) fp); const float fr = fp - (float) f0;
            auto at = [&] (int i) { const float a = points[(size_t) (f0 * N + i)], b = points[(size_t) ((f0 + 1) * N + i)]; return a + (b - a) * fr; };
            auto put = [&] (float x, float y) { cachedPts.push_back ({ x, y }); };      // one cycle first, the places in the picture below
            wts::shaper::Pair kinds; for (int s = 0; s < 2; ++s) { const int k = roundToInt (now[(size_t) (2 + 2 * s)]); kinds.kind[s] = k < wts::kNumWarpKinds ? k : 0; }
            const bool pulse = osc == 1 && roundToInt (now[6]) == 0; if (pulse) for (int& k : kinds.kind) if (wts::shaper::isPhase (k)) k = 0;
            if (frames >= 2 && ! pulse && ! kinds.any()) for (int i = 0; i < N; ++i) put ((float) i / (float) (N - 1), at (i));
            else if (frames >= 2)
            {
                auto read = [&] (double q) { const double x = q * (double) (N - 1); const int i = jlimit (0, N - 2, (int) x); return at (i) + (at (i + 1) - at (i)) * (float) (x - (double) i); };
                for (auto& q : shaped (proc, kinds, now[3], now[5], [&] (double q) { if (! pulse) return read (q); const double r = q + (double) now[7]; return 0.6f * (read (q) - read (r - std::floor (r))); })) put (q.x, q.y);
            }
            if (now.back() > 0.5f && cachedPts.size() > 2)
            {
                double c = 0.0, s = 0.0; for (auto& q : cachedPts) { c += (double) q.y * wts::curve::cosTurn ((double) q.x); s += (double) q.y * wts::curve::sinTurn ((double) q.x); }
                const double k = 2.0 / (double) cachedPts.size(); for (auto& q : cachedPts) q.y -= (float) (k * (c * wts::curve::cosTurn ((double) q.x) + s * wts::curve::sinTurn ((double) q.x)));
            }
            for (auto& q : cachedPts) q = { 14.0f + (w - 28.0f) * q.x, h * 0.5f - jlimit (-1.3f, 1.3f, q.y) * (h * 0.36f) };
        }
        pencilLine (g, { { 14.0f, h * 0.5f }, { w - 14.0f, h * 0.5f } }, line.withAlpha (0.25f), 0.9f, 2.0f);
        pencilLine (g, cachedPts, line, 2.0f, 11.0f);
    }
    // One cycle through the shapers as the engine runs them, as high as the original
    template <typename Read> static std::vector<Point<float>> shaped (const WTSynthProcessor& proc, const wts::shaper::Pair& kinds, float a0, float a1, Read read)
    {
        constexpr int M = 480; wts::shaper::Run run; run.k = kinds; run.n = 1; const double a[2] { (double) a0, (double) a1 }; for (int s = 0; s < 2; ++s) run.c[s][0] = wts::shaper::coefsOf (kinds.kind[s], a[s], 1.0 / (double) M, 1.0, 0.0);
        auto curves = std::make_unique<std::array<wts::DrawnMove, 2>>(); for (size_t s = 0; s < 2; ++s) if (wts::shaper::isDrawn (kinds.kind[s])) { (*curves)[s].step (proc.drawnCurve (kinds.kind[s] - wts::wkCurve1), 1.0); run.drawn[s] = &(*curves)[s]; }
        wts::shaper::Memory m; std::vector<Point<float>> out; double was = 0.0, is = 0.0, mean = 0.0;
        for (int round = 0; round < 2; ++round)                               // the first cycle fills the filters
            for (int i = 0; i < M; ++i)
            {
                const double q = (double) i / (double) M; const float y = wts::shaper::formOne (run, 0, m, wts::shaper::bendOne (run, 0, q, [&] (double z, int) { return read (z); }));
                if (round > 0) { const float x = read (q); was += (double) (x * x); is += (double) (y * y); mean += (double) y; out.push_back ({ (float) q, y }); }
            }
        mean /= (double) M; is = is / (double) M - mean * mean; was /= (double) M; const bool forms = wts::shaper::isMatched (kinds.kind[0]) || wts::shaper::isMatched (kinds.kind[1]);
        if (forms) { const float k = (float) std::sqrt (was / jmax (1.0e-6, is)); for (auto& p : out) p.y = (p.y - (float) mean) * k; }
        return out;
    }
    WTSynthProcessor& proc; const int osc; const Colour line; std::vector<float> points, cachedNow; std::vector<Point<float>> cachedPts; int frames = 0, cachedW = -1, cachedH = -1; float copied = -1.0f, copiedAt = -1.0f;
};

// The curve of filter 1 as it sounds: with its resonance compensation and, while a note sounds, where the matrix has moved cutoff and resonance.
// Not in the picture: the filter envelope, key tracking and filter 2 (said in the picture when filter 2 is on).
// Filter 1 or 2 as it stands now, with what the matrix does to it. Every kind has a picture of its own: the answer over the frequency, for the diffusor the delay,
// for the sampler and the ring a sine that went through it. The combs and the ring are drawn for the note C3.
// The switch "Live" in the upper corner of a filter picture: one for all of them, off when the window opens.
struct LiveToggle final : Component
{
    LiveToggle (std::atomic<bool>& f, const Assets& a, Colour c) : on (f), assets (a), line (c) { setComponentID ("filterLive"); }
    void mouseDown (const MouseEvent&) override { on.store (! on.load()); repaint(); }
    void paint (Graphics& g) override
    {
        const bool lit = on.load(); const float w = (float) getWidth(), h = (float) getHeight();
        g.setColour (line == kInk ? kPaper : kInk); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 6.0f);      // covers the corner frequency line
        if (lit) { g.setColour (line.withAlpha (0.18f)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 6.0f); }
        pencilLine (g, { { 2.0f, 2.0f }, { w - 2.0f, 2.0f }, { w - 2.0f, h - 2.0f }, { 2.0f, h - 2.0f }, { 2.0f, 2.0f } }, line.withAlpha (lit ? 0.9f : 0.4f), 1.0f, 8.0f);
        g.setColour (line.withAlpha (lit ? 1.0f : 0.6f)); g.setFont (handFont (assets, 14.0f)); g.drawText ("Live", getLocalBounds(), Justification::centred, false);
    }
    std::atomic<bool>& on; const Assets& assets; const Colour line;
};

struct FilterDisplay final : Display
{
    FilterDisplay (WTSynthProcessor& p, const Assets& a, int which = 0, bool onPaper = false) : Display (p.apvts, a), proc (p), slot (which), paper (onPaper), line (onPaper ? kInk : kPaper),
        toggle (p.uiSpectrum.wanted, a, onPaper ? kInk : kPaper) { addAndMakeVisible (toggle); }
    void resized() override { toggle.setBounds (getWidth() - 50, 7, 40, 18); }

    // The silhouette of what sounds, behind the curve. Its own scale (0 dB full scale at the top, kFloor at the bottom), not that of the curve. It belongs to the whole output, not to one filter.
    static constexpr int kOrder = 10, kN = 1 << kOrder, kPoints = 97, kHold = 8;      // kHold: ticks without new samples until the host counts as silent (blocks longer than a tick)
    static constexpr float kFloor = -80.0f;
    struct Spectrum
    {
        juce::dsp::FFT fft { kOrder }; float data[2 * kN] {}, db[kPoints]; std::uint32_t seen = 0; int quiet = kHold;
        Spectrum() { std::fill (std::begin (db), std::end (db), kFloor); }
    };
    void look() override
    {
        Display::look();
        const bool on = proc.uiSpectrum.wanted.load();
        if (on != (spec != nullptr))
        {
            if (on) { spec = std::make_unique<Spectrum>(); spec->seen = proc.uiSpectrum.written.load (std::memory_order_acquire); }      // what is in the ring is old
            else { spec.reset(); specY.clear(); }
            repaint();
        }
        if (spec == nullptr) return;
        const std::uint32_t w = proc.uiSpectrum.written.load (std::memory_order_acquire);
        spec->quiet = w != spec->seen ? 0 : jmin (kHold, spec->quiet + 1);
        const bool fresh = w != spec->seen; spec->seen = w;
        if (! fresh && spec->quiet < kHold) return;              // nothing new yet: the picture stays
        std::fill (std::begin (spec->data), std::end (spec->data), 0.0f);
        if (fresh) for (int i = 0; i < kN; ++i)
        {
            const float hann = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) kN);
            spec->data[i] = hann * proc.uiSpectrum.ring[(w - (std::uint32_t) (kN - i)) & (WTSynthProcessor::SpectrumTap::kSize - 1)].load (std::memory_order_relaxed);
        }
        if (fresh) spec->fft.performFrequencyOnlyForwardTransform (spec->data, true);
        const double rate = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0, perBin = rate / (double) kN;
        bool any = false; std::vector<float> now; now.reserve (kPoints);
        for (int p = 0; p < kPoints; ++p)
        {
            auto bin = [&] (double at) { return jlimit (0.0, (double) (kN / 2), 20.0 * std::pow (1000.0, at / (double) (kPoints - 1)) / perBin); };
            const double lo = bin (p - 0.5), hi = bin (p + 0.5); float mag = 0.0f;
            if (hi - lo < 1.0) { const double x = bin (p); const int i = jmin (kN / 2 - 1, (int) x); mag = spec->data[i] + (spec->data[i + 1] - spec->data[i]) * (float) (x - i); }      // low end: fewer bins than points
            else for (int i = (int) lo; i <= (int) hi; ++i) mag = jmax (mag, spec->data[i]);
            const float target = jlimit (kFloor, 0.0f, 20.0f * std::log10 (mag * 4.0f / (float) kN + 1.0e-9f));      // 0 dB: a full sine (Hann)
            float& v = spec->db[p]; v = target > v ? v + 0.6f * (target - v) : jmax (target, v - 2.5f);      // fast up, slowly down
            any = any || v > kFloor + 0.5f;
            now.push_back (std::round (2.0f * (float) (getHeight() - 8) - 2.0f * (v - kFloor) / -kFloor * (float) (getHeight() - 16)) * 0.5f);      // to half a point
        }
        if (! any) now.clear();
        if (now != specY) { specY = std::move (now); repaint(); }
    }
    std::vector<const char*> ids() const override
    {
        if (slot == 1) return { "f2_cutoff", "f2_res", "f2_type", "f2_ext", "f2_var", "f2_y", "f2_set" };
        return { "cutoff", "resonance", "filter_mode", "f1_ext", "f1_var", "svf_res_comp", "f2_type", "f2_ext", "f1_y", "f1_set" };
    }
    float live (const char* id, int target, float lo, float hi) const
    {
        return proc.uiSounding.load (std::memory_order_relaxed) ? jlimit (lo, hi, MoveView::moved (target, v (id), proc.uiMoves[target].load (std::memory_order_relaxed))) : v (id);
    }
    static float thousandth (float x) { return std::round (x * 1000.0f) / 1000.0f; }
    std::vector<float> values() const override
    {
        const float fc = std::round (slot == 0 ? live ("cutoff", 7, 20.0f, 20000.0f) : live ("f2_cutoff", 14, 20.0f, 20000.0f)), res = thousandth (slot == 0 ? live ("resonance", 8, 0.0f, 1.0f) : live ("f2_res", 15, 0.0f, 1.0f));
        const float var = thousandth (slot == 0 ? live ("f1_var", wts::htF1Var, 0.0f, 1.0f) : live ("f2_var", wts::htF2Var, 0.0f, 1.0f));
        const float y = thousandth (slot == 0 ? live ("f1_y", wts::ctF1Y, 0.0f, 1.0f) : live ("f2_y", wts::ctF2Y, 0.0f, 1.0f)), set = v (slot == 0 ? "f1_set" : "f2_set");
        std::vector<float> all = slot == 1 ? std::vector<float> { fc, res, v ("f2_type"), v ("f2_ext"), var, 0.0f, 0.0f, 0.0f, y, set }
                                           : std::vector<float> { fc, res, v ("filter_mode"), v ("f1_ext"), var, v ("svf_res_comp"), v ("f2_type"), v ("f2_ext"), y, set };
        if (roundToInt (all[3]) == wts::fkPz) for (const auto& d : wts::kPzParams) all.push_back (v (d.id));      // the corners
        return all;
    }
    float X (double part) const { return 14.0f + ((float) getWidth() - 28.0f) * (float) part; }
    float Y (double db) const { return (float) getHeight() - 16.0f - (float) ((jlimit (-42.0, 26.0, db) + 42.0) / 68.0) * ((float) getHeight() - 34.0f); }
    void note (Graphics& g, const String& text, Justification place) const { g.setColour (paper ? kInk : kAmber); g.setFont (handFont (assets, 15.0f)); g.drawText (text, getLocalBounds().reduced (12, 8).withTrimmedRight (place == Justification::topRight ? 44 : 0), place, false); }
    void paint (Graphics& g) override
    {
        frame (g);
        const auto now = values(); const float w = (float) getWidth(), h = (float) getHeight();
        if (now != cachedNow || getWidth() != cachedW || getHeight() != cachedH)
        {
            cachedNow = now; cachedW = getWidth(); cachedH = getHeight();
            cachedPts.clear(); cachedHasZero = cachedHasCorner = false; cachedLeft.clear(); cachedRight.clear();
            const int listed = roundToInt (now[3]), kind = listed < wts::kNumFilterKinds ? listed : 0;
            const double fc = now[0]; constexpr double kSr = 48000.0, kKey = 48.0;
            auto over = [&] (auto db) { for (int i = 0; i <= 160; ++i) cachedPts.push_back ({ X ((double) i / 160.0), Y (db (20.0 * std::pow (1000.0, (double) i / 160.0))) }); };      // 20 Hz .. 20 kHz
            auto corner = [&] { cachedHasCorner = true; cachedCornerX = X (std::log10 (fc / 20.0) / 3.0); };
            auto zero = [&] (float y) { cachedHasZero = true; cachedZeroY = y; };
            if (kind != 0)
            {
                wts::PzValues corners; if (kind == wts::fkPz) for (int i = 0; i < wts::kNumPzParams; ++i) corners[(size_t) i] = now[(size_t) (10 + i)];
                const auto pz = wts::ext::pzSet (corners, slot);
                wts::ext::Coefs c; wts::ext::make (c, kind, std::log2 (fc), now[1], now[4], kKey, kSr, now[8], &wts::ext::formSet (roundToInt (now[9])), &pz); String extra;
                if (kind == wts::fkSampler || kind == wts::fkRing)
                {
                    constexpr int M = 672; std::vector<float> x ((size_t) M); for (int i = 0; i < M; ++i) x[(size_t) i] = std::sin (6.2831853f * 214.2857f * (float) i / (float) kSr); wts::ext::State st; st.reset (3);
                    for (int i = 0; i < M; i += wts::ext::kRun) wts::ext::Runner::run (kind, st, c, c, nullptr, 0, kSr, &x[(size_t) i], &x[(size_t) i], 0, wts::ext::kRun);
                    for (int i = 0; i < M; ++i) cachedPts.push_back ({ X ((double) i / (double) (M - 1)), h * 0.5f - 0.36f * h * jlimit (-1.3f, 1.3f, x[(size_t) i]) }); zero (h * 0.5f);
                }
                else if (kind == wts::fkDiffusor)
                {
                    std::vector<double> ms; double top = 1.0e-3; for (int i = 0; i <= 160; ++i) { ms.push_back (1000.0 * wts::ext::lateness (c, 20.0 * std::pow (1000.0, (double) i / 160.0), kSr)); top = jmax (top, ms.back()); }
                    for (int i = 0; i <= 160; ++i) cachedPts.push_back ({ X ((double) i / 160.0), h - 16.0f - (float) (ms[(size_t) i] / top) * (h - 46.0f) }); zero (h - 16.0f); corner(); extra = String (CharPointer_UTF8 ("sp\xc3\xa4t um ")) + (top < 10.0 ? String (top, 1) : String (roundToInt (top))) + " ms";
                }
                else { zero (Y (0.0)); over ([&] (double f) { return 20.0 * std::log10 (std::abs (wts::ext::answer (kind, c, f, kSr)) + 1.0e-9); }); if (kind != wts::fkVowel && kind != wts::fkForm && kind != wts::fkTint && kind != wts::fkPz) corner(); }
                static const char* const var[wts::kNumFilterKinds] { "", "Breite", "Breite", "S\xc3\xa4ttigung", "S\xc3\xa4ttigung", "S\xc3\xa4ttigung", "Tief, Kerbe, Hoch", "Stimmung", "Stimmung", "Stufen", "a e i o u", "Antrieb", "Stufen", "Zittern", "frei / Taste", "Antrieb", "Antrieb", "X", "Tiefpass, nichts, Hochpass", "Antrieb", "Stimmung", "X (Morph)" };
                cachedLeft = String (CharPointer_UTF8 (wts::hyn::filter[kind])); cachedRight = extra.isNotEmpty() ? extra : "Var: " + String (CharPointer_UTF8 (var[kind]));
            }
            else if (slot == 1)
            {
                const int type = roundToInt (now[2]); zero (Y (0.0));
                if (type <= 0 || type > wts::Filter2::SallenKeyV2) { cachedLeft = "Filter 2 ist aus"; }
                else
                {
                    struct Steps { double cr[161], ci[161]; Steps() noexcept { for (int i = 0; i <= 160; ++i) { const double hz = 20.0 * std::pow (1000.0, (double) i / 160.0), a = -6.283185307179586 * hz / 48000.0; cr[i] = std::cos (a); ci[i] = std::sin (a); } } };
                    static const Steps kSteps;
                    wts::Filter2 f; f.setCoefficients (fc, now[1], 0.0f, kSr, 1.0f); constexpr int M = 2048; float x[M]; for (int i = 0; i < M; ++i) x[i] = 1000.0f * f.process ((wts::Filter2::Type) type, i == 0 ? 0.001f : 0.0f);      // measured: a small impulse
                    for (int idx = 0; idx <= 160; ++idx)
                    {
                        double sr = 0.0, si = 0.0; const double cr = kSteps.cr[idx], ci = kSteps.ci[idx];
                        for (int i = M; --i >= 0;) { const double nr = sr * cr - si * ci + (double) x[i]; si = sr * ci + si * cr; sr = nr; }
                        cachedPts.push_back ({ X ((double) idx / 160.0), Y (20.0 * std::log10 (std::sqrt (sr * sr + si * si) + 1.0e-9)) });
                    }
                    corner(); cachedLeft = "wie bisher";
                }
            }
            else
            {
                const double k = wts::resonanceToDamping (now[1]); const int mode = roundToInt (now[2]);
                const double gain = mode == 2 ? 1.0 : std::pow (k / 1.41421356, 0.5 * (double) now[5]);      // as the engine lowers low and high pass
                over ([&] (double f) { const double x = f / fc, den = std::sqrt ((1 - x * x) * (1 - x * x) + k * k * x * x); return 20.0 * std::log10 (gain * (mode == 0 ? 1.0 / den : mode == 1 ? x * x / den : k * x / den) + 1e-9); });      // LP / HP / BP (unity at cutoff)
                zero (Y (0.0)); corner();
                if (paper) cachedLeft = "wie bisher"; else if (now[6] > 0.5f || now[7] > 0.5f) cachedRight = "ohne Filter 2";
            }
        }
        if ((int) specY.size() == kPoints)
        {
            Path area; area.startNewSubPath (14.0f, h - 8.0f);
            for (int p = 0; p < kPoints; ++p) area.lineTo (X ((double) p / (double) (kPoints - 1)), specY[(size_t) p]);
            area.lineTo (w - 14.0f, h - 8.0f); area.closeSubPath();
            g.setColour (line.withAlpha (0.18f)); g.fillPath (area);
        }
        if (cachedHasZero) pencilLine (g, { { 14.0f, cachedZeroY }, { w - 14.0f, cachedZeroY } }, line.withAlpha (0.25f), 0.9f, 3.0f);
        if (! cachedPts.empty()) pencilLine (g, cachedPts, line, 2.0f, 13.0f);
        if (cachedHasCorner) pencilLine (g, { { cachedCornerX, 10.0f }, { cachedCornerX, h - 10.0f } }, kAmber.withAlpha (0.5f), 1.0f, 4.0f);
        if (cachedLeft.isNotEmpty()) note (g, cachedLeft, Justification::topLeft);
        if (cachedRight.isNotEmpty()) note (g, cachedRight, Justification::topRight);
    }
    WTSynthProcessor& proc; const int slot; const bool paper; const Colour line;
    std::vector<float> cachedNow; std::vector<Point<float>> cachedPts; int cachedW = -1, cachedH = -1;
    bool cachedHasZero = false, cachedHasCorner = false; float cachedZeroY = 0.0f, cachedCornerX = 0.0f;
    String cachedLeft, cachedRight;
    std::unique_ptr<Spectrum> spec; std::vector<float> specY;      // only while "Live" is on
    LiveToggle toggle;
};

struct EnvDisplay final : Display
{
    using Display::Display;
    std::vector<const char*> ids() const override { return { "amp_a", "amp_d", "amp_s", "amp_r", "flt_a", "flt_d", "flt_s", "flt_r" }; }
    std::vector<Point<float>> curve (const char* pre, float totalT, float w, float h) const
    {
        const String p (pre);
        const float a = v ((p + "_a").toRawUTF8()), d = v ((p + "_d").toRawUTF8()), s = v ((p + "_s").toRawUTF8()), r = v ((p + "_r").toRawUTF8());
        const float hold = totalT * 0.2f;
        std::vector<Point<float>> pts;
        auto X = [&] (float t) { return 14.0f + (w - 28.0f) * t / (totalT + 1e-6f); };
        auto Y = [&] (float lvl) { return h - 16.0f - lvl * (h - 34.0f); };
        const int n = 40;
        for (int i = 0; i <= n; ++i) pts.push_back ({ X (a * (float) i / n), Y ((float) i / n) });
        for (int i = 1; i <= n; ++i) pts.push_back ({ X (a + d * (float) i / n), Y (s + (1.0f - s) * std::exp (-6.9f * (float) i / n)) });
        pts.push_back ({ X (a + d + hold), Y (s) });
        for (int i = 1; i <= n; ++i) pts.push_back ({ X (a + d + hold + r * (float) i / n), Y (s * std::exp (-6.9f * (float) i / n)) });
        return pts;
    }
    void paint (Graphics& g) override
    {
        frame (g);
        const auto now = values(); const float w = (float) getWidth(), h = (float) getHeight();
        if (now != cachedNow || getWidth() != cachedW || getHeight() != cachedH)
        {
            cachedNow = now; cachedW = getWidth(); cachedH = getHeight();
            const float T = jmax (now[0] + now[1] + now[3], now[4] + now[5] + now[7]) * 1.25f;
            cachedFlt = curve ("flt", T, w, h);
            cachedAmp = curve ("amp", T, w, h);
        }
        pencilLine (g, cachedFlt, kAmber, 2.0f, 17.0f);
        pencilLine (g, cachedAmp, kPaper, 2.0f, 19.0f);
    }
    std::vector<float> cachedNow; std::vector<Point<float>> cachedFlt, cachedAmp; int cachedW = -1, cachedH = -1;
};
} // namespace

// The classes below keep external linkage, as they had in PluginEditor.cpp. In a header GCC would warn that they build on types of the
// anonymous namespace; this header has one includer, so the warning does not apply.
#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif

// ---------------------------------------------------------------- melody page (whole editor surface, switched with the synth page)
// The melody as birds on the sea: band (time on x, pitch on y) or ring (steps on a circle, pitch = radius). Click switches the view.
struct MelodyPlot final : Component, Live
{
    MelodyPlot (WTSynthProcessor& p, const Assets& a) : proc (p), assets (a) {}
    struct Ring { float x, y, r, gr, life, t; };
    // One stroke of the picture. look() lays them out, always in the same places of the list for the same melody and view; a stroke that differs from the last one repaints its old and its new place.
    struct Stroke
    {
        enum Kind { none, line, circle, arc, sheen, flap, number, wave } kind = none;
        float x = 0, y = 0, a = 0, b = 0, w = 0, al = 0; int n = 0;          // line: to (a, b). circle, wave: radius a. arc: radius a, from b to w. sheen: radius a. flap: picture n, width w. number: size a
        bool operator== (const Stroke&) const = default;
        Rectangle<int> reach (const Assets& as) const
        {
            Rectangle<float> r;
            if (kind == none) return {};
            if (kind == line) r = Rectangle<float> ({ x, y }, { a, b }).expanded (w);
            else if (kind == flap) { const auto& im = as.bird[n]; const float h = im.isValid() ? w * (float) im.getHeight() / (float) im.getWidth() : 0.0f; r = { x - w * 0.5f, y - h * 0.5f, w, h }; }
            else if (kind == number) r = { x - a * 0.4f, y - a * 0.3f, a * 0.8f, a * 0.6f };
            else { const float k = kind == wave ? a * 1.12f + 2.0f : a + 2.0f; r = { x - k, y - k, 2.0f * k, 2.0f * k }; }
            return r.expanded (2.0f).getSmallestIntegerContainer();
        }
    };
    static Colour paperA (float a) { return Colour::fromFloatRGBA (0.98f, 0.965f, 0.90f, jlimit (0.0f, 1.0f, a)); }

    void bird (Graphics& g, int f, float cx, float cy, float w, float al) const
    {
        const auto& im = assets.bird[f];
        if (! im.isValid()) return;
        const float h = w * (float) im.getHeight() / (float) im.getWidth();
        g.setOpacity (al); g.drawImage (im, Rectangle<float> (cx - w * 0.5f, cy - h * 0.5f, w, h)); g.setOpacity (1.0f);
    }
    static Path wobble (float cx, float cy, float r, float ph)
    {
        Path p; const int n = 22;
        for (int i = 0; i <= n; ++i)
        {
            const float a = MathConstants<float>::twoPi * (float) i / n, k = r * (1.0f + 0.07f * std::sin (a * 3.0f + ph) + 0.04f * std::sin (a * 5.0f + ph * 2.0f));
            if (i == 0) p.startNewSubPath (cx + std::cos (a) * k, cy + std::sin (a) * k); else p.lineTo (cx + std::cos (a) * k, cy + std::sin (a) * k);
        }
        return p;
    }
    void mouseDown (const MouseEvent&) override { proc.uiView.store (1 - proc.uiView.load()); repaint(); }

    void look() override
    {
        const auto now = layOut();
        if (now.size() != strokes.size()) repaint();
        else for (size_t i = 0; i < now.size(); ++i) if (! (now[i] == strokes[i])) { repaint (strokes[i].reach (assets)); repaint (now[i].reach (assets)); }
        strokes = now; laidOut = true;
    }
    std::vector<Stroke> layOut()
    {
        std::vector<Stroke> v; const auto& pat = proc.displayPatternRef();
        const double nowS = Time::getMillisecondCounterHiRes() * 0.001; const float dt = (float) jlimit (0.0, 0.05, nowS - lastTime); lastTime = nowS;
        const float W = (float) getWidth(), H = (float) getHeight();
        const bool ring = proc.uiView.load() != 0, running = proc.uiRunning.load();
        const double ppq = proc.uiPpq.load();
        if (! pat.valid) return v;
        const int LEN = pat.len; const double beats = LEN * 0.25;
        const double ph = running ? std::fmod (ppq, beats) : -1.0;          // position in the loop (beats)
        // kick: one hand-drawn ring pulse per beat (picture only; the plugin has no drums), from build-up 0.2 on
        if (running)
        {
            const long long beat = (long long) std::floor (ppq);
            if (beat != lastBeat) { lastBeat = beat; if (proc.uiBuild.load() >= 0.2f) spawnKick (W, H, ring); }
        }
        else { lastBeat = -1; if (! rings.empty() && nowS - lastRingTime > 2.0) rings.clear(); }
        int lo = 1000, hi = -1000;
        for (int s = 0; s < LEN; ++s) if (pat.steps[s].on) { lo = jmin (lo, pat.steps[s].pitch); hi = jmax (hi, pat.steps[s].pitch); }
        if (lo > hi) { lo = 48; hi = 60; }
        lo -= 2; hi += 2;
        auto line = [&] (float x0, float y0, float x1, float y1, float w, float al) { v.push_back ({ Stroke::line, x0, y0, x1, y1, w, al, 0 }); };
        auto skip = [&] (bool drawn) { if (! drawn) v.push_back ({}); };          // keeps the places in the list
        auto birdAt = [&] (int s, float bx, float by, float bw, bool big)
        {
            const auto& e = pat.steps[s]; const int f = running ? (int) std::floor (nowS * 6.0 + s * 0.37) % 3 : 1;
            v.push_back (big ? Stroke { Stroke::sheen, bx, by, bw * 1.6f, 0, 0, 0, 0 } : Stroke {});
            v.push_back ({ Stroke::flap, bx, by, 0, 0, (e.acc ? bw * 1.18f : bw) * (big ? 1.35f : 1.0f), e.acc ? 0.96f : 0.8f, f });
        };
        int cur = -1; for (int s = 0; s < LEN; ++s) if (pat.steps[s].on && ph >= 0 && s * 0.25 <= ph) cur = s;
        if (! ring)
        {
            const float pad = W * 0.04f, top = H * 0.10f, bot = H * 0.90f, bw = W * 0.034f;
            auto X = [&] (double b) { return pad + (W - 2 * pad) * (float) (b / beats); };
            auto Y = [&] (int p) { return bot - (float) (p - lo) / (float) (hi - lo) * (bot - top); };
            for (int s = 0; s < LEN; ++s)
            {
                const auto& e = pat.steps[s]; if (! e.on) continue;
                const float x = X (s * 0.25), y = Y (e.pitch);
                const float len = jmax (0.0f, X (e.lenSteps * 0.25) - X (0) - bw * 0.4f);
                if (len > 1.0f) line (x + bw * 0.4f, y, x + bw * 0.4f + len, y, 2.2f, 0.30f);
                const auto& nx = pat.steps[(s + 1) % LEN];
                if (e.slide && nx.on) line (x + bw * 0.4f, y, X ((s + 1) * 0.25), Y (nx.pitch), 1.0f, 0.16f);
            }
            if (ph >= 0) line (X (ph), top - 6, X (ph), bot + 6, 1.2f, 0.16f);
            skip (ph >= 0);
            for (int s = 0; s < LEN; ++s) if (pat.steps[s].on) birdAt (s, X (s * 0.25) + bw * 0.4f, Y (pat.steps[s].pitch), bw, s == cur);
        }
        else
        {
            const float cx = W * 0.5f, cy = H * 0.52f, R = jmin (W * 0.46f, H * 0.46f), r0 = R * 0.42f, bw = jmax (22.0f, H * 0.075f);
            auto A = [&] (double st) { return -MathConstants<float>::halfPi + MathConstants<float>::twoPi * (float) (st / LEN); };
            auto Rr = [&] (int p) { return r0 + (R - r0) * (float) (p - lo) / (float) (hi - lo); };
            v.push_back ({ Stroke::circle, cx, cy, r0, 0, 0, 0.14f, 0 }); v.push_back ({ Stroke::circle, cx, cy, R, 0, 0, 0.14f, 0 });
            for (int b = 0; b < pat.bars; ++b) { const float a = A (b * 16); line (cx + std::cos (a) * r0, cy + std::sin (a) * r0, cx + std::cos (a) * (R + 6), cy + std::sin (a) * (R + 6), 1.0f, 0.14f); }
            for (int s = 0; s < LEN; ++s)
            {
                const auto& e = pat.steps[s]; if (! e.on) continue;
                const float rr = Rr (e.pitch);
                if (e.lenSteps > 0.3) v.push_back ({ Stroke::arc, cx, cy, rr, A (s) + MathConstants<float>::halfPi, A (s + e.lenSteps) + MathConstants<float>::halfPi, 0.30f, 0 });
                const auto& nx = pat.steps[(s + 1) % LEN];
                if (e.slide && nx.on) line (cx + std::cos (A (s)) * rr, cy + std::sin (A (s)) * rr, cx + std::cos (A (s + 1)) * Rr (nx.pitch), cy + std::sin (A (s + 1)) * Rr (nx.pitch), 1.0f, 0.16f);
            }
            if (ph >= 0)
            {
                const float ap = A (ph * 4.0);
                line (cx + std::cos (ap) * r0 * 0.6f, cy + std::sin (ap) * r0 * 0.6f, cx + std::cos (ap) * (R + 8), cy + std::sin (ap) * (R + 8), 1.2f, 0.2f);
                v.push_back ({ Stroke::number, cx, cy, R, 0, 0, 0.5f, 1 + (int) (std::floor (ph / 4.0)) % jmax (1, pat.bars) });
            }
            skip (ph >= 0); skip (ph >= 0);
            for (int s = 0; s < LEN; ++s) if (pat.steps[s].on) { const float a2 = A (s), rr2 = Rr (pat.steps[s].pitch); birdAt (s, cx + std::cos (a2) * rr2, cy + std::sin (a2) * rr2, bw, s == cur); }
        }
        // kick rings
        for (int i = (int) rings.size() - 1; i >= 0; --i)
        {
            auto& q = rings[(size_t) i]; q.t += dt / q.life;
            if (q.t >= 1.0f) { rings.erase (rings.begin() + i); continue; }
            const float k = q.t, al = k < 0.12f ? k / 0.12f : (k > 0.6f ? (1.0f - k) / 0.4f : 1.0f);
            q.r += q.gr * dt * (1.0f - k * 0.6f);
            v.push_back ({ Stroke::wave, q.x, q.y, q.r, 0, 0, al, 0 });
        }
        for (size_t i = rings.size(); i < kMaxRings; ++i) v.push_back ({});
        return v;
    }
    void paint (Graphics& g) override                                   // draws what look() has laid out, never newer values: outside the repainted places those would be missing
    {
        if (! laidOut) { strokes = layOut(); laidOut = true; }
        for (const auto& s : strokes)
        {
            if (s.kind == Stroke::none || ! g.clipRegionIntersects (s.reach (assets))) continue;
            if (s.kind == Stroke::line) { g.setColour (paperA (s.al)); g.drawLine (s.x, s.y, s.a, s.b, s.w); }
            else if (s.kind == Stroke::circle) { g.setColour (paperA (s.al)); g.drawEllipse (s.x - s.a, s.y - s.a, 2 * s.a, 2 * s.a, 1.0f); }
            else if (s.kind == Stroke::arc) { Path arc; arc.addCentredArc (s.x, s.y, s.a, s.a, 0.0f, s.b, s.w, true); g.setColour (paperA (s.al)); g.strokePath (arc, PathStrokeType (2.2f)); }
            else if (s.kind == Stroke::sheen) glow (g, s.x, s.y, s.a);
            else if (s.kind == Stroke::flap) bird (g, s.n, s.x, s.y, s.w, s.al);
            else if (s.kind == Stroke::number) { g.setColour (paperA (s.al)); g.setFont (handFont (assets, s.a * 0.5f)); g.drawText (String (s.n), Rectangle<float> (s.x - s.a * 0.4f, s.y - s.a * 0.3f, s.a * 0.8f, s.a * 0.6f), Justification::centred, false); }
            else if (s.kind == Stroke::wave)
            {
                g.setColour (paperA (s.al * 0.5f)); g.strokePath (wobble (s.x, s.y, s.a, s.x), PathStrokeType (1.6f));
                g.setColour (paperA (s.al * 0.22f)); g.strokePath (wobble (s.x + 1.5f, s.y - 1.0f, s.a * 0.93f, s.x + 2.0f), PathStrokeType (1.0f));
            }
        }
    }
    static void glow (Graphics& g, float x, float y, float r)
    {
        g.setGradientFill (ColourGradient (paperA (0.55f), x, y, paperA (0.0f), x + r, y, true)); g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
    }
    void spawnKick (float W, float H, bool ring)
    {
        const float Rb = jmin (W * 0.46f, H * 0.46f) * 0.45f;
        lastRingTime = Time::getMillisecondCounterHiRes() * 0.001;
        if (ring) rings.push_back ({ W * 0.5f, H * 0.52f, Rb, 45.0f, 1.1f, 0.0f });
        else      rings.push_back ({ W * (0.12f + 0.76f * rng.nextFloat()), H * (0.9f + 0.1f * rng.nextFloat()), 6.0f, 90.0f, 1.1f, 0.0f });
        if (rings.size() > kMaxRings) rings.erase (rings.begin());
    }
    static constexpr size_t kMaxRings = 24;
    WTSynthProcessor& proc; const Assets& assets; std::vector<Stroke> strokes; bool laidOut = false;
    std::vector<Ring> rings; long long lastBeat = -1; double lastTime = 0.0, lastRingTime = 0.0; Random rng;
};

// ---------------------------------------------------------------- page "Aufnahme": the second engine (a recording or a library sound as an instrument)
// The sound as a drawing: every partial a pencil line (time to the right, pitch upwards), the breath as grain. The start position is a pebble on the lower edge, a thin line shows where the newest note is.
struct SoundPicture final : ParamWidget
{
    SoundPicture (RangedAudioParameter& p, const Assets& a, WTSynthProcessor& pr) : ParamWidget (p, a), proc (pr) {}
    static Image draw (const wts::spec::Model& m, int w, int h)
    {
        Image im (Image::ARGB, 2 * w, 2 * h, true); Graphics g (im); g.addTransform (AffineTransform::scale (2.0f)); const bool free = m.usesFree (0); const int n = free ? m.nFree : m.nHarm; const auto& lev = free ? m.freeAmp : m.harm; const auto& nz = free ? m.noiseF : m.noiseH;
        auto Y = [&] (double hz) { return (float) h * (1.0f - (float) (std::log2 (jmax (30.0, hz) / 45.0) / std::log2 (14000.0 / 45.0))); };
        uint8_t top = 0; for (auto v : lev) top = jmax (top, v); if (top == 0 || m.frames < 2) return im;
        const int cols = w / 3; Random rng (7); auto frameAt = [&] (int c) { return jmin (m.frames - 1, (int) ((double) c / cols * (m.frames - 1) + 0.5)); };
        for (int c = 0; c < cols; ++c) for (int b = 0; b < wts::spec::kNoiseBands; ++b)
        {
            const float v = 1.0f - (float) (top - nz[(size_t) (frameAt (c) * wts::spec::kNoiseBands + b)]) / 130.0f; if (v <= 0.05f) continue;
            for (int d = 0; d < 2; ++d) { const float hz = (float) (wts::spec::bandEdge (b) * std::pow (wts::spec::bandEdge (b + 1) / wts::spec::bandEdge (b), rng.nextDouble())); g.setColour (kPaper.withAlpha (jmin (0.4f, 0.45f * v * v))); g.fillEllipse (3.0f * (float) c + 3.0f * rng.nextFloat(), Y (hz), 1.4f, 1.4f); }
        }
        for (int k = 0; k < n; ++k)
        {
            float px = 0, py = 0, pa = 0;
            for (int c = 0; c <= cols; ++c)
            {
                const int f = frameAt (c); const uint8_t v = lev[(size_t) (f * n + k)]; const float a = v == 0 ? 0.0f : jmax (0.0f, 1.0f - (float) (top - v) / 125.0f);
                const double hz = free ? (double) m.freeHz[(size_t) k] : m.rootHz * (k + 1) * std::exp2 ((double) m.dev[(size_t) f]); const float x = 3.0f * (float) c, y = Y (hz) + 0.5f * smoothNoise (0.21f * (float) c, (float) k);
                if (c > 0 && a + pa > 0.06f && y > 0.0f) { const float s = 0.5f * (a + pa); g.setColour ((k == 0 ? kAmber : kPaper).withAlpha (jmin (1.0f, 2.6f * s * s))); g.drawLine (px, py, x, y, 0.8f + 2.8f * s * s); }
                px = x; py = y; pa = a;
            }
        }
        return im;
    }
    static constexpr float kPad = 14.0f;
    float X (float n) const { return kPad + n * ((float) getWidth() - 2.0f * kPad); }
    void show (int s) { slot = s; repaint(); }
    // All that paint() reads apart from the knob value itself (its attachment repaints) and the moving line. The sound is held, so its address cannot come back as another one.
    struct State { bool drop = false, loading = false, old = false; float progress = 0.0f; String key, name; wts::SoundPtr sound; Way way; bool operator== (const State&) const = default; };
    State state() const
    {
        State s; s.drop = dropHere; s.loading = proc.loadingSound(); s.way = movement(); if (s.loading) { s.progress = proc.loadingProgress(); return s; }
        const auto q = proc.soundSlot (slot); s.key = q.key; s.name = q.name; s.sound = q.sound; s.old = q.oldAttack; return s;
    }
    static double lengthOf (const wts::spec::Sound& s) { return s.zones[s.zones.size() / 2].seconds(); }
    float lineAt (const State& s) const                                // where the newest note is, -1 = no line
    {
        const float sec = proc.uiSoundSec.load (std::memory_order_relaxed); if (sec < 0.0f || s.sound == nullptr || lengthOf (*s.sound) <= 0.0) return -1.0f;
        return X (jlimit (0.0f, 1.0f, (float) (sec / lengthOf (*s.sound))));
    }
    void look() override
    {
        const auto now = state(); const float wasLine = line; line = lineAt (now); const float h = (float) getHeight();
        State was = shown.last; const float wasAt = was.way.at; was.way.at = now.way.at; const bool only = shown.sure && now.way.on && was == now;
        if (shown.due (now)) { if (! only) { repaint(); return; } for (float n : { wasAt, now.way.at }) repaint (around (X (n), h - 22.5f, 5.0f)); }      // the small circle of the movement
        if (line != wasLine) for (float x : { wasLine, line }) if (x >= 0.0f) repaint (Rectangle<float> (x - 5.0f, 4.0f, 10.0f, h - 22.0f).getSmallestIntegerContainer());
    }
    void paint (Graphics& g) override
    {
        shown.painted (state());
        const float w = (float) getWidth(), h = (float) getHeight(); g.setColour (Colours::black.withAlpha (0.24f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        pencilLine (g, { { 4, 4 }, { w - 4, 4 }, { w - 4, h - 4 }, { 4, h - 4 }, { 4, 4 } }, (dropHere ? kAmber : kPaper).withAlpha (dropHere ? 0.95f : 0.45f), dropHere ? 2.4f : 1.1f, 5.0f);
        auto big = [&] (const String& t, float y, float size) { g.setColour (kPaper); g.setFont (handFont (assets, size)); g.drawText (t, Rectangle<float> (20.0f, y, w - 40.0f, size + 6.0f), Justification::centred, true); };
        if (proc.loadingSound())
        {
            const float p = proc.loadingProgress(); big (u8 ("Die Aufnahme wird zerlegt \xe2\x80\xa6 ") + String (roundToInt (100.0f * p)) + " %", h * 0.3f, 24.0f);
            pencilLine (g, { { w * 0.25f, h * 0.65f }, { w * 0.75f, h * 0.65f } }, kPaper.withAlpha (0.4f), 1.2f, 2.0f); pencilLine (g, { { w * 0.25f, h * 0.65f }, { w * (0.25f + 0.25f * p), h * 0.65f }, { w * (0.25f + 0.5f * p), h * 0.65f } }, kAmber, 4.0f, 3.0f); return;
        }
        const auto s = proc.soundSlot (slot);
        if (s.sound == nullptr)
        {
            if (s.missing()) { big (u8 ("\xe2\x80\x9e") + s.name + u8 ("\xe2\x80\x9c fehlt"), h * 0.24f, 25.0f); big (u8 ("Die Klangbibliothek liegt nicht neben dem Plugin. Alles andere l\xc3\xa4uft normal weiter."), h * 0.52f, 18.0f); }
            else { big (u8 ("Aufnahme hierher ziehen"), h * 0.24f, 27.0f); big (u8 ("ein einzelner gesungener oder gespielter Ton, h\xc3\xb6" "chstens 10 Sekunden"), h * 0.52f, 18.0f); }
            return;
        }
        if (s.sound != drawn) { drawn = s.sound; const auto& z = drawn->zones; picture = draw (z[z.size() / 2], getWidth() - 28, getHeight() - 30); seconds = lengthOf (*drawn); }
        g.drawImage (picture, Rectangle<float> (kPad, 8.0f, w - 2.0f * kPad, h - 30.0f));
        if (isMoved()) { float a, b, at; moveNorms (a, b, at); g.setColour (kAmber.withAlpha (0.22f)); g.fillRect (X (jmin (a, b)), 8.0f, X (jmax (a, b)) - X (jmin (a, b)), h - 30.0f); g.setColour (kPaper); g.fillEllipse (X (at) - 3.5f, h - 26.0f, 7.0f, 7.0f); }
        if (s.oldAttack) { g.setFont (handFont (assets, 16.0f)); g.setColour (kAmber); g.drawText (u8 ("Neu laden f\xc3\xbcr saubereren Anschlag"), Rectangle<float> (w - 300.0f, 8.0f, 284.0f, 20.0f), Justification::centredRight, false); }
        if (const float x = line; x >= 0.0f) { g.setColour (kAmber.withAlpha (0.25f)); g.drawLine (x, 8.0f, x, h - 22.0f, 5.0f); g.setColour (kAmber); g.drawLine (x, 8.0f, x, h - 22.0f, 1.6f); }
        const float x = X (norm); pencilLine (g, { { x, 8.0f }, { x, h * 0.5f }, { x, h - 22.0f } }, kPaper, 1.6f, 9.0f); g.drawImage (assets.pebble, Rectangle<float> (x - 11.0f, h - 25.0f, 22.0f, 22.0f), RectanglePlacement::stretchToFit);
        g.setFont (handFont (assets, 14.0f)); g.setColour (kPaper.withAlpha (0.85f)); g.drawText (String (norm * (float) seconds, 2) + " s", Rectangle<float> (x > w - 80.0f ? x - 66.0f : x + 14.0f, h - 24.0f, 52.0f, 18.0f), x > w - 80.0f ? Justification::centredRight : Justification::centredLeft, false);
    }
    void setFromX (float x) { setNorm ((x - kPad) / ((float) getWidth() - 2.0f * kPad), true); }
    void mouseDown (const MouseEvent& e) override { held = false; if (proc.loadingSound() || proc.soundSlot (slot).sound == nullptr || depthDown (e)) return; held = true; attachment->beginGesture(); setFromX (e.position.x); }
    void mouseDrag (const MouseEvent& e) override { if (depthDrag (e) || ! held) return; setFromX (e.position.x); }
    void mouseUp (const MouseEvent&) override { if (depthUp() || ! held) return; held = false; attachment->endGesture(); }
    void mouseDoubleClick (const MouseEvent&) override { resetToDefault(); }
    WTSynthProcessor& proc; int slot = 0; bool dropHere = false, held = false; wts::SoundPtr drawn; Image picture; double seconds = 0.0; Drawn<State> shown;
    float line = -1.0f;                                                // set by look() only: paint() must not draw it outside the repainted places
};

#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic pop
#endif
