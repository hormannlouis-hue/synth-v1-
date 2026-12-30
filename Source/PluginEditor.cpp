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
#include "TableFile.h"
#include "TableImport.h"
#include "Fft.h"
#include <juce_dsp/juce_dsp.h>
#include <cmath>

namespace
{
using namespace juce;

#include "UiTheme.h"

} // namespace

#include "UiMoveView.h"
#include "UiControls.h"
#include "UiDisplays.h"
#include "UiModStrip.h"
#include "UiOscPage.h"
#include "UiRoutingView.h"
#include "UiMorphFilterPage.h"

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
        places = std::make_unique<MelodyPlacesRow> (p, as); put (places.get(), { 302, 542, 634, 34 }); places->setComponentID ("melodyPlaces");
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

// a text field that gives the keyboard back to the host when it is left, so that space plays there again
struct HostField final : TextEditor
{
    void mouseDown (const MouseEvent& m) override { remember(); TextEditor::mouseDown (m); }
    void take() { remember(); grabKeyboardFocus(); }
    void leave() { giveAwayKeyboardFocus(); wts::giveKeyboardFocusBack (before); before = nullptr; }
    void remember() { if (! hasKeyboardFocus (true)) before = wts::keyboardFocusNow(); }
    void* before = nullptr;
};

// the small sheet "Preset speichern" of the sound page: name and category
struct SaveSheet final : Component
{
    SaveSheet (WTSynthProcessor& p, const Assets& as, std::function<void()> done) : proc (p), assets (as), saved (std::move (done))
    {
        setComponentID ("saveSheet");
        addAndMakeVisible (name); name.setBounds (20, 48, 400, 32); name.setFont (handFont (as, 20.0f)); name.setInputRestrictions (wts::finder::UserPresets::kMaxName); name.setSelectAllWhenFocused (true); name.setComponentID ("presetName");
        name.setTextToShowWhenEmpty ("Name", kPaper.withAlpha (0.6f));
        name.setColour (TextEditor::backgroundColourId, kInk); name.setColour (TextEditor::textColourId, kPaper); name.setColour (TextEditor::outlineColourId, kPaper.withAlpha (0.6f)); name.setColour (TextEditor::focusedOutlineColourId, kAmber); name.setColour (CaretComponent::caretColourId, kAmber);
        name.onTextChange = [this] { replace = false; problem = false; repaint(); };
        name.onReturnKey = [this] { store(); }; name.onEscapeKey = [this] { close(); };
        kind = std::make_unique<PencilButton> (as, [this] { return String ("Kategorie: ") + u8 (wts::kPresetCategories[category]); }, [this] { category = (category + 1) % wts::kArchiveCategory; });
        ok = std::make_unique<PencilButton> (as, [this] { return u8 (replace ? "Ersetzen" : "Speichern"); }, [this] { store(); });
        no = std::make_unique<PencilButton> (as, [] { return String ("Abbrechen"); }, [this] { close(); });
        int at = 0; for (auto* b : { kind.get(), ok.get(), no.get() }) { b->row = true; addAndMakeVisible (*b); b->setBounds (at == 0 ? Rectangle<int> (20, 90, 400, 34) : Rectangle<int> (20 + (at - 1) * 205, 134, 195, 34)); ++at; }
        kind->setComponentID ("presetKind"); ok->setComponentID ("presetStore"); no->setComponentID ("presetCancel");
    }
    void open (int startCategory, const String& current)
    {
        category = jlimit (0, wts::kArchiveCategory - 1, startCategory); replace = problem = false; name.setText (current, false);
        setVisible (true); toFront (false); repaint(); if (isShowing()) name.take();
    }
    void close() { if (! isVisible()) return; name.leave(); setVisible (false); }
    void store()
    {
        const auto n = name.getText().trim(); if (n.isEmpty()) return;
        bool exists = false; const auto file = wts::finder::UserPresets::fileFor (n, wts::kArchiveCategory, exists);
        if (exists && ! replace) { replace = true; repaint(); return; }          // a second click replaces
        if (! proc.saveUserPreset (n, category, file)) { problem = true; repaint(); return; }
        close(); saved();
    }
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (kInk.withAlpha (0.95f)); g.fillRoundedRectangle (r, 6.0f);
        std::vector<Point<float>> box { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() };
        pencilLine (g, box, kPaper, 1.5f, 4.0f);
        g.setFont (handFont (assets, 22.0f)); g.setColour (kPaper); g.drawText ("Preset speichern", Rectangle<int> (20, 10, 400, 30), Justification::centredLeft, false);
        g.setFont (handFont (assets, 16.0f)); g.setColour (kAmber);
        if (problem || replace) g.drawText (u8 (problem ? "Speichern fehlgeschlagen" : "Name gibt es schon"), Rectangle<int> (200, 10, 220, 30), Justification::centredRight, false);
    }
    WTSynthProcessor& proc; const Assets& assets; std::function<void()> saved; HostField name; std::unique_ptr<PencilButton> kind, ok, no; int category = 0; bool replace = false, problem = false;
};

