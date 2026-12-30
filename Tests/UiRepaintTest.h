#pragma once
// Does the window keep up? The editor repaints only what has changed. Here a picture is kept like a real window keeps it: painted anew only in the places the editor asks for.
// Whatever changes, after the next timer tick it must look like a freshly drawn picture. Included by HostContractTest.cpp (uses check, setParam and SoundHostTest.h).
namespace uitest
{
struct Window final : juce::CachedComponentImage                             // JUCE tells it about every repaint() in the component or below it
{
    explicit Window (juce::Component& c) : comp (c) { dirty = c.getLocalBounds(); }
    void paint (juce::Graphics&) override {}
    bool invalidateAll() override { dirty = comp.getLocalBounds(); return true; }
    bool invalidate (const juce::Rectangle<int>& r) override { dirty.add (r); return true; }
    void releaseResources() override {}
    static juce::Image blank (juce::Rectangle<int> r) { return { juce::Image::ARGB, r.getWidth(), r.getHeight(), true, juce::SoftwareImageType() }; }      // the same renderer on every system
    double refresh()                                                          // paints the places that were asked for, like the window system; returns their share of the window
    {
        const auto all = comp.getLocalBounds(); if (screen.getBounds() != all) { screen = blank (all); dirty = all; }
        juce::RectangleList<int> now; now.swapWith (dirty); now.clipTo (all); last = now; if (now.isEmpty()) return 0.0;
        double area = 0; for (auto& r : now) { screen.clear (r); area += (double) r.getWidth() * r.getHeight(); }
        juce::Graphics g (screen); g.reduceClipRegion (now); comp.paintEntireComponent (g, true); return area / ((double) all.getWidth() * all.getHeight());
    }
    juce::Component& comp; juce::RectangleList<int> dirty, last; juce::Image screen;
};

struct Rig
{
    WTSynthProcessor p; std::unique_ptr<juce::AudioProcessorEditor> ed; Window* win = nullptr; int page, compared = 0, stale = 0, rounded = 0, asked = 0, moved = 0, largest = 0; juce::Random rng { 42 }; juce::String first;
    explicit Rig (int pg) : page (pg) { p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); p.setCurrentProgram (135); open (960); }
    void open (int width) { ed.reset(); p.uiPage.store (page); ed.reset (p.createEditor()); ed->setSize (width, width * 5 / 8); ed->setVisible (true); win = new Window (*ed); ed->setCachedComponentImage (win); }
    double tick() { static_cast<WTSynthEditor&> (*ed).updateNow(); return win->refresh(); }
    static constexpr int kRound = 6;                                          // steps of 255: an image that is scaled is rounded differently when only a part of it is drawn (JUCE); up to 3 were measured, where several lie on each other
    static constexpr int kRoundMost = 16;                                     // and only drawn in this very tick (onlyRounded): 13 measured on the hub at 1130, the slider o2_w2a at its left stop
    void same (const juce::String& after)                                     // one tick, then the window against a fresh picture
    {
        poll(); tick(); auto fresh = Window::blank (ed->getLocalBounds()); { juce::Graphics g (fresh); ed->paintEntireComponent (g, true); } ++compared;
        const juce::Image::BitmapData a (fresh, juce::Image::BitmapData::readOnly), b (win->screen, juce::Image::BitmapData::readOnly); int most = 0; juce::Rectangle<int> where;
        for (int y = 0; y < a.height; ++y) if (std::memcmp (a.getLinePointer (y), b.getLinePointer (y), (size_t) (a.width * a.pixelStride)) != 0)
            for (int x = 0; x < a.width; ++x) { int d = 0; for (int k = 0; k < a.pixelStride; ++k) d = std::max (d, std::abs ((int) a.getPixelPointer (x, y)[k] - (int) b.getPixelPointer (x, y)[k])); most = std::max (most, d); if (d > kRound) where = where.getUnion ({ x, y, 1, 1 }); }
        if (most <= kRound) { largest = std::max (largest, most); return; }
        if (most <= kRoundMost && onlyRounded (where)) { ++rounded; win->invalidateAll(); return; }      // drawn anew: else the next change, which paints somewhere else, would find the same rounding and call it old
        ++stale; const juce::String what = after + " at " + where.toString() + " by " + juce::String (most); if (first.isEmpty()) first = what; if (stale <= 6) std::printf ("    page %d, stale after %s\n", page, what.toRawUTF8());
        win->invalidateAll();
    }
    // JUCE steps through a scaled image from the left end of what it may draw, so the same state looks up to 8 of 255 different when only one slider is drawn (measured: knob at its left stop).
    // That is not an old picture: the place was drawn in this very tick, and drawing the same places again changes no single bit.
    bool onlyRounded (juce::Rectangle<int> where)
    {
        const auto places = win->last; if (! places.containsRectangle (where)) return false; const auto was = win->screen.createCopy(); win->dirty = places; win->refresh();
        const juce::Image::BitmapData a (was, juce::Image::BitmapData::readOnly), b (win->screen, juce::Image::BitmapData::readOnly); for (int y = 0; y < a.height; ++y) if (std::memcmp (a.getLinePointer (y), b.getLinePointer (y), (size_t) (a.width * a.pixelStride)) != 0) return false; return true;
    }
    void moves (const juce::String& after) { const auto was = win->screen.createCopy(); same (after); ++asked; const juce::Image::BitmapData a (was, juce::Image::BitmapData::readOnly), b (win->screen, juce::Image::BitmapData::readOnly); for (int y = 0; y < a.height; ++y) if (std::memcmp (a.getLinePointer (y), b.getLinePointer (y), (size_t) (a.width * a.pixelStride)) != 0) { ++moved; return; } }      // the picture must also have become another one
    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::Point<float> down, bool right = false) const
    { const auto t = juce::Time::getCurrentTime(); return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, down, t, 1, at != down }; }
    void click (juce::Component& c, juce::Point<float> at, bool right = false) { c.mouseDown (mouse (c, at, at, right)); c.mouseUp (mouse (c, at, at, right)); }
    bool shown (juce::Component& c) const { for (auto* k = &c; k != ed.get(); k = k->getParentComponent()) if (k == nullptr || ! k->isVisible()) return false; return true; }
    void set (const juce::String& id, float plain) { setParam (p, id.toRawUTF8(), plain); }
    void poll() { ((juce::Timer&) p).timerCallback(); while (p.roomBusy() || p.loadingRoom()) { juce::Thread::sleep (1); ((juce::Timer&) p).timerCallback(); } }      // the processor's own timer does not run here: melody, wavetable, finished work in the background

    void parameters()
    {
        std::vector<juce::RangedAudioParameter*> plain, chain;
        for (auto* base : p.getParameters()) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (base)) { const auto& id = q->paramID; (id.startsWith ("fx_slot") || id == "drive_ext" || id == "echo_engine" || id == "chorus_ext" || id == "rev_engine" || id == "specfx_mode" ? chain : plain).push_back (q); }
        for (int step = 0; step < 24; ++step)                                 // neighbours in different steps: a missing one is not hidden by the repaint of the next one
        {
            for (size_t i = (size_t) step; i < plain.size(); i += 24) plain[i]->setValueNotifyingHost (rng.nextFloat());
            same ("parameters, step " + juce::String (step));
        }
        if (page == 12) for (auto* q : chain) for (int k = 0; k < 3; ++k) { q->setValueNotifyingHost (rng.nextFloat()); same (q->paramID); }
    }
    void movement()
    {
        for (int k = 1; k <= 16; ++k) { const juce::String m ("m" + juce::String (k)); set (m + "_src", 0.0f); set (m + "_dst", 0.0f); set (m + "_via", 0.0f); } same ("all connections gone");
        for (int from = 1; from < wts::kNumModTargets; from += 16)
        {
            for (int k = 1; k <= 16; ++k) { const juce::String m ("m" + juce::String (k)); set (m + "_src", 3.0f); set (m + "_dst", (float) std::min (wts::kNumModTargets - 1, from + k - 1)); set (m + "_amt", 0.1f + 0.05f * (float) k); }
            same ("connections to targets from " + juce::String (from));
            for (int i = 0; i < 3; ++i) { for (auto& u : p.uiMoves) u.store (rng.nextFloat() * 0.6f - 0.3f); same ("movement of targets from " + juce::String (from)); }
        }
        for (auto& u : p.uiMoves) u.store (0.0f); for (int k = 1; k <= 16; ++k) set ("m" + juce::String (k) + "_amt", 0.0f); same ("depth of all connections to zero");
        set ("m1_src", 15.0f); set ("m1_dst", 7.0f); set ("m1_amt", 0.5f); set ("c1_y1", 0.9f); same ("a curve as the source"); set ("c1_y1", -0.4f); same ("the curve was drawn anew");
    }
    void presets() { for (int k : { 219, 3, 136, 90, 0, 170, 249, 254, 262, 281 }) if (k < p.getNumPrograms()) { p.setCurrentProgram (k); same ("program " + juce::String (k)); } p.diceMutate(); same ("mutate"); p.diceUndo(); same ("undo"); p.abSwitch (1); same ("side B"); p.diceSmart(); p.abSwitch (0); same ("side A again"); p.setDiceLocks (p.diceLocks() ^ 5); p.setDiceTarget (3); same ("locks and target of the dice"); juce::MemoryBlock b; p.getStateInformation (b); p.setCurrentProgram (5); same ("another program"); p.setStateInformation (b.getData(), (int) b.getSize()); same ("project loaded"); }
    void note()                                                               // the real engine: movement and recording line of a held note
    {
        p.setCurrentProgram (249); set ("m1_src", 3.0f); set ("m1_dst", 7.0f); set ("m1_amt", 0.4f); juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < 12; ++i) { juce::MidiBuffer m; if (i == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0); for (int k = 0; k < 3; ++k) { p.processBlock (b, m); m.clear(); } same ("note held, picture " + juce::String (i)); }
        juce::MidiBuffer off; off.addEvent (juce::MidiMessage::allSoundOff (1), 0); p.processBlock (b, off); same ("all sound off");
    }
    void hands()                                                              // every widget of the page once with the left button, sliders also with the right one
    {
        std::vector<juce::Component*> all; std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { all.push_back (k); walk (*k); } }; walk (*ed);
        auto opensFile = [] (const juce::String& id) { return id == "load" || id == "loadScale" || id == "tblLoad" || id == "tblSave" || id.startsWith ("roomLoad"); };
        for (auto* c : all)
        {
            bool box = false; for (auto* k = c; k != nullptr; k = k->getParentComponent()) box |= dynamic_cast<juce::TextEditor*> (k) != nullptr || dynamic_cast<juce::ResizableCornerComponent*> (k) != nullptr;
            if (box || ! shown (*c) || opensFile (c->getComponentID()) || c->getWidth() >= 900) continue;
            const auto at = c->getLocalBounds().toFloat().getRelativePoint (0.7f, 0.4f); const auto name = c->getComponentID() + " " + ed->getLocalArea (c, c->getLocalBounds()).toString();
            click (*c, at); same ("click on " + name); if (p.uiPage.load() != page) { p.uiPage.store (page); open (ed->getWidth()); return; }
            if ((page == 1 && c->getBounds() == juce::Rectangle<int> (726, 8, 194, 38)) || c->getComponentID() == "sliceMidi") continue;      // the MIDI buttons would start a real drag to other programs; on Windows it never ends without a hand on the mouse, and the test program waits for it
            c->mouseDown (mouse (*c, at, at)); c->mouseDrag (mouse (*c, at + juce::Point<float> (9, -12), at)); tick(); c->mouseUp (mouse (*c, at + juce::Point<float> (9, -12), at)); same ("drag on " + name); if (p.uiPage.load() != page) { open (ed->getWidth()); return; }
        }
    }
    void places()                                                             // the pages that take the mouse themselves
    {
        if (page == 2) for (auto* k : ed->getChildren()[0]->getChildren()) if (k->isVisible() && k->getWidth() == 960) for (auto at : { juce::Point<float> (50, 75), juce::Point<float> (260, 75), juce::Point<float> (420, 75), juce::Point<float> (60, 125), juce::Point<float> (300, 165) }) { click (*k, at); same ("click at " + at.toString()); }
        if (page == 11) { auto* list = soundtest::byId (*ed, "browser"); click (*soundtest::byId (*ed, "browse"), { 10, 10 }); same ("list of sounds"); for (auto at : { juce::Point<float> (150, 15), juce::Point<float> (15, 56), juce::Point<float> (60, 56), juce::Point<float> (15, 15), juce::Point<float> (15, 56), juce::Point<float> (300, 88), juce::Point<float> (15, 88) }) { click (*list, at); same ("list, click at " + at.toString()); } if (auto* text = dynamic_cast<juce::TextEditor*> (list->getChildComponent (0))) { text->setText ("a"); same ("search"); } click (*soundtest::byId (*ed, "browse"), { 10, 10 }); same ("list of sounds closed"); }
        if (page == 16)                                                       // "Körner": the wave of a sound under all three ways of reading, both sounds, cuts moved, set and removed
        {
            const auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts-ui", ".wav"); soundtest::writeWav (wav, art::artVoice (1.0, 140.0), 0.1, 0.1); for (int slot = 0; slot < 2; ++slot) { p.loadRecording ({ wav }, slot); while (p.loadingSound()) { juce::Thread::sleep (5); poll(); } } wav.deleteFile();
            auto ready = [this] { for (int k = 0; k < 2000 && (p.rawSound (0) == nullptr || p.rawSound (1) == nullptr); ++k) { juce::Thread::sleep (5); poll(); } }; ready(); same ("the sounds are there"); auto* w = soundtest::byId (*ed, "kornPicture");
            for (float mode : { 0.0f, 1.0f, 2.0f }) for (float src : { 0.0f, 1.0f, 2.0f })
            {
                set ("korn_mode", mode); set ("korn_src", src); same ("way of reading, source"); w->mouseDown (mouse (*w, { 300, 40 }, { 300, 40 })); same ("picture held"); w->mouseDrag (mouse (*w, { 380, 45 }, { 300, 40 })); same ("picture dragged"); w->mouseUp (mouse (*w, { 380, 45 }, { 300, 40 })); same ("picture let go");
                for (float x : { 500.0f, 700.0f, 500.0f }) { w->mouseDoubleClick (mouse (*w, { x, 40 }, { x, 40 })); same ("double click"); } set ("sch_n", 2); same ("equal parts"); set ("sch_n", 0); same ("own cuts again");
            }
            p.chooseSound (0, {}); same ("place A is empty");
        }
        if (page == 17)                                                       // "Tabelle": every button once, a stroke over the bars, the places
        {
            auto ready = [this] { for (int k = 0; k < 4000 && p.tablesBusy(); ++k) { juce::Thread::sleep (2); poll(); } }; auto* bars = soundtest::byId (*ed, "tblBars");
            for (const char* id : { "tblExample0", "tblExample7", "tblCompute", "tblNoFund", "tblOdd", "tblDark", "tblLight", "tblPlace1", "tblFreeze", "tblPlace2", "tblFromA", "tblPlace4", "tblPlace0", "tblClear", "tblPlace1" }) { click (*soundtest::byId (*ed, id), { 10, 10 }); same (id); ready(); same (juce::String (id) + " done"); }
            bars->mouseDown (mouse (*bars, { 60, 60 }, { 60, 60 })); same ("bars held"); bars->mouseDrag (mouse (*bars, { 200, 90 }, { 60, 60 })); same ("bars drawn"); bars->mouseUp (mouse (*bars, { 200, 90 }, { 60, 60 })); same ("bars let go"); for (float x : { 45.0f, 150.0f, 20.0f }) { click (*bars, { x, 14 }); same ("pictures"); }
        }
        if (page == 3) for (const char* view : { "oscSrc1", "oscMore", "oscMore", "oscSrc2", "oscSrc3", "oscSrc0", "oscMore" }) { click (*soundtest::byId (*ed, view), { 10, 10 }); same (view); parameters(); }      // the hub: every source, and the settings behind "Mehr"
        if (page == 5) { click (*soundtest::byId (*ed, "slotPager"), { 10, 10 }); same ("connections 9-16"); movement(); }
        if (page == 10) for (const char* view : { "view1", "view2", "view0" }) { click (*soundtest::byId (*ed, view), { 10, 10 }); same (view); parameters();
            for (auto* base : p.getParameters()) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (base)) if (q->paramID.startsWith ("curve") || q->paramID.startsWith ("step_")) { q->setValueNotifyingHost (q->getValue() > 0.5f ? 0.1f : 0.9f); same (q->paramID); }
            for (const char* c : { "curve1", "curve2" }) { set (juce::String (c) + "_loop", 0.4f); set (juce::String (c) + "_mode", 1.0f); same ("curve with a loop"); set (juce::String (c) + "_mode", 0.0f); same ("curve without its loop"); }
            if (juce::String (view) == "view1")
            {
                set ("step_follow", 1.0f); same ("steps follow the melody"); set ("gen_ts", 77.0f); same ("the melody changes under them"); const int n = p.stepsLength();
                for (int i = 0; i < n; ++i) set (WTSynthProcessor::moveDataId (2 * WTSynthProcessor::kCurveData + i), p.stepsValue (i)); set ("step_n", (float) n); same ("the same steps drawn by hand"); set ("step_follow", 0.0f); same ("own steps again, only the colour differs");
            } }
    }
    void label()                                                              // right button on a moved control: the label with the depth comes, follows and goes
    {
        set ("m1_src", 3.0f); set ("m1_dst", 7.0f); set ("m1_amt", 0.2f); same ("one connection"); juce::Component* knob = nullptr; std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (k->getBounds() == juce::Rectangle<int> (40, 392, 112, 112)) knob = k; walk (*k); } }; walk (*ed);
        if (knob == nullptr || ! shown (*knob)) return;
        knob->mouseDown (mouse (*knob, { 50, 50 }, { 50, 50 }, true)); same ("label of the depth"); for (int i = 1; i < 4; ++i) { knob->mouseDrag (mouse (*knob, { 50, 50.0f - 9.0f * (float) i }, { 50, 50 }, true)); same ("depth pulled"); } knob->mouseUp (mouse (*knob, { 50, 20 }, { 50, 50 }, true));
        for (int i = 0; i < 98; ++i) tick(); for (int i = 0; i < 5; ++i) same ("label goes");
    }
    void carry()                                                              // a source on its way to a control
    {
        auto* strip = soundtest::byId (*ed, "sources"); auto* open_ = soundtest::byId (*ed, "toMoves"); if (strip == nullptr) return; if (! shown (*strip) && page == 0) { click (*open_, { 5, 5 }); same ("sources shown"); } if (! shown (*strip)) return;
        strip->mouseDown (mouse (*strip, { 40, 11 }, { 40, 11 })); same ("source taken"); for (int i = 1; i < 6; ++i) { strip->mouseDrag (mouse (*strip, { 40.0f - 20.0f * (float) i, 11.0f - 70.0f * (float) i }, { 40, 11 })); same ("source carried"); }
        strip->mouseUp (mouse (*strip, { -60, -100 }, { 40, 11 })); same ("source dropped"); for (int i = 0; i < 102; ++i) tick(); same ("label of the drop gone"); if (page == 0) { click (*open_, { 5, 5 }); same ("sources hidden"); }
    }
    void melody()
    {
        for (int view = 0; view < 2; ++view)
        {
            p.uiView.store (view); same ("view changed"); p.uiRunning.store (true); p.uiBuild.store (0.7f);
            for (int i = 0; i < 40; ++i) { p.uiPpq.store (0.13 * i + (view == 0 ? 0.0 : 15.0)); if (i % 3 == 0) juce::Thread::sleep (30); moves ("melody runs, picture " + juce::String (i)); } p.uiBuild.store (0.99f); same ("drop"); p.uiRunning.store (false); same ("melody stopped");
            for (int i = 0; i < 6; ++i) { juce::Thread::sleep (60); same ("rings fade"); } juce::Thread::sleep (1900); same ("rings gone");
        }
    }
    void sounds()
    {
        const auto a = soundtest::modelOf (art::artVoice (1.0, 140.0)), b = soundtest::modelOf (art::artGlass (1.0)); auto browse = [&] { if (auto* c = soundtest::byId (*ed, "browse")) if (shown (*c)) { click (*c, { 10, 10 }); same ("list of sounds opened or closed"); } };
        for (int round = 0; round < 2; ++round)
        {
            p.addRecording (0, "Eins " + juce::String (round), a); same ("recording in A"); p.addRecording (1, "Zwei " + juce::String (round), b); same ("recording in B"); for (float s : { 0.1f, 0.2f, 0.22f, 0.6f, 5.0f, -1.0f }) { p.uiSoundSec.store (s); const auto what = "line at " + juce::String (s); if (round == 0) moves (what); else same (what); }      // the second time the list of sounds lies over it
            p.soundMessage = "Eine Nachricht"; same ("message"); p.soundTrouble = true; same ("message in the other colour"); p.soundMessage = {}; p.soundTrouble = false; same ("message gone");
            p.uiSoundSec.store (0.4f); same ("line"); p.chooseSound (0, "gibt-es-nicht"); same ("missing sound in A"); p.chooseSound (0, p.recordings()[0].key); same ("sound in A again"); p.chooseSound (0, {}); same ("A empty"); browse();
        }
        for (const char* id : { "slotB", "slotA" }) if (auto* c = soundtest::byId (*ed, id)) if (shown (*c)) { click (*c, { 10, 10 }); same (id); }
        const auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts-ui", ".wav"); soundtest::writeWav (wav, art::artVoice (2.0, 140.0), 0.5, 0.5); p.loadRecording ({ wav }, 0);
        while (p.loadingSound()) { tick(); juce::Thread::sleep (5); poll(); } same ("loading has ended"); wav.deleteFile();
    }
    void room()
    {
        p.plugEffect (0, wts::fxRoom); same ("own room plugged"); p.chooseRoomSound ("gibt-es-nicht"); same ("room is missing"); p.roomTrouble = true; p.roomMessage = "Fehler"; same ("trouble with the room"); p.roomTrouble = false; same ("no trouble"); p.chooseRoomSound ({}); p.waitForRoom(); same ("no room");
        p.plugEffect (1, wts::fxRoom); same ("the same effect twice"); p.swapEffects (0, 1); same ("swapped"); p.plugEffect (0, wts::fxOff); p.plugEffect (1, wts::fxOff); same ("empty places"); set ("fx_on0", 0.0f); same ("place off");
        if (auto* t = soundtest::byId (*ed, "fxTile0")) { t->mouseDown (mouse (*t, { 20, 20 }, { 20, 20 })); for (int i = 1; i < 5; ++i) { t->mouseDrag (mouse (*t, { 20.0f + 60.0f * (float) i, 30 }, { 20, 20 })); same ("tile carried"); } t->mouseUp (mouse (*t, { 260, 30 }, { 20, 20 })); same ("tile dropped"); }
    }
    double rest() { double most = 0; for (int i = 0; i < 3; ++i) tick(); for (int i = 0; i < 6; ++i) most = std::max (most, tick()); return most; }
};

