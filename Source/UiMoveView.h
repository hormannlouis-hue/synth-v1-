// The matrix targets and MoveView (included by PluginEditor.cpp outside its namespace, after UiTheme.h and before UiControls.h).

namespace
{
// Which control belongs to which matrix target ("also": a second target that moves the same control)
struct MoveTarget { const char* id; int target, also; const char* name; };
const MoveTarget kMoveTargets[] = {
    { "wt_pos", 2, 0, "Position" }, { "osc_warp", 16, 3, "Phasen-Warp" }, { "pm_depth", 17, 3, "PM-Tiefe" }, { "detune", 4, 0, "Verstimmung" }, { "sub_level", 5, 0, "Sub" }, { "click_level", 6, 0, "Klick" },
    { "cutoff", 7, 0, "Cutoff" }, { "resonance", 8, 0, "Resonanz" }, { "f2_drive", 9, 0, "F2 Pre-Drive" }, { "drive", 10, 0, "Verzerrung" }, { "echo_mix", 11, 0, "Echo" }, { "lfo_rate", 12, 0, "LFO-1-Tempo" },
    { "sync_ratio", 13, 0, "Sync" }, { "f2_cutoff", 14, 0, "F2 Cutoff" }, { "f2_res", 15, 0, "F2 Resonanz" }, { "master", 18, 0, "Lautst\xc3\xa4rke" }, { "echo_time", 20, 0, "Echo-Zeit" }, { "chorus_mix", 21, 0, "Chorus-Mix" },
    { "osc2_level", 22, 0, "Osz 2 Pegel" }, { "osc2_semi", 23, 0, "Osz 2 Tonh\xc3\xb6he" }, { "osc2_pos", 24, 0, "Osz 2 Position" }, { "osc2_pw", 25, 0, "Pulsbreite" }, { "voice_width", 26, 0, "Breite" },
    { "osc3_level", 27, 0, "Osz 3 Pegel" }, { "osc3_semi", 28, 0, "Osz 3 Tonh\xc3\xb6he" }, { "osc3_pos", 29, 0, "Osz 3 Position" }, { "timbre_drift", 31, 0, "Lebendig" }, { "reverb_time", 32, 0, "Hall-Zeit" },
    { "osc1_level", 33, 0, "Osz 1 Pegel" }, { "spc_level", 34, 0, "Aufnahme: Pegel" }, { "spc_semi", 35, 0, "Aufnahme: Tonh\xc3\xb6he" }, { "spc_pos", 36, 0, "Aufnahme: Position" }, { "spc_tempo", 37, 0, "Aufnahme: Tempo" }, { "spc_tone", 38, 0, "Ton/Hauch" },
    { "spc_formant", 39, 0, "Formant" }, { "spc_track", 40, 0, "Formant folgt Taste" }, { "spc_nature", 41, 0, "Nat\xc3\xbcrlichkeit" }, { "spc_width", 42, 0, "Aufnahme: Breite" }, { "spc_stretch", 43, 0, "Strecken" }, { "spc_evenodd", 44, 0, "Gerade/Ungerade" },
    { "spc_tilt", 45, 0, "Neigung" }, { "spc_morph", 46, 0, "A wird B" },
    { "echo2_pitch", 50, 0, "Echo-Tonh\xc3\xb6he" }, { "gran_dens", 58, 0, "K\xc3\xb6rner-Dichte" }, { "specfx_mix", 61, 0, "Spektral-St\xc3\xa4rke" }, { "gran_size", 62, 0, "K\xc3\xb6rner-Gr\xc3\xb6\xc3\x9f" "e" }, { "conv_mix", 63, 0, "Raum-Anteil" },
    { "rev2_size", 47, 0, "Hall 2 Gr\xc3\xb6\xc3\x9f" "e" }, { "rev2_shim", 48, 0, "Hall 2 Shimmer" }, { "echo2_age", 49, 0, "Echo 2 Alter" }, { "crush_rate", 51, 0, "Crusher Rate" }, { "crush_bits", 52, 0, "Crusher Bits" }, { "phaser_freq", 53, 0, "Phaser Mitte" },
    { "flang_depth", 54, 0, "Flanger Tiefe" }, { "rotor_speed", 55, 0, "Rotor Tempo" }, { "fshift_hz", 56, 0, "Frequenzversatz" }, { "trem_depth", 57, 0, "Tremolo Tiefe" }, { "body_morph", 59, 0, "K\xc3\xb6rper: A wird B" }, { "chord_mix", 60, 0, "Akkordhall" },
    { "o1_w1a", 64, 0, "Osz 1 Verformer 1" }, { "o1_w2a", 65, 0, "Osz 1 Verformer 2" }, { "o2_w1a", 66, 0, "Osz 2 Verformer 1" }, { "o2_w2a", 67, 0, "Osz 2 Verformer 2" }, { "vs_amt", 68, 0, "Zerre je Note" },
    { "f1_var", 69, 0, "Filter 1 Var" }, { "f2_var", 70, 0, "Filter 2 Var" }, { "flt_bal", 71, 0, "Filter-Balance" }, { "o1_morph", 72, 0, "Tabelle A wird B" }, { "noise_level", 86, 0, "Rauschen" },
    { "korn_level", 73, 0, "K\xc3\xb6rner: Pegel" }, { "korn_semi", 74, 0, "K\xc3\xb6rner: Tonh\xc3\xb6he" }, { "korn_pos", 75, 0, "K\xc3\xb6rner: Position" }, { "korn_size", 76, 0, "K\xc3\xb6rner: Gr\xc3\xb6\xc3\x9f" "e" }, { "korn_dens", 77, 0, "K\xc3\xb6rner: Dichte" }, { "korn_spray", 78, 0, "K\xc3\xb6rner: Streuung" },
    { "flt_d", wts::ptFltDecay, 0, "Filter: Abklingzeit" },
    { "o1_fm", wts::ctO1Fm, 0, "Osz 1 FM" }, { "o2_fm", wts::ctO2Fm, 0, "Osz 2 FM" }, { "o1_fb", wts::ctO1Fb, 0, "Osz 1 R\xc3\xbc" "ckkopplung" }, { "f1_y", wts::ctF1Y, 0, "Filter 1 Y" }, { "f2_y", wts::ctF2Y, 0, "Filter 2 Y" },
    { "o1_uni_blend", wts::ctO1Blend, 0, "Osz 1 Au\xc3\x9f" "enkopien" }, { "o2_uni_blend", wts::ctO2Blend, 0, "Osz 2 Au\xc3\x9f" "enkopien" }, { "fshift_time", wts::ctShTime, 0, "Shift Zeit" }, { "fshift_blur", wts::ctShBlur, 0, "Shift Unsch\xc3\xa4rfe" },
    { "ffx_hz", 79, 0, "Filter-FX Ecke" }, { "ffx_var", 80, 0, "Filter-FX Var" }, { "way_a", 81, 0, "Weg A Pegel" }, { "way_b", 82, 0, "Weg B Pegel" }, { "zr2_amt", 83, 0, "Zerre 2" }, { "fx_split", 84, 0, "Trennung" } };

// The matrix as the controls see it: the way each target can move, where it is now, and the source that is being dragged
struct MoveView
{
    explicit MoveView (WTSynthProcessor& p) : proc (p)
    {
        for (int k = 0; k < wts::kNumModSlots; ++k)
        {
            const String n ("m" + String (k + 1));
            slot[k] = { p.apvts.getParameter (n + "_src"), p.apvts.getParameter (n + "_dst"), p.apvts.getParameter (n + "_via"), p.apvts.getParameter (n + "_amt") };
        }
        for (int& l : last) l = -1;
    }
    struct Slot { RangedAudioParameter *src, *dst, *via, *amt; };
    static int whole (RangedAudioParameter* p) { return roundToInt (p->convertFrom0to1 (p->getValue())); }
    String sourceName (int s) const { return static_cast<AudioParameterChoice*> (slot[wts::kOldModSlots].src)->choices[s]; }      // the longer list
    void range (int s, float& a, float& b) const                       // what a source can put out
    {
        auto raw = [this] (const String& id) { return proc.apvts.getRawParameterValue (id)->load(); };
        a = (s == 3 && raw ("lfo1_uni") < 0.5f) || s == 4 || s == 6 || s == 7 || s == 12 ? -1.0f : 0.0f; b = 1.0f;
        if (s >= wts::kOldModSources) a = wts::kBipolar[s] ? -1.0f : 0.0f;
        if (s < 15 || s >= wts::kOldModSources) return;
        a = 1.0f; b = -1.0f; auto take = [&] (float v) { a = jmin (a, v); b = jmax (b, v); };
        if (s == 17) { for (int i = 0; i < proc.stepsLength(); ++i) take (proc.stepsValue (i)); return; }
        const String c (s - 14); const int n = roundToInt (raw ("curve" + c + "_n")); for (int i = 1; i <= n; ++i) take (raw ("c" + c + "_y" + String (i)));
    }
    bool still (int s) const { float a, b; range (s, a, b); return b - a < 0.001f; }        // nothing drawn yet
    void update()
    {
        for (int t = 0; t < wts::kAllModTargets; ++t) { lo[t] = hi[t] = 0.0f; now[t] = proc.uiMoves[t].load (std::memory_order_relaxed); }
        for (int t = 0; t < wts::kAllModTargets; ++t) { feeds[t] = 0; wires[t] = 0; }
        for (int& n : used) n = 0;
        for (auto& sl : slot)
        {
            const int s = whole (sl.src), d = whole (sl.dst); const float amt = sl.amt->convertFrom0to1 (sl.amt->getValue());
            if (s <= 0 || s >= wts::kNumModSources || d <= 0 || std::abs (amt) < 0.0005f) continue;      // the lists have spare entries behind the sources: silent
            const int by = whole (sl.via);
            ++wires[d]; feeds[d] |= bit (s); ++used[s];                        // a "via" source takes part in the connection too
            if (by > 0 && by < wts::kNumModSources) { feeds[d] |= bit (by); if (by != s) ++used[by]; }
            float a, b; range (s, a, b); if (by > 0) { a = jmin (0.0f, a); b = jmax (0.0f, b); }
            lo[d] += jmin (a * amt, b * amt); hi[d] += jmax (a * amt, b * amt);
        }
        if (saidFor > 0) --saidFor;
        if (flashTicks > 0) --flashTicks;
    }
    static std::uint64_t bit (int source) { static_assert (wts::kNumModSources <= 64); return (std::uint64_t) 1 << source; }
    // Focus: the sources of the control under the mouse (the strip lights their chips) / the controls of the chip under the mouse
    std::uint64_t hoveredFeeds() const;
    static float moved (int t, float plain, float x)                   // the value of a control after the matrix has moved it by the sum x
    {
        switch (t)
        {
            case 2: case 24: case 29: return plain + 0.5f * x;
            case 4: return plain + 50.0f * x;
            case 7: case 14: return plain * std::exp2 (4.0f * x);
            case 12: case 32: case wts::ptFltDecay: return plain * std::exp2 (2.0f * x);
            case 13: return plain + 3.0f * x;
            case 18: return plain + Decibels::gainToDecibels (jmax (0.0f, 1.0f + x), -60.0f);
            case 20: return plain * std::exp2 (x);
            case 23: case 28: case 35: case 39: return plain + 12.0f * x;
            case 37: case 44: return plain + 2.0f * x;
            case 43: return plain + 0.2f * x;
            case 45: return plain + 6.0f * x;
            case 25: return plain + 0.45f * x;
            case 47: return plain * std::exp2 (x);
            case 50: return plain + 12.0f * x;
            case 58: case 62: return plain * std::exp2 (2.0f * x);
            case 51: return plain * std::exp2 (5.0f * x);
            case 52: case 53: return plain * std::exp2 (3.0f * x);
            case 56: { const float k = jlimit (-1.0f, 1.0f, std::cbrt (plain / 500.0f) + x); return 500.0f * k * k * k; }       // on the scale of the knob
            case 74: return plain + 12.0f * x;
            case 76: case 77: return plain * std::exp2 (3.0f * x);
            case wts::ctShTime: return wts::ShiftLoop::together (plain, x);
            default: return plain + x;
        }
    }
    static void put (RangedAudioParameter* p, float plain) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (plain)); p->endChangeGesture(); }
    int slotOf (int target) const                                      // the connection that the right mouse button changes: the one laid last, else the strongest
    {
        const int l = last[target]; if (l >= 0 && whole (slot[l].dst) == target && whole (slot[l].src) > 0) return l;
        int best = -1; float most = -1.0f;
        for (int k = 0; k < wts::kNumModSlots; ++k) if (whole (slot[k].dst) == target && whole (slot[k].src) > 0) { const float a = std::abs (slot[k].amt->convertFrom0to1 (slot[k].amt->getValue())); if (a > most) { most = a; best = k; } }
        return best;
    }
    int freeSlot (int from) const
    {
        for (int i = from; i < wts::kNumModSlots; ++i) if (whole (slot[i].src) == 0 && whole (slot[i].dst) == 0) return i;
        for (int i = from; i < wts::kNumModSlots; ++i) if (whole (slot[i].src) == 0 || whole (slot[i].dst) == 0) return i;      // half wired: silent, may be used
        return -1;
    }
    void slotCounts (int& stdUsed, int& extUsed) const noexcept
    {
        stdUsed = extUsed = 0;
        for (int i = 0; i < wts::kNumModSlots; ++i)
            if (whole (slot[i].src) > 0 && whole (slot[i].dst) > 0)
                (i < wts::kOldModSlots ? stdUsed : extUsed) += 1;
    }
    // A source is chosen for the row k of the table, as source or as "via". The first 16 rows have a list without the newer sources: with one of those the connection moves to a free row behind them.
    // Returns the row where it stands now, -1 = none of the newer rows is free
    int wire (int k, bool via, int source)
    {
        if (k >= wts::kOldModSlots || source < wts::kOldModSources) { put (via ? slot[k].via : slot[k].src, (float) source); return k; }
        const int to = freeSlot (wts::kOldModSlots); if (to < 0) return -1;
        const int src = via ? whole (slot[k].src) : source, dst = whole (slot[k].dst), by = via ? source : whole (slot[k].via); const float amt = slot[k].amt->convertFrom0to1 (slot[k].amt->getValue());
        for (auto* p : { slot[k].src, slot[k].dst, slot[k].via, slot[k].amt }) put (p, 0.0f);
        put (slot[to].via, (float) by); put (slot[to].amt, amt); put (slot[to].dst, (float) dst); put (slot[to].src, (float) src); if (last[dst] == k) last[dst] = to; return to;
    }
    String moved (int to) const { return to < 0 ? u8 ("Neue Quellen passen nur auf die Pl\xc3\xa4tze 17 bis 24, und die sind alle belegt") : u8 ("Steht jetzt auf Platz ") + String (to + 1) + u8 (": Neue Quellen haben die Pl\xc3\xa4tze 17 bis 24"); }
    int connect (int source, int target)                               // returns the connection that carries it, -1 = all in use
    {
        int k = -1;
        for (int i = 0; i < wts::kNumModSlots && k < 0; ++i) if (whole (slot[i].src) == source && whole (slot[i].dst) == target) k = i;
        if (k < 0)
        {
            k = freeSlot (source >= wts::kOldModSources ? wts::kOldModSlots : 0); if (k < 0) return -1;
            put (slot[k].via, 0.0f); put (slot[k].amt, 0.3f); put (slot[k].src, (float) source); put (slot[k].dst, (float) target);
        }
        last[target] = k; return k;
    }
    String describe (int k) const { const float a = slot[k].amt->convertFrom0to1 (slot[k].amt->getValue()); return sourceName (whole (slot[k].src)) + "  " + (a >= 0.0f ? "+" : "") + String (a, 2) + "   (Verbindung " + String (k + 1) + ")"; }
    void say (const String& t, Point<int> at) { said = t; saidAt = at; saidFor = 100; }
    void flash (Rectangle<int> r) { flashRect = r; flashTicks = 30; }
    void alert (const String& msg) { if (onAlert) onAlert (msg); }

    WTSynthProcessor& proc; Slot slot[wts::kNumModSlots]; int last[wts::kAllModTargets];
    float lo[wts::kAllModTargets] {}, hi[wts::kAllModTargets] {}, now[wts::kAllModTargets] {};
    std::uint64_t feeds[wts::kAllModTargets] {}; int wires[wts::kAllModTargets] {}, used[wts::kNumModSources] {};      // per target: its sources and connections; per source: connections
    int hotSource = 0; Component::SafePointer<Component> hovered;      // the chip / the moved control under the mouse
    int dragged = 0; Point<int> dragFrom, dragAt;                      // source on its way to a control, in the coordinates of the page
    String said; Point<int> saidAt; int saidFor = 0;
    Rectangle<int> flashRect; int flashTicks = 0; std::function<void (const String&)> onAlert;
};
} // namespace
