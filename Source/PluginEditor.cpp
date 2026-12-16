#include "PluginEditor.h"
#include "BinaryData.h"
#include "Wavetable.h"
#include "SvfFilter.h"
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
    Typeface::Ptr hand = Typeface::createSystemTypefaceFor (BinaryData::PatrickHandRegular_ttf, BinaryData::PatrickHandRegular_ttfSize);
};

Font handFont (const Assets& a, float h) { return FontOptions (a.hand).withHeight (h); }
String u8 (const char* s) { return String (CharPointer_UTF8 (s)); }

const Colour kPaper = Colour (0xfff6f0e2), kAmber = Colour (0xfff3c97a), kInk = Colour (0xff17231c);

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
struct ParamWidget : Component
{
    ParamWidget (RangedAudioParameter& prm, const Assets& as) : param (prm), assets (as)
    {
        attachment = std::make_unique<ParameterAttachment> (param, [this] (float v) { norm = param.convertTo0to1 (v); repaint(); }, nullptr);
        attachment->sendInitialUpdate();
    }
    void setNorm (float n, bool part)
    {
        norm = jlimit (0.0f, 1.0f, n);
        const float plain = param.convertFrom0to1 (norm);
        if (part) attachment->setValueAsPartOfGesture (plain); else attachment->setValueAsCompleteGesture (plain);
        repaint();
    }
    void resetToDefault() { setNorm (param.getDefaultValue(), false); }

    RangedAudioParameter& param;
    const Assets& assets;
    std::unique_ptr<ParameterAttachment> attachment;
    float norm = 0.0f;
};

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
    }
    void mouseDown (const MouseEvent&) override { attachment->beginGesture(); dragNorm = norm; }
    void mouseDrag (const MouseEvent& e) override
    {
        dragNorm += (float) (e.getDistanceFromDragStartY() * -1 - lastDy * -1) / (e.mods.isShiftDown() ? 1200.0f : 200.0f);
        lastDy = e.getDistanceFromDragStartY();
        setNorm (dragNorm, true);
    }
    void mouseUp (const MouseEvent&) override { lastDy = 0; attachment->endGesture(); }
    void mouseDoubleClick (const MouseEvent&) override { resetToDefault(); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { setNorm (norm + w.deltaY * 0.1f, false); }
    float dragNorm = 0.0f; int lastDy = 0;
};

struct PebbleSlider final : ParamWidget
{
    PebbleSlider (RangedAudioParameter& p, const Assets& a, bool longTrack) : ParamWidget (p, a), isLong (longTrack) {}
    float xFor (float n) const { const float pad = 15.0f; return pad + n * ((float) getWidth() - 2 * pad); }
    void paint (Graphics& g) override
    {
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (isLong ? assets.trackL : assets.trackS, getLocalBounds().toFloat(), RectanglePlacement::stretchToFit);
        const float d = 26.0f;
        g.drawImage (assets.pebble, Rectangle<float> (xFor (norm) - d * 0.5f, ((float) getHeight() - d) * 0.5f, d, d), RectanglePlacement::stretchToFit);
    }
    void setFromX (float x) { setNorm ((x - 15.0f) / ((float) getWidth() - 30.0f), true); }
    void mouseDown (const MouseEvent& e) override { attachment->beginGesture(); setFromX ((float) e.x); }
    void mouseDrag (const MouseEvent& e) override { setFromX ((float) e.x); }
    void mouseUp (const MouseEvent&) override { attachment->endGesture(); }
    void mouseDoubleClick (const MouseEvent&) override { resetToDefault(); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { setNorm (norm + w.deltaY * 0.1f, false); }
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
    Colour ink = kInk;
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (3.0f);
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
        attachment->setValueAsCompleteGesture ((float) ((cur + d + n) % n));
    }
    void mouseDown (const MouseEvent& e) override { step (e.mods.isRightButtonDown() ? -1 : 1); }
};

// Pencil-drawn die: click = new melody (both seeds re-rolled). Does not touch any sound parameter.
struct DiceButton final : Component
{
    DiceButton (RangedAudioParameter& a, RangedAudioParameter& b) : pa (a), pb (b) {}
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
    void mouseDown (const MouseEvent&) override
    {
        for (auto* prm : { &pa, &pb })
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) rng.nextInt (100000)));
            prm->endChangeGesture();
        }
    }
    RangedAudioParameter &pa, &pb; Random rng;
};