// ---------------------------------------------------------------- sound page: factory and own presets by category, dice, locks, undo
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
        saveBtn = std::make_unique<PencilButton> (as, [] { return u8 ("Preset speichern"); }, [this] { openSave(); }, kPaper);
        put (saveBtn.get(), { 40, 291, 180, 28 }); saveBtn->setComponentID ("presetSave");
        ownBtn = std::make_unique<PencilButton> (as, [this] { return String (ownOnly ? "* Eigene" : "Eigene"); }, [this] { ownOnly = ! ownOnly; readOwn(); page = 0; repaint(); }, kPaper);
        put (ownBtn.get(), { 226, 291, 120, 28 }); ownBtn->setComponentID ("presetOwn");
        saveBtn->fontHeight = ownBtn->fontHeight = 17.0f;
        sheet = std::make_unique<SaveSheet> (p, as, [this] { readOwn(); repaint(); }); addChildComponent (*sheet); sheet->setBounds (260, 110, 440, 182);
        readOwn();
        setInterceptsMouseClicks (true, true);
    }
    void readOwn() { own = wts::finder::UserPresets::list (wts::kArchiveCategory); ++ownRead; }
    void openSave()
    {
        const auto shownName = proc.userPresetName(); int c = proc.programCategory (proc.getCurrentProgram());
        for (const auto& u : own) if (u.name == shownName) c = u.category;
        sheet->open (c >= 0 && c < wts::kArchiveCategory ? c : 0, shownName);
    }
    ~SoundPage() override { removeMouseListener (&clickAway); }
    void leaveSearch() { search.leave(); }
    void leaveFields() { leaveSearch(); sheet->close(); }
    struct ClickAway final : MouseListener
    {
        explicit ClickAway (SoundPage& o) : page (o) {}
        void mouseDown (const MouseEvent& e) override
        {
            for (auto* field : { &page.search, &page.sheet->name }) if (e.eventComponent != field && ! field->isParentOf (e.eventComponent) && field->hasKeyboardFocus (true)) field->leave();
        }
        SoundPage& page;
    } clickAway { *this };
    void visibilityChanged() override { if (! isVisible()) leaveFields(); }
    static constexpr int kCols = 4, kRows = 5, kPerPage = kCols * kRows;
    bool searching() const { return search.getText().trim().isNotEmpty() || favouritesOnly || ownOnly; }
    // shows the current program: its category and the page it stands on
    void syncCategory()
    {
        favourites = wts::finder::Favourites::read(); readOwn(); const int c = proc.programCategory (proc.getCurrentProgram()); if (c < 0 || proc.userPresetName().isNotEmpty()) return;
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
    // an entry from 0 on is a program, -1 - k is own preset k
    std::vector<int> listed() const
    {
        const auto word = search.getText().trim(); std::vector<int> mine;
        if (! favouritesOnly) for (int k = 0; k < (int) own.size(); ++k)
            if (searching() ? wts::finder::matches (word, own[(size_t) k].name) || wts::finder::matches (word, u8 (wts::kPresetCategories[own[(size_t) k].category])) : own[(size_t) k].category == cat) mine.push_back (-1 - k);
        if (ownOnly) return mine;                                  // own presets have no star: with "Lieblinge" on there are none
        if (! searching()) { auto v = programsOf (cat); v.insert (v.end(), mine.begin(), mine.end()); return v; }
        auto found = wts::finder::search (proc.getNumPrograms(), [this] (int i) { return proc.getProgramName (i); }, [this] (int i) { return proc.programCategory (i); }, [] (int c) { return u8 (wts::kPresetCategories[c]); }, search.getText(), favouritesOnly, favourites, wts::kArchiveCategory);
        found.insert (found.begin(), mine.begin(), mine.end()); return found;
    }
    static int pagesOf (size_t n) { return jmax (1, ((int) n + kPerPage - 1) / kPerPage); }
    Rectangle<int> tabRect (int i) const { return { 36 + i * 893 / wts::kNumPresetCategories, 62, jmin (44, 893 / wts::kNumPresetCategories), 34 }; }
    // always 4 x 5 tiles of one size, more programs go on further pages
    static Rectangle<int> cellRect (int k) { return { 40 + (k % kCols) * 222, 104 + (k / kCols) * 38, 216, 34 }; }
    static Rectangle<int> pagerRect() { return { 620, 294, 300, 24 }; }
    void mouseDown (const MouseEvent& e) override
    {
        for (int i = 0; i < wts::kNumPresetCategories; ++i) if (tabRect (i).contains (e.getPosition())) { cat = i; page = 0; favouritesOnly = ownOnly = false; search.setText ({}, false); repaint(); return; }
        const auto v = listed(); const int pages = pagesOf (v.size()); page = jlimit (0, pages - 1, page);
        if (pages > 1 && pagerRect().contains (e.getPosition())) { page = (page + 1) % pages; repaint(); return; }
        for (int k = 0; k < kPerPage && page * kPerPage + k < (int) v.size(); ++k)
        {
            const auto r = cellRect (k); if (! r.contains (e.getPosition())) continue;
            const int i = v[(size_t) (page * kPerPage + k)];
            if (i < 0) { if (! proc.loadUserPreset (own[(size_t) (-1 - i)].file)) readOwn(); }      // gone or damaged: the list is read anew
            else if (e.x < r.getX() + 28) { wts::finder::Favourites::set (i, proc.getProgramName (i), favourites.count (i) == 0); favourites = wts::finder::Favourites::read(); }
            else proc.chooseProgram (i);
            repaint(); return;
        }
    }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        const int pages = pagesOf (listed().size()), p = jlimit (0, pages - 1, page + (w.deltaY < 0 ? 1 : -1));
        if (p != page && Time::getMillisecondCounter() - lastTurn > 150) { page = p; lastTurn = Time::getMillisecondCounter(); repaint(); }
    }
    using State = std::tuple<int, int, int, bool, String, int, bool, int, String>;
    State state() const { return { proc.getCurrentProgram(), cat, page, favouritesOnly, search.getText(), (int) favourites.size(), ownOnly, ownRead, proc.userPresetName() }; }      // all that paint() reads: names and categories of the programs are fixed, the buttons look after themselves
    void look() override { if (shown.due (state())) repaint(); }
    void paint (Graphics& g) override
    {
        shown.painted (state());
        auto text = [&] (const String& t, Rectangle<int> r, float h, Colour c, Justification j = Justification::centredLeft)
        { pageText (g, assets, t, r, h, c, j, true); };
        text (u8 ("Kl\xc3\xa4nge"), { 36, 4, 300, 50 }, 46.0f, kPaper);
        const auto mineShown = proc.userPresetName();
        text (mineShown.isNotEmpty() ? mineShown : proc.getProgramName (proc.getCurrentProgram()), { 690, 14, 230, 30 }, 22.0f, kPaper, Justification::centredRight);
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
            if (i < 0)
            {
                const auto& mine = own[(size_t) (-1 - i)];
                if (mine.name == mineShown) { g.setColour (kPaper.withAlpha (0.26f)); g.fillRoundedRectangle (r.toFloat().reduced (1.0f), 4.0f); }
                g.setColour (kAmber); g.fillEllipse ((float) r.getX() + 10.0f, (float) r.getCentreY() - 4.0f, 8.0f, 8.0f);
                text (mine.name, r.withTrimmedLeft (28).withTrimmedRight (4), 19.0f, kPaper); continue;
            }
            if (i == proc.getCurrentProgram() && mineShown.isEmpty()) { g.setColour (kPaper.withAlpha (0.26f)); g.fillRoundedRectangle (r.toFloat().reduced (1.0f), 4.0f); }
            const bool fav = favourites.count (i) != 0, old = searching() && proc.programCategory (i) == wts::kArchiveCategory;
            Path star; star.addStar (Point<float> ((float) r.getX() + 14.0f, (float) r.getCentreY()), 5, 3.6f, 8.0f); g.setColour (fav ? kAmber : kPaper.withAlpha (0.45f)); if (fav) g.fillPath (star); else g.strokePath (star, PathStrokeType (1.0f));
            text (proc.getProgramName (i), r.withTrimmedLeft (28).withTrimmedRight (old ? 52 : 4), 19.0f, old ? kPaper.withAlpha (0.65f) : kPaper);
            if (old) text ("Archiv", r.withTrimmedLeft (r.getWidth() - 52), 15.0f, kAmber, Justification::centred);
        }
        if (v.empty()) text (ownOnly && search.getText().trim().isEmpty() ? u8 ("Noch keine eigenen Presets: \"Preset speichern\" legt eines an.") : favouritesOnly && search.getText().trim().isEmpty() ? u8 ("Noch keine Lieblinge: Stern vor einem Preset anklicken.") : u8 ("Nichts gefunden."), { 40, 150, 888, 40 }, 22.0f, kPaper, Justification::centred);
        if (pages > 1) text ("Seite " + String (at + 1) + " von " + String (pages) + u8 ("  (Mausrad oder klicken)"), pagerRect(), 17.0f, kPaper, Justification::centredRight);
        text (u8 ("W\xc3\xbcrfel (ver\xc3\xa4ndert nur Klangregler, nie die Melodie; der Begrenzer bleibt an)"), { 40, 318, 880, 28 }, 21.0f, kInk);
        text (u8 ("Sperren: gesperrte Gruppen bleiben beim W\xc3\xbcrfeln unver\xc3\xa4ndert"), { 40, 424, 880, 24 }, 19.0f, kInk);
        text (u8 ("Mutate: kleine Schritte (Klasse = Klang oder Ziel). Smart Dice: erst eine Klangklasse, dann Werte um sie herum. Die Arpeggiator-Sperre gilt bei ausgeschaltetem Arp automatisch."), { 40, 506, 880, 40 }, 16.0f, kInk);
    }
    WTSynthProcessor& proc; const Assets& assets; int cat = 0, page = 0; Drawn<State> shown;
    HostField search; std::unique_ptr<PencilButton> saveBtn, ownBtn; std::unique_ptr<SaveSheet> sheet; std::vector<wts::finder::UserPreset> own; int ownRead = 0; bool ownOnly = false;
    std::unique_ptr<PencilButton> favBtn; std::set<int> favourites; bool favouritesOnly = false; uint32 lastTurn = 0;
    std::unique_ptr<PencilButton> mutateBtn, smartBtn, undoBtn, targetBtn, locks[5], back;
};

