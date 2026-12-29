#include "PluginEditor.h"
#include "Formula.h"
#include "Shaper.h"
#include "FactoryPresets.h"
#include "BinaryData.h"
#include "Wavetable.h"
#include "SvfFilter.h"
#include "ExtFilter.h"
#include "Filter2.h"
#include "ValueEntry.h"
#include "PresetFinder.h"
#include "HostFocus.h"
#include <cmath>

namespace
{
using namespace juce;

// ---------------------------------------------------------------- assets
struct Assets
{
    Image bg   = ImageCache::getFromMemory (BinaryData::bg2x_jpg, BinaryData::bg2x_jpgSize);
    Image grain = ImageCache::getFromMemory (BinaryData::grain2x_png, BinaryData::grain2x_pngSize);
    Image knob = ImageCache::getFromMemory (BinaryData::knob2x_png, BinaryData::knob2x_pngSize);
    Image pebble = ImageCache::getFromMemory (BinaryData::pebble2x_png, BinaryData::pebble2x_pngSize);
    Image trackL = ImageCache::getFromMemory (BinaryData::track_l2x_png, BinaryData::track_l2x_pngSize);
    Image trackS = ImageCache::getFromMemory (BinaryData::track_s2x_png, BinaryData::track_s2x_pngSize);
    Image bud    = ImageCache::getFromMemory (BinaryData::bud2x_png, BinaryData::bud2x_pngSize);
    Image flower = ImageCache::getFromMemory (BinaryData::flower2x_png, BinaryData::flower2x_pngSize);
    Image bird[3] { ImageCache::getFromMemory (BinaryData::bird0_png, BinaryData::bird0_pngSize), ImageCache::getFromMemory (BinaryData::bird1_png, BinaryData::bird1_pngSize),
                    ImageCache::getFromMemory (BinaryData::bird2_png, BinaryData::bird2_pngSize) };
    Image play = ImageCache::getFromMemory (BinaryData::play_png, BinaryData::play_pngSize);
    Image stop = ImageCache::getFromMemory (BinaryData::stop_png, BinaryData::stop_pngSize);
    Typeface::Ptr hand = Typeface::createSystemTypefaceFor (BinaryData::PatrickHandRegular_ttf, BinaryData::PatrickHandRegular_ttfSize);

    // How bright the landscape is behind a place of the page (960 x 600), 0..1 linear; measured once on a coarse grid
    static constexpr int kCell = 10, kGridW = 96, kGridH = 60;
    std::vector<float> light = [this]
    {
        std::vector<float> v ((size_t) (kGridW * kGridH), 0.1f); if (! bg.isValid()) return v;
        const Image::BitmapData px (bg, Image::BitmapData::readOnly); const int w = bg.getWidth(), h = bg.getHeight();
        for (int y = 0; y < kGridH; ++y) for (int x = 0; x < kGridW; ++x)
        {
            float sum = 0.0f; constexpr int n = 5;
            for (int i = 0; i < n * n; ++i) { const auto c = px.getPixelColour (jmin (w - 1, (int) (((float) x + ((float) (i % n) + 0.5f) / n) * (float) w / kGridW)), jmin (h - 1, (int) (((float) y + ((float) (i / n) + 0.5f) / n) * (float) h / kGridH))); sum += linearLight (c); }
            v[(size_t) (y * kGridW + x)] = sum / (float) (n * n);
        }
        return v;
    }();
    static float linearLight (Colour c)
    {
        auto lin = [] (float u) { return u <= 0.04045f ? u / 12.92f : std::pow ((u + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * lin (c.getFloatRed()) + 0.7152f * lin (c.getFloatGreen()) + 0.0722f * lin (c.getFloatBlue());
    }
    float lightBehind (Rectangle<int> r) const
    {
        const int x0 = jlimit (0, kGridW - 1, r.getX() / kCell), x1 = jlimit (x0, kGridW - 1, (r.getRight() - 1) / kCell), y0 = jlimit (0, kGridH - 1, r.getY() / kCell), y1 = jlimit (y0, kGridH - 1, (r.getBottom() - 1) / kCell);
        float sum = 0.0f; for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) sum += light[(size_t) (y * kGridW + x)];
        return sum / (float) ((x1 - x0 + 1) * (y1 - y0 + 1));
    }
};

Font handFont (const Assets& a, float h) { return FontOptions (a.hand).withHeight (h); }
String u8 (const char* s) { return String (CharPointer_UTF8 (s)); }

const Colour kPaper = Colour (0xfff6f0e2), kAmber = Colour (0xfff3c97a), kInk = Colour (0xff17231c);

// Text on the landscape: paper or ink, whichever stands out more, over a breath of the other colour where that alone is under 5 : 1
String shortValue (const RangedAudioParameter& p)         // whole numbers from 100 on, fewer digits the larger the value; words stay as they are
{
    const auto t = p.getCurrentValueAsText(); if (t.isEmpty() || ! t.containsOnly ("-0123456789.")) return t.substring (0, 7);
    if (! t.containsChar ('.')) return t;
    const double v = t.getDoubleValue(), a = std::abs (v); return a >= 99.95 ? String (roundToInt (v)) : String (v, a >= 9.995 ? 1 : a >= 0.0995 || a == 0.0 ? 2 : 3);
}
struct Reading { Colour text, wash; };
Reading readingAt (const Assets& a, Rectangle<int> r)
{
    static const float paper = Assets::linearLight (kPaper) + 0.05f, ink = Assets::linearLight (kInk) + 0.05f;
    const float bg = a.lightBehind (r) + 0.05f; const bool dark = bg / ink > paper / bg; const float have = dark ? bg / ink : paper / bg;
    return { dark ? kInk : kPaper, (dark ? kPaper : kInk).withAlpha (have >= 5.0f ? 0.0f : jmin (0.5f, 0.14f * (5.0f - have) + 0.08f)) };
}
void washBehind (Graphics& g, const Reading& c, Rectangle<float> r) { if (c.wash.getAlpha() > 0) { g.setColour (c.wash); g.fillRoundedRectangle (r, 6.0f); } }
void pageText (Graphics& g, const Assets& a, const String& t, Rectangle<int> r, float h, Colour c, Justification j, bool dots)
{
    const auto f = handFont (a, h); g.setFont (f);
    if (c != kInk && c != kPaper) { g.setColour (c); g.drawText (t, r, j, dots); return; }
    const float w = jmin ((float) r.getWidth(), GlyphArrangement::getStringWidth (f, t)); if (w < 1.0f) return;
    const auto box = j.appliedToRectangle (Rectangle<float> (w, jmin (h, (float) r.getHeight())), r.toFloat()); const auto q = readingAt (a, box.getSmallestIntegerContainer());
    washBehind (g, q, box.expanded (4.0f, 0.0f)); g.setColour (q.text); g.drawText (t, r, j, dots);
}
void pageNote (Graphics& g, const Assets& a, const String& t, Rectangle<int> r, float h, int lines)      // a longer hint, one patch behind all its lines
{
    const auto f = handFont (a, h); const float w = GlyphArrangement::getStringWidth (f, t); const int need = jlimit (1, lines, (int) std::ceil (w * 1.04f / (float) r.getWidth()));
    const auto box = r.withHeight (jmin (r.getHeight(), (int) std::ceil (h * 1.12f) * need + 4)).withWidth (need > 1 ? r.getWidth() : jmin (r.getWidth(), (int) w + 6)); const Reading q { kPaper, kInk.withAlpha (0.45f) };
    washBehind (g, q, box.toFloat().expanded (6.0f, 2.0f)); g.setFont (f); g.setColour (q.text); g.drawFittedText (t, r, Justification::topLeft, lines, 0.95f);
}

// ---------------------------------------------------------------- repaint only what has changed
// The timer asks every visible widget to look(): it compares what it would draw now with what it drew last, and repaints only that place.
struct Live { virtual ~Live() = default; virtual void look() = 0; };

// The values one picture is drawn from. due(): they differ from the last repaint. painted(): what paint() really found; if a value moved between the timer and paint(),
// the next look() repaints once more, so a picture can never stay behind, even when the value has gone back by then.
template <typename T> struct Drawn
{
    T last {}; bool sure = false;
    bool due (const T& now) { if (sure && now == last) return false; last = now; sure = true; return true; }
    void painted (const T& now) { if (! (now == last)) sure = false; }
};

// Everything a page writes goes through a pen: with a Graphics it draws, without one it only lists. So the list the timer compares cannot miss a value that is drawn.
struct Written
{
    String t; Rectangle<int> r; float h = 0.0f; Colour c; int just = 0, lines = 0;
    bool operator== (const Written& o) const { return r == o.r && h == o.h && c == o.c && just == o.just && lines == o.lines && t == o.t; }
    Rectangle<int> reach() const { return r.expanded (8); }                // the wash behind a text goes up to 6 px over its place
};
struct Pen
{
    Graphics* g; const Assets& a; std::vector<Written> list;
    void text (const String& t, Rectangle<int> r, float h, Colour c, Justification j, bool dots) { list.push_back ({ t, r, h, c, j.getFlags(), 0 }); if (g != nullptr && g->clipRegionIntersects (r.expanded (8))) pageText (*g, a, t, r, h, c, j, dots); }
    void note (const String& t, Rectangle<int> r, float h, int lines) { list.push_back ({ t, r, h, {}, 0, lines }); if (g != nullptr && g->clipRegionIntersects (r.expanded (8))) pageNote (*g, a, t, r, h, lines); }
    void plain (const String& t, Rectangle<int> r, float h, Colour c, Justification j) { list.push_back ({ t, r, h, c, j.getFlags(), -1 }); if (g != nullptr && g->clipRegionIntersects (r.expanded (8))) { g->setColour (c); g->setFont (handFont (a, h)); g->drawText (t, r, j); } }
    void box (Rectangle<int> r, Colour c, float round) { list.push_back ({ {}, r, round, c, 0, -2 }); if (g != nullptr && g->clipRegionIntersects (r.expanded (2))) { g->setColour (c); g->fillRoundedRectangle (r.toFloat(), round); } }
};
struct PageList                                                             // what a page has written, and the repaint of the places that changed
{
    std::vector<Written> last; bool sure = false;
    void look (Component& page, std::vector<Written>&& now)
    {
        if (! sure || now.size() != last.size()) page.repaint();
        else for (size_t i = 0; i < now.size(); ++i) if (! (now[i] == last[i])) { page.repaint (last[i].reach()); page.repaint (now[i].reach()); }
        last = std::move (now); sure = true;
    }
    void painted (const std::vector<Written>& now)
    {
        if (now.size() != last.size()) { sure = false; return; }
        for (size_t i = 0; i < now.size(); ++i) if (! (now[i] == last[i])) { last[i].r = last[i].r.getUnion (now[i].r); last[i].h = -1.0f; }      // no text is written that small: the next look() finds a difference here
    }
};

// ---------------------------------------------------------------- pencil line
float smoothNoise (float x, float seed)
{
    return 0.5f * std::sin (x * 1.7f + seed * 12.9898f) + 0.3f * std::sin (x * 3.1f + seed * 78.233f) + 0.2f * std::sin (x * 5.3f + seed * 37.719f);
}

// Three slightly offset, wobbling passes with different weight/opacity: reads as a soft pencil line.
void pencilLine (Graphics& g, const std::vector<Point<float>>& pts, Colour c, float width, float seed)
{
    if (pts.size() < 2) return;
    for (int pass = 0; pass < 3; ++pass)
    {
        Path p;
        for (size_t i = 0; i < pts.size(); ++i)
        {
            const float t = (float) i * 0.35f + (float) pass * 3.1f;
            const Point<float> q (pts[i].x + smoothNoise (t, seed) * 0.9f, pts[i].y + smoothNoise (t + 7.0f, seed + 1.0f) * 0.9f);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        g.setColour (c.withAlpha (pass == 0 ? 0.9f : 0.32f));
        g.strokePath (p, PathStrokeType (width * (pass == 0 ? 1.0f : 0.6f), PathStrokeType::curved, PathStrokeType::rounded));
    }
}

// ---------------------------------------------------------------- widgets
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
        for (auto& sl : slot)
        {
            const int s = whole (sl.src), d = whole (sl.dst); const float amt = sl.amt->convertFrom0to1 (sl.amt->getValue());
            if (s <= 0 || d <= 0 || std::abs (amt) < 0.0005f) continue;
            float a, b; range (s, a, b); if (whole (sl.via) > 0) { a = jmin (0.0f, a); b = jmax (0.0f, b); }
            lo[d] += jmin (a * amt, b * amt); hi[d] += jmax (a * amt, b * amt);
        }
        if (saidFor > 0) --saidFor;
        if (flashTicks > 0) --flashTicks;
    }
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
    int dragged = 0; Point<int> dragFrom, dragAt;                      // source on its way to a control, in the coordinates of the page
    String said; Point<int> saidAt; int saidFor = 0;
    Rectangle<int> flashRect; int flashTicks = 0; std::function<void (const String&)> onAlert;
};

struct StatusBar;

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
    std::function<void (ParamWidget&)> typeIn, openMenu; StatusBar* statusBar = nullptr; bool entered = false, percent = false, rightDown = false, rightDragged = false; float wheelAt = 0.0f, wheelLeft = -1.0f;      // percent: this place writes the value in percent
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
    struct Way { bool on = false; float a = 0.0f, b = 0.0f, at = 0.0f; bool operator== (const Way&) const = default; };
    Way movement() const { Way w; w.on = isMoved(); if (w.on) moveNorms (w.a, w.b, w.at); return w; }
    void look() override {}                                            // switches and lists do not show the movement
    template <typename Dot> void lookMoved (Dot dot)                   // dot: the place of the small circle for a value; while only that moves, only its two places are drawn again
    {
        const Way was = way.last, now = movement(); const bool only = way.sure && was.on && now.on && was.a == now.a && was.b == now.b && getAlpha() >= 1.0f;      // a faded control is drawn whole: the edge of a part of it would be rounded differently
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
        if (auto* w = dynamic_cast<ParamWidget*> (hovered.getComponent()); w != nullptr && w->isShowing())
        {
            const String name = w->target != nullptr ? u8 (w->target->name) : w->param.getName (48);
            String val;
            if (dynamic_cast<AudioParameterChoice*> (&w->param) != nullptr || dynamic_cast<AudioParameterBool*> (&w->param) != nullptr)
                val = w->param.getCurrentValueAsText();
            else
                val = wts::entry::shown (w->param, w->percent).text;
            const String hint = w->isContinuousControl()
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

inline void ParamWidget::mouseEnter (const MouseEvent&) { if (statusBar != nullptr) statusBar->hover (this); }
inline void ParamWidget::mouseExit (const MouseEvent&) { if (statusBar != nullptr) statusBar->unhover (this); }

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
        g.setColour (kInk.withAlpha (0.55f)); { Path p; p.startNewSubPath (arc[0]); for (auto& q : arc) p.lineTo (q); g.strokePath (p, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded)); }
        pencilLine (g, arc, kAmber, 3.2f, 6.0f);
        const float w = turn (mv.at); g.setColour (kPaper); g.fillEllipse (cx + r * std::sin (w) - 4.0f, cy - r * std::cos (w) - 4.0f, 8.0f, 8.0f); g.setColour (kInk); g.drawEllipse (cx + r * std::sin (w) - 4.0f, cy - r * std::cos (w) - 4.0f, 8.0f, 8.0f, 1.0f);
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

struct PebbleSlider final : ParamWidget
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
            g.setColour (kInk.withAlpha (0.55f)); g.fillRoundedRectangle (x0 - 1.5f, cy - 4.0f, x1 - x0 + 3.0f, 8.0f, 4.0f);
            pencilLine (g, { { x0, cy }, { (x0 + x1) * 0.5f, cy }, { x1, cy } }, kAmber, 4.0f, 6.0f);
        }
        g.setOpacity (1.0f); g.drawImage (assets.pebble, Rectangle<float> (xFor (norm) - d * 0.5f, ((float) getHeight() - d) * 0.5f, d, d), RectanglePlacement::stretchToFit);
        if (mv) { g.setColour (kPaper); g.fillEllipse (xFor (at) - 3.5f, cy - 3.5f, 7.0f, 7.0f); g.setColour (kInk); g.drawEllipse (xFor (at) - 3.5f, cy - 3.5f, 7.0f, 7.0f, 1.0f); }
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
    static constexpr int kW = 224, kRowH = 26, kPad = 5;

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
                    const float amt = moveView->slot[k].amt->convertFrom0to1 (moveView->slot[k].amt->getValue());
                    const String txt = moveView->sourceName (src) + " " + (amt >= 0.0f ? "+" : "") + String (amt, 2) + " (Pl. " + String (k + 1) + ")";
                    rows.push_back ({ txt, true, k, 3 });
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
        const int h = 2 * kPad + (int) rows.size() * kRowH;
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
        setVisible (false);
    }

    int rowAt (Point<int> p) const
    {
        if (p.y < kPad) return -1;
        const int r = (p.y - kPad) / kRowH;
        return r >= 0 && r < (int) rows.size() ? r : -1;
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
            const Rectangle<int> rr (kPad, kPad + (int) i * kRowH, getWidth() - 2 * kPad, kRowH);
            if ((int) i == hoverRow)
            {
                g.setColour (kAmber.withAlpha (0.22f));
                g.fillRoundedRectangle (rr.toFloat(), 4.0f);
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
        if (w == nullptr || r < 0) { close(); return; }
        const auto row = rows[(size_t) r];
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
        else if (row.action == 3 && moveView != nullptr && row.slot >= 0 && row.slot < wts::kNumModSlots)
        {
            for (auto* prm : { moveView->slot[row.slot].src, moveView->slot[row.slot].dst, moveView->slot[row.slot].via, moveView->slot[row.slot].amt })
                MoveView::put (prm, 0.0f);
            proc.commitEdit (false);
            moveView->update();
            rebuildRows (*w);
            if (rows.size() <= 2) close();
            else
            {
                const int h = 2 * kPad + (int) rows.size() * kRowH;
                setSize (kW, h);
                repaint();
            }
        }
    }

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
struct FilterDisplay final : Display
{
    FilterDisplay (WTSynthProcessor& p, const Assets& a, int which = 0, bool onPaper = false) : Display (p.apvts, a), proc (p), slot (which), paper (onPaper), line (onPaper ? kInk : kPaper) {}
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
        if (slot == 1) return { fc, res, v ("f2_type"), v ("f2_ext"), var, 0.0f, 0.0f, 0.0f, y, set };
        return { fc, res, v ("filter_mode"), v ("f1_ext"), var, v ("svf_res_comp"), v ("f2_type"), v ("f2_ext"), y, set };
    }
    float X (double part) const { return 14.0f + ((float) getWidth() - 28.0f) * (float) part; }
    float Y (double db) const { return (float) getHeight() - 16.0f - (float) ((jlimit (-42.0, 26.0, db) + 42.0) / 68.0) * ((float) getHeight() - 34.0f); }
    void note (Graphics& g, const String& text, Justification place) const { g.setColour (paper ? kInk : kAmber); g.setFont (handFont (assets, 15.0f)); g.drawText (text, getLocalBounds().reduced (12, 8), place, false); }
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
                wts::ext::Coefs c; wts::ext::make (c, kind, std::log2 (fc), now[1], now[4], kKey, kSr, now[8], &wts::ext::formSet (roundToInt (now[9]))); String extra;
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
                else { zero (Y (0.0)); over ([&] (double f) { return 20.0 * std::log10 (std::abs (wts::ext::answer (kind, c, f, kSr)) + 1.0e-9); }); if (kind != wts::fkVowel && kind != wts::fkForm && kind != wts::fkTint) corner(); }
                static const char* const var[wts::kNumFilterKinds] { "", "Breite", "Breite", "S\xc3\xa4ttigung", "S\xc3\xa4ttigung", "S\xc3\xa4ttigung", "Tief, Kerbe, Hoch", "Stimmung", "Stimmung", "Stufen", "a e i o u", "Antrieb", "Stufen", "Zittern", "frei / Taste", "Antrieb", "Antrieb", "X", "Tiefpass, nichts, Hochpass", "Antrieb", "Stimmung" };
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

// Credits (About): click anywhere to close. Full texts: THIRD_PARTY_NOTICES.txt in the repository.
struct AboutPanel final : Component
{
    explicit AboutPanel (const Assets& as) : assets (as) { setVisible (false); }
    void paint (Graphics& g) override
    {
        g.setColour (Colour (0xe6101a14)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 14.0f);
        g.setColour (kPaper.withAlpha (0.8f)); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 14.0f, 1.5f);
        auto r = getLocalBounds().reduced (30, 22);
        g.setColour (kPaper); g.setFont (handFont (assets, 34.0f));
        g.drawText (JucePlugin_Name "  " JucePlugin_VersionString, r.removeFromTop (44), Justification::centredLeft);
        g.setFont (handFont (assets, 17.0f));
        const char* lines[] = {
            "Eigener Code: Oszillator, Filter, Effekte, Hall, Arpeggiator, Melodie-Generator, Oberfl\xc3\xa4" "che. Kein fremder Quelltext \xc3\xbc" "bernommen.",
            "",
            "JUCE 9 (c) Raw Material Software Limited: Framework, JUCE-Lizenz.  juce.com",
            "VST3 SDK (c) 2025 Steinberg Media Technologies GmbH, MIT-Lizenz (in JUCE enthalten).",
            "VST is a trademark of Steinberg Media Technologies GmbH.",
            "Schrift Patrick Hand (c) 2010-2012 Patrick Wagesreiter, SIL Open Font License 1.1.",
            "",
            "Werkkl\xc3\xa4nge, bearbeitet: in Spektralmodelle umgerechnet.",
            "Ch\xc3\xb6re: VocalSet (Wilkins, Seetharaman, Wahl, Pardo 2018) und epic-choir (thepok), CC BY 4.0.  creativecommons.org/licenses/by/4.0",
            "E-Pianos (Pianet T, Wurlitzer): Greg Sullivan, CC BY 3.0.  creativecommons.org/licenses/by/3.0",
            "\xc3\x9c" "brige Kl\xc3\xa4nge CC0, Dank an Versilian Studios, Karoryfer Samples, D. Smolken und sfzinstruments. Liste: docs/Klangquellen.md",
            "",
            "Regler: Umschalt + Ziehen oder Mausrad = fein, Strg + Klick = Wert eintippen, Doppelklick = Grundwert.",
            "Volltexte und Quellen: THIRD_PARTY_NOTICES.txt (im Projekt).",
            "",
            "Zum Schlie\xc3\x9f" "en irgendwo klicken." };
        for (auto* l : lines) g.drawText (String::fromUTF8 (l), r.removeFromTop (l[0] == 0 ? 12 : 26), Justification::centredLeft, true);
    }
    void mouseDown (const MouseEvent&) override { setVisible (false); }
    const Assets& assets;
};

struct InfoButton final : Component
{
    explicit InfoButton (const Assets& as, std::function<void()> cb) : assets (as), onClick (std::move (cb)) {}
    void paint (Graphics& g) override
    {
        g.setColour (kPaper.withAlpha (0.85f)); g.setFont (handFont (assets, 18.0f));
        g.drawText ("Info", getLocalBounds(), Justification::centred, false);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 6.0f, 1.2f);
    }
    void mouseDown (const MouseEvent&) override { onClick(); }
    const Assets& assets; std::function<void()> onClick;
};