inline int count() { return WTSynthProcessor::kLastPage + 1; }
inline void run (int pg)
{
    std::printf ("window keeps up with every change, page %d\n", pg); char m[300]; auto& home = wts::FxStore::folder(); const auto real = home; home = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts-ui", ""); juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFavouritesFile (home.getSiblingFile (home.getFileName() + ".txt"));
    {
        auto r = std::make_unique<Rig> (pg); r->same ("opening"); const double calm = r->rest(); std::snprintf (m, sizeof m, "page %d at rest: nothing is painted (%.1f %% of the window per picture)", pg, 100.0 * calm); check (calm == 0.0, m);
        for (int width : { 960, 1130 })                                       // the second width: no pixel of the page falls on a pixel of the window
        {
            if (width != 960) r->open (width); r->parameters(); r->movement(); r->presets(); r->note(); r->p.uiSpectrum.wanted.store (true); r->same ("live spectrum on"); r->note(); r->p.uiSpectrum.wanted.store (false); r->same ("live spectrum off"); if (pg == 1) r->melody(); if (pg == 11) r->sounds(); if (pg == 12) r->room();
            if (width == 960) { r->hands(); r->places(); r->label(); r->carry(); }
        }
        std::snprintf (m, sizeof m, "page %d: %d changes, the window equals a fresh picture after each (stale: %d%s%s; rounding of scaled images at most %d of 255, more than %d in %d pictures)", pg, r->compared, r->stale, r->stale > 0 ? ", first after " : "", r->first.toRawUTF8(), r->largest, Rig::kRound, r->rounded); check (r->stale == 0, m);
        if (r->asked > 0) { std::snprintf (m, sizeof m, "page %d: the moving picture really moves (%d of %d times)", pg, r->moved, r->asked); check (r->moved == r->asked, m); }
    }
    home.getSiblingFile (home.getFileName() + ".txt").deleteFile(); lib->useFavouritesFile (juce::File()); home.deleteRecursively(); home = real;
}
}