// ---------------------------------------------------------------- detail pages: all parameters of Sound-Plan packages 1-3 (oscillator, filter/fx, modulation matrix)
struct DetailTile { const char* id; const char* label; int kind; };    // kind: 0 slider, 1 choice, 2 on/off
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
static const DetailTile kTilesWays[] = {          // drive per note (6), then what happens at the output (4); the ways of the sources are the diagram (UiRoutingView.h)
    { "vs_type", "Zerre: Art", 1 },
    { "vs_amt", "St\xc3\xa4rke", 0 },
    { "vs_bias", "Schieflage", 0 },
    { "vs_mix", "Anteil", 0 },
    { "vs_pos", "Ort", 1 },
    { "vs_hp", "Hochpass danach (Hz)", 0 },
    { "o_fund", "Grundton weg", 1 },                 // what happens at the output: a row of its own
    { "xover_hz", "Weiche Verz./Raum", 0 },
    { "xover_dry", "Bassband trocken", 2 },
    { "limiter", "Begrenzer", 2 },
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
#include "UiImportOverlay.h"
#include "PluginEditorPlay.h"

struct DetailPage final : Component, Live
{
    DetailPage (WTSynthProcessor& p, const Assets& as, MoveView& mv, std::function<void (int)> go) : proc (p), assets (as), moves (mv), goPage (std::move (go)), choices (as)
    {
        auto prm = [&] (const char* id) -> RangedAudioParameter& { return *p.apvts.getParameter (id); };
        auto put = [&] (Component* c, Rectangle<int> r) { addChildComponent (c); c->setBounds (r); };
        const DetailTile* const tables[kTabs] = { nullptr, kTilesFx, kTilesMod, nullptr, kTilesExpr, kTilesPlay, nullptr, kTilesMove, nullptr, nullptr, kTilesWarp, kTilesKinds, kTilesWays, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, kTilesFmForm, nullptr, nullptr };
        const int counts[kTabs] = { 0, (int) std::size (kTilesFx), (int) std::size (kTilesMod), 0, (int) std::size (kTilesExpr), (int) std::size (kTilesPlay), 0, (int) std::size (kTilesMove), 0, 0, (int) std::size (kTilesWarp), (int) std::size (kTilesKinds), (int) std::size (kTilesWays), 0, 0, 0, 0, 0, 0, 0, (int) std::size (kTilesFmForm), 0, 0 };
        for (int t = 0; t < kTabs; ++t)
        {
            const DetailTile* tl = tables[t];
            const int n = counts[t];
            for (int i = 0; i < n; ++i)
            {
                Rectangle<int> r;
                int w = 150;
                if (t == kMoveTab) r = movePlace (i);
                else if (t == kKindTab) { const int k = i < 10 ? i : i + 2; r = { 36 + (k % 4) * 225, 84 + (k / 4) * 56, 0, 0 }; }
                else if (t == kFmTab) r = { 36 + (i % 4) * 225, i < 8 ? 98 + (i / 4) * 78 : i < 12 ? 308 : 408, 0, 0 };
                else if (t == kWarpTab) r = { 36 + (i % 4) * 225, i < 8 ? 86 + (i / 4) * 54 : 222, 0, 0 };
                else if (t == kWayTab) r = { 36 + ((i < 6 ? i : i - 6) % 4) * 225, i < 6 ? 226 + (i / 4) * 56 : 370, 0, 0 };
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
        static const char* const tabNames[kTabs] = { "Oszillatoren", "Filter", "Modulation", "Arp", "Ausdruck", "Spiel", "Osz 2+3", "Bewegung", "Aufnahme", "Effekte", "Verformer", "Filterarten", "Zerre + Wege", "K\xc3\xb6rner", "Tabelle", "Chaos + LFO", "Weg", "Makros", "Zonen", "Stimmung", "FM + Formen", "Unisono", "Morph-Filter" };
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
        osc = std::make_unique<OscHub> (p, as); addChildComponent (*osc); osc->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); osc->toBack(); osc->setComponentID ("oscHub");
        sound = std::make_unique<SoundTab> (p, as); addChildComponent (*sound); sound->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); sound->toBack(); sound->setComponentID ("soundTab");
        fx = std::make_unique<FxTab> (p, as); addChildComponent (*fx); fx->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); fx->toBack(); fx->setComponentID ("fxTab");
        korn = std::make_unique<KornTab> (p, as, [this] { goPage (3 + kSoundTab); }); addChildComponent (*korn); korn->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); korn->toBack(); korn->setComponentID ("kornTab");
        table = std::make_unique<TableTab> (p, as); addChildComponent (*table); table->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); table->toBack(); table->setComponentID ("tableTab");
        own[0] = { 3, std::make_unique<ArpTab> (p, as), "arpTab" }; own[1] = { kChaosTab, std::make_unique<ChaosTab> (p, as), "chaosTab" }; own[2] = { kPathTab, std::make_unique<PathTab> (p, as), "pathTab" }; own[3] = { kMacroTab, std::make_unique<MacroTab> (p, as), "macroTab" }; own[4] = { kZoneTab, std::make_unique<ZoneTab> (p, as), "zoneTab" }; own[5] = { kTuningTab, std::make_unique<TuningTab> (p, as), "tuningTab" };
        for (auto& o : own) { addChildComponent (*o.page); o.page->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); o.page->toBack(); o.page->setComponentID (o.id); }
        morph = std::make_unique<MorphPage> (p, as, mv); addChildComponent (*morph); morph->setBounds (0, 0, WTSynthEditor::kLogicalW, WTSynthEditor::kLogicalH); morph->toBack(); morph->setComponentID ("morphTab");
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
        route = std::make_unique<RoutingView> (p, as); addChildComponent (*route); route->setBounds (36, 60, RoutingView::kW, RoutingView::kH); route->setComponentID ("routingView");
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
        if (t == kOsc2Tab || t == kUniTab) { osc->show (t == kOsc2Tab ? OscHub::osc2 : OscHub::osc1); t = kOscTab; }      // saved pages of the two former tabs: the hub took them over
        tab = t; lastOf[groupOf (t)] = t; for (int k = 0; k < kTabs; ++k) if (tabs[k] != nullptr) tabs[k]->setVisible (groupOf (k) == groupOf (t)); stepBack();
        for (auto& it : items) it.w_->setVisible (shows (it));
        for (auto& w : slotW) w.first->setVisible (t == kModTab && w.second == slotPage);
        slotPager->setVisible (t == kModTab); osc->setVisible (t == kOscTab); sound->setVisible (t == kSoundTab); fx->setVisible (t == kFxTab); if (t == kFxTab) fx->show(); korn->setVisible (t == kKornTab); table->setVisible (t == kTableTab); morph->setVisible (t == kMorphTab); for (auto& o : own) o.page->setVisible (t == o.tab);
        for (auto& m : moveTabs) m->setVisible (t == kMoveTab);
        for (auto& c : curves) c->setVisible (t == kMoveTab && moveView == 0);
        for (auto& w : waves) w->setVisible (t == kWarpTab); for (auto& f : filters) f->setVisible (t == kKindTab); route->setVisible (t == kWayTab);
        steps->setVisible (t == kMoveTab && moveView == 1); suggest->setVisible (steps->isVisible()); sequence->setVisible (steps->isVisible());
        repaint();
    }
    static constexpr int kGroups = 5, kPerGroup = 7, kOrder[kGroups][kPerGroup] = { { 0, 10, 8, 13, 14, -1, -1 }, { 1, 11, 12, 20, 22, -1, -1 }, { 2, 7, 15, 16, 17, -1, -1 }, { 9, -1, -1, -1, -1, -1, -1 }, { 3, 4, 5, 18, 19, -1, -1 } };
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
        if (tab == kOscTab || tab == kSoundTab || tab == kFxTab || tab == kKornTab || tab == kTableTab || tab == kMorphTab) return; for (auto& o : own) if (o.tab == tab) return;
        if (tab == kKindTab) { text ("Filter 1", { 36, 312, 400, 22 }, 18.0f, kInk); text ("Filter 2", { 490, 312, 400, 22 }, 18.0f, kInk); }
        if (tab == kWarpTab) { text ("Oszillator 1", { 36, 64, 400, 22 }, 18.0f, kPaper); text ("Oszillator 2", { 36, 200, 400, 22 }, 18.0f, kPaper); text ("Welle 1", { 36, 312, 400, 22 }, 18.0f, kInk); text ("Welle 2", { 490, 312, 400, 22 }, 18.0f, kInk); }
        if (tab == kWayTab) { text (u8 ("Zerre je Note: Jede Stimme verzerrt f\xc3\xbcr sich, Akkorde bleiben klar"), { 36, 200, 888, 22 }, 18.0f, kPaper); text (u8 ("Am Ausgang: Grundton, Weiche zwischen Verzerrung und Raum, Begrenzer"), { 36, 346, 888, 20 }, 18.0f, kInk); }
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
                "",
                "Filter 2 liegt hinter Filter 1. Verzerrung, Echo, Chorus, Hall und alles Neue stehen im Reiter Effekte.",
                "",
                "",
                "Der Ausgangs-Trim gleicht die Lautst\xc3\xa4" "rke der Presets an; ein Presetwechsel stellt ihn neu ein.",
                "Delay und Einblenden z\xc3\xa4hlen ab jeder neuen Note (Legato startet nicht neu). Sie wirken nicht auf Verzerrung, Echo und Raum. Nur einmal = ein Durchlauf, dann Halt.",
                "",
                "", "", "",
                "Zwei Verformer hintereinander verbiegen oder falten die Welle; das Bild zeigt, was herauskommt. Die St\xc3\xa4rken lassen sich modulieren. Im Prototyp geh\xc3\xb6rt: Sinusfalter, Biegen zur Mitte, Sync mit Fenster; alles andere ist ungeh\xc3\xb6rt. Umformen: Kurve 1 oder 2 aus Bewegung ist die Kennlinie, links die tiefsten Ausschl\xc3\xa4ge.",
                "Art \"Aus\" = das bisherige Filter. Ecke und Resonanz sind dieselben Regler wie auf der Synth-Seite, Var bedeutet bei jeder Art etwas anderes. Nebeneinander: beide Filter h\xc3\xb6ren dasselbe, Balance mischt. Oszillator bewegt Filter 1: nur bei Art \"Aus\", bis zu drei Oktaven auf und ab, so schnell wie der Ton selbst.",
                "Klick auf eine Quelle = n\xc3\xa4" "chster Weg. In Reihe l\xc3\xa4uft Filter 1 in Filter 2 weiter, Weg Filter 2 \xc3\xbc" "berspringt Filter 1. Direkt geht an Filtern, Zerre und Hochpass vorbei. FB: Pille ziehen = Filter 1 zur\xc3\xbc" "ck auf Oszillator 1. Grundton weg macht Platz f\xc3\xbcr den Sub.", "", "", "", "", "", "", "",
                "Die Oszillatoren modulieren sich, ohne sich zu verstimmen; ganze Verh\xc3\xa4ltnisse klingen rein. Durch null ist am klarsten, Rauschen macht den Ton rau. Die R\xc3\xbc" "ckkopplung wird ab etwa 30 % rau, das ist Absicht. Alles ungeh\xc3\xb6rt.",
                "" };
            pen.note (u8 (notes[tab]), { 36, 486, 880, 44 }, 17.0f, 2);
        }
    }
    WTSynthProcessor& proc; const Assets& assets; MoveView& moves; std::function<void (int)> goPage; ChoiceSheet choices;
    std::vector<Item> items; std::vector<std::pair<Component*, int>> slotW; std::vector<RangedAudioParameter*> slotAmt, slotCrv; juce::OwnedArray<Component> owned;
    std::unique_ptr<MorphPage> morph;
    static constexpr int kMorphTab = 22, kTabs = 23, kOscTab = 0, kFmTab = 20, kUniTab = 21, kChaosTab = 15, kPathTab = 16, kMacroTab = 17, kZoneTab = 18, kTuningTab = 19, kModTab = 2, kOsc2Tab = 6, kMoveTab = 7, kSoundTab = 8, kFxTab = 9, kWarpTab = 10, kKindTab = 11, kWayTab = 12, kKornTab = 13, kTableTab = 14; std::unique_ptr<TableTab> table; std::unique_ptr<OscHub> osc; std::unique_ptr<SoundTab> sound; std::unique_ptr<FxTab> fx; std::unique_ptr<KornTab> korn; struct OwnPage { int tab = 0; std::unique_ptr<TilePage> page; const char* id = ""; }; OwnPage own[6];
    std::unique_ptr<PencilButton> slotPager, moveTabs[3], suggest, sequence; std::unique_ptr<CurveEditor> curves[2]; std::unique_ptr<StepEditor> steps;
    int slotPage = 0, moveView = 0, seq = 0, variant = 0; String told; PageList list;
    std::unique_ptr<WaveDisplay> waves[2];                                  // on the page of the shapers
    std::unique_ptr<FilterDisplay> filters[2];                              // on the page of the filter kinds
    std::unique_ptr<RoutingView> route;                                     // on the page of the ways
    std::unique_ptr<PencilButton> tabs[kTabs], groups[kGroups], back; int tab = 0, lastOf[kGroups] {};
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
            addAndMakeVisible (*toMelody); toMelody->setBounds (40, 540, 112, 38);
            toSound = std::make_unique<PencilButton> (assets, [] { return u8 ("Kl\xc3\xa4nge \xe2\x86\x92"); }, [this] { setPage (2); }, kPaper);
            addAndMakeVisible (*toSound); toSound->setBounds (155, 540, 112, 38);
            toDetail = std::make_unique<PencilButton> (assets, [] { return u8 ("Details \xe2\x86\x92"); }, [this] { setPage (3); }, kPaper);
            addAndMakeVisible (*toDetail); toDetail->setBounds (270, 540, 112, 38);
            toRecording = std::make_unique<PencilButton> (assets, [] { return u8 ("Aufnahme \xe2\x86\x92"); }, [this] { setPage (11); }, kPaper);
            addAndMakeVisible (*toRecording); toRecording->setBounds (385, 540, 134, 38); toRecording->setComponentID ("toRecording");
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
        ab = std::make_unique<AbButtons> (p, assets); addAndMakeVisible (*ab);
        mono = std::make_unique<MonoButton> (p.mono, assets); addAndMakeVisible (*mono);
        meter = std::make_unique<OutputMeter> (p, assets); addAndMakeVisible (*meter);
        quality = std::make_unique<QualityBadge> (prm ("osc_os"), assets); addAndMakeVisible (*quality);
        statusBar = std::make_unique<StatusBar> (assets); addAndMakeVisible (*statusBar); statusBar->setBounds (24, 582, 912, 18);
        import = std::make_unique<ImportOverlay> (p, assets); addChildComponent (*import); import->setBounds (0, 0, kLogicalW, kLogicalH);
        detail->table->isTable = [] (const File& f) { return isWavetableFile (f); }; detail->table->importFile = [this] (const File& f, int to) { import->open (f, to); };
        moves.onAlert = [this] (const String& msg) { statusBar->alert (msg); };
        entry = std::make_unique<ValueEntry> (assets); addChildComponent (*entry); entry->setComponentID ("valueEntry");
        paramMenu = std::make_unique<ParamMenu> (p, assets, [this] (ParamWidget& t) { entry->open (t, getLocalArea (&t, t.getLocalBounds()), getLocalBounds()); });
        addChildComponent (*paramMenu);
        std::function<void (Component&)> typing = [&] (Component& c)
        {
            if (auto* pw = dynamic_cast<ParamWidget*> (&c))
            {
                pw->statusBar = statusBar.get();
                if (dynamic_cast<Knob*> (&c) != nullptr || dynamic_cast<PebbleSlider*> (&c) != nullptr || dynamic_cast<RouteFeedback*> (&c) != nullptr)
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

    bool openImport (const File& f) { detail->table->take (f, false, detail->table->place); return import->isVisible(); }      // for the tests: as the file chooser would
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
        if (import != nullptr) import->close();
        page = pg; proc.uiPage.store (pg);
        moves.hotSource = 0; moves.hovered = nullptr;                 // the mouse may never say that it has left
        for (auto* c : getChildren())
            if (c != melody.get() && c != toMelody.get() && c != about.get() && c != sound.get() && c != toSound.get() && c != detail.get() && c != toDetail.get() && c != entry.get() && c != paramMenu.get() && c != history.get() && c != ab.get() && c != mono.get() && c != meter.get() && c != quality.get() && c != statusBar.get() && c != import.get()) c->setVisible (pg == 0);
        toMelody->setVisible (pg == 0); toSound->setVisible (pg == 0); melody->setVisible (pg == 1); sound->setVisible (pg == 2);
        toDetail->setVisible (pg == 0); detail->setVisible (pg >= 3); if (pg >= 3) detail->setTab (pg - 3);
        proc.uiWantsRaw.store (pg >= 3 && detail->tab == DetailPage::kKornTab, std::memory_order_relaxed);
        const bool open = pg == 0 && stripOpen;                      // the simple page shows the sources only when asked to
        if (open) { toMelody->setVisible (false); toSound->setVisible (false); toDetail->setVisible (false); toRecording->setVisible (false); accentSlider->setVisible (false); }
        toMoves->setVisible (pg == 0); toMoves->setBounds (open ? 844 : 523, 540, open ? 92 : 124, 38);
        strip->setVisible (open || pg >= 3); strip->setBounds (open ? 40 : 300, 535, open ? 668 : 636, 46); overlay->setVisible (true);
        history->setBounds (pg != 0 ? 169 : open ? 713 : 651, 536, HistoryButtons::kW, 44); history->toFront (false);
        ab->setBounds (pg != 0 ? 252 : open ? 796 : 735, 536, AbButtons::kW, AbButtons::kH); ab->toFront (false);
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
    std::unique_ptr<MelodyPage> melody; std::unique_ptr<SoundPage> sound; std::unique_ptr<DetailPage> detail; std::unique_ptr<PencilButton> toMelody, toSound, toDetail, toMoves, toRecording; std::unique_ptr<SourceStrip> strip; std::unique_ptr<MoveOverlay> overlay; std::unique_ptr<ValueEntry> entry; std::unique_ptr<ParamMenu> paramMenu; std::unique_ptr<MonoButton> mono; std::unique_ptr<OutputMeter> meter; std::unique_ptr<QualityBadge> quality; std::unique_ptr<StatusBar> statusBar; std::unique_ptr<HistoryButtons> history; std::unique_ptr<AbButtons> ab; std::unique_ptr<ImportOverlay> import; int page = 0;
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

WTSynthEditor::~WTSynthEditor() { stopTimer(); removeMouseListener (this); static_cast<WTSynthProcessor&> (processor).endEdits(); static_cast<WTSynthProcessor&> (processor).uiSpectrum.wanted.store (false); }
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

#if WTSYNTH_FX
bool WTSynthEditor::openImportForTest (const juce::File&) { return false; }      // no tables there
#else
bool WTSynthEditor::openImportForTest (const juce::File& f) { return content->openImport (f); }
#endif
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