// ---------------------------------------------------------------- melody page (whole editor surface, switched with the synth page)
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

// Drag this onto a piano roll / playlist: the melody that plays now leaves the plugin as a .mid file (external drag and drop; behaviour in FL unheard).
struct MidiDragButton final : Component
{
    MidiDragButton (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as) {}
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (3.0f);
        std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() };
        pencilLine (g, box, kPaper, 1.4f, 7.0f);
        g.setFont (handFont (assets, 20.0f)); g.setColour (kPaper);
        g.drawText (failed ? u8 ("MIDI: Fehler") : u8 ("MIDI ziehen \xe2\x86\x97"), getLocalBounds().reduced (6, 0), Justification::centred, true);
    }
    void mouseDown (const MouseEvent&) override { dragged = false; if (failed) repaint(); failed = false; }
    void mouseDrag (const MouseEvent& e) override
    {
        if (dragged || e.getDistanceFromDragStart() < 8) return;
        dragged = true;
        const auto f = proc.writeMidiExport();
        failed = ! f.existsAsFile();
        if (! failed) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
        repaint();
    }
    WTSynthProcessor& proc; const Assets& assets; bool dragged = false, failed = false;
};

// ---------------------------------------------------------------- places for melodies: a row on the melody page
struct MelodyPlacesRow final : Component, Live
{
    MelodyPlacesRow (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as) {}
    struct State { int want = 0, plays = 0, filled = 0; bool operator== (const State&) const = default; };
    State now() const { State s; s.want = roundToInt (proc.apvts.getRawParameterValue ("gen_mem")->load()); s.plays = proc.uiMelodyPlace.load(); for (int k = 0; k < 8; ++k) if (proc.playState().melodies[(size_t) k]) s.filled |= 1 << k; return s; }
    void look() override { if (seen.due (now())) repaint(); }
    static Rectangle<int> cell (int k) { return { 112 + k * 40, 0, 37, 34 }; }
    void paint (Graphics& g) override
    {
        const auto s = now(); seen.painted (s); g.setColour (kInk.withAlpha (0.55f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f); g.setFont (handFont (assets, 18.0f)); g.setColour (kPaper); g.drawText (u8 ("Melodie-Pl\xc3\xa4tze"), 8, 0, 102, 34, Justification::centredLeft);
        for (int k = 0; k < 8; ++k)
        {
            const auto r = cell (k).toFloat().reduced (3.0f); const bool full = (s.filled >> k & 1) != 0, on = s.want == k + 1 && full; if (on) { g.setColour (kAmber.withAlpha (s.plays == k + 1 ? 0.95f : 0.6f)); g.fillRoundedRectangle (r, 4.0f); }
            pencilLine (g, { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() }, kPaper.withAlpha (full ? 1.0f : 0.45f), 1.3f, (float) k); g.setColour (on ? kInk : kPaper.withAlpha (full ? 1.0f : 0.55f)); g.drawText (full ? String (k + 1) : "+", r, Justification::centred);
        }
        const bool on = s.want > 0 && s.want <= 8 && (s.filled >> (s.want - 1) & 1) != 0; if (on) { const auto r = back().toFloat().reduced (3.0f); pencilLine (g, { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() }, kPaper, 1.3f, 9.0f); g.setColour (kPaper); g.drawText ("In die Regler", r, Justification::centred); }
        else { g.setColour (kPaper); g.setFont (handFont (assets, 15.0f)); g.drawFittedText (u8 ("+ merkt die Melodie von oben. Klick = spielen, Rechtsklick = leeren."), { 440, 0, getWidth() - 446, 34 }, Justification::centredLeft, 2); }
    }
    static Rectangle<int> back() { return { 440, 0, 118, 34 }; }
    void mouseDown (const MouseEvent& e) override
    {
        const auto s = now(); auto& mem = *proc.apvts.getParameter ("gen_mem"); if (s.want > 0 && back().contains (e.getPosition())) { proc.melodyToKnobs(); look(); return; }
        for (int k = 0; k < 8; ++k) if (cell (k).contains (e.getPosition()))
        {
            const bool full = (s.filled >> k & 1) != 0; if (! full) { if (! e.mods.isRightButtonDown()) proc.changePlay ([&] (WTSynthProcessor::Play& p) { p.melodies[(size_t) k] = proc.shownMelody(); }); }
            else if (e.mods.isRightButtonDown()) { const auto one = proc.beginEdit(); if (s.want == k + 1) MoveView::put (&mem, 0.0f); proc.changePlay ([&] (WTSynthProcessor::Play& p) { p.melodies[(size_t) k].reset(); }); }
            else MoveView::put (&mem, s.want == k + 1 ? 0.0f : (float) (k + 1));
        }
        look();
    }
    WTSynthProcessor& proc; const Assets& assets; Drawn<State> seen;
};

struct MelodyPage final : Component, Live
{
    MelodyPage (WTSynthProcessor& p, const Assets& as, std::function<void()> toSynth) : proc (p), assets (as)
    {
        auto& s = p.apvts;
        auto prm = [&] (const char* id) -> RangedAudioParameter& { return *s.getParameter (id); };
        auto put = [&] (Component* c, Rectangle<int> r) { addAndMakeVisible (c); c->setBounds (r); };
        plot = std::make_unique<MelodyPlot> (p, as); put (plot.get(), { 40, 54, 880, 238 });
        playBtn = std::make_unique<PlayButton> (prm ("gen_on"), as); put (playBtn.get(), { 40, 304, 150, 56 });
        profile = std::make_unique<ProfileButton> (prm ("gen_profile"), as); put (profile.get(), { 206, 312, 190, 40 });
        dice = std::make_unique<DiceButton> ([this] { rollDice(); }); put (dice.get(), { 410, 308, 48, 48 });
        seedA = std::make_unique<SeedBox> (prm ("gen_rs"), as, "Rhythmus"); put (seedA.get(), { 480, 312, 200, 40 });
        seedB = std::make_unique<SeedBox> (prm ("gen_ts"), as, u8 ("T\xc3\xb6ne")); put (seedB.get(), { 696, 312, 200, 40 });
        root = std::make_unique<ProfileButton> (prm ("gen_root"), as); put (root.get(), { 40, 394, 96, 38 });
        scale = std::make_unique<ProfileButton> (prm ("gen_scale"), as); put (scale.get(), { 150, 394, 250, 38 });
        source = std::make_unique<ProfileButton> (prm ("gen_source"), as); put (source.get(), { 420, 394, 150, 38 });
        reading = std::make_unique<ProfileButton> (prm ("gen_reading"), as); put (reading.get(), { 584, 394, 120, 38 });
        offset = std::make_unique<PebbleSlider> (prm ("gen_offset"), as, false); put (offset.get(), { 720, 399, 190, 28 });
        len = std::make_unique<PebbleSlider> (prm ("gen_len"), as, false); put (len.get(), { 40, 470, 250, 28 });
        build = std::make_unique<PebbleSlider> (prm ("gen_build"), as, false); put (build.get(), { 330, 470, 280, 28 });
        autoBud = std::make_unique<BudToggle> (prm ("gen_auto"), as); put (autoBud.get(), { 640, 458, 52, 52 });
        midiBtn = std::make_unique<MidiDragButton> (p, as); put (midiBtn.get(), { 726, 8, 194, 38 });
        viewBtn = std::make_unique<PencilButton> (as, [this] { return u8 (proc.uiView.load() != 0 ? "Als Band zeigen" : "Als Ring zeigen"); },
                                               [this] { proc.uiView.store (1 - proc.uiView.load()); });
        put (viewBtn.get(), { 790, 462, 120, 40 });
        back = std::make_unique<PencilButton> (as, [] { return u8 ("\xe2\x86\x90 Synth"); }, std::move (toSynth), kPaper);
        put (back.get(), { 40, 540, 120, 38 });
        places = std::make_unique<MelodyPlacesRow> (p, as); put (places.get(), { 252, 542, 668, 34 }); places->setComponentID ("melodyPlaces");
        setInterceptsMouseClicks (false, true);
    }
    bool fromPlace() const { const auto s = places->now(); return s.want > 0 && s.want <= 8 && (s.filled >> (s.want - 1) & 1) != 0; }      // a place plays, the knobs wait
    void rollDice()
    {
        auto& s = proc.apvts; if (fromPlace()) proc.melodyToKnobs();      // the die goes on from what is heard
        if (proc.currentGenSettings().source > 0) setIntParam (*s.getParameter ("gen_offset"), (float) rng.nextInt (300));     // number mode: another stretch of the number
        else { setIntParam (*s.getParameter ("gen_rs"), (float) (1 + rng.nextInt (9999))); setIntParam (*s.getParameter ("gen_ts"), (float) (1 + rng.nextInt (9999))); }
    }
    void look() override
    {
        const float a = fromPlace() ? 0.5f : 1.0f; for (Component* w : { (Component*) profile.get(), (Component*) seedA.get(), (Component*) seedB.get(), (Component*) root.get(), (Component*) scale.get(), (Component*) source.get(), (Component*) reading.get(), (Component*) offset.get(), (Component*) len.get() }) if (w->getAlpha() != a) w->setAlpha (a);
        const auto gs = proc.currentGenSettings();
        if (! shownOnce || ! (gs == lastShown)) { shownOnce = true; lastShown = gs; number = String (wts::generatorNumber (gs)); }
        Pen pen { nullptr, assets, {} }; write (pen); list.look (*this, std::move (pen.list));
    }
    void visibilityChanged() override { if (isVisible()) { look(); plot->look(); } }        // the first picture is up to date
    void paint (Graphics& g) override { Pen pen { &g, assets, {} }; write (pen); list.painted (pen.list); }
    void write (Pen& pen) const
    {
        auto text = [&] (const String& t, Rectangle<int> r, float h, Colour c, Justification j = Justification::centredLeft) { pen.text (t, r, h, c, j, false); };
        text ("Melodie", { 36, 4, 300, 50 }, 46.0f, kPaper);
        text (u8 ("Eine Formel macht die Melodie. Start spielt auch ohne FL-Play."), { 300, 14, 420, 26 }, 16.0f, kPaper, Justification::centredRight);
        const auto lab = [&] (const char* t, int x, int y, int w) { text (u8 (t), { x, y, w, 20 }, 15.0f, kInk); };
        lab ("Profil", 206, 292, 190); lab ("Tonart", 40, 374, 96); lab ("Skala", 150, 374, 250); lab ("Zahlenquelle", 420, 374, 150); lab ("Lesart", 584, 374, 120);
        const auto gs = proc.currentGenSettings();
        const bool num = gs.source > 0;
        text (u8 ("Ab Stelle ") + String (gs.offset), { 720, 372, 190, 22 }, 15.0f, num ? kInk : kInk.withAlpha (0.4f));
        text (u8 ("L\xc3\xa4nge: ") + (gs.hold <= 0.0f ? String (u8 ("Profil")) : String (roundToInt (gs.hold * 100.0f)) + " %"), { 40, 446, 250, 22 }, 17.0f, kInk);
        const float b = proc.uiBuild.load();
        text (String (u8 ("Aufbau: ")) + (b >= 0.98f ? "Drop" : b < 0.08f ? "Intro" : String (roundToInt (b * 100.0f)) + " %"), { 330, 446, 280, 22 }, 17.0f, kInk);
        text (u8 ("von selbst"), { 696, 470, 90, 22 }, 16.0f, kInk);
        const auto& pat = proc.displayPatternRef();
        if (pat.valid)
        {
            static const char* nn[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" };
            text (String (u8 ("Gespielt: ")) + nn[pat.root % 12] + " " + String::fromUTF8 (wts::scaleName (pat.scaleIdx)) + ", " + String (pat.len) + " Schritte, " + String (pat.bars) + " Takte", { 40, 512, 560, 22 }, 16.0f, kInk);
        }
        if (num && number.isNotEmpty())
        {
            text (u8 ("Die Melodie-Zahl (") + String (gs.reading == 1 ? "Basis 16" : "Basis 32") + "):", { 40, 528, 300, 20 }, 15.0f, kInk);
            const int digits = number.length();           // up to 200 digits: the beginning, readable
            text (digits > 96 ? number.substring (0, 88) + u8 ("\xe2\x80\xa6  (") + String (digits) + " Stellen)" : number, { 206, 528, 720, 20 }, 15.0f, kInk);
        }
    }
    WTSynthProcessor& proc; const Assets& assets;
    std::unique_ptr<MelodyPlot> plot; std::unique_ptr<PlayButton> playBtn; std::unique_ptr<ProfileButton> profile, root, scale, source, reading;
    std::unique_ptr<DiceButton> dice; std::unique_ptr<SeedBox> seedA, seedB; std::unique_ptr<PebbleSlider> offset, len, build; std::unique_ptr<BudToggle> autoBud;
    std::unique_ptr<PencilButton> viewBtn, back; std::unique_ptr<MidiDragButton> midiBtn; std::unique_ptr<MelodyPlacesRow> places;
    wts::GenSettings lastShown; PageList list; String number; Random rng; bool shownOnce = false;
};

// ---------------------------------------------------------------- sound page: factory presets by category, dice, locks, undo
struct SoundPage final : Component, Live
{
    SoundPage (WTSynthProcessor& p, const Assets& as, std::function<void()> toSynth) : proc (p), assets (as)
    {
        proc.diceLevelInBackground = true;                  // the level measurement after a roll must not freeze the editor
        auto put = [&] (Component* c, Rectangle<int> r) { addAndMakeVisible (c); c->setBounds (r); };
        mutateBtn = std::make_unique<PencilButton> (as, [] { return u8 ("Mutate (kleine Schritte)"); }, [this] { proc.diceMutate(); repaint(); });
        smartBtn = std::make_unique<PencilButton> (as, [] { return u8 ("Smart Dice (neuer Klang)"); }, [this] { proc.diceSmart(); syncCategory(); repaint(); });
        undoBtn = std::make_unique<PencilButton> (as, [this] { return u8 ("Zur\xc3\xbc" "ck (") + String (proc.diceUndoDepth()) + ")"; }, [this] { proc.diceUndo(); repaint(); });
        targetBtn = std::make_unique<PencilButton> (as, [this] { return String (u8 ("Ziel: ")) + (proc.diceTarget() == 0 ? String ("Auto") : String (wts::dice::kClsNames[proc.diceTarget() - 1])); },
                                                    [this] { proc.setDiceTarget ((proc.diceTarget() + 1) % (wts::dice::kNumCls + 1)); repaint(); });
        put (mutateBtn.get(), { 40, 352, 250, 44 }); put (smartBtn.get(), { 305, 352, 250, 44 }); put (undoBtn.get(), { 570, 352, 160, 44 }); put (targetBtn.get(), { 745, 352, 175, 44 });
        static const char* lockNames[5] = { "Sub/Mono", "H\xc3\xbcllkurven", "FX/Echo", "Sequenzer", "Arpeggiator" };
        for (int i = 0; i < 5; ++i)
        {
            locks[i] = std::make_unique<PencilButton> (as, [this, i] { return String (u8 (lockNames[i])) + (proc.diceLocks() & (1 << i) ? ": gesperrt" : ": frei"); },
                                                       [this, i] { proc.setDiceLocks (proc.diceLocks() ^ (1 << i)); repaint(); });
            put (locks[i].get(), { 40 + i * 178, 452, 172, 40 });
        }
        back = std::make_unique<PencilButton> (as, [] { return u8 ("\xe2\x86\x90 Synth"); }, std::move (toSynth), kPaper);
        put (back.get(), { 40, 540, 120, 38 });
        put (&search, { 232, 14, 250, 32 }); search.setFont (handFont (as, 20.0f)); search.setTextToShowWhenEmpty ("Suchen", kPaper.withAlpha (0.6f)); search.setSelectAllWhenFocused (true); search.setComponentID ("presetSearch");
        search.setColour (TextEditor::backgroundColourId, kInk.withAlpha (0.5f)); search.setColour (TextEditor::textColourId, kPaper); search.setColour (TextEditor::outlineColourId, kPaper.withAlpha (0.6f)); search.setColour (TextEditor::focusedOutlineColourId, kAmber); search.setColour (CaretComponent::caretColourId, kAmber);
        search.onTextChange = [this] { page = 0; repaint(); };
        addMouseListener (&clickAway, true);                // a click anywhere else on this page gives the keyboard back to the host
        search.onReturnKey = [this] { leaveSearch(); }; search.onEscapeKey = [this] { search.setText ({}, false); page = 0; repaint(); leaveSearch(); };
        favBtn = std::make_unique<PencilButton> (as, [this] { return String (favouritesOnly ? "* Lieblinge" : "Lieblinge"); }, [this] { favouritesOnly = ! favouritesOnly; favourites = wts::finder::Favourites::read(); page = 0; repaint(); }, kPaper);
        put (favBtn.get(), { 492, 10, 140, 40 }); favBtn->setComponentID ("presetFavourites");
        favourites = wts::finder::Favourites::read();
        setInterceptsMouseClicks (true, true);
    }
    ~SoundPage() override { removeMouseListener (&clickAway); }
    void leaveSearch() { search.leave(); }
    struct ClickAway final : MouseListener
    {
        explicit ClickAway (SoundPage& o) : page (o) {}
        void mouseDown (const MouseEvent& e) override { if (e.eventComponent != &page.search && ! page.search.isParentOf (e.eventComponent) && page.search.hasKeyboardFocus (true)) page.leaveSearch(); }
        SoundPage& page;
    } clickAway { *this };
    void visibilityChanged() override { if (! isVisible()) leaveSearch(); }
    static constexpr int kCols = 4, kRows = 5, kPerPage = kCols * kRows;
    bool searching() const { return search.getText().trim().isNotEmpty() || favouritesOnly; }
    // shows the current program: its category and the page it stands on
    void syncCategory()
    {
        favourites = wts::finder::Favourites::read(); const int c = proc.programCategory (proc.getCurrentProgram()); if (c < 0) return;
        cat = c; if (searching()) return;
        const auto v = programsOf (c); const auto it = std::find (v.begin(), v.end(), proc.getCurrentProgram()); page = it == v.end() ? 0 : (int) (it - v.begin()) / kPerPage;
    }
    std::vector<int> programsOf (int c) const
    {
        std::vector<int> v;
        for (int i = 0; i < proc.getNumPrograms(); ++i) if (proc.programCategory (i) == c) v.push_back (i);
        return v;
    }
    // what the grid lists: one category, or everything that matches the search word and the favourites switch, the archive at the end
    std::vector<int> listed() const
    {
        if (! searching()) return programsOf (cat);
        return wts::finder::search (proc.getNumPrograms(), [this] (int i) { return proc.getProgramName (i); }, [this] (int i) { return proc.programCategory (i); }, [] (int c) { return u8 (wts::kPresetCategories[c]); }, search.getText(), favouritesOnly, favourites, wts::kArchiveCategory);
    }
    static int pagesOf (size_t n) { return jmax (1, ((int) n + kPerPage - 1) / kPerPage); }
    Rectangle<int> tabRect (int i) const { return { 36 + i * 893 / wts::kNumPresetCategories, 62, jmin (44, 893 / wts::kNumPresetCategories), 34 }; }
    // always 4 x 5 tiles of one size, more programs go on further pages
    static Rectangle<int> cellRect (int k) { return { 40 + (k % kCols) * 222, 104 + (k / kCols) * 38, 216, 34 }; }
    static Rectangle<int> pagerRect() { return { 620, 294, 300, 24 }; }
    void mouseDown (const MouseEvent& e) override
    {
        for (int i = 0; i < wts::kNumPresetCategories; ++i) if (tabRect (i).contains (e.getPosition())) { cat = i; page = 0; favouritesOnly = false; search.setText ({}, false); repaint(); return; }
        const auto v = listed(); const int pages = pagesOf (v.size()); page = jlimit (0, pages - 1, page);
        if (pages > 1 && pagerRect().contains (e.getPosition())) { page = (page + 1) % pages; repaint(); return; }
        for (int k = 0; k < kPerPage && page * kPerPage + k < (int) v.size(); ++k)
        {
            const auto r = cellRect (k); if (! r.contains (e.getPosition())) continue;
            const int i = v[(size_t) (page * kPerPage + k)];
            if (e.x < r.getX() + 28) { wts::finder::Favourites::set (i, proc.getProgramName (i), favourites.count (i) == 0); favourites = wts::finder::Favourites::read(); }
            else proc.chooseProgram (i);
            repaint(); return;
        }
    }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        const int pages = pagesOf (listed().size()), p = jlimit (0, pages - 1, page + (w.deltaY < 0 ? 1 : -1));
        if (p != page && Time::getMillisecondCounter() - lastTurn > 150) { page = p; lastTurn = Time::getMillisecondCounter(); repaint(); }
    }
    std::tuple<int, int, int, bool, String, int> state() const { return { proc.getCurrentProgram(), cat, page, favouritesOnly, search.getText(), (int) favourites.size() }; }      // all that paint() reads: names and categories of the programs are fixed, the buttons look after themselves
    void look() override { if (shown.due (state())) repaint(); }
    void paint (Graphics& g) override
    {
        shown.painted (state());
        auto text = [&] (const String& t, Rectangle<int> r, float h, Colour c, Justification j = Justification::centredLeft)
        { pageText (g, assets, t, r, h, c, j, true); };
        text (u8 ("Kl\xc3\xa4nge"), { 36, 4, 300, 50 }, 46.0f, kPaper);
        text (proc.getProgramName (proc.getCurrentProgram()), { 640, 14, 280, 30 }, 22.0f, kPaper, Justification::centredRight);
        for (int i = 0; i < wts::kNumPresetCategories; ++i)
        {
            const auto r = tabRect (i).toFloat().reduced (2.0f);
            if (i == cat && ! searching()) { g.setColour (kPaper.withAlpha (0.22f)); g.fillRoundedRectangle (r, 4.0f); }
            std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() };
            pencilLine (g, box, kPaper, 1.3f, 3.0f + (float) i);
            g.setFont (handFont (assets, 14.0f)); g.setColour (kPaper); g.drawFittedText (String (wts::kPresetCategories[i]), tabRect (i).reduced (2, 0), Justification::centred, 1, 0.6f);
        }
        const auto v = listed(); const int pages = pagesOf (v.size()), at = jlimit (0, pages - 1, page);
        for (int k = 0; k < kPerPage && at * kPerPage + k < (int) v.size(); ++k)
        {
            const int i = v[(size_t) (at * kPerPage + k)]; const auto r = cellRect (k);
            if (i == proc.getCurrentProgram()) { g.setColour (kPaper.withAlpha (0.26f)); g.fillRoundedRectangle (r.toFloat().reduced (1.0f), 4.0f); }
            const bool fav = favourites.count (i) != 0, old = searching() && proc.programCategory (i) == wts::kArchiveCategory;
            Path star; star.addStar (Point<float> ((float) r.getX() + 14.0f, (float) r.getCentreY()), 5, 3.6f, 8.0f); g.setColour (fav ? kAmber : kPaper.withAlpha (0.45f)); if (fav) g.fillPath (star); else g.strokePath (star, PathStrokeType (1.0f));
            text (proc.getProgramName (i), r.withTrimmedLeft (28).withTrimmedRight (old ? 52 : 4), 19.0f, old ? kPaper.withAlpha (0.65f) : kPaper);
            if (old) text ("Archiv", r.withTrimmedLeft (r.getWidth() - 52), 15.0f, kAmber, Justification::centred);
        }
        if (v.empty()) text (favouritesOnly && search.getText().trim().isEmpty() ? u8 ("Noch keine Lieblinge: Stern vor einem Preset anklicken.") : u8 ("Nichts gefunden."), { 40, 150, 888, 40 }, 22.0f, kPaper, Justification::centred);
        if (pages > 1) text ("Seite " + String (at + 1) + " von " + String (pages) + u8 ("  (Mausrad oder klicken)"), pagerRect(), 17.0f, kPaper, Justification::centredRight);
        text (u8 ("W\xc3\xbcrfel (ver\xc3\xa4ndert nur Klangregler, nie die Melodie; der Begrenzer bleibt an)"), { 40, 318, 880, 28 }, 21.0f, kInk);
        text (u8 ("Sperren: gesperrte Gruppen bleiben beim W\xc3\xbcrfeln unver\xc3\xa4ndert"), { 40, 424, 880, 24 }, 19.0f, kInk);
        text (u8 ("Mutate: kleine Schritte (Klasse = Klang oder Ziel). Smart Dice: erst eine Klangklasse, dann Werte um sie herum. Die Arpeggiator-Sperre gilt bei ausgeschaltetem Arp automatisch."), { 40, 506, 880, 40 }, 16.0f, kInk);
    }
    WTSynthProcessor& proc; const Assets& assets; int cat = 0, page = 0; Drawn<std::tuple<int, int, int, bool, String, int>> shown;
    struct SearchBox final : TextEditor
    {
        void mouseDown (const MouseEvent& m) override { if (! hasKeyboardFocus (true)) before = wts::keyboardFocusNow(); TextEditor::mouseDown (m); }
        void leave() { giveAwayKeyboardFocus(); wts::giveKeyboardFocusBack (before); before = nullptr; }      // space plays in the host again
        void* before = nullptr;
    };
    SearchBox search; std::unique_ptr<PencilButton> favBtn; std::set<int> favourites; bool favouritesOnly = false; uint32 lastTurn = 0;
    std::unique_ptr<PencilButton> mutateBtn, smartBtn, undoBtn, targetBtn, locks[5], back;
};