// ---------------------------------------------------------------- displays (drawn in code)
struct Display : Component
{
    Display (AudioProcessorValueTreeState& s, const Assets& a) : state (s), assets (a) {}
    float v (const char* id) const { return state.getRawParameterValue (id)->load(); }
    virtual float signature() const = 0;
    AudioProcessorValueTreeState& state; const Assets& assets; float lastSig = -1.0f;
    void frame (Graphics& g) const
    {
        g.setColour (Colours::black.withAlpha (0.18f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        std::vector<Point<float>> box { { 4, 4 }, { (float) getWidth() - 4, 4 }, { (float) getWidth() - 4, (float) getHeight() - 4 }, { 4, (float) getHeight() - 4 }, { 4, 4 } };
        pencilLine (g, box, kPaper.withAlpha (0.45f), 1.1f, 5.0f);
    }
};

struct WaveDisplay final : Display
{
    using Display::Display;
    float signature() const override { return v ("wt_pos"); }
    void paint (Graphics& g) override
    {
        frame (g);
        static const wts::WavetableSet set;
        const float w = (float) getWidth(), h = (float) getHeight(), pos = v ("wt_pos");
        std::vector<Point<float>> pts;
        for (int i = 0; i <= 160; ++i)
        {
            const float y = set.readMorph ((double) i / 160.0 * 0.9999, pos, 0);
            pts.push_back ({ 14.0f + (w - 28.0f) * (float) i / 160.0f, h * 0.5f - y * (h * 0.36f) });
        }
        std::vector<Point<float>> mid { { 14.0f, h * 0.5f }, { w - 14.0f, h * 0.5f } };
        pencilLine (g, mid, kPaper.withAlpha (0.25f), 0.9f, 2.0f);
        pencilLine (g, pts, kPaper, 2.0f, 11.0f);
    }
};

struct FilterDisplay final : Display
{
    using Display::Display;
    float signature() const override { return v ("cutoff") * 1.0f + v ("resonance") * 7919.0f + v ("filter_mode") * 104729.0f; }
    void paint (Graphics& g) override
    {
        frame (g);
        const float w = (float) getWidth(), h = (float) getHeight();
        const double fc = v ("cutoff"), k = wts::resonanceToDamping (v ("resonance"));
        const int mode = roundToInt (v ("filter_mode"));
        std::vector<Point<float>> pts;
        for (int i = 0; i <= 160; ++i)
        {
            const double f = 20.0 * std::pow (1000.0, (double) i / 160.0);          // 20 Hz .. 20 kHz
            const double x = f / fc, den = std::sqrt ((1 - x * x) * (1 - x * x) + k * k * x * x);
            const double mag = mode == 0 ? 1.0 / den : mode == 1 ? x * x / den : k * x / den;   // LP / HP / BP (unity at cutoff)
            const double db = jlimit (-42.0, 26.0, 20.0 * std::log10 (mag + 1e-9));
            pts.push_back ({ 14.0f + (w - 28.0f) * (float) i / 160.0f, h - 16.0f - (float) ((db + 42.0) / 68.0) * (h - 34.0f) });
        }
        const float y0 = h - 16.0f - (float) (42.0 / 68.0) * (h - 34.0f);
        pencilLine (g, { { 14.0f, y0 }, { w - 14.0f, y0 } }, kPaper.withAlpha (0.25f), 0.9f, 3.0f);
        pencilLine (g, pts, kPaper, 2.0f, 13.0f);
        const float cx = 14.0f + (w - 28.0f) * (float) (std::log10 (fc / 20.0) / 3.0);
        pencilLine (g, { { cx, 10.0f }, { cx, h - 10.0f } }, kAmber.withAlpha (0.5f), 1.0f, 4.0f);
    }
};

struct EnvDisplay final : Display
{
    using Display::Display;
    float signature() const override
    {
        float s = 0; int i = 1;
        for (const char* id : { "amp_a", "amp_d", "amp_s", "amp_r", "flt_a", "flt_d", "flt_s", "flt_r" }) s += v (id) * (float) (i++ * 31);
        return s;
    }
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
        const float w = (float) getWidth(), h = (float) getHeight();
        auto total = [&] (const char* p) { const String s (p); return v ((s + "_a").toRawUTF8()) + v ((s + "_d").toRawUTF8()) + v ((s + "_r").toRawUTF8()); };
        const float T = jmax (total ("amp"), total ("flt")) * 1.25f;
        pencilLine (g, curve ("flt", T, w, h), kAmber, 2.0f, 17.0f);
        pencilLine (g, curve ("amp", T, w, h), kPaper, 2.0f, 19.0f);
    }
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
        g.drawText ("WT Synth  " JucePlugin_VersionString, r.removeFromTop (44), Justification::centredLeft);
        g.setFont (handFont (assets, 19.0f));
        const char* lines[] = {
            "Eigener Code: Oszillator, Filter, Effekte, Melodie-Generator, Oberfl\xc3\xa4" "che. Kein fremder Quelltext \xc3\xbc" "bernommen.",
            "",
            "JUCE 9 (c) Raw Material Software Limited: Framework, JUCE-Lizenz.  juce.com",
            "VST3 SDK (c) 2025 Steinberg Media Technologies GmbH, MIT-Lizenz (in JUCE enthalten).",
            "VST is a trademark of Steinberg Media Technologies GmbH.",
            "Schrift Patrick Hand (c) 2010-2012 Patrick Wagesreiter, SIL Open Font License 1.1.",
            "",
            "Volltexte und Quellen: THIRD_PARTY_NOTICES.txt (im Projekt).",
            "",
            "Zum Schlie\xc3\x9f" "en irgendwo klicken." };
        for (auto* l : lines) g.drawText (String::fromUTF8 (l), r.removeFromTop (30), Justification::centredLeft, true);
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

// ---------------------------------------------------------------- content (logical 960x600)
struct WTSynthEditor::Content final : Component
{
    explicit Content (WTSynthProcessor& p) : proc (p)
    {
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
                const int x = col == 0 ? 665 : 805, y = 334 + i * 56;
                sl->setBounds (x, y, 120, 24);
                labels.push_back ({ id, String::charToString ((juce_wchar) "ADSR"[i]), { x - 22, y, 20, 24 } });
            }
        // melody generator strip (bottom): on/off bud, profile, dice (new melody), buildup slider
        {
            auto* on = buds.add (new BudToggle (prm ("gen_on"), assets)); addAndMakeVisible (on); on->setBounds (40, 546, 52, 52);
            auto* pr = profileButtons.add (new ProfileButton (prm ("gen_profile"), assets)); addAndMakeVisible (pr); pr->setBounds (200, 552, 190, 38);
            auto* dice = new DiceButton (prm ("gen_rs"), prm ("gen_ts")); dices.add (dice); addAndMakeVisible (dice); dice->setBounds (404, 550, 44, 44);
            auto* bu = sliders.add (new PebbleSlider (prm ("gen_build"), assets, false)); addAndMakeVisible (bu); bu->setBounds (590, 558, 120, 24);
            labels.push_back ({ "gen_build", "", { 590, 558, 120, 24 } });
            auto* ac = sliders.add (new PebbleSlider (prm ("accent"), assets, false)); addAndMakeVisible (ac); ac->setBounds (846, 558, 90, 24);
        }
        // voices strip (top, on the sea): mode, glide, unison, detune, stereo spread, pitch envelope; tone (before the distortion) left of it
        {
            auto sld = [&] (const char* id, int x, int w) { auto* sl = sliders.add (new PebbleSlider (prm (id), assets, false)); addAndMakeVisible (sl); sl->setBounds (x, 27, w, 24); labels.push_back ({ id, "", { x, 27, w, 24 } }); };
            auto* vm = profileButtons.add (new ProfileButton (prm ("voice_mode"), assets)); vm->ink = kPaper; addAndMakeVisible (vm); vm->setBounds (360, 24, 86, 30);
            sld ("glide", 452, 78);
            auto* un = profileButtons.add (new ProfileButton (prm ("unison"), assets)); un->ink = kPaper; addAndMakeVisible (un); un->setBounds (538, 24, 40, 30);
            sld ("detune", 584, 72); sld ("spread", 662, 72); sld ("pitch_env_amt", 740, 72); sld ("pitch_env_ms", 818, 72);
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
        addDisp (new WaveDisplay (s, assets), 40);
        addDisp (new FilterDisplay (s, assets), 340);
        addDisp (new EnvDisplay (s, assets), 640);
        about = std::make_unique<AboutPanel> (assets); addChildComponent (*about); about->setBounds (60, 70, 840, 400);
        info = std::make_unique<InfoButton> (assets, [this] { about->setVisible (true); about->toFront (false); });
        addAndMakeVisible (*info); info->setBounds (300, 34, 50, 22);
        setInterceptsMouseClicks (false, true);
    }

    void tick()
    {
        for (auto* d : displays)
        {
            const float sig = d->signature();
            if (std::abs (sig - d->lastSig) > 1.0e-6f) { d->lastSig = sig; d->repaint(); }
        }
    }

    void paint (Graphics& g) override
    {
        g.setFont (handFont (assets, 46.0f));
        g.setColour (kPaper);
        g.drawText ("WT Synth", 36, 4, 300, 50, Justification::centredLeft);

        auto text = [&] (const String& t, Rectangle<int> r, float h, Colour c, Justification j = Justification::centred)
        {
            g.setFont (handFont (assets, h)); g.setColour (c); g.drawText (t, r, j, false);
        };
        text (u8 ("Verzerrungsart"), { 30, 226, 120, 20 }, 15.0f, kPaper); text ("Echo", { 190, 226, 110, 20 }, 15.0f, kPaper); text ("Takt", { 316, 226, 70, 20 }, 15.0f, kPaper);
        text ("Zeit (frei)", { 400, 226, 110, 20 }, 15.0f, kPaper); text (u8 ("R\xc3\xbc" "ckkopplung"), { 530, 226, 110, 20 }, 15.0f, kPaper);
        text ("Echo Tiefpass", { 660, 226, 110, 20 }, 15.0f, kPaper); text ("Echo Hochpass", { 790, 226, 110, 20 }, 15.0f, kPaper);
        text ("Sub", { 40, 168, 110, 20 }, 15.0f, kPaper); text ("Sub Welle / Oktave", { 160, 168, 144, 20 }, 15.0f, kPaper); text ("Sub-Weg", { 314, 168, 90, 20 }, 15.0f, kPaper);
        text ("LFO Ziel / Form", { 440, 168, 190, 20 }, 15.0f, kPaper); text ("LFO Tempo", { 640, 168, 100, 20 }, 15.0f, kPaper); text ("Takt", { 750, 168, 76, 20 }, 15.0f, kPaper); text ("LFO Tiefe", { 836, 168, 84, 20 }, 15.0f, kPaper);
        text ("Stimmen", { 360, 4, 86, 20 }, 15.0f, kPaper); text ("Gleiten", { 452, 4, 78, 20 }, 15.0f, kPaper);
        text ("Unisono", { 530, 4, 56, 20 }, 15.0f, kPaper); text ("Verstimmung", { 580, 4, 80, 20 }, 15.0f, kPaper);
        text ("Breite", { 662, 4, 72, 20 }, 15.0f, kPaper); text ("Pitch-Drop", { 740, 4, 72, 20 }, 15.0f, kPaper); text ("Drop-Zeit", { 818, 4, 72, 20 }, 15.0f, kPaper);
        text ("Ton vor Verzerrung", { 150, 4, 150, 20 }, 15.0f, kPaper);
        text ("Melodie", { 98, 556, 96, 30 }, 22.0f, kInk, Justification::centredLeft);
        text ("Aufbau", { 470, 556, 110, 30 }, 22.0f, kInk, Justification::centredRight);
        text (String (roundToInt (proc.apvts.getRawParameterValue ("gen_build")->load() * 100.0f)) + " %", { 714, 556, 56, 30 }, 18.0f, kInk, Justification::centredLeft);
        text ("Akzent", { 770, 556, 74, 30 }, 22.0f, kInk, Justification::centredRight);
        text ("Welle", { 40, 146, 280, 24 }, 20.0f, kPaper);
        text ("Filterkurve", { 340, 146, 280, 24 }, 20.0f, kPaper);
        text (u8 ("H\xc3\xbcllkurven  (wei\xc3\x9f: Lautst\xc3\xa4rke, gelb: Filter)"), { 640, 146, 280, 24 }, 17.0f, kPaper);

        text ("Wellenform", { 40, 296, 360, 26 }, 22.0f, kInk, Justification::centredLeft);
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
                text (l.text, { l.bounds.getX() - 10, l.bounds.getBottom() + 0, l.bounds.getWidth() + 20, 24 }, 20.0f, kInk);
                text (valueText (l.id), { l.bounds.getX() - 10, l.bounds.getBottom() + 20, l.bounds.getWidth() + 20, 20 }, 16.0f, kInk.withAlpha (0.92f));
            }
            else
            {
                text (l.text, l.bounds, 18.0f, kInk);
                text (valueText (l.id), { l.bounds.getX(), l.bounds.getBottom() - 2, l.bounds.getWidth() + 22, 16 }, 14.0f, kInk.withAlpha (0.92f));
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
    WTSynthProcessor& proc;
    Assets assets;
    OwnedArray<Knob> knobs; OwnedArray<PebbleSlider> sliders; OwnedArray<FlowerSwitch> flowers; OwnedArray<Display> displays; OwnedArray<BudToggle> buds; OwnedArray<ProfileButton> profileButtons; OwnedArray<DiceButton> dices;
    std::vector<Label> labels;
    std::unique_ptr<AboutPanel> about; std::unique_ptr<InfoButton> info;
};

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
    setWantsKeyboardFocus (false);
    startTimerHz (30);
}

WTSynthEditor::~WTSynthEditor() { stopTimer(); }

void WTSynthEditor::resized()
{
    content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) kLogicalW));
    const int tile = juce::jmax (64, juce::roundToInt (256.0f * (float) getWidth() / (float) kLogicalW));
    grainTile = content->assets.grain.rescaled (tile, tile, juce::Graphics::highResamplingQuality);
}

void WTSynthEditor::paint (juce::Graphics& g)
{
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
    content->tick();
    content->repaint (0, 286, kLogicalW, 314);      // value read-outs under the knobs
}