// ---------------------------------------------------------------- detail pages: all parameters of Sound-Plan packages 1-3 (oscillator, filter/fx, modulation matrix)
struct DetailTile { const char* id; const char* label; int kind; };    // kind: 0 slider, 1 choice, 2 on/off
static const DetailTile kTilesOsc[] = {
    { "wt_table", "Wavetable", 1 },
    { "osc_warp", "Phasen-Warp", 0 },
    { "pm_depth", "PM-Tiefe", 0 },
    { "pm_ratio", "PM-Verh\xc3\xa4" "ltnis", 1 },
    { "sync_ratio", "Hard Sync", 0 },
    { "ring_mix", "Ringmod", 0 },
    { "ring_ratio", "Ring-Verh\xc3\xa4" "ltnis", 1 },
    { "osc_os", "Osz. 2x Oversampling", 2 },
    { "click_level", "Rausch-Klick", 0 },
    { "click_ms", "Klick-Zeit", 0 },
    { "click_color", "Klick-Farbe", 1 },
    { "uni_shape", "Unisono-Form", 0 },
    { "uni_rand_phase", "Zufallsphase", 2 },
    { "uni_wt_spread", "WT-Streuung", 0 },
    { "drift_cents", "Drift", 0 },
    { "var_amt", "Varianz", 0 },
    { "fund_remove", "Fundament entfernen", 2 },
    { "sub_phase", "Sub-Phase", 0 },
    { "xover_hz", "Weiche Verz./Raum", 0 },
    { "xover_dry", "Bassband trocken", 2 },
    { "limiter", "Begrenzer", 2 },
    { "noise_level", "Rauschen", 0 },
    { "noise_color", "Rauschfarbe", 0 },
    { "noise_hp", "Rausch-Hochpass", 0 },
    { "noise_post", "Rauschen nach Filter", 2 },
    { "click_pre_flt", "Klick vor Filter", 2 },
    { "drift_mode", "Drift-Art", 1 },
    { "voice_var", "Varianz: Klang/Raum", 0 },
    { "timbre_drift", "Lebendig", 0 },
    { "timbre_rate", "Lebendig: Tempo", 0 },
};
static const DetailTile kTilesOsc2[] = {
    { "osc2_level", "Pegel", 0 },
    { "osc2_table", "Tabelle", 1 },
    { "osc2_route", "Weg", 1 },
    { "osc2_semi", "Halbt\xc3\xb6ne", 0 },
    { "osc2_fine", "Fein (ct)", 0 },
    { "osc2_pos", "Position", 0 },
    { "osc2_pw", "Pulsbreite", 0 },
    { "osc2_phase", "Startphase", 0 },
    { "osc2_unison", "Unisono", 0 },
    { "osc2_detune", "Verstimmung (ct)", 0 },
    { "osc2_spread", "Unisono-Breite", 0 },
    { "osc2_pan", "Panorama", 0 },
    { "osc3_level", "Osz 3: Pegel", 0 },
    { "osc3_table", "Osz 3: Tabelle", 1 },
    { "osc3_route", "Osz 3: Weg", 1 },
    { "osc3_semi", "Osz 3: Halbt\xc3\xb6ne", 0 },
    { "osc3_fine", "Osz 3: Fein (ct)", 0 },
    { "osc3_pos", "Osz 3: Position/Farbe", 0 },
    { "pm_env_amt", "PM-H\xc3\xbc" "llkurve: St\xc3\xa4rke", 0 },
    { "pm_env_a", "PM: Anstieg (ms)", 0 },
    { "pm_env_d", "PM: Abklingen (ms)", 0 },
    { "voice_width", "Breite (ganze Stimme)", 0 },
    { "voice_spread", "Akkord auff\xc3\xa4" "chern", 0 },
    { "uni_low", "Unisono: unten schmaler", 0 },
};
static const DetailTile kTilesFx[] = {
    { "f2_type", "Filter 2", 1 },
    { "f2_cutoff", "F2 Cutoff", 0 },
    { "f2_res", "F2 Resonanz", 0 },
    { "f2_drive", "F2 Pre-Drive", 0 },
    { "f2_env", "F2 H\xc3\xbc" "llkurve", 0 },
    { "f2_key", "F2 Tastatur", 0 },
    { "f2_accmem", "Akzent-Speicher", 0 },
    { "ladder_comp", "Ladder: Bass halten", 0 },
    { "svf_res_comp", "Filter 1: Pegel halten", 0 },
    { "pre_sat", "S\xc3\xa4ttigung je Stimme", 0 },
};
static const DetailTile kTilesExpr[] = {
    { "vel_amp", "Anschlag > Lautst.", 0 },
    { "attack_curve", "Attack-Form", 1 },
    { "bend_range", "Pitch-Bend-Bereich", 1 },
    { "lfo2_voice", "LFO 2 je Stimme", 2 },
    { "side_mono_hz", "Bass mono unter (Hz)", 0 },
    { "out_trim", "Ausgangs-Trim (dB)", 0 },
};
static const DetailTile kTilesMod[] = {
    { "mod_vel_cut", "Velocity > Cutoff", 0 },
    { "mod_key_cut", "Taste > Cutoff", 0 },
    { "mod_env_pitch", "Mod-Env > Pitch", 0 },
    { "mod_lfo1_cut", "LFO 1 > Cutoff", 0 },
    { "menv_a", "Mod-Env Attack", 0 },
    { "menv_d", "Mod-Env Decay", 0 },
    { "lfo1_retrig", "LFO 1 Retrigger", 2 },
    { "lfo2_rate", "LFO 2 Rate", 0 },
    { "lfo2_shape", "LFO 2 Form", 1 },
    { "macro_grit", "Makro Grit", 0 },
    { "macro_motion", "Makro Motion", 0 },
};

static const DetailTile kTilesPlay[] = {
    { "lfo1_delay", "LFO 1 Delay (ms)", 0 },
    { "lfo1_fade", "LFO 1 Einblenden (ms)", 0 },
    { "lfo1_phase", "LFO 1 Startphase", 0 },
    { "lfo1_oneshot", "LFO 1 nur einmal", 2 },
    { "lfo2_delay", "LFO 2 Delay (ms)", 0 },
    { "lfo2_fade", "LFO 2 Einblenden (ms)", 0 },
    { "lfo2_sync", "LFO 2 Takt", 1 },
    { "lfo1_uni", "LFO 1 nur positiv", 2 },
    { "mono_prio", "Mono: welche Taste", 1 },
    { "glide_mode", "Gleit-Art", 1 },
    { "glide_fingered", "Gleiten nur gebunden", 2 },
    { "poly_glide", "Gleiten auch Poly", 2 },
    { "phase_mode", "Startphase", 1 },
    { "phase_angle", "Winkel (nur Reset)", 0 },
    { "env_decay_shape", "Abfall: Form", 0 },
    { "flt_attack_curve", "Filter: Anstiegsform", 1 },
    { "flt_env_fine", "Filterh\xc3\xbcllkurve fein", 2 },
};

static const DetailTile kTilesWarp[] = {          // four per row: oscillator 1, its second table and what belongs to all, oscillator 2
    { "o1_w1", "Verformer 1", 1 },
    { "o1_w1a", "St\xc3\xa4rke 1", 0 },
    { "o1_w2", "Verformer 2", 1 },
    { "o1_w2a", "St\xc3\xa4rke 2", 0 },
    { "o1_tbl_b", "Zweite Tabelle (B)", 1 },
    { "o1_morph", "Tabelle A wird B", 0 },
    { "uni_stack", "Unisono-Stapel", 1 },
    { "sub_ext", "Sub-Form", 1 },
    { "o2_w1", "Verformer 1", 1 },
    { "o2_w1a", "St\xc3\xa4rke 1", 0 },
    { "o2_w2", "Verformer 2", 1 },
    { "o2_w2a", "St\xc3\xa4rke 2", 0 },
};
static const DetailTile kTilesKinds[] = {         // four per row: filter 1, filter 2, how they stand to each other, filter 1 moved by an oscillator
    { "f1_ext", "Filter 1: Art", 1 },
    { "f1_var", "Var", 0 },
    { "cutoff", "Ecke / Ton", 0 },
    { "resonance", "Resonanz", 0 },
    { "f2_ext", "Filter 2: Art", 1 },
    { "f2_var", "Var", 0 },
    { "f2_cutoff", "Ecke / Ton", 0 },
    { "f2_res", "Resonanz", 0 },
    { "flt_route", "Filter 1 und 2", 1 },
    { "flt_bal", "Balance 1 / 2", 0 },
    { "f1_fm", "Oszillator bewegt Filter 1", 0 },      // a row of its own
    { "f1_fm_src", "Wer bewegt", 1 },
    { "f1_fm_ratio", "Sinus: Verh\xc3\xa4ltnis zur Note", 0 },
};
static const DetailTile kTilesFmForm[] = {        // four per row: oscillator 1, oscillator 2, the way back from filter 1, then what "Formwandler" and "Doppelkamm" have besides Var
    { "o1_fm_kind", "FM: Art", 1 },
    { "o1_fm", "Tiefe", 0 },
    { "o1_fm_src", "Wer moduliert", 1 },
    { "o1_fm_ratio", "Sinus, Rauschen: Verh\xc3\xa4ltnis", 0 },
    { "o2_fm_kind", "FM: Art", 1 },
    { "o2_fm", "Tiefe", 0 },
    { "o2_fm_src", "Wer moduliert", 1 },
    { "o2_fm_ratio", "Sinus, Rauschen: Verh\xc3\xa4ltnis", 0 },
    { "f1_y", "Filter 1: Y", 0 },
    { "f1_set", "Filter 1: Satz", 1 },
    { "f2_y", "Filter 2: Y", 0 },
    { "f2_set", "Filter 2: Satz", 1 },
    { "o1_fb", "Filter 1 \xe2\x86\x92 Oszillator 1", 0 },
};
static const DetailTile kTilesUni[] = {           // two rows: oscillator 1, oscillator 2 (blend and curve beside what the other pages hold), then the switches
    { "o1_uni_crv", "Verteilung", 1 },
    { "o1_uni_blend", "Au\xc3\x9f" "enkopien", 0 },
    { "unison", "Kopien", 1 },
    { "detune", "Verstimmung", 0 },
    { "o2_uni_crv", "Verteilung", 1 },
    { "o2_uni_blend", "Au\xc3\x9f" "enkopien", 0 },
    { "osc2_unison", "Kopien", 0 },
    { "osc2_detune", "Verstimmung", 0 },
    { "uni_sym", "Seiten ausgeglichen", 2 },
    { "wt_smooth", "Tabellen weich lesen", 2 },
};
static const DetailTile kTilesWays[] = {          // drive per note (6), then the ways of the sources (5)
    { "vs_type", "Zerre: Art", 1 },
    { "vs_amt", "St\xc3\xa4rke", 0 },
    { "vs_bias", "Schieflage", 0 },
    { "vs_mix", "Anteil", 0 },
    { "vs_pos", "Ort", 1 },
    { "vs_hp", "Hochpass danach (Hz)", 0 },
    { "way_o1", "Oszillator 1", 1 },
    { "way_o2", "Oszillator 2", 1 },
    { "way_o3", "Oszillator 3", 1 },
    { "way_spc", "Aufnahme", 1 },
    { "way_noise", "Rauschen", 1 },
    { "o_fund", "Grundton weg", 1 },
};
// The switch a control belongs to: while it is off the control steps back (it stays usable)
static const char* switchOf (const String& id)
{
    static const char* const pairs[][2] = { { "o1_w1a", "o1_w1" }, { "o1_w2a", "o1_w2" }, { "o2_w1a", "o2_w1" }, { "o2_w2a", "o2_w2" }, { "o1_morph", "o1_tbl_b" }, { "f1_var", "f1_ext" }, { "f2_var", "f2_ext" }, { "flt_bal", "flt_route" }, { "o1_fm", "o1_fm_kind" }, { "o1_fm_src", "o1_fm_kind" }, { "o1_fm_ratio", "o1_fm_kind" }, { "o2_fm", "o2_fm_kind" }, { "o2_fm_src", "o2_fm_kind" }, { "o2_fm_ratio", "o2_fm_kind" }, { "f1_y", "f1_ext" }, { "f1_set", "f1_ext" }, { "f2_y", "f2_ext" }, { "f2_set", "f2_ext" },
                                            { "vs_amt", "vs_type" }, { "vs_bias", "vs_type" }, { "vs_mix", "vs_type" }, { "vs_pos", "vs_type" } };      // the high-pass is off at 20 Hz by itself
    for (auto& p : pairs) if (id == p[0]) return p[1];
    return nullptr;
}

static const DetailTile kTilesSound[] = {         // the seven large knobs, then the small ones; the position is the picture itself
    { "spc_level", "Pegel", 3 },
    { "spc_tempo", "Tempo (0 = steht)", 3 },
    { "spc_tone", "Ton / Hauch", 3 },
    { "spc_formant", "Formant", 3 },
    { "spc_nature", "Nat\xc3\xbcrlichkeit", 3 },
    { "spc_width", "Breite", 3 },
    { "spc_morph", "A wird B", 3 },
    { "spc_semi", "Halbt\xc3\xb6ne", 0 },
    { "spc_fine", "Fein (ct)", 0 },
    { "spc_track", "Formant folgt Taste", 0 },
    { "osc1_level", "Oszillator 1", 0 },
    { "spc_stretch", "Strecken: glasig", 0 },
    { "spc_evenodd", "Ungerade / gerade", 0 },
    { "spc_tilt", "Dunkel / hell", 0 },
    { "spc_route", "Weg", 1 },
    { "spc_model", "Nachbau", 1 },
    { "spc_saving", "Sparen", 2 },
};
static const DetailTile kTilesMove[] = {          // order: curve 1 (5), curve 2 (5), steps (6), LFO 3 (6), envelopes 3 and 4 (8), the moving points of the curves (2)
    { "curve1_sync", "Kurve 1: Takt", 1 },
    { "curve1_rate", "Tempo frei (Hz)", 0 },
    { "curve1_mode", "Ablauf", 1 },
    { "curve1_loop", "Schleife ab (je Note)", 0 },
    { "curve1_n", "Punkte", 0 },
    { "curve2_sync", "Kurve 2: Takt", 1 },
    { "curve2_rate", "Tempo frei (Hz)", 0 },
    { "curve2_mode", "Ablauf", 1 },
    { "curve2_loop", "Schleife ab (je Note)", 0 },
    { "curve2_n", "Punkte", 0 },
    { "step_rate", "Schrittweite", 1 },
    { "step_n", "Anzahl Schritte", 0 },
    { "step_smooth", "Gl\xc3\xa4ttung", 0 },
    { "step_swing", "Swing (%)", 0 },
    { "step_mode", "Ablauf", 1 },
    { "step_follow", "Melodie folgen", 2 },
    { "lfo3_shape", "Form", 1 },
    { "lfo3_sync", "Takt", 1 },
    { "lfo3_rate", "Tempo frei (Hz)", 0 },
    { "lfo3_mode", "Ablauf", 1 },
    { "lfo3_phase", "Startphase", 0 },
    { "lfo3_fade", "Einblenden (ms)", 0 },
    { "env3_a", "H\xc3\xbcllkurve 3: Anstieg", 0 },
    { "env3_d", "Abfall", 0 },
    { "env3_s", "Haltepegel", 0 },
    { "env3_r", "Ausklang", 0 },
    { "env4_a", "H\xc3\xbcllkurve 4: Anstieg", 0 },
    { "env4_d", "Abfall", 0 },
    { "env4_s", "Haltepegel", 0 },
    { "env4_r", "Ausklang", 0 },
    { "curve1_pt", "Beweglicher Punkt", 0 },         // stands beside the points of curve 1
    { "curve2_pt", "Beweglicher Punkt", 0 },
};

// A widget that edits many parameters at once (drawn curve, step bars)
struct MultiParam { virtual ~MultiParam() = default; virtual StringArray paramIds() const = 0; };

// Values that are drawn with the mouse: gestures of all touched parameters are opened on the first change and closed when the mouse goes up.
struct DrawnValues
{
    std::vector<RangedAudioParameter*> prm, open;
    float get (int i) const { auto* p = prm[(size_t) i]; return p->convertFrom0to1 (p->getValue()); }
    void set (int i, float plain)
    {
        auto* p = prm[(size_t) i];
        if (std::find (open.begin(), open.end(), p) == open.end()) { open.push_back (p); p->beginChangeGesture(); }
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
    }
    void done() { for (auto* p : open) p->endChangeGesture(); open.clear(); }
    ~DrawnValues() { done(); }
};

struct CurveEditor final : Component, MultiParam, Live
{
    CurveEditor (WTSynthProcessor& p, const Assets& a, int index) : proc (p), assets (a), c (index)
    {
        for (int i = 0; i < WTSynthProcessor::kCurveData; ++i) data.prm.push_back (p.apvts.getParameter (WTSynthProcessor::moveDataId (c * WTSynthProcessor::kCurveData + i)));
        data.prm.push_back (p.apvts.getParameter ("curve" + String (c + 1) + "_n"));
    }
    static constexpr int kNx = wts::kCurvePoints - 2, kY = kNx, kB = kNx + wts::kCurvePoints, kN = WTSynthProcessor::kCurveData;      // places in `data`
    StringArray paramIds() const override { StringArray ids; for (int i = 0; i < kN; ++i) ids.add (WTSynthProcessor::moveDataId (c * WTSynthProcessor::kCurveData + i)); return ids; }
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
    float X (float x) const { return 16.0f + x * ((float) getWidth() - 32.0f); }
    float Y (float y) const { return (float) getHeight() * 0.5f - y * ((float) getHeight() * 0.5f - 16.0f); }
    float toX (float px) const { return jlimit (0.0f, 1.0f, (px - 16.0f) / ((float) getWidth() - 32.0f)); }
    float toY (float py) const { return jlimit (-1.0f, 1.0f, ((float) getHeight() * 0.5f - py) / ((float) getHeight() * 0.5f - 16.0f)); }
    std::vector<float> values() const                                  // every parameter that paint() reads
    {
        std::vector<float> now; for (int i = 0; i <= kN; ++i) now.push_back (data.get (i));
        const String id ("curve" + String (c + 1)); for (const char* end : { "_loop", "_mode", "_pt" }) now.push_back (proc.apvts.getRawParameterValue (id + end)->load()); now.push_back (moves() ? 1.0f : 0.0f); return now;
    }
    void look() override { if (shown.due (values())) repaint(); }
    void paint (Graphics& g) override
    {
        shown.painted (values()); const float w = (float) getWidth(), h = (float) getHeight(); const auto s = shape();
        g.setColour (Colours::black.withAlpha (0.18f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        pencilLine (g, { { 4, 4 }, { w - 4, 4 }, { w - 4, h - 4 }, { 4, h - 4 }, { 4, 4 } }, kPaper.withAlpha (0.45f), 1.1f, 5.0f);
        for (int q = 1; q < 4; ++q) pencilLine (g, { { X (0.25f * (float) q), 12.0f }, { X (0.25f * (float) q), h - 12.0f } }, kPaper.withAlpha (q == 2 ? 0.3f : 0.16f), 0.8f, 2.0f + (float) q);
        pencilLine (g, { { X (0), Y (0) }, { X (1), Y (0) } }, kPaper.withAlpha (0.3f), 0.8f, 7.0f);
        const String id ("curve" + String (c + 1)); const float loop = proc.apvts.getRawParameterValue (id + "_loop")->load();
        if ((int) proc.apvts.getRawParameterValue (id + "_mode")->load() == 1 && loop > 0.0f)
        {
            pencilLine (g, { { X (loop), 10.0f }, { X (loop), h - 10.0f } }, kAmber.withAlpha (0.8f), 1.4f, 3.0f);
            g.setFont (handFont (assets, 14.0f)); g.setColour (kAmber); g.drawText ("Schleife", roundToInt (X (loop)) + (loop > 0.75f ? -60 : 4), 8, 56, 16, loop > 0.75f ? Justification::centredRight : Justification::centredLeft);
        }
        std::vector<Point<float>> pts; for (int i = 0; i <= 200; ++i) { const float x = (float) i / 200.0f; pts.push_back ({ X (x), Y (s.at (x)) }); }
        pencilLine (g, pts, kAmber, 2.2f, 11.0f + (float) c);
        for (int i = 0; i < s.count(); ++i)
        {
            const float r = i == held ? 7.0f : 5.0f; const Point<float> q (X (s.xAt (i)), Y (s.y[i]));
            g.setColour (kPaper); g.fillEllipse (q.x - r, q.y - r, 2 * r, 2 * r); g.setColour (kInk); g.drawEllipse (q.x - r, q.y - r, 2 * r, 2 * r, 1.2f);
            if (moves() && i == roundToInt (proc.apvts.getRawParameterValue (id + "_pt")->load()) - 1) { g.setColour (kPaper); g.drawEllipse (q.x - 9, q.y - 9, 18, 18, 1.6f); }
        }
    }
    bool moves() const { for (int m = wts::kOldModSlots + 1; m <= wts::kNumModSlots; ++m) { const int t = (int) proc.apvts.getRawParameterValue ("m" + String (m) + "_dst")->load() - wts::ptCurve1X - 2 * c; if (t == 0 || t == 1) return true; } return false; }      // something is connected with the point
    int pointAt (Point<float> m) const
    {
        const auto s = shape(); int best = -1; float d = 13.0f;
        for (int i = 0; i < s.count(); ++i) { const float e = m.getDistanceFrom ({ X (s.xAt (i)), Y (s.y[i]) }); if (e < d) { d = e; best = i; } }
        return best;
    }
    int pieceAt (float px) const { const auto s = shape(); const float x = toX (px); for (int i = 0; i < s.count() - 1; ++i) if (x < s.xAt (i + 1)) return i; return s.count() - 2; }
    void mouseDown (const MouseEvent& e) override
    {
        held = pointAt (e.position); piece = held < 0 ? pieceAt (e.position.x) : -1;
        if (piece >= 0) bend0 = shape().bend[piece];
        repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        const auto s = shape();
        if (held >= 0)
        {
            if (held > 0 && held < s.count() - 1) data.set (held - 1, jlimit (s.xAt (held - 1), s.xAt (held + 1), toX (e.position.x)));
            data.set (kY + held, std::abs (toY (e.position.y)) < 0.03f ? 0.0f : toY (e.position.y));              // catches the middle line
        }
        else if (piece >= 0) data.set (kB + piece, jlimit (-1.0f, 1.0f, bend0 + (s.y[piece + 1] >= s.y[piece] ? 1.0f : -1.0f) * (float) e.getDistanceFromDragStartY() / 90.0f));      // pull the line down: it bends down
        repaint();
    }
    void mouseUp (const MouseEvent&) override { data.done(); held = -1; piece = -1; repaint(); }
    void mouseDoubleClick (const MouseEvent& e) override       // on a point: remove it, elsewhere: a new point
    {
        auto s = shape(); const int n = s.count(), at = pointAt (e.position);
        if (at > 0 && at < n - 1) { for (int i = at; i < n - 1; ++i) { s.x[i] = s.x[i + 1]; s.y[i] = s.y[i + 1]; s.bend[i] = s.bend[jmin (i + 1, wts::kCurvePoints - 1)]; } s.n = n - 1; }
        else if (at < 0 && n < wts::kCurvePoints)
        {
            const int i = pieceAt (e.position.x); for (int k = n; k > i + 1; --k) { s.x[k] = k == n ? 1.0f : s.x[k - 1]; s.y[k] = s.y[k - 1]; s.bend[k] = s.bend[k - 1]; }
            s.x[i + 1] = toX (e.position.x); s.y[i + 1] = toY (e.position.y); s.bend[i + 1] = 0.0f; s.bend[i] = 0.0f; s.n = n + 1;
        }
        else return;
        store (s); data.done(); held = -1; repaint();
    }
    WTSynthProcessor& proc; const Assets& assets; int c; DrawnValues data; int held = -1, piece = -1; float bend0 = 0.0f; Drawn<std::vector<float>> shown;
};

struct StepEditor final : Component, MultiParam, Live
{
    StepEditor (WTSynthProcessor& p, const Assets& a) : proc (p), assets (a)
    { for (int i = 0; i < wts::kMaxSteps; ++i) data.prm.push_back (p.apvts.getParameter (WTSynthProcessor::moveDataId (2 * WTSynthProcessor::kCurveData + i))); }
    StringArray paramIds() const override { StringArray ids; for (int i = 0; i < wts::kMaxSteps; ++i) ids.add (WTSynthProcessor::moveDataId (2 * WTSynthProcessor::kCurveData + i)); return ids; }
    float cell() const { return ((float) getWidth() - 24.0f) / (float) proc.stepsLength(); }
    float mid() const { return (float) getHeight() * 0.5f - 6.0f; }
    float span() const { return (float) getHeight() * 0.5f - 18.0f; }
    std::vector<float> values() const { std::vector<float> now { proc.followMelodyLength() > 0 ? 1.0f : 0.0f }; const int n = proc.stepsLength(); for (int i = 0; i < n; ++i) now.push_back (proc.stepsValue (i)); return now; }      // all that paint() reads
    void look() override { if (shown.due (values())) repaint(); }
    void paint (Graphics& g) override
    {
        shown.painted (values()); const float w = (float) getWidth(), h = (float) getHeight(), c = cell(); const int n = proc.stepsLength(); const bool follows = proc.followMelodyLength() > 0;
        g.setColour (Colours::black.withAlpha (0.18f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        pencilLine (g, { { 4, 4 }, { w - 4, 4 }, { w - 4, h - 4 }, { 4, h - 4 }, { 4, 4 } }, kPaper.withAlpha (0.45f), 1.1f, 5.0f);
        pencilLine (g, { { 12, mid() }, { w - 12, mid() } }, kPaper.withAlpha (0.35f), 0.9f, 7.0f);
        for (int i = 0; i < n; ++i)
        {
            const float x = 12.0f + (float) i * c, v = proc.stepsValue (i), y = mid() - v * span(), gap = jmin (4.0f, c * 0.12f);
            const auto bar = Rectangle<float>::leftTopRightBottom (x + gap, jmin (y, mid()), x + c - gap, jmax (y, mid())); const Colour col = follows ? kPaper : kAmber;
            g.setColour (col.withAlpha (i % 4 == 0 ? 0.5f : 0.34f)); g.fillRect (bar);
            pencilLine (g, { { bar.getX(), y }, { bar.getRight(), y } }, col, 2.0f, (float) i + 3.0f);
            if (i % 4 == 0) { g.setFont (handFont (assets, 13.0f)); g.setColour (kPaper.withAlpha (0.8f)); g.drawText (String (i + 1), Rectangle<float> (x, h - 18.0f, jmax (c, 20.0f), 14.0f), Justification::centredLeft); }
        }
    }
    void draw (Point<float> from, Point<float> to, bool zero)         // every bar the mouse crossed gets its height at that place
    {
        if (proc.followMelodyLength() > 0) return;                    // these steps belong to the melody
        const int n = proc.stepsLength(); auto at = [&] (float px) { return jlimit (0, n - 1, (int) std::floor ((px - 12.0f) / cell())); };
        const int a = at (from.x), b = at (to.x);
        for (int i = jmin (a, b); i <= jmax (a, b); ++i)
        {
            const float t = a == b ? 1.0f : (float) (i - a) / (float) (b - a), py = from.y + (to.y - from.y) * t, v = jlimit (-1.0f, 1.0f, (mid() - py) / span());
            data.set (i, zero || std::abs (v) < 0.04f ? 0.0f : v);
        }
        repaint();
    }
    void mouseDown (const MouseEvent& e) override { last = e.position; draw (last, last, e.mods.isRightButtonDown()); }
    void mouseDrag (const MouseEvent& e) override { draw (last, e.position, e.mods.isRightButtonDown()); last = e.position; }
    void mouseUp (const MouseEvent&) override { data.done(); }
    void fill (const float* v, int n) { for (int i = 0; i < n; ++i) data.set (i, v[i]); data.done(); repaint(); }
    WTSynthProcessor& proc; const Assets& assets; DrawnValues data; Point<float> last; Drawn<std::vector<float>> shown;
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

// Choosing a sound: categories, search, favourites. A click puts it into the chosen slot at once, so that it can be tried with the keys held.
struct SoundBrowser final : Component, Live
{
    SoundBrowser (WTSynthProcessor& p, const Assets& a) : proc (p), assets (a)
    {
        addAndMakeVisible (search); search.setBounds (690, 2, 198, 30); search.setFont (handFont (a, 19.0f)); search.setTextToShowWhenEmpty ("Suchen", kPaper.withAlpha (0.6f)); search.setSelectAllWhenFocused (true);
        search.setColour (TextEditor::backgroundColourId, kInk.withAlpha (0.5f)); search.setColour (TextEditor::textColourId, kPaper); search.setColour (TextEditor::outlineColourId, kPaper.withAlpha (0.6f)); search.setColour (TextEditor::focusedOutlineColourId, kAmber); search.setColour (CaretComponent::caretColourId, kAmber);
        search.onTextChange = [this] { page = 0; repaint(); };
        search.onReturnKey = search.onEscapeKey = search.onFocusLost = [this] { search.leave(); };
    }
    void refresh()
    {
        all = proc.library().entries(); favs = proc.library().favourites(); cats.clear(); cats.add ("Alle"); cats.add ("Lieblinge"); if (withOwn && ! proc.recordings().empty()) cats.add ("Eigene");
        for (auto& e : all) cats.addIfNotAlreadyThere (e.category);
        cat = jmin (cat, cats.size() - 1); repaint();
    }
    std::vector<std::pair<String, String>> shown() const          // key, name
    {
        std::vector<std::pair<String, String>> v; const auto what = search.getText().trim(); const auto c = cats[cat];
        if (withOwn) for (auto& r : proc.recordings()) if ((cat == 0 || c == "Eigene") && (what.isEmpty() || r.name.containsIgnoreCase (what))) v.push_back ({ r.key, r.name });
        for (auto& e : all) if ((cat == 0 || c == e.category || (cat == 1 && favs.contains (e.id))) && (what.isEmpty() || e.name.containsIgnoreCase (what) || e.category.containsIgnoreCase (what))) v.push_back ({ e.id, e.name });
        return v;
    }
    static constexpr int kCols = 4, kRows = 11;
    Rectangle<int> catRect (int i) const { const int w = jmin (96, 680 / jmax (1, cats.size())); return { i * w, 2, w - 4, 30 }; }
    static Rectangle<int> cell (int k) { return { (k % kCols) * 222, 42 + (k / kCols) * 32, 216, 29 }; }
    int pages() const { return jmax (1, ((int) shown().size() + kCols * kRows - 1) / (kCols * kRows)); }
    StringArray outside() const                                        // what paint() reads from the processor and the search box; the rest changes with refresh() or the mouse, which repaint
    {
        StringArray s; if (chosenKey) s.add (chosenKey()); else for (int i = 0; i < 2; ++i) s.add (proc.soundSlot (i).key);
        if (withOwn) for (auto& r : proc.recordings()) { s.add (r.key); s.add (r.name); } s.add (search.getText()); return s;
    }
    void look() override { if (seen.due (outside())) repaint(); }
    void paint (Graphics& g) override
    {
        seen.painted (outside());
        g.setColour (kInk.withAlpha (0.55f)); g.fillRoundedRectangle (getLocalBounds().withTrimmedTop (36).toFloat(), 10.0f);
        for (int i = 0; i < cats.size(); ++i)
        {
            const auto r = catRect (i).toFloat(); g.setColour (i == cat ? kPaper.withAlpha (0.85f) : kInk.withAlpha (0.5f)); g.fillRoundedRectangle (r, 6.0f); g.setColour (i == cat ? kInk : kPaper); g.drawRoundedRectangle (r.reduced (0.6f), 6.0f, 1.0f);
            g.setFont (handFont (assets, 17.0f)); g.drawFittedText (cats[i], catRect (i).reduced (3, 0), Justification::centred, 1, 0.7f);
        }
        const auto v = shown(); page = jlimit (0, pages() - 1, page); g.setFont (handFont (assets, 19.0f));
        if (all.empty())
        {
            g.setColour (kPaper); g.drawFittedText (u8 ("Keine Klangbibliothek gefunden. Die Datei ") + wts::SoundLibrary::kFileName + u8 (" geh\xc3\xb6rt in denselben Ordner wie das Plugin:\n") + wts::SoundLibrary::pluginFolder().getFullPathName() + u8 ("\noder hierher:\n") + wts::SoundLibrary::userFolder().getFullPathName()
                                                    + u8 ("\n\nEigene Aufnahmen gehen auch ohne sie. Hier klicken, um noch einmal zu suchen."), { 30, 60 + (v.empty() ? 0 : 80), getWidth() - 60, 190 }, Justification::centredTop, 8);
        }
        else if (v.empty()) { g.setColour (kPaper); g.drawText (cat == 1 && search.isEmpty() ? u8 ("Noch keine Lieblinge: Stern vor einem Klang anklicken.") : u8 ("Nichts gefunden."), getLocalBounds().withTrimmedTop (36).withHeight (80), Justification::centred, false); }
        const String a = chosenKey ? chosenKey() : proc.soundSlot (0).key, b = chosenKey ? String() : proc.soundSlot (1).key;
        for (int k = 0; k < kCols * kRows && page * kCols * kRows + k < (int) v.size(); ++k)
        {
            const auto& [key, name] = v[(size_t) (page * kCols * kRows + k)]; const auto r = cell (k); const bool isA = key == a, isB = key == b;
            if (isA || isB) { g.setColour (kPaper.withAlpha (0.24f)); g.fillRoundedRectangle (r.toFloat(), 5.0f); }
            const bool fav = favs.contains (key); const bool mine = key.startsWith ("own:");
            if (! mine) { Path s; s.addStar (Point<float> ((float) r.getX() + 14.0f, (float) r.getCentreY()), 5, 3.4f, 7.5f); g.setColour (fav ? kAmber : kPaper.withAlpha (0.45f)); if (fav) g.fillPath (s); else g.strokePath (s, PathStrokeType (1.0f)); }
            g.setColour (kPaper); g.setFont (handFont (assets, 19.0f)); g.drawFittedText (name, r.withTrimmedLeft (28).withTrimmedRight (isA || isB ? 26 : 4), Justification::centredLeft, 1, 0.75f);
            if (isA || isB) { g.setColour (kAmber); if (! chosenKey) g.drawText (isA && isB ? "A B" : isA ? "A" : "B", r.withTrimmedLeft (r.getWidth() - 30), Justification::centred, false); }
        }
        if (pages() > 1) { g.setColour (kPaper); g.setFont (handFont (assets, 17.0f)); g.drawText ("Seite " + String (page + 1) + " von " + String (pages()) + u8 ("  (Mausrad oder klicken)"), pager(), Justification::centredRight, false); }
    }
    Rectangle<int> pager() const { return { getWidth() - 270, getHeight() - 26, 260, 22 }; }
    void mouseDown (const MouseEvent& e) override
    {
        if (search.hasKeyboardFocus (true)) giveAwayKeyboardFocus();
        for (int i = 0; i < cats.size(); ++i) if (catRect (i).contains (e.getPosition())) { cat = i; page = 0; repaint(); return; }
        if (pages() > 1 && pager().contains (e.getPosition())) { page = (page + 1) % pages(); repaint(); return; }
        const auto v = shown();
        for (int k = 0; k < kCols * kRows && page * kCols * kRows + k < (int) v.size(); ++k)
            if (cell (k).contains (e.getPosition()))
            {
                const auto key = v[(size_t) (page * kCols * kRows + k)].first;
                if (e.x < cell (k).getX() + 28 && ! key.startsWith ("own:")) { proc.library().setFavourite (key, ! favs.contains (key)); favs = proc.library().favourites(); } else if (onPick) onPick (key);
                repaint(); return;
            }
        if (all.empty()) { proc.library().rescan(); refresh(); }
    }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { const int p = jlimit (0, pages() - 1, page + (w.deltaY < 0 ? 1 : -1)); if (p != page && Time::getMillisecondCounter() - lastTurn > 150) { page = p; lastTurn = Time::getMillisecondCounter(); repaint(); } }
    struct HostField final : TextEditor
    {
        void mouseDown (const MouseEvent& m) override { if (! hasKeyboardFocus (true)) before = wts::keyboardFocusNow(); TextEditor::mouseDown (m); }
        void leave() { giveAwayKeyboardFocus(); wts::giveKeyboardFocusBack (before); before = nullptr; }
        void* before = nullptr;
    };
    WTSynthProcessor& proc; const Assets& assets; HostField search; std::vector<wts::LibraryEntry> all; StringArray favs, cats; int cat = 0, page = 0; uint32 lastTurn = 0; std::function<void (const String&)> onPick;
    Drawn<StringArray> seen; bool withOwn = true; std::function<String()> chosenKey;      // "Eigener Raum" shows the library only and marks its own choice
};

struct SoundTab final : Component, Live
{
    SoundTab (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as), browser (p, as)
    {
        auto prm = [&] (const char* id) -> RangedAudioParameter& { return *p.apvts.getParameter (id); };
        picture = std::make_unique<SoundPicture> (prm ("spc_pos"), as, p); addAndMakeVisible (*picture); picture->setBounds (36, 92, 888, 158); picture->setComponentID ("picture");
        int knob = 0, small = 0;
        for (auto& t : kTilesSound)
        {
            ParamWidget* w = nullptr; Rectangle<int> r;
            if (t.kind == 3) { r = { 36 + 127 * knob++, 278, 126, 100 }; w = new Knob (prm (t.id), as); w->setBounds (r.getX() + 29, 297, 68, 64); }
            else
            {
                r = { 36 + (small % 5) * 180, 382 + (small / 5) * 48, 168, 46 }; ++small;
                if (t.kind == 0) { w = new PebbleSlider (prm (t.id), as, false); w->setBounds (r.getX(), r.getY() + 19, 122, 26); }
                else if (t.kind == 1) { w = new ProfileButton (prm (t.id), as); w->setBounds (r.getX(), r.getY() + 17, 160, 30); }
                else { w = new BudToggle (prm (t.id), as); w->setBounds (r.getX(), r.getY() + 14, 34, 34); }
            }
            owned.add (w); addAndMakeVisible (w); tiles.push_back ({ t, r, w });
        }
        for (int i = 0; i < 2; ++i) { slotBtn[i] = std::make_unique<PencilButton> (as, [this, i] { const auto s = proc.soundSlot (i); return String (i == slot ? "* " : "") + (i == 0 ? "A: " : "B: ") + (s.empty() ? u8 ("leer") : s.name); }, [this, i] { pick (i); }); add (*slotBtn[i], { 36 + 252 * i, 54, 248, 34 }, i == 0 ? "slotA" : "slotB"); }
        load = std::make_unique<PencilButton> (as, [this] { return proc.loadingSound() ? String ("Abbrechen") : String ("Datei laden"); }, [this] { if (proc.loadingSound()) proc.cancelLoading(); else ask(); }); add (*load, { 540, 54, 120, 34 }, "load");
        choose = std::make_unique<PencilButton> (as, [this] { return u8 (browsing ? "Regler zeigen" : "Kl\xc3\xa4nge zeigen"); }, [this] { browse (! browsing); }); add (*choose, { 664, 54, 130, 34 }, "browse");
        undo = std::make_unique<PencilButton> (as, [] { return u8 ("Zur\xc3\xbc" "ck"); }, [this] { proc.diceUndo(); proc.soundMessage = {}; repaint(); }); add (*undo, { 798, 54, 126, 34 }, "undo");
        for (int i = 0; i < WTSynthProcessor::kNumStarts; ++i) { starts[i] = std::make_unique<PencilButton> (as, [i] { return u8 (WTSynthProcessor::startName (i)); }, [this, i] { proc.applyStart (i); proc.soundMessage = u8 (WTSynthProcessor::startName (i)) + u8 (": der ganze Klang ist neu eingestellt. \"Zur\xc3\xbc" "ck\" holt den alten."); proc.soundTrouble = false; repaint(); }); starts[i]->row = true; add (*starts[i], { 96 + 138 * i, 482, 134, 36 }, "start" + String (i)); }
        keep = std::make_unique<PencilButton> (as, [this] { return proc.keepsOriginals() ? u8 ("Original: ja") : u8 ("Original: nein"); }, [this] { proc.setKeepOriginals (! proc.keepsOriginals()); proc.soundMessage = proc.keepsOriginals() ? u8 ("Originale werden mit dem Projekt gespeichert: K\xc3\xb6rner, Band und Scheiben spielen die Aufnahme selbst.") : u8 ("Originale bleiben drau\xc3\x9f" "en: Das Projekt wird kleiner, K\xc3\xb6rner, Band und Scheiben spielen nach dem \xc3\x96" "ffnen den Nachbau."); proc.soundTrouble = false; repaint(); });
        add (*keep, { 806, 516, 118, 30 }, "keepOriginal"); keep->fontHeight = 17.0f;
        pair = std::make_unique<PencilButton> (as, [] { return u8 ("Klangpaar w\xc3\xbcrfeln"); }, [this] { proc.rollPair(); browser.refresh(); repaint(); }); add (*pair, { 36, 512, 190, 34 }, "pair");
        browser.onPick = [this] (const String& key) { proc.pickSound (slot, key); repaint(); }; addChildComponent (browser); browser.setBounds (36, 92, 888, 414); browser.setComponentID ("browser");
        setInterceptsMouseClicks (false, true); browse (false);
    }
    void add (Component& c, Rectangle<int> r, const String& id) { addAndMakeVisible (c); c.setBounds (r); c.setComponentID (id); }
    void pick (int s) { slot = s; picture->show (s); repaint(); }
    void browse (bool on)
    {
        browsing = on; if (on) browser.refresh(); browser.setVisible (on); pair->setVisible (on); picture->setVisible (! on);
        for (auto& t : tiles) t.w->setVisible (! on); for (auto& s : starts) s->setVisible (! on); keep->setVisible (! on); picture->look(); repaint();
    }
    static const char* kinds() { return "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.aac"; }
    static bool wanted (const String& f) { return File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;m4a;aac;wma;mp4"); }
    void ask()
    {
        chooser = std::make_unique<FileChooser> (u8 ("Aufnahme laden (mehrere Dateien = ein Klang mit mehreren Tonh\xc3\xb6hen)"), File::getSpecialLocation (File::userMusicDirectory), kinds());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [safe = SafePointer<SoundTab> (this)] (const FileChooser& c) { if (safe != nullptr && ! c.getResults().isEmpty()) safe->take (c.getResults()); });
    }
    void take (const Array<File>& files) { browse (false); proc.loadRecording (files, slot); repaint(); }
    void visibilityChanged() override { if (isVisible()) picture->look(); }           // the first picture has the line in its place
    void look() override { Pen pen { nullptr, assets, {} }; write (pen); list.look (*this, std::move (pen.list)); }
    void paint (Graphics& g) override { Pen pen { &g, assets, {} }; write (pen); list.painted (pen.list); }
    void write (Pen& pen) const
    {
        auto text = [&] (const String& t, Rectangle<int> r, float h, Justification j) { pen.text (t, r, h, kInk, j, true); };
        const auto a = proc.soundSlot (slot);
        const String msg = proc.soundMessage.isNotEmpty() ? proc.soundMessage : browsing ? u8 ("Ein Klick l\xc3\xa4" "dt den Klang in ") + String (slot == 0 ? "A" : "B") + u8 (", der Stern merkt ihn vor.") : slot == 1 && ! a.empty() ? u8 ("Klang B h\xc3\xb6rt man, wenn \"A wird B\" aufgedreht ist.") : u8 ("Kiesel = Anfang der Note, helle Linie = die Note jetzt. Rechte Maustaste an bewegten Reglern: Tiefe der Modulation.");
        pen.text (msg, browsing ? Rectangle<int> (236, 514, 688, 30) : Rectangle<int> (36, 252, 888, 22), 17.0f, proc.soundTrouble ? kPaper : kInk, Justification::centredLeft, true);
        if (browsing) return;
        for (auto& t : tiles)
        {
            if (t.t.kind == 3) { text (u8 (t.t.label), { t.r.getX(), 277, 126, 20 }, 17.0f, Justification::centred); text (valueOf (t.t.id, t.w->param), { t.r.getX(), 360, 126, 18 }, 15.0f, Justification::centred); }
            else { text (u8 (t.t.label), t.r.withHeight (20), 16.0f, Justification::centredLeft); if (t.t.kind == 0) text (valueOf (t.t.id, t.w->param), { t.r.getX() + 125, t.r.getY() + 19, 52, 26 }, 14.0f, Justification::centredLeft); }
        }
        text ("Start:", { 36, 482, 58, 36 }, 20.0f, Justification::centredLeft);
        text (usedBy(), { 36, 520, 764, 22 }, 16.0f, Justification::centredLeft);
    }
    String usedBy() const                                              // who plays the two sounds right now
    {
        const auto v = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); }; String out;
        for (int k = 0; k < 2; ++k)
        {
            const auto s = proc.soundSlot (k); if (s.sound == nullptr) continue; StringArray who; const int src = roundToInt (v ("korn_src"));
            if (v ("spc_level") > 0.0f && (k == 0 || v ("spc_morph") > 0.0f)) who.add ("Teiltonmotor (diese Seite)"); if (v ("korn_level") > 0.0f && (src == wts::ksBoth || src == k || (k == 0 && src >= wts::kNumKornSources))) { const int m = roundToInt (v ("korn_mode")); who.add (u8 (wts::kon::mode[m < wts::kNumKornModes ? m : 0])); }
            for (int o = 0; o < 3; ++o) if (const int place = roundToInt (v (o == 0 ? "o1_own" : o == 1 ? "o2_own" : "o3_own")) - 1; place >= 0 && place < WTSynthProcessor::kOwnPlaces) if (const auto t = proc.ownPlace (place).table; t != nullptr && t->kind == wts::own::kSound && u8 (t->name.c_str()) == s.name) who.add ("Tabelle (Osz " + String (o + 1) + ")");
            out << (out.isEmpty() ? "" : "     ") << (k == 0 ? "A" : "B") << u8 (" klingt in: ") << (who.isEmpty() ? u8 ("nichts, Pegel aufdrehen oder Seite K\xc3\xb6rner") : who.joinIntoString (", "));
        }
        return out.isEmpty() ? u8 ("Ein Start stellt den ganzen Klang neu ein; von dort aus verbiegen.") : out;
    }
    static String valueOf (const String& id, const RangedAudioParameter& p)
    {
        const float v = p.convertFrom0to1 (p.getValue());
        if (id == "spc_semi" || id == "spc_formant" || id == "spc_fine" || id == "spc_tilt") return (v > 0.0f ? "+" : "") + String (v, id == "spc_formant" || id == "spc_tilt" ? 1 : 0);
        if (id == "spc_tempo" || id == "spc_stretch") return u8 ("\xc3\x97 ") + String (v, id == "spc_tempo" ? 2 : 3);
        return String (roundToInt (100.0f * v)) + " %";
    }
    struct Tile { DetailTile t; Rectangle<int> r; ParamWidget* w; };
    WTSynthProcessor& proc; const Assets& assets; SoundBrowser browser; std::unique_ptr<SoundPicture> picture; std::vector<Tile> tiles; OwnedArray<Component> owned;
    std::unique_ptr<PencilButton> slotBtn[2], load, choose, undo, pair, keep, starts[WTSynthProcessor::kNumStarts]; std::unique_ptr<FileChooser> chooser; int slot = 0; bool browsing = false; PageList list;
};

#include "PluginEditorFx.h"
#include "PluginEditorKorn.h"
#include "PluginEditorTable.h"
#include "PluginEditorPlay.h"

struct DetailPage final : Component, Live
{
    DetailPage (WTSynthProcessor& p, const Assets& as, MoveView& mv, std::function<void (int)> go) : proc (p), assets (as), moves (mv), goPage (std::move (go)), choices (as)
    {
        auto prm = [&] (const char* id) -> RangedAudioParameter& { return *p.apvts.getParameter (id); };
        auto put = [&] (Component* c, Rectangle<int> r) { addChildComponent (c); c->setBounds (r); };
        const DetailTile* const tables[kTabs] = { kTilesOsc, kTilesFx, kTilesMod, nullptr, kTilesExpr, kTilesPlay, kTilesOsc2, kTilesMove, nullptr, nullptr, kTilesWarp, kTilesKinds, kTilesWays, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, kTilesFmForm, kTilesUni };
        const int counts[kTabs] = { (int) std::size (kTilesOsc), (int) std::size (kTilesFx), (int) std::size (kTilesMod), 0, (int) std::size (kTilesExpr), (int) std::size (kTilesPlay), (int) std::size (kTilesOsc2), (int) std::size (kTilesMove), 0, 0, (int) std::size (kTilesWarp), (int) std::size (kTilesKinds), (int) std::size (kTilesWays), 0, 0, 0, 0, 0, 0, 0, (int) std::size (kTilesFmForm), (int) std::size (kTilesUni) };
        for (int t = 0; t < kTabs; ++t)
        {
            const DetailTile* tl = tables[t];
            const int n = counts[t];
            for (int i = 0; i < n; ++i)
            {
                Rectangle<int> r;
                int w = 150;
                if (t == 0) r = { 36 + (i % 4) * 225, 84 + (i / 4) * 56, 0, 0 };
                else if (t == kOsc2Tab) r = { 36 + (i % 4) * 225, 100 + (i / 4) * 52 + (i >= 12 ? 88 : 0), 0, 0 };      // sections with a heading of their own
                else if (t == kMoveTab) r = movePlace (i);
                else if (t == kKindTab) { const int k = i < 10 ? i : i + 2; r = { 36 + (k % 4) * 225, 84 + (k / 4) * 56, 0, 0 }; }
                else if (t == kFmTab) r = { 36 + (i % 4) * 225, i < 8 ? 98 + (i / 4) * 78 : i < 12 ? 308 : 408, 0, 0 };
                else if (t == kUniTab) r = { 36 + (i % 4) * 225, i < 8 ? 98 + (i / 4) * 78 : 308, 0, 0 };
                else if (t == kWarpTab) r = { 36 + (i % 4) * 225, i < 8 ? 86 + (i / 4) * 54 : 222, 0, 0 };
                else if (t == kWayTab) r = { 36 + ((i < 6 ? i : i - 6) % 4) * 225, i < 6 ? 98 + (i / 4) * 56 : 316 + ((i - 6) / 4) * 56, 0, 0 };
                else if (t != kModTab) r = { 36 + (i % 4) * 225, 84 + (i / 4) * 56, 0, 0 };
                else { w = 90; r = { 640 + (i % 2) * 150, 84 + (i / 2) * 56, 0, 0 }; }
                Item it { tl[i], t, r, w, nullptr, t == kMoveTab ? (i < 10 || i >= 30 ? 0 : i < 16 ? 1 : 2) : 0, nullptr }; if (auto* sw = switchOf (tl[i].id)) it.sw = p.apvts.getRawParameterValue (sw);
                if (String (tl[i].id).startsWith ("f1_fm")) { it.sw = p.apvts.getRawParameterValue ("f1_ext"); it.whenOn = true; }      // only the plain low-, high- and band-pass can be moved
                const int y = r.getY() + 20;
                if (tl[i].kind == 0) { auto* c = new PebbleSlider (prm (tl[i].id), assets, false); put (c, { r.getX(), y, w, 26 }); it.w_ = c; }
                else if (tl[i].kind == 1) { auto* c = new ProfileButton (prm (tl[i].id), assets); c->ink = r.getY() < 270 ? kPaper : kInk; put (c, { r.getX(), y - 2, t != kModTab ? w + 30 : 130, 30 }); it.w_ = c; }
                else { auto* c = new BudToggle (prm (tl[i].id), assets); put (c, { r.getX(), y - 4, 34, 34 }); it.w_ = c; }
                owned.add (it.w_); items.push_back (it);
            }
        }
        for (int k = 0; k < wts::kNumModSlots; ++k)
        {
            const String n (k + 1); const int y = 112 + (k & 7) * 40;
            const Colour ink = y < 262 ? kPaper : kInk;
            auto choice = [&] (const String& id, int x, int w) { auto* c = new ProfileButton (prm (id.toRawUTF8()), assets); c->ink = ink; put (c, { x, y, w, 32 }); owned.add (c); slotW.push_back ({ c, k / 8 }); return c; };
            auto pebble = [&] (const String& id, int x, int w) { auto* a = new PebbleSlider (prm (id.toRawUTF8()), assets, false); put (a, { x, y + 3, w, 26 }); owned.add (a); slotW.push_back ({ a, k / 8 }); };
            auto* from = choice ("m" + n + "_src", 36, 130); auto* to = choice ("m" + n + "_dst", 172, 150); auto* by = choice ("m" + n + "_via", 328, 130); pebble ("m" + n + "_amt", 464, 110);
            for (auto* c : { from, by }) c->sheet = [this, k, c, via = c == by] (ProfileButton&) { choices.open (static_cast<AudioParameterChoice*> (moves.slot[wts::kOldModSlots].src)->choices, MoveView::whole (&c->param), "Verbindung " + String (k + 1) + (via ? u8 (": Via (regelt die Strecke)") : ": Quelle"), [this, k, via] (int s) { wire (k, via, s); }); };
            to->sheet = [this, k] (ProfileButton& c) { choices.open (static_cast<AudioParameterChoice&> (c.param).choices, MoveView::whole (&c.param), "Verbindung " + String (k + 1) + ": Ziel", [&c] (int t) { MoveView::put (&c.param, (float) t); }); };
            if (k >= wts::kOldModSlots) { pebble ("m" + n + "_crv", 640, 90); choice ("m" + n + "_map", 784, 140); slotCrv.push_back (&prm (("m" + n + "_crv").toRawUTF8())); }
            slotAmt.push_back (&prm (("m" + n + "_amt").toRawUTF8()));
        }
        // Two rows: the groups, below them the tabs of the group. The page numbers are saved with the project: a new tab gets a new number and its place in its group here.
        static const char* const tabNames[kTabs] = { "Osz 1", "Filter", "Modulation", "Arp", "Ausdruck", "Spiel", "Osz 2+3", "Bewegung", "Aufnahme", "Effekte", "Verformer", "Filterarten", "Zerre + Wege", "K\xc3\xb6rner", "Tabelle", "Chaos + LFO", "Weg", "Makros", "Zonen", "Stimmung", "FM + Formen", "Unisono" };
        static const char* const groupNames[kGroups] = { "Quellen", "Filter", "Bewegung", "Effekte", "Spiel" };
        for (int k = 0; k < kGroups; ++k)
        {
            groups[k] = std::make_unique<PencilButton> (as, [this, k] { return String (k == groupOf (tab) ? "* " : "") + groupNames[k]; }, [this, k] { goPage (3 + lastOf[k]); }, kPaper);
            addAndMakeVisible (*groups[k]); groups[k]->setBounds (206 + k * 118, 2, 116, 27); groups[k]->setComponentID ("group" + String (k)); groups[k]->fontHeight = 19.0f; lastOf[k] = kOrder[k][0];
            for (int i = 0; i < kPerGroup && kOrder[k][i] >= 0; ++i)
            {
                const int t = kOrder[k][i]; tabs[t] = std::make_unique<PencilButton> (as, [this, t] { return String (t == tab ? "* " : "") + u8 (tabNames[t]); }, [this, t] { goPage (3 + t); }, kPaper);
                addChildComponent (*tabs[t]); { const int wide = kOrder[k][kPerGroup - 1] >= 0 ? 104 : 118; tabs[t]->setBounds (206 + i * wide, 28, wide - 2, 27); } tabs[t]->setComponentID ("tab" + String (t)); tabs[t]->fontHeight = 19.0f;
            }
        }
        sound = std::make_unique<SoundTab> (p, as); addChildComponent (*sound); sound->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); sound->toBack(); sound->setComponentID ("soundTab");
        fx = std::make_unique<FxTab> (p, as); addChildComponent (*fx); fx->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); fx->toBack(); fx->setComponentID ("fxTab");
        korn = std::make_unique<KornTab> (p, as, [this] { goPage (3 + kSoundTab); }); addChildComponent (*korn); korn->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); korn->toBack(); korn->setComponentID ("kornTab");
        table = std::make_unique<TableTab> (p, as); addChildComponent (*table); table->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); table->toBack(); table->setComponentID ("tableTab");
        own[0] = { 3, std::make_unique<ArpTab> (p, as), "arpTab" }; own[1] = { kChaosTab, std::make_unique<ChaosTab> (p, as), "chaosTab" }; own[2] = { kPathTab, std::make_unique<PathTab> (p, as), "pathTab" }; own[3] = { kMacroTab, std::make_unique<MacroTab> (p, as), "macroTab" }; own[4] = { kZoneTab, std::make_unique<ZoneTab> (p, as), "zoneTab" }; own[5] = { kTuningTab, std::make_unique<TuningTab> (p, as), "tuningTab" };
        for (auto& o : own) { addChildComponent (*o.page); o.page->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); o.page->toBack(); o.page->setComponentID (o.id); }
        back = std::make_unique<PencilButton> (as, [] { return u8 ("\xe2\x86\x90 Synth"); }, [this] { goPage (0); }, kPaper);
        slotPager = std::make_unique<PencilButton> (as, [this] { return u8 (slotPage == 0 ? "Verbindungen 9-16 \xe2\x86\x92" : slotPage == 1 ? "Verbindungen 17-24 \xe2\x86\x92" : "\xe2\x86\x90 Verbindungen 1-8"); }, [this] { slotPage = (slotPage + 1) % 3; setTab (tab); });
        addChildComponent (*slotPager); slotPager->setBounds (410, 434, 220, 36);
        static const char* const views[] = { "Kurven", "Schritte", "LFO 3 / H\xc3\xbcllkurven" };
        for (int i = 0; i < 3; ++i)
        {
            moveTabs[i] = std::make_unique<PencilButton> (as, [this, i] { return String (i == moveView ? "* " : "") + u8 (views[i]); }, [this, i] { showMove (i); }, kPaper);
            addChildComponent (*moveTabs[i]); moveTabs[i]->setBounds (36 + i * 150, 58, i == 2 ? 200 : 142, 32);
        }
        for (int i = 0; i < 2; ++i) { curves[i] = std::make_unique<CurveEditor> (p, as, i); addChildComponent (*curves[i]); curves[i]->setBounds (36 + i * 458, 98, 430, 172); }
        steps = std::make_unique<StepEditor> (p, as); addChildComponent (*steps); steps->setBounds (36, 98, 888, 172);
        suggest = std::make_unique<PencilButton> (as, [] { return String ("Muster vorschlagen"); }, [this] { suggestPattern(); });
        static const char* const sequences[] = { "Euklid", "Fibonacci", "Collatz", "Pi" };
        sequence = std::make_unique<PencilButton> (as, [this] { return "Zahlen: " + String (sequences[seq]); }, [this] { seq = (seq + 1) % wts::kNumStepSequences; variant = 0; });
        addChildComponent (*suggest); addChildComponent (*sequence); suggest->setBounds (36, 424, 190, 38); sequence->setBounds (236, 424, 180, 38);
        for (int i = 0; i < 2; ++i) { waves[i] = std::make_unique<WaveDisplay> (p, as, i, true); addChildComponent (*waves[i]); waves[i]->setBounds (36 + i * 454, 336, 434, 150); waves[i]->setComponentID ("wave" + String (i + 1)); }
        for (int i = 0; i < 2; ++i) { filters[i] = std::make_unique<FilterDisplay> (p, as, i, true); addChildComponent (*filters[i]); filters[i]->setBounds (36 + i * 454, 336, 434, 150); filters[i]->setComponentID ("filter" + String (i + 1)); }
        for (int i = 0; i < 3; ++i) moveTabs[i]->setComponentID ("view" + String (i));
        slotPager->setComponentID ("slotPager"); suggest->setComponentID ("suggest"); steps->setComponentID ("steps"); curves[0]->setComponentID ("curve1"); curves[1]->setComponentID ("curve2");
        addAndMakeVisible (*back); back->setBounds (40, 540, 120, 38);
        addChildComponent (choices); choices.setBounds (24, 58, 912, 484); choices.setComponentID ("choices");
        setInterceptsMouseClicks (false, true);
    }
    struct Item { DetailTile t; int page; Rectangle<int> r; int w; Component* w_; int sub = 0; std::atomic<float>* sw = nullptr; bool whenOn = false; };
    void wire (int k, bool via, int source)      // chosen from the sheet or dropped on the row
    {
        const int to = moves.wire (k, via, source); if (to == k) return;
        if (to >= 0) { slotPage = to / 8; setTab (tab); }
        else
        {
            moves.alert (u8 ("Alle 8 erweiterten Mod-Pl\xc3\xa4tze (17\xe2\x80\x93" "24) belegt"));
            moves.flash ({ 36, 112 + (k & 7) * 40, 540, 32 });
        }
        moves.say (moves.moved (to), to >= 0 ? Point<int> (330, 74 + (to & 7) * 40) : Point<int> (330, 74 + (k & 7) * 40));
    }
    bool shows (const Item& it) const { return it.page == tab && (tab != kMoveTab || it.sub == moveView) && (tab != kModTab || slotPage < 2); }      // the connections 17 to 24 need the right half for bend and map
    void setTab (int t)
    {
        choices.setVisible (false);
        tab = t; lastOf[groupOf (t)] = t; for (int k = 0; k < kTabs; ++k) tabs[k]->setVisible (groupOf (k) == groupOf (t)); stepBack();
        for (auto& it : items) it.w_->setVisible (shows (it));
        for (auto& w : slotW) w.first->setVisible (t == kModTab && w.second == slotPage);
        slotPager->setVisible (t == kModTab); sound->setVisible (t == kSoundTab); fx->setVisible (t == kFxTab); if (t == kFxTab) fx->show(); korn->setVisible (t == kKornTab); table->setVisible (t == kTableTab); for (auto& o : own) o.page->setVisible (t == o.tab);
        for (auto& m : moveTabs) m->setVisible (t == kMoveTab);
        for (auto& c : curves) c->setVisible (t == kMoveTab && moveView == 0);
        for (auto& w : waves) w->setVisible (t == kWarpTab); for (auto& f : filters) f->setVisible (t == kKindTab);
        steps->setVisible (t == kMoveTab && moveView == 1); suggest->setVisible (steps->isVisible()); sequence->setVisible (steps->isVisible());
        repaint();
    }
    static constexpr int kGroups = 5, kPerGroup = 7, kOrder[kGroups][kPerGroup] = { { 0, 6, 21, 10, 8, 13, 14 }, { 1, 11, 12, 20, -1, -1, -1 }, { 2, 7, 15, 16, 17, -1, -1 }, { 9, -1, -1, -1, -1, -1, -1 }, { 3, 4, 5, 18, 19, -1, -1 } };
    static int groupOf (int t) { for (int k = 0; k < kGroups; ++k) for (int i : kOrder[k]) if (i == t) return k; return 0; }
    bool idle (const Item& it) const { return it.sw != nullptr && (it.sw->load() < 0.5f) != it.whenOn; }      // its function is off
    void stepBack() { for (auto& it : items) if (it.page == tab && it.sw != nullptr) { const float a = idle (it) ? 0.5f : 1.0f; if (it.w_->getAlpha() != a) it.w_->setAlpha (a); } }
    void showMove (int view) { moveView = view; setTab (kMoveTab); }        // 0 curves, 1 steps, 2 LFO 3 and envelopes
    static Rectangle<int> movePlace (int i)
    {
        if (i >= 30) return { (i == 30 ? 36 : 494) + 225, 316 + 2 * 52, 0, 0 };
        if (i < 10) { const int k = i % 5; return { (i < 5 ? 36 : 494) + (k % 2) * 225, 316 + (k / 2) * 52, 0, 0 }; }
        if (i < 16) return { 36 + ((i - 10) % 4) * 225, 316 + ((i - 10) / 4) * 52, 0, 0 };
        if (i < 22) return { 36 + ((i - 16) % 4) * 225, 134 + ((i - 16) / 4) * 60, 0, 0 };
        return { 36 + ((i - 22) % 4) * 225, 344 + ((i - 22) / 4) * 60, 0, 0 };
    }
    void suggestPattern()
    {
        float v[wts::kMaxSteps]; auto& follow = *proc.apvts.getParameter ("step_follow"); const int n = roundToInt (proc.apvts.getRawParameterValue ("step_n")->load());
        const int used = wts::suggestSteps (seq, variant, n, v); ++variant;
        if (follow.getValue() > 0.5f) setIntParam (follow, 0.0f);                    // the suggestion fills the own steps, so they have to play
        steps->fill (v, n);
        told = seq == wts::sqEuclid ? "Euklid: " + String (used) + " in " + String (n) : seq == wts::sqFibonacci ? "Fibonacci modulo " + String (used) : seq == wts::sqCollatz ? "Collatz ab " + String (used) : "Pi ab Stelle " + String (used + 1);
    }
    void look() override { stepBack(); Pen pen { nullptr, assets, {} }; write (pen); list.look (*this, std::move (pen.list)); }
    void paint (Graphics& g) override { Pen pen { &g, assets, {} }; write (pen); list.painted (pen.list); }
    void write (Pen& pen) const
    {
        auto text = [&] (const String& t, Rectangle<int> r, float h, Colour c, Justification j = Justification::centredLeft) { pen.text (t, r, h, c, j, true); };
        text (u8 ("Klang-Details"), { 36, 4, 204, 50 }, 36.0f, kPaper);
        if (tab == kSoundTab || tab == kFxTab || tab == kKornTab || tab == kTableTab) return; for (auto& o : own) if (o.tab == tab) return;
        if (tab == kOsc2Tab)
        {
            text (u8 ("Oszillator 2  (vor Filter 1; Pegel 0 = aus, bei PM und Ring ist der Pegel die St\xc3\xa4rke)"), { 36, 74, 888, 22 }, 18.0f, kPaper);
            text (u8 ("Oszillator 3, Helligkeit im Anschlag (PM-H\xc3\xbc" "llkurve) und Raumbild"), { 36, 316, 888, 22 }, 18.0f, kInk);
        }
        if (tab == kKindTab) { text ("Filter 1", { 36, 312, 400, 22 }, 18.0f, kInk); text ("Filter 2", { 490, 312, 400, 22 }, 18.0f, kInk); }
        if (tab == kWarpTab) { text ("Oszillator 1", { 36, 64, 400, 22 }, 18.0f, kPaper); text ("Oszillator 2", { 36, 200, 400, 22 }, 18.0f, kPaper); text ("Welle 1", { 36, 312, 400, 22 }, 18.0f, kInk); text ("Welle 2", { 490, 312, 400, 22 }, 18.0f, kInk); }
        if (tab == kWayTab) { text (u8 ("Zerre je Note: Jede Stimme verzerrt f\xc3\xbcr sich, Akkorde bleiben klar"), { 36, 74, 888, 22 }, 18.0f, kPaper); text (u8 ("Welche Quelle geht durch welches Filter"), { 36, 290, 888, 22 }, 18.0f, kInk); }
        if (tab == kUniTab) { text ("Oszillator 1", { 36, 76, 400, 22 }, 18.0f, kPaper); text ("Oszillator 2", { 36, 154, 400, 22 }, 18.0f, kPaper); text (u8 ("F\xc3\xbcr beide Oszillatoren"), { 36, 284, 888, 22 }, 18.0f, kInk); }
        if (tab == kFmTab) { text ("Oszillator 1", { 36, 76, 400, 22 }, 18.0f, kPaper); text ("Oszillator 2", { 36, 154, 400, 22 }, 18.0f, kPaper); text (u8 ("Filterarten Formwandler (Y, Satz) und Doppelkamm (Y = Abstand)"), { 36, 284, 888, 22 }, 18.0f, kInk); text (u8 ("Das Filter wirkt auf den Oszillator zur\xc3\xbc" "ck"), { 36, 384, 888, 22 }, 18.0f, kInk); }
        for (auto& it : items)
        {
            if (! shows (it)) continue;
            const Colour c2 = (it.r.getY() < 270 ? kPaper : kInk).withMultipliedAlpha (idle (it) ? 0.55f : 1.0f);
            const Colour c = c2;
            String label = u8 (it.t.label);
            text (label, { it.r.getX(), it.r.getY(), it.page != kModTab ? it.w + 30 : 140, 20 }, 16.0f, c);
            if (it.t.kind == 0)
            {
                auto* pw = static_cast<ParamWidget*> (it.w_);
                text (shortValue (pw->param), { it.r.getX() + it.w + 4, it.r.getY() + 20, 50, 26 }, 14.0f, c2, Justification::centredLeft);
            }
        }
        if (tab == kModTab)
        {
            int stdUsed = 0, extUsed = 0; moves.slotCounts (stdUsed, extUsed);
            const String cap = "Standard: " + String (stdUsed) + "/16" + u8 ("  \xc2\xb7  Erweitert: ") + String (extUsed) + "/8";
            if (extUsed >= 8 || stdUsed >= 16)
            {
                pen.box ({ 612, 61, 314, 22 }, kInk.withAlpha (0.62f), 6.0f);
                pen.plain (cap, { 616, 61, 306, 22 }, 15.0f, Colour (0xffff7a5c), Justification::centredRight);
            }
            else
                pen.text (cap, { 610, 62, 316, 22 }, 15.0f, kPaper, Justification::centredRight, false);
            text ("Quelle", { 36, 86, 130, 22 }, 16.0f, kPaper); text ("Ziel", { 172, 86, 150, 22 }, 16.0f, kPaper);
            text ("Via (skaliert)", { 328, 86, 130, 22 }, 16.0f, kPaper); text ("Tiefe", { 464, 86, 110, 22 }, 16.0f, kPaper);
            if (slotPage == 2) { text ("Biegung", { 640, 86, 110, 22 }, 16.0f, kPaper); text ("Kennlinie", { 784, 86, 140, 22 }, 16.0f, kPaper); }
            for (int k = 8 * slotPage; k < 8 * slotPage + 8; ++k)
            {
                const int y = 112 + (k & 7) * 40; const Colour c = y < 262 ? kPaper : kInk;
                text (String (k + 1), { 14, y, 20, 32 }, 18.0f, c, Justification::centred);
                text (shortValue (*slotAmt[(size_t) k]), { 576, y, 54, 32 }, 14.0f, c, Justification::centredRight);
                if (slotPage == 2) text (shortValue (*slotCrv[(size_t) (k - wts::kOldModSlots)]), { 732, y, 48, 32 }, 14.0f, c, Justification::centredRight);
            }
            pen.note (u8 ("Eine Quelle von unten auf einen Regler ziehen, auch auf anderen Seiten; rechte Maustaste am Regler = Tiefe. Tiefe: Mitte = aus. Via = eine zweite Quelle regelt die Strecke. Verzerrung, Echo, Raum und LFO-1-Tempo folgen allen Stimmen zusammen."), { 36, 474, 596, 58 }, 17.0f, 3);
            if (slotPage == 2) pen.note (u8 ("Nur hier: neue Quellen (Chaos, LFO 4-6, Weg, Makros). Biegung = sanfter oder steiler Anfang. Kennlinie formt die Quelle um, etwa in Stufen."), { 640, 440, 296, 94 }, 17.0f, 5);
        }
        else if (tab == kMoveTab)
        {
            static const char* const hints[] = {
                "Punkt ziehen, an der Linie ziehen = Biegung, Doppelklick = Punkt setzen oder entfernen. Zu h\xc3\xb6ren \xc3\xbc" "ber eine Verbindung mit Quelle Curve 1 oder 2. Der bewegliche Punkt (heller Ring) folgt den Zielen \"Curve 1 Point X\" und \"Y\" der Verbindungen 17-24.",
                "Balken ziehen, rechte Maustaste = Null. Melodie folgen nimmt die T\xc3\xb6ne der Melodie-Seite mit versetzter L\xc3\xa4nge. Zu h\xc3\xb6ren \xc3\xbc" "ber eine Verbindung mit Quelle Steps.",
                "Quellen f\xc3\xbcr den Reiter Modulation: LFO 3, Env 3, Env 4. Running = l\xc3\xa4uft mit dem Takt des Hosts, Per Note = jede Note beginnt neu, Once = ein Durchlauf, dann Halt." };
            if (moveView == 2) { text ("LFO 3", { 36, 104, 300, 24 }, 20.0f, kPaper); text (u8 ("Zwei H\xc3\xbcllkurven je Note"), { 36, 316, 400, 24 }, 20.0f, kInk); }
            if (moveView == 1)
            {
                const int m = proc.followMelodyLength(); const String s = m > 0 ? String (proc.stepsLength()) + " Schritte gegen " + String (m) + " der Melodie: das Muster wandert" : told;
                text (s, { 430, 424, 490, 38 }, 18.0f, kInk);
            }
            pen.note (u8 (hints[moveView]), { 36, 480, 880, 48 }, 17.0f, 2);
        }
        else
        {
            static const char* const notes[kTabs] = {
                "Alle Regler hier stehen auf Aus/Neutral, bis du sie aufdrehst (Klang dann bitgleich wie ohne). Alles ungeh\xc3\xb6" "rt.",
                "Filter 2 liegt hinter Filter 1. Verzerrung, Echo, Chorus, Hall und alles Neue stehen im Reiter Effekte.",
                "",
                "",
                "Der Ausgangs-Trim gleicht die Lautst\xc3\xa4" "rke der Presets an; ein Presetwechsel stellt ihn neu ein.",
                "Delay und Einblenden z\xc3\xa4hlen ab jeder neuen Note (Legato startet nicht neu). Sie wirken nicht auf Verzerrung, Echo und Raum. Nur einmal = ein Durchlauf, dann Halt.",
                "PM = ein Oszillator verbiegt den anderen (Glocken, Tasten); die H\xc3\xbc" "llkurve macht den Anschlag hell. Breite: Osz 1 und 2 wandern gegenl\xc3\xa4" "ufig nach au\xc3\x9f" "en, der Bass bleibt mittig. Akkord auff\xc3\xa4" "chern: jede weitere Taste bekommt einen eigenen Platz.",
                "", "", "",
                "Zwei Verformer hintereinander verbiegen oder falten die Welle; das Bild zeigt, was herauskommt. Die St\xc3\xa4rken lassen sich modulieren. Im Prototyp geh\xc3\xb6rt: Sinusfalter, Biegen zur Mitte, Sync mit Fenster; alles andere ist ungeh\xc3\xb6rt. Umformen: Kurve 1 oder 2 aus Bewegung ist die Kennlinie, links die tiefsten Ausschl\xc3\xa4ge.",
                "Art \"Aus\" = das bisherige Filter. Ecke und Resonanz sind dieselben Regler wie auf der Synth-Seite, Var bedeutet bei jeder Art etwas anderes. Nebeneinander: beide Filter h\xc3\xb6ren dasselbe, Balance mischt. Oszillator bewegt Filter 1: nur bei Art \"Aus\", bis zu drei Oktaven auf und ab, so schnell wie der Ton selbst.",
                "Der Ort bestimmt, ob die Zerre vor, zwischen oder hinter den Filtern sitzt. In Reihe l\xc3\xa4uft Filter 1 weiter in Filter 2, und der Weg Filter 2 \xc3\xbc" "berspringt Filter 1. Direkt geht an allem vorbei, auch an Zerre und Hochpass. Nur Modulator ist nicht zu h\xc3\xb6ren. Grundton weg macht Platz f\xc3\xbcr den Sub, mit weniger Spitze als der Hochpass.", "", "", "", "", "", "", "",
                "Die Oszillatoren modulieren sich, ohne sich zu verstimmen; ganze Verh\xc3\xa4ltnisse klingen rein. Durch null ist am klarsten, Rauschen macht den Ton rau. Die R\xc3\xbc" "ckkopplung wird ab etwa 30 % rau, das ist Absicht. Alles ungeh\xc3\xb6rt.",
                "Die Verteilung sagt, wo zwischen den \xc3\xa4u\xc3\x9f" "ersten Kopien die \xc3\xbc" "brigen sitzen; Zufall w\xc3\xbcrfelt bei jeder Note neu. Au\xc3\x9f" "enkopien bei 0 l\xc3\xa4sst nur die Mitte. Seiten ausgeglichen: links und rechts gleich viel Hohes und Tiefes. Weich lesen hat keinen Knick zwischen zwei Bildern. Alles ungeh\xc3\xb6rt." };
            if (tab != 0) pen.note (u8 (notes[tab]), { 36, 486, 880, 44 }, 17.0f, 2);
        }
    }
    WTSynthProcessor& proc; const Assets& assets; MoveView& moves; std::function<void (int)> goPage; ChoiceSheet choices;
    std::vector<Item> items; std::vector<std::pair<Component*, int>> slotW; std::vector<RangedAudioParameter*> slotAmt, slotCrv; juce::OwnedArray<Component> owned;
    static constexpr int kTabs = 22, kFmTab = 20, kUniTab = 21, kChaosTab = 15, kPathTab = 16, kMacroTab = 17, kZoneTab = 18, kTuningTab = 19, kModTab = 2, kOsc2Tab = 6, kMoveTab = 7, kSoundTab = 8, kFxTab = 9, kWarpTab = 10, kKindTab = 11, kWayTab = 12, kKornTab = 13, kTableTab = 14; std::unique_ptr<TableTab> table; std::unique_ptr<SoundTab> sound; std::unique_ptr<FxTab> fx; std::unique_ptr<KornTab> korn; struct OwnPage { int tab = 0; std::unique_ptr<TilePage> page; const char* id = ""; }; OwnPage own[6];
    std::unique_ptr<PencilButton> slotPager, moveTabs[3], suggest, sequence; std::unique_ptr<CurveEditor> curves[2]; std::unique_ptr<StepEditor> steps;
    int slotPage = 0, moveView = 0, seq = 0, variant = 0; String told; PageList list;
    std::unique_ptr<WaveDisplay> waves[2];                                  // on the page of the shapers
    std::unique_ptr<FilterDisplay> filters[2];                              // on the page of the filter kinds
    std::unique_ptr<PencilButton> tabs[kTabs], groups[kGroups], back; int tab = 0, lastOf[kGroups] {};
};

// ---------------------------------------------------------------- sources to drag onto a control
struct SourceStrip final : Component
{
    SourceStrip (MoveView& v, const Assets& a, std::function<void (Point<int>)> drop) : view (v), assets (a), onDrop (std::move (drop)) {}
    // Three pages: movement first, then what the hands do; the newer movements; the further macros. The last place turns the page.
    static constexpr int kCols = 9, kCount = 17, kPages = 3; int page_ = 0;
    int sourceAt (int i) const
    {
        static const int order[kPages][kCount] = { { 3, 4, 12, 15, 16, 17, 1, 2, 13, 14, 5, 6, 7, 11, 8, 9, 10 },
            { wts::srcChaos1X, wts::srcChaos1Y, wts::srcChaos2X, wts::srcChaos2Y, wts::srcPathX, wts::srcPathY, wts::srcLfo4, wts::srcLfo5, wts::srcLfo6, wts::srcAlternate, wts::srcDice, wts::srcVoice, wts::srcActive, wts::srcCard },
            { wts::srcMacro3, wts::srcMacro3 + 1, wts::srcMacro3 + 2, wts::srcMacro3 + 3, wts::srcMacro3 + 4, wts::srcMacro8 } };
        return order[page_][i];
    }
    Rectangle<int> cell (int i) const { const int w = getWidth() / kCols; return { (i % kCols) * w, (i / kCols) * 24, w - 4, 22 }; }
    int at (Point<int> p) const { for (int i = 0; i < kCount; ++i) if (sourceAt (i) > 0 && cell (i).contains (p)) return i; return -1; }
    void paint (Graphics& g) override
    {
        for (int i = 0; i < kCount; ++i)
        {
            if (sourceAt (i) == 0) continue; const auto c = cell (i); const bool on = view.dragged == sourceAt (i);
            g.setColour (on ? kAmber.withAlpha (0.85f) : kInk.withAlpha (0.55f)); g.fillRoundedRectangle (c.toFloat(), 6.0f);
            g.setColour (on ? kInk : kAmber); g.drawRoundedRectangle (c.toFloat().reduced (0.6f), 6.0f, 1.0f);
            g.setColour (on ? kInk : kPaper); g.setFont (handFont (assets, 16.0f)); g.drawFittedText (view.sourceName (sourceAt (i)), c.reduced (2, 0), Justification::centred, 1, 0.7f);
        }
        const auto c = cell (kCount); g.setColour (kPaper); g.setFont (handFont (assets, 16.0f)); g.drawRoundedRectangle (c.toFloat().reduced (0.6f), 6.0f, 1.0f); g.drawText (u8 (page_ == kPages - 1 ? "\xe2\x86\x90 zur\xc3\xbc" "ck" : "mehr \xe2\x86\x92"), c, Justification::centred, false);
    }
    Point<int> page (const MouseEvent& e) const { return e.getPosition() + getPosition(); }
    void mouseDown (const MouseEvent& e) override { if (cell (kCount).contains (e.getPosition())) { page_ = (page_ + 1) % kPages; repaint(); return; } const int i = at (e.getPosition()); if (i >= 0) { view.dragged = sourceAt (i); view.dragFrom = cell (i).getCentre() + getPosition(); view.dragAt = page (e); getParentComponent()->repaint(); } }
    void mouseDrag (const MouseEvent& e) override { if (view.dragged > 0) { view.dragAt = page (e); getParentComponent()->repaint(); } }
    void mouseUp (const MouseEvent& e) override { if (view.dragged > 0) { view.dragAt = page (e); onDrop (view.dragAt); view.dragged = 0; getParentComponent()->repaint(); } }
    MoveView& view; const Assets& assets; std::function<void (Point<int>)> onDrop;
};

struct MoveOverlay final : Component, Live
{
    MoveOverlay (MoveView& v, const Assets& a, std::function<std::vector<std::pair<Rectangle<int>, String>>()> places) : view (v), assets (a), dropPlaces (std::move (places)) { setInterceptsMouseClicks (false, false); }
    Rectangle<int> labelPlace (const String& t, Point<int> at) const
    {
        const int w = (int) std::ceil (GlyphArrangement::getStringWidth (handFont (assets, 18.0f), t)) + 20, h = 26;
        return { jlimit (6, getWidth() - w - 6, at.x - w / 2), jlimit (6, getHeight() - h - 6, at.y + 2), w, h };
    }
    void label (Graphics& g, const String& t, Point<int> at) const
    {
        const auto f = handFont (assets, 18.0f); const auto r = labelPlace (t, at);
        g.setColour (kInk.withAlpha (0.9f)); g.fillRoundedRectangle (r.toFloat(), 7.0f); g.setColour (kAmber); g.drawRoundedRectangle (r.toFloat().reduced (0.7f), 7.0f, 1.2f); g.setColour (kPaper); g.setFont (f); g.drawText (t, r, Justification::centred, false);
    }
    void paint (Graphics& g) override
    {
        if (view.flashTicks > 0 && ! view.flashRect.isEmpty())
        {
            const auto r = view.flashRect.toFloat().expanded (3.0f);
            g.setColour (Colour (0xffff7a5c).withAlpha (0.24f)); g.fillRoundedRectangle (r, 8.0f);
            g.setColour (Colour (0xffff7a5c)); g.drawRoundedRectangle (r, 8.0f, 2.4f);
        }
        if (view.dragged > 0)
        {
            const auto places = dropPlaces(); String under;
            for (auto& p : places) { const bool in = p.first.contains (view.dragAt); const auto r = p.first.toFloat().expanded (3.0f); if (in) { under = p.second; g.setColour (kAmber.withAlpha (0.3f)); g.fillRoundedRectangle (r, 9.0f); } g.setColour (kAmber.withAlpha (in ? 1.0f : 0.75f)); g.drawRoundedRectangle (r, 9.0f, in ? 2.4f : 1.3f); }
            const auto a = view.dragFrom.toFloat(), b = view.dragAt.toFloat(); pencilLine (g, { a, a + (b - a) * 0.33f, a + (b - a) * 0.66f, b }, kAmber, 2.2f, 4.0f);
            label (g, view.sourceName (view.dragged) + u8 (" \xe2\x86\x92 ") + (under.isEmpty() ? String ("auf einen umrandeten Regler ziehen") : under), view.dragAt + Point<int> (0, view.dragAt.y > 90 ? -44 : 20));
        }
        else if (view.saidFor > 0) label (g, view.said, view.saidAt);
        said.painted (current());
    }
    struct Saying { String t; Point<int> at; bool operator== (const Saying& o) const { return t == o.t && at == o.at; } };
    struct OverlayState { Saying s; Rectangle<int> flash; bool operator== (const OverlayState& o) const { return s == o.s && flash == o.flash; } };
    OverlayState current() const { return { view.dragged > 0 || view.saidFor <= 0 ? Saying {} : Saying { view.said, view.saidAt }, view.flashTicks > 0 ? view.flashRect : Rectangle<int> {} }; }
    void look() override                                               // the label and flash come, change and go; while a source is carried, the mouse repaints everything
    {
        const bool known = said.sure; const auto was = said.last, now = current(); if (! said.due (now)) return;
        if (! known) { repaint(); return; }
        for (auto* x : { &was.s, &now.s }) if (x->t.isNotEmpty()) repaint (labelPlace (x->t, x->at).expanded (2));
        for (auto* f : { &was.flash, &now.flash }) if (! f->isEmpty()) repaint (f->expanded (6));
    }
    MoveView& view; const Assets& assets; std::function<std::vector<std::pair<Rectangle<int>, String>>()> dropPlaces; Drawn<OverlayState> said;
};

// ---------------------------------------------------------------- content (logical 960x600)
#if WTSYNTH_FX
 #include "PluginEditorInput.h"
#else
struct WTSynthEditor::Content final : Component, FileDragAndDropTarget
{
    // an audio file dropped anywhere on the window becomes the sound of the chosen slot; on the page "Effekte", with "Eigener Raum" in front or under the mouse, it becomes the room
    bool isInterestedInFileDrag (const StringArray& f) override { return ! f.isEmpty() && SoundTab::wanted (f[0]); }
    bool forRoom (int x, int y) const { return proc.uiPage.load() == 12 && detail->fx->takesDrop ({ x, y }); }
    void fileDragEnter (const StringArray&, int x, int y) override { if (! forRoom (x, y)) { setPage (11); mark (true); } }
    void fileDragExit (const StringArray&) override { if (proc.uiPage.load() == 11) mark (false); }
    void filesDropped (const StringArray& f, int x, int y) override
    {
        if (forRoom (x, y)) { for (auto& n : f) if (SoundTab::wanted (n)) { detail->fx->drop (File (n), { x, y }); break; } return; }
        setPage (11); mark (false); Array<File> files; for (auto& n : f) if (SoundTab::wanted (n)) files.add (File (n));
        for (int i = 0; i < 2; ++i) if (detail->sound->slotBtn[i]->getBounds().contains (x, y)) detail->sound->pick (i);
        detail->sound->take (files);
    }
    void mark (bool on) { detail->sound->browse (false); detail->sound->picture->dropHere = on; detail->sound->repaint(); }
    explicit Content (WTSynthProcessor& p) : proc (p), moves (p)
    {
        setComponentID ("content");
        auto& s = p.apvts;
        auto prm = [&] (const char* id) -> RangedAudioParameter& { return *s.getParameter (id); };
        auto addKnob = [&] (const char* id, Rectangle<int> r, const char* label)
        {
            auto* k = knobs.add (new Knob (prm (id), assets)); addAndMakeVisible (k); k->setBounds (r);
            labels.push_back ({ id, u8 (label), r });
        };
        addKnob ("cutoff",      { 40, 392, 112, 112 }, "Cutoff");
        addKnob ("resonance",   { 182, 402, 96, 96 },  "Resonanz");
        addKnob ("flt_env_amt", { 300, 402, 96, 96 },  "Filter-H\xc3\xbcllk.");
        addKnob ("drive",       { 418, 402, 96, 96 },  "Verzerrung");
        addKnob ("master",      { 536, 402, 96, 96 },  "Lautst\xc3\xa4rke");

        auto* wt = sliders.add (new PebbleSlider (prm ("wt_pos"), assets, true)); addAndMakeVisible (wt); wt->setBounds (40, 326, 360, 24);
        labels.push_back ({ "wt_pos", "", { 40, 326, 360, 24 } });
        auto* alive = sliders.add (new PebbleSlider (prm ("timbre_drift"), assets, false)); addAndMakeVisible (alive); alive->setBounds (272, 298, 128, 24);   // next to the waveform: how much a held note lives

        for (int i = 0; i < 3; ++i)
        {
            auto* f = flowers.add (new FlowerSwitch (prm ("filter_mode"), assets, i, 3, {})); addAndMakeVisible (f);
            f->setBounds (440 + i * 66, 314, 60, 60);
        }
        const char* sfx[4] = { "_a", "_d", "_s", "_r" };
        for (int col = 0; col < 2; ++col)
            for (int i = 0; i < 4; ++i)
            {
                const String id = String (col == 0 ? "amp" : "flt") + sfx[i];
                auto* sl = sliders.add (new PebbleSlider (prm (id.toRawUTF8()), assets, false)); addAndMakeVisible (sl);
                const int x = col == 0 ? 665 : 805, y = 332 + i * 53;
                sl->setBounds (x, y, 120, 24);
                labels.push_back ({ id, String::charToString ((juce_wchar) "ADSR"[i]), { x - 22, y, 20, 24 } });
            }
        // melody generator strip (bottom): on/off bud, profile, dice (new melody), buildup slider
        {
            toMelody = std::make_unique<PencilButton> (assets, [] { return u8 ("Melodie \xe2\x86\x92"); }, [this] { setPage (1); }, kPaper);
            addAndMakeVisible (*toMelody); toMelody->setBounds (40, 540, 128, 38);
            toSound = std::make_unique<PencilButton> (assets, [] { return u8 ("Kl\xc3\xa4nge \xe2\x86\x92"); }, [this] { setPage (2); }, kPaper);
            addAndMakeVisible (*toSound); toSound->setBounds (172, 540, 128, 38);
            toDetail = std::make_unique<PencilButton> (assets, [] { return u8 ("Details \xe2\x86\x92"); }, [this] { setPage (3); }, kPaper);
            addAndMakeVisible (*toDetail); toDetail->setBounds (304, 540, 128, 38);
            toRecording = std::make_unique<PencilButton> (assets, [] { return u8 ("Aufnahme \xe2\x86\x92"); }, [this] { setPage (11); }, kPaper);
            addAndMakeVisible (*toRecording); toRecording->setBounds (436, 540, 140, 38); toRecording->setComponentID ("toRecording");
            auto* ac = sliders.add (new PebbleSlider (prm ("accent"), assets, false)); addAndMakeVisible (ac); ac->setBounds (846, 548, 90, 24); accentSlider = ac;
        }
        // voices strip (top, on the sea): mode, glide, unison, detune, stereo spread, pitch envelope; tone (before the distortion) left of it
        {
            auto sld = [&] (const char* id, int x, int w) { auto* sl = sliders.add (new PebbleSlider (prm (id), assets, false)); addAndMakeVisible (sl); sl->setBounds (x, 27, w, 24); labels.push_back ({ id, "", { x, 27, w, 24 } }); };
            auto* vm = profileButtons.add (new ProfileButton (prm ("voice_mode"), assets)); vm->ink = kPaper; addAndMakeVisible (vm); vm->setBounds (356, 24, 82, 30);
            sld ("glide", 442, 72);
            auto* un = profileButtons.add (new ProfileButton (prm ("unison"), assets)); un->ink = kPaper; addAndMakeVisible (un); un->setBounds (518, 24, 38, 30);
            sld ("detune", 560, 68); sld ("spread", 632, 68); sld ("pitch_env_amt", 704, 68); sld ("pitch_env_ms", 776, 68);
            sld ("tone", 160, 130);
        }
        // effects row (between the displays and the knobs): distortion mode, echo
        {
            auto* dm = profileButtons.add (new ProfileButton (prm ("drive_mode"), assets)); dm->ink = kPaper; addAndMakeVisible (dm); dm->setBounds (40, 246, 100, 28);
            auto slider = [&] (const char* id, int x, int w) { auto* sl = sliders.add (new PebbleSlider (prm (id), assets, false)); addAndMakeVisible (sl); sl->setBounds (x, 248, w, 24); labels.push_back ({ id, "", { x, 248, w, 24 } }); };
            slider ("echo_mix", 190, 110);
            auto* sy = profileButtons.add (new ProfileButton (prm ("echo_sync"), assets)); sy->ink = kPaper; addAndMakeVisible (sy); sy->setBounds (316, 246, 70, 28);
            slider ("echo_time", 400, 110); slider ("echo_fb", 530, 110); slider ("echo_lp", 660, 110); slider ("echo_hp", 790, 110);
        }
        // sub oscillator and LFO row (between the displays and the effects row)
        {
            auto btn = [&] (const char* id, int x, int w) { auto* b = profileButtons.add (new ProfileButton (prm (id), assets)); b->ink = kPaper; addAndMakeVisible (b); b->setBounds (x, 186, w, 28); };
            auto sld = [&] (const char* id, int x, int w) { auto* sl = sliders.add (new PebbleSlider (prm (id), assets, false)); addAndMakeVisible (sl); sl->setBounds (x, 188, w, 24); labels.push_back ({ id, "", { x, 188, w, 24 } }); };
            sld ("sub_level", 40, 110); btn ("sub_wave", 160, 84); btn ("sub_oct", 254, 50); btn ("sub_bypass", 314, 90);
            btn ("lfo_dest", 440, 90); btn ("lfo_shape", 540, 90); sld ("lfo_rate", 640, 100); btn ("lfo_sync", 750, 76); sld ("lfo_depth", 836, 84);
        }
        auto addDisp = [&] (Display* d, int x) { displays.add (d); addAndMakeVisible (d); d->setBounds (x, 62, 280, 84); };
        addDisp (new WaveDisplay (p, assets), 40);
        addDisp (new FilterDisplay (p, assets), 340);
        addDisp (new EnvDisplay (s, assets), 640);
        about = std::make_unique<AboutPanel> (assets); addChildComponent (*about); about->setBounds (60, 60, 840, 456); about->setComponentID ("about");
        info = std::make_unique<InfoButton> (assets, [this] { about->setVisible (true); about->toFront (false); });
        addAndMakeVisible (*info); info->setBounds (300, 34, 50, 22);
        melody = std::make_unique<MelodyPage> (p, assets, [this] { setPage (0); });
        addChildComponent (*melody); melody->setBounds (0, 0, kLogicalW, kLogicalH);
        sound = std::make_unique<SoundPage> (p, assets, [this] { setPage (0); });
        addChildComponent (*sound); sound->setBounds (0, 0, kLogicalW, kLogicalH);
        detail = std::make_unique<DetailPage> (p, assets, moves, [this] (int pg) { setPage (pg); });
        addChildComponent (*detail); detail->setBounds (0, 0, kLogicalW, kLogicalH);
        strip = std::make_unique<SourceStrip> (moves, assets, [this] (Point<int> at) { drop (at); }); addChildComponent (*strip); strip->setComponentID ("sources");
        toMoves = std::make_unique<PencilButton> (assets, [this] { return String (stripOpen ? "Fertig" : "Modulation"); }, [this] { stripOpen = ! stripOpen; setPage (0); }, kPaper); toMoves->setComponentID ("toMoves");
        addChildComponent (*toMoves);
        overlay = std::make_unique<MoveOverlay> (moves, assets, [this] { return dropPlaces(); }); addAndMakeVisible (*overlay); overlay->setBounds (0, 0, kLogicalW, kLogicalH);
        history = std::make_unique<HistoryButtons> (p, assets); addAndMakeVisible (*history);
        mono = std::make_unique<MonoButton> (p.mono, assets); addAndMakeVisible (*mono);
        meter = std::make_unique<OutputMeter> (p, assets); addAndMakeVisible (*meter);
        quality = std::make_unique<QualityBadge> (prm ("osc_os"), assets); addAndMakeVisible (*quality);
        statusBar = std::make_unique<StatusBar> (assets); addAndMakeVisible (*statusBar); statusBar->setBounds (24, 582, 912, 18);
        moves.onAlert = [this] (const String& msg) { statusBar->alert (msg); };
        entry = std::make_unique<ValueEntry> (assets); addChildComponent (*entry); entry->setComponentID ("valueEntry");
        paramMenu = std::make_unique<ParamMenu> (p, assets, [this] (ParamWidget& t) { entry->open (t, getLocalArea (&t, t.getLocalBounds()), getLocalBounds()); });
        addChildComponent (*paramMenu);
        std::function<void (Component&)> typing = [&] (Component& c)
        {
            if (auto* pw = dynamic_cast<ParamWidget*> (&c))
            {
                pw->statusBar = statusBar.get();
                if (dynamic_cast<Knob*> (&c) != nullptr || dynamic_cast<PebbleSlider*> (&c) != nullptr)
                {
                    const auto* q = dynamic_cast<AudioProcessorParameterWithID*> (&pw->param); const String id = q != nullptr ? q->paramID : String();
                    pw->percent = (pw->getParentComponent() == this && wts::entry::percentOnMainPage (id)) || (dynamic_cast<SoundTab*> (pw->getParentComponent()) != nullptr && wts::entry::percentOnSoundPage (id));
                    pw->typeIn = [this] (ParamWidget& t) { entry->open (t, getLocalArea (&t, t.getLocalBounds()), getLocalBounds()); };
                    pw->openMenu = [this] (ParamWidget& t) { paramMenu->open (t, getLocalArea (&t, t.getLocalBounds()), getLocalBounds(), &moves); };
                }
            }
            for (auto* k : c.getChildren()) typing (*k);
        };
        typing (*this);
        std::function<void (Component&)> collect = [&] (Component& c) { if (auto* w = dynamic_cast<ParamWidget*> (&c)) { w->watch (moves); auto* q = dynamic_cast<AudioProcessorParameterWithID*> (&w->param); if (w->view != nullptr || (q != nullptr && q->paramID.startsWith ("m") && (q->paramID.endsWith ("_src") || q->paramID.endsWith ("_via")))) places.push_back (w); } for (auto* k : c.getChildren()) collect (*k); };
        collect (*this); moves.update();
        std::function<void (Component&)> gather = [&] (Component& c) { if (auto* l = dynamic_cast<Live*> (&c)) lives.push_back ({ &c, l }); for (auto* k : c.getChildren()) gather (*k); }; gather (*this);      // a page comes before its widgets: it may show and hide them
        setInterceptsMouseClicks (false, true);
        setPage (p.uiPage.load());
    }

    void dismissMenuIfOutside (Component* hit)
    {
        if (paramMenu != nullptr && paramMenu->isVisible() && hit != paramMenu.get() && ! paramMenu->isParentOf (hit))
            paramMenu->close();
    }

    // --- sources dragged onto controls
    bool shown (const Component* c) const { for (; c != nullptr && c != this; c = c->getParentComponent()) if (! c->isVisible()) return false; return true; }
    std::vector<std::pair<Rectangle<int>, String>> dropPlaces()
    {
        std::vector<std::pair<Rectangle<int>, String>> v;
        for (auto* w : places) if (shown (w)) v.push_back ({ getLocalArea (w, w->getLocalBounds()), w->view != nullptr ? u8 (w->target->name) : u8 ("Verbindung ") + dynamic_cast<AudioProcessorParameterWithID&> (w->param).paramID.substring (1).upToFirstOccurrenceOf ("_", false, false) + (dynamic_cast<AudioProcessorParameterWithID&> (w->param).paramID.endsWith ("_via") ? ", Via" : ", Quelle") });
        return v;
    }
    void drop (Point<int> at)
    {
        for (auto* w : places)
        {
            if (! shown (w) || ! getLocalArea (w, w->getLocalBounds()).contains (at)) continue;
            if (w->view == nullptr) { const auto id = dynamic_cast<AudioProcessorParameterWithID&> (w->param).paramID; detail->wire (id.substring (1).upToFirstOccurrenceOf ("_", false, false).getIntValue() - 1, id.endsWith ("_via"), moves.dragged); return; }          // onto the table: source or via of that row
            const int k = moves.connect (moves.dragged, w->target->target);
            if (k < 0)
            {
                moves.flash (getLocalArea (w, w->getLocalBounds()));
                moves.alert (moves.dragged >= wts::kOldModSources ? u8 ("Alle 8 erweiterten Mod-Pl\xc3\xa4tze (17\xe2\x80\x93" "24) belegt") : u8 ("Alle 24 Mod-Pl\xc3\xa4tze belegt"));
            }
            moves.say (k < 0 ? (moves.dragged >= wts::kOldModSources ? moves.moved (-1) : u8 ("Alle 24 Verbindungen sind belegt (Details, Modulation)")) : moves.describe (k) + (moves.still (moves.dragged) ? u8 ("   steht noch still: im Reiter Bewegung zeichnen") : u8 ("   rechte Maustaste am Regler: Tiefe")), at + Point<int> (0, 16)); moves.update(); return;
        }
    }

    void setPage (int pg)
    {
        if (entry != nullptr) entry->close();
        if (paramMenu != nullptr) paramMenu->close();
        page = pg; proc.uiPage.store (pg);
        for (auto* c : getChildren())
            if (c != melody.get() && c != toMelody.get() && c != about.get() && c != sound.get() && c != toSound.get() && c != detail.get() && c != toDetail.get() && c != entry.get() && c != paramMenu.get() && c != history.get() && c != mono.get() && c != meter.get() && c != quality.get() && c != statusBar.get()) c->setVisible (pg == 0);
        toMelody->setVisible (pg == 0); toSound->setVisible (pg == 0); melody->setVisible (pg == 1); sound->setVisible (pg == 2);
        toDetail->setVisible (pg == 0); detail->setVisible (pg >= 3); if (pg >= 3) detail->setTab (pg - 3);
        proc.uiWantsRaw.store (pg >= 3 && detail->tab == DetailPage::kKornTab, std::memory_order_relaxed);
        const bool open = pg == 0 && stripOpen;                      // the simple page shows the sources only when asked to
        if (open) { toMelody->setVisible (false); toSound->setVisible (false); toDetail->setVisible (false); toRecording->setVisible (false); accentSlider->setVisible (false); }
        toMoves->setVisible (pg == 0); toMoves->setBounds (open ? 812 : 580, 540, open ? 124 : 128, 38);
        strip->setVisible (open || pg >= 3); strip->setBounds (open ? 40 : 252, 535, open ? 668 : 684, 46); overlay->setVisible (true);
        history->setBounds (pg == 0 ? 713 : 169, 536, HistoryButtons::kW, 44); history->toFront (false);
        if (pg >= 3)
        {
            mono->setBounds (800, 1, 100, MonoButton::kH / 2);
            quality->setBounds (902, 2, 32, 22);
            meter->setBounds (938, 4, OutputMeter::kW, OutputMeter::kH);
        }
        else if (pg == 0)
        {
            mono->setBounds (874, 6, MonoButton::kW, MonoButton::kH);
            quality->setBounds (302, 8, 46, 22);
            meter->setBounds (936, 6, OutputMeter::kW, OutputMeter::kH);
        }
        else if (pg == 1)
        {
            mono->setBounds (300, 6, MonoButton::kW, MonoButton::kH);
            quality->setBounds (258, 12, 38, 22);
            meter->setBounds (360, 6, OutputMeter::kW, OutputMeter::kH);
        }
        else
        {
            mono->setBounds (148, 6, MonoButton::kW, MonoButton::kH);
            quality->setBounds (640, 14, 42, 24);
            meter->setBounds (208, 6, OutputMeter::kW, OutputMeter::kH);
        }
        mono->toFront (false); quality->toFront (false); meter->toFront (false);
        statusBar->setBounds (24, 582, 912, 18); statusBar->toFront (false);
        statusBar->setPageName (pg == 0 ? String ("Synth") : pg == 1 ? String ("Melodie") : pg == 2 ? String (u8 ("Kl\xc3\xa4nge")) : String (u8 ("Klang-Details")));
        if (pg == 2) sound->syncCategory();
        if (pg != 0) about->setVisible (false);
        repaint();
    }
    void refresh()
    {
        if (page == 0) { Pen pen { nullptr, assets, {} }; write (pen); list.look (*this, std::move (pen.list)); }
        for (auto& l : lives) if (shown (l.first)) l.second->look();
        if (auto* c = entry->target.getComponent(); c != nullptr && ! shown (c)) entry->close();       // its control has gone (another tab or effect)
        if (auto* c = paramMenu->target.getComponent(); c != nullptr && ! shown (c)) paramMenu->close();
    }

    void tick()
    {
        moves.update();                                                // the widgets and the overlay see it in look()
    }

    void paint (Graphics& g) override
    {
        if (page != 0) return;                       // the melody and sound pages paint themselves
        Pen pen { &g, assets, {} }; write (pen); list.painted (pen.list);
    }
    void write (Pen& pen) const
    {
        pen.plain ("WT Synth", { 36, 4, 300, 50 }, 46.0f, kPaper, Justification::centredLeft);
        auto text = [&] (const String& t, Rectangle<int> r, float h, Colour c, Justification j = Justification::centred) { pen.text (t, r, h, c, j, false); };
        text (u8 ("Verzerrungsart"), { 30, 226, 120, 20 }, 15.0f, kPaper); text ("Echo", { 190, 226, 110, 20 }, 15.0f, kPaper); text ("Takt", { 316, 226, 70, 20 }, 15.0f, kPaper);
        text ("Zeit (frei)", { 400, 226, 110, 20 }, 15.0f, kPaper); text (u8 ("R\xc3\xbc" "ckkopplung"), { 530, 226, 110, 20 }, 15.0f, kPaper);
        text ("Echo Tiefpass", { 660, 226, 110, 20 }, 15.0f, kPaper); text ("Echo Hochpass", { 790, 226, 110, 20 }, 15.0f, kPaper);
        text ("Sub", { 40, 168, 110, 20 }, 15.0f, kPaper); text ("Sub Welle / Oktave", { 160, 168, 144, 20 }, 15.0f, kPaper); text ("Sub-Weg", { 314, 168, 90, 20 }, 15.0f, kPaper);
        text ("LFO Ziel / Form", { 440, 168, 190, 20 }, 15.0f, kPaper); text ("LFO Tempo", { 640, 168, 100, 20 }, 15.0f, kPaper); text ("Takt", { 750, 168, 76, 20 }, 15.0f, kPaper); text ("LFO Tiefe", { 836, 168, 84, 20 }, 15.0f, kPaper);
        text ("Stimmen", { 356, 4, 82, 20 }, 15.0f, kPaper); text ("Gleiten", { 442, 4, 72, 20 }, 15.0f, kPaper);
        text ("Unisono", { 510, 4, 52, 20 }, 15.0f, kPaper); text ("Verstimmung", { 556, 4, 76, 20 }, 15.0f, kPaper);
        text ("Breite", { 632, 4, 68, 20 }, 15.0f, kPaper); text ("Pitch-Drop", { 704, 4, 68, 20 }, 15.0f, kPaper); text ("Drop-Zeit", { 776, 4, 68, 20 }, 15.0f, kPaper);
        text ("Ton vor Verzerrung", { 150, 4, 150, 20 }, 15.0f, kPaper);
        if (! stripOpen) text ("Akzent", { 770, 544, 74, 30 }, 22.0f, kInk, Justification::centredRight);
        text ("Welle", { 40, 146, 280, 24 }, 20.0f, kPaper);
        text ("Filterkurve", { 340, 146, 280, 24 }, 20.0f, kPaper);
        text (u8 ("H\xc3\xbcllkurven  (wei\xc3\x9f: Lautst\xc3\xa4rke, gelb: Filter)"), { 640, 146, 280, 24 }, 17.0f, kPaper);

        text ("Wellenform", { 40, 296, 120, 26 }, 22.0f, kInk, Justification::centredLeft);
        text ("Lebendig  " + String (roundToInt (100.0f * proc.apvts.getRawParameterValue ("timbre_drift")->load())) + " %", { 150, 296, 118, 26 }, 20.0f, kInk, Justification::centredRight);
        const char* wts[4] = { "Sinus", "Dreieck", "S\xc3\xa4ge", "Rechteck" };
        for (int i = 0; i < 4; ++i)
            text (u8 (wts[i]), { 40 + 15 + (int) ((360 - 30) * i / 3.0) - 40, 352, 80, 22 }, 17.0f, kInk);
        text ("Filter", { 440, 286, 190, 26 }, 22.0f, kInk, Justification::centredLeft);
        const char* fm[3] = { "Tief", "Hoch", "Band" };
        for (int i = 0; i < 3; ++i) text (fm[i], { 440 + i * 66, 374, 60, 22 }, 17.0f, kInk);
        text (u8 ("Lautst\xc3\xa4rke-H\xc3\xbcllkurve"), { 645, 296, 160, 26 }, 18.0f, kInk, Justification::centredLeft);
        text (u8 ("Filter-H\xc3\xbcllkurve"), { 785, 296, 160, 26 }, 18.0f, kInk, Justification::centredLeft);

        for (const auto& l : labels)
        {
            if (l.text.isEmpty()) continue;
            const bool isKnob = l.bounds.getWidth() >= 96;
            if (l.id == "wt_pos") continue;
            if (isKnob)
            {
                text (l.text, { l.bounds.getX() - 10, l.bounds.getBottom() - 2, l.bounds.getWidth() + 20, 19 }, 19.0f, kInk);
                text (valueText (l.id), { l.bounds.getX() - 10, l.bounds.getBottom() + 15, l.bounds.getWidth() + 20, 17 }, 15.0f, kInk);
            }
            else
            {
                text (l.text, l.bounds, 18.0f, kInk);
                text (valueText (l.id), { l.bounds.getX(), l.bounds.getBottom() - 2, l.bounds.getWidth() + 22, 16 }, 14.0f, kInk);
            }
        }
    }

    String valueText (const String& id) const
    {
        const float v = proc.apvts.getRawParameterValue (id)->load();
        if (id == "cutoff")      return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (roundToInt (v)) + " Hz";
        if (id == "sub_level" || id == "lfo_depth") return String (roundToInt (v * 100.0f)) + " %";
        if (id == "lfo_rate")    return String (v, 2) + " Hz";
        if (id == "master")      return String (v, 1) + " dB";
        if (id == "flt_env_amt") return String (v, 1) + " Okt.";
        if (id.endsWithIgnoreCase ("_s") || id == "resonance" || id == "drive") return String (roundToInt (v * 100.0f)) + " %";
        if (id.endsWithIgnoreCase ("_a") || id.endsWithIgnoreCase ("_d") || id.endsWithIgnoreCase ("_r"))
            return v < 1.0f ? String (roundToInt (v * 1000.0f)) + " ms" : String (v, 2) + " s";
        return {};
    }

    struct Label { String id, text; Rectangle<int> bounds; };
    WTSynthProcessor& proc; MoveView moves; std::vector<ParamWidget*> places; std::vector<std::pair<Component*, Live*>> lives; PebbleSlider* accentSlider = nullptr; bool stripOpen = false;
    SharedResourcePointer<Assets> sharedAssets; const Assets& assets { *sharedAssets };
    OwnedArray<Knob> knobs; OwnedArray<PebbleSlider> sliders; OwnedArray<FlowerSwitch> flowers; OwnedArray<Display> displays; OwnedArray<BudToggle> buds; OwnedArray<ProfileButton> profileButtons; OwnedArray<DiceButton> dices;
    std::vector<Label> labels; PageList list;
    std::unique_ptr<AboutPanel> about; std::unique_ptr<InfoButton> info;
    std::unique_ptr<MelodyPage> melody; std::unique_ptr<SoundPage> sound; std::unique_ptr<DetailPage> detail; std::unique_ptr<PencilButton> toMelody, toSound, toDetail, toMoves, toRecording; std::unique_ptr<SourceStrip> strip; std::unique_ptr<MoveOverlay> overlay; std::unique_ptr<ValueEntry> entry; std::unique_ptr<ParamMenu> paramMenu; std::unique_ptr<MonoButton> mono; std::unique_ptr<OutputMeter> meter; std::unique_ptr<QualityBadge> quality; std::unique_ptr<StatusBar> statusBar; std::unique_ptr<HistoryButtons> history; int page = 0;
};

#endif

// ---------------------------------------------------------------- editor
WTSynthEditor::WTSynthEditor (WTSynthProcessor& p) : AudioProcessorEditor (p)
{
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);
    content->setBounds (0, 0, kLogicalW, kLogicalH);
    constrainer.setFixedAspectRatio ((double) kLogicalW / kLogicalH);
    constrainer.setSizeLimits (640, 400, 1920, 1200);
    setConstrainer (&constrainer);
    setResizable (true, true);
    setSize (kLogicalW, kLogicalH);
    setOpaque (true);
    setWantsKeyboardFocus (false);
    addMouseListener (this, true);
    startTimerHz (30);
}

WTSynthEditor::~WTSynthEditor() { stopTimer(); removeMouseListener (this); static_cast<WTSynthProcessor&> (processor).endEdits(); }
void WTSynthEditor::mouseDown (const juce::MouseEvent& e)
{
    if (content != nullptr) content->dismissMenuIfOutside (e.eventComponent);
}
// after the control under the mouse has finished its gesture: what the mouse did is one step of undo
void WTSynthEditor::mouseUp (const juce::MouseEvent& e)
{
    auto& proc = static_cast<WTSynthProcessor&> (processor); const bool dragged = e.mouseWasDraggedSinceMouseDown();
    // a knob never sets a value on a plain click (a slider does only without shift): whatever moved meanwhile was automation
    if (! dragged && e.getNumberOfClicks() < 2)
        if (auto* w = dynamic_cast<ParamWidget*> (e.eventComponent); w != nullptr && (dynamic_cast<Knob*> (w) != nullptr || (dynamic_cast<PebbleSlider*> (w) != nullptr && e.mods.isShiftDown())))
            proc.clickedWithoutMoving (w->param);
    proc.commitEdit (dragged);
}

juce::StringArray WTSynthEditor::controlledParameterIds() const
{
    juce::StringArray ids;
    std::function<void (const juce::Component&)> walk = [&] (const juce::Component& c)
    {
        if (auto* w = dynamic_cast<const ParamWidget*> (&c))
            if (auto* prm = dynamic_cast<const juce::AudioProcessorParameterWithID*> (&w->param)) ids.addIfNotAlreadyThere (prm->paramID);
        if (auto* m = dynamic_cast<const MultiParam*> (&c)) ids.addArray (m->paramIds());
        for (auto* ch : c.getChildren()) walk (*ch);
    };
    walk (*content);
    return ids;
}

float WTSynthEditor::displayScale() const noexcept
{
    float s = 1.0f;
    if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
        s = (float) d->scale;
    return juce::jlimit (1.0f, 3.0f, s);
}

void WTSynthEditor::rebuildBgCache()
{
    if (getWidth() <= 0 || getHeight() <= 0 || content == nullptr) return;
    const float s = displayScale();
    const int pw = juce::jmax (1, juce::roundToInt ((float) getWidth() * s));
    const int ph = juce::jmax (1, juce::roundToInt ((float) getHeight() * s));
    if (bgCache.isValid() && bgCache.getWidth() == pw && bgCache.getHeight() == ph && std::abs (bgScale - s) < 0.01f) return;
    bgScale = s;
    const int tile = juce::jmax (64, juce::roundToInt (256.0f * (float) pw / (float) kLogicalW));
    grainTile = content->assets.grain.rescaled (tile, tile, juce::Graphics::highResamplingQuality);
    bgCache = juce::Image (juce::Image::RGB, pw, ph, false);
    juce::Graphics bg (bgCache);
    bg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    bg.drawImage (content->assets.bg, bgCache.getBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    if (grainTile.isValid())
    {
        bg.setTiledImageFill (grainTile, 0, 0, 0.16f);
        bg.fillRect (bgCache.getBounds());
    }
}

void WTSynthEditor::resized()
{
    content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) kLogicalW));
    rebuildBgCache();
}

void WTSynthEditor::paint (juce::Graphics& g)
{
    if (bgCache.isValid())
    {
        if (bgCache.getWidth() == getWidth() && bgCache.getHeight() == getHeight())
        {
            g.drawImageAt (bgCache, 0, 0);
            return;
        }
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (bgCache, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
        return;
    }
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (content->assets.bg, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    if (grainTile.isValid())
    {
        g.setTiledImageFill (grainTile, 0, 0, 0.16f);
        g.fillRect (getLocalBounds());
    }
}

void WTSynthEditor::timerCallback()
{
    if (std::abs (displayScale() - bgScale) >= 0.01f) { rebuildBgCache(); repaint(); }
    content->tick();
    content->refresh();
}
