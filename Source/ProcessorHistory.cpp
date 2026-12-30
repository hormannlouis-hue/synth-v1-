// Undo and redo: one history for everything that is changed by hand in the window, dice, sounds, effects and room included.
// A step keeps only what it changed: the parameters that had a gesture (host automation starts none, so it is never taken back),
// the two sound slots, the room and the chosen program. Message thread only; nothing here is touched by the audio thread.
#include "PluginProcessor.h"

namespace
{
bool sameSlots (const std::array<WTSynthProcessor::SoundSlot, 2>& a, const std::array<WTSynthProcessor::SoundSlot, 2>& b)
{
    for (int k = 0; k < 2; ++k) if (a[(size_t) k].key != b[(size_t) k].key || a[(size_t) k].sound != b[(size_t) k].sound || a[(size_t) k].takes != b[(size_t) k].takes || a[(size_t) k].cuts != b[(size_t) k].cuts) return false;
    return true;
}
#if ! WTSYNTH_FX
bool samePlaces (const std::array<WTSynthProcessor::OwnPlace, WTSynthProcessor::kOwnPlaces>& a, const std::array<WTSynthProcessor::OwnPlace, WTSynthProcessor::kOwnPlaces>& b)      // what was asked for, not whether it is ready yet
{
    auto id = [] (const WTSynthProcessor::OwnPlace& p) { return p.next.isNotEmpty() ? p.next : p.source; };
    for (size_t k = 0; k < a.size(); ++k) if (id (a[k]) != id (b[k]) || (id (a[k]).isEmpty() && a[k].table != b[k].table)) return false;
    return true;
}
#endif
bool sameRoom (const WTSynthProcessor::Room& a, const WTSynthProcessor::Room& b) { return a.key == b.key && a.sound == b.sound && a.take[0] == b.take[0] && a.take[1] == b.take[1]; }
// A float parameter holds the plain value, and its normalised form does not always lead back to it (skewed range, last bit). So a step
// keeps the plain value too, and undo looks for the normalised neighbour that gives exactly that one.
void setExactly (juce::AudioProcessorParameter& p, float v, float plain)
{
    float n = v;
    if (auto* f = dynamic_cast<juce::AudioParameterFloat*> (&p))
    {
        if (juce::exactlyEqual (f->get(), plain)) return;
        auto near = [v] (auto fits) { float x = v, up = v, down = v; for (int i = 0; i < 128 && ! fits (x); ++i) { if (i % 2 == 0) x = up = std::nextafter (up, 1.0f); else x = down = std::nextafter (down, 0.0f); } return x; };
        n = near ([&] (float x) { return juce::exactlyEqual (f->convertFrom0to1 (x), plain); });
        // a plain value that nothing gives back (a default held as it is, 1200 Hz): then at least the normalised value the parameter showed
        if (! juce::exactlyEqual (f->convertFrom0to1 (n), plain)) { n = near ([&] (float x) { return juce::exactlyEqual (f->convertTo0to1 (f->convertFrom0to1 (x)), v); }); if (! juce::exactlyEqual (f->convertTo0to1 (f->convertFrom0to1 (n)), v)) n = v; }
    }
    else if (juce::exactlyEqual (p.getValue(), v)) return;
    p.beginChangeGesture(); p.setValueNotifyingHost (n); p.endChangeGesture();
}
}

float WTSynthProcessor::plainOf (int index) const
{
    const auto* f = dynamic_cast<const juce::AudioParameterFloat*> (getParameters()[index]);
    return f != nullptr ? f->get() : 0.0f;
}

void WTSynthProcessor::watchGestures()
{
    for (auto* p : getParameters()) p->addListener (&gestures);
    if (auto* p = apvts.getParameter ("out_trim")) outTrimIndex = p->getParameterIndex();
}

void WTSynthProcessor::Gestures::parameterGestureChanged (int index, bool starting)
{
    if (! juce::MessageManager::existsAndIsCurrentThread() || p.muted > 0) return;
    if (! starting) { if (auto it = std::find (p.openGestures.begin(), p.openGestures.end(), index); it != p.openGestures.end()) p.openGestures.erase (it); return; }
    p.touch (index); p.openGestures.push_back (index);
}

void WTSynthProcessor::forgetIfReplaced()
{
    if (const auto now = historyEpoch.load(); now != historySeen) { historySeen = now; undoSteps.clear(); redoSteps.clear(); pending.reset(); openGestures.clear(); abSlots = {}; abNow = 0; userShown.store (false); }
}

WTSynthProcessor::Side WTSynthProcessor::look() const
{
    Side s;
    { const std::lock_guard<std::recursive_mutex> only (buildMutex); s.slots = slots;
#if ! WTSYNTH_FX
        s.places = places;
#endif
        s.play = play; }
    s.room = room(); s.ab = abNow; if (userShown.load()) s.ownName = userName; s.program = currentProgram; s.category = diceCategory; s.cls = diceClass;
#if ! WTSYNTH_FX
    s.level = { diceLevelPending(), levelJobCategory, levelJobClass };
#endif
    return s;
}

void WTSynthProcessor::openEdit()
{
    forgetIfReplaced();
    if (pending == nullptr) { pending = std::make_unique<Step>(); pending->before = look(); }
}

void WTSynthProcessor::touch (int index)
{
    openEdit();
    for (const auto& c : pending->changes) if (c.index == index) return;
    const float v = getParameters()[index]->getValue(), plain = plainOf (index); pending->changes.push_back ({ index, v, v, plain, plain });
}

// The sound is replaced as a whole: a level that is still being measured for the sound before must not land on it.
void WTSynthProcessor::markReplaced() { openEdit(); pending->replaced = true; invalidateRelevel(); }

WTSynthProcessor::Edit::Edit (WTSynthProcessor& a) : p (a) { if (p.editDepth == 0) p.commitEdit(); p.openEdit(); ++p.editDepth; }
WTSynthProcessor::Edit::~Edit() { if (--p.editDepth == 0) p.commitEdit(); }

bool WTSynthProcessor::changedSomething (const Step& s, const Side& now) const
{
    for (const auto& c : s.changes) if (! juce::exactlyEqual (c.before, getParameters()[c.index]->getValue())) return true;
    return ! sameSlots (s.before.slots, now.slots)
#if ! WTSYNTH_FX
        || ! samePlaces (s.before.places, now.places)
#endif
        || ! (s.before.play == now.play) || ! sameRoom (s.before.room, now.room) || s.before.program != now.program || s.before.ab != now.ab || s.before.ownName != now.ownName;
}

void WTSynthProcessor::commitEdit (bool dragged)
{
    forgetIfReplaced();
    if (editDepth > 0 || pending == nullptr) return;
    auto step = std::move (pending); step->after = look(); step->dragged = dragged;
    if (! changedSomething (*step, step->after)) return;          // a click that changed nothing is no step and leaves "redo" alone
    auto& c = step->changes;
    for (auto& x : c) { x.after = getParameters()[x.index]->getValue(); x.plainAfter = plainOf (x.index); }
    c.erase (std::remove_if (c.begin(), c.end(), [&] (const Change& x) { return juce::exactlyEqual (x.before, x.after) && ! (step->replaced && x.index == outTrimIndex); }), c.end());
    step->time = juce::Time::getMillisecondCounterHiRes();
    // wheel notches and a double click: the same single control again, right away, stays one step
    auto onlyKnobs = [] (const Step& s) { return ! s.replaced && ! s.dragged && s.changes.size() == 1 && s.before.program == s.after.program && s.before.ownName == s.after.ownName && sameSlots (s.before.slots, s.after.slots)
#if ! WTSYNTH_FX
        && samePlaces (s.before.places, s.after.places)
#endif
        && s.before.play == s.after.play && sameRoom (s.before.room, s.after.room); };
    if (onlyKnobs (*step) && redoSteps.empty() && ! undoSteps.empty())
    {
        auto& top = *undoSteps.back();
        if (onlyKnobs (top) && top.changes[0].index == c[0].index && juce::exactlyEqual (top.changes[0].after, c[0].before) && step->time - top.time < undoMergeMs)
        {
            top.changes[0].after = c[0].after; top.changes[0].plainAfter = c[0].plainAfter; top.time = step->time;
            if (juce::exactlyEqual (top.changes[0].before, top.changes[0].after)) undoSteps.pop_back();
            return;
        }
    }
    undoSteps.push_back (std::move (step)); redoSteps.clear();
    if ((int) undoSteps.size() > kUndoDepth) undoSteps.pop_front();
}

// The dice measures the level of a roll later and sets out_trim: that belongs to the roll, it is no step of its own.
void WTSynthProcessor::levelled (float n)
{
    if (applying || editDepth > 0) return;
    for (auto it = undoSteps.rbegin(); it != undoSteps.rend(); ++it)
        if ((*it)->replaced) for (auto& c : (*it)->changes) if (c.index == outTrimIndex) { c.after = n; c.plainAfter = plainOf (outTrimIndex); (*it)->after.level.pending = false; return; }
}

void WTSynthProcessor::applyStep (const Step& s, bool back)
{
    const Side& to = back ? s.before : s.after; const Side now = look();
    const juce::ScopedValueSetter<bool> inside (applying, true); const Mute quiet (*this);
    if (s.before.ab != s.after.ab) { abSlots[(size_t) now.ab] = capture(); abNow = to.ab; }          // the side that is left keeps what it sounds like now
    if (s.before.ownName != s.after.ownName) { userName = to.ownName; userShown.store (userName.isNotEmpty()); }
    if (s.replaced) invalidateRelevel();
    if (! sameSlots (now.slots, to.slots) && ! sameSlots (s.before.slots, s.after.slots)) setSlots (to.slots);
#if ! WTSYNTH_FX
    if (! samePlaces (now.places, to.places) && ! samePlaces (s.before.places, s.after.places)) setPlaces (to.places);
#endif
    if (! (now.play == to.play) && ! (s.before.play == s.after.play)) setPlay (to.play);
    const bool roomMoves = ! sameRoom (s.before.room, s.after.room);
    bool effects = roomMoves;
    for (const auto& c : s.changes) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (getParameters()[c.index])) for (int k = 0; k < wts::kNumFxValues; ++k) effects = effects || (wts::fxOfChain (k) && q->paramID == wts::fxDef (k).id);
    {
        const FxLoad whole (*this, effects);                    // several effect values at once only like this, else it clicks
        if (roomMoves) setRoom (to.room);
        for (const auto& c : s.changes) setExactly (*getParameters()[c.index], back ? c.before : c.after, back ? c.plainBefore : c.plainAfter);
    }
    if (s.before.program != s.after.program) { currentProgram = to.program; updateHostDisplay(); }
    if (s.before.category != s.after.category || s.before.cls != s.after.cls) { diceCategory = to.category; diceClass = to.cls; }
    syncWavetable (false);
    if (s.replaced && to.level.pending && diceLevel) diceRelevel (to.level.category, to.level.cls);
}

bool WTSynthProcessor::undo()
{
    commitEdit(); if (undoSteps.empty()) return false;
    auto s = std::move (undoSteps.back()); undoSteps.pop_back();
#if ! WTSYNTH_FX
    if (s->replaced && diceLevelPending()) s->after.level = { true, levelJobCategory, levelJobClass };      // taken back before its level was known
#endif
    applyStep (*s, true); redoSteps.push_back (std::move (s));
    return true;
}
bool WTSynthProcessor::redo()
{
    commitEdit(); if (redoSteps.empty()) return false;
    auto s = std::move (redoSteps.back()); redoSteps.pop_back();
    applyStep (*s, false); s->time = 0.0; undoSteps.push_back (std::move (s));
    return true;
}
int WTSynthProcessor::undoDepth() const noexcept
{
    if (historyEpoch.load() != historySeen) return 0;
    const bool open = pending != nullptr && changedSomething (*pending, look());
    return std::min ((int) kUndoDepth, (int) undoSteps.size() + (open ? 1 : 0));
}
int WTSynthProcessor::redoDepth() const noexcept { return historyEpoch.load() != historySeen ? 0 : (int) redoSteps.size(); }

std::unique_ptr<WTSynthProcessor::Snapshot> WTSynthProcessor::capture() const
{
    auto s = std::make_unique<Snapshot>(); s->side = look();
    for (int i = 0; i < getParameters().size(); ++i) s->values.push_back ({ getParameters()[i]->getValue(), plainOf (i) });
    return s;
}

// A switch is a step like any other, put together from what the other side holds. "gen_on" is left alone: comparing must not start or stop the generator.
void WTSynthProcessor::abSwitch (int side)
{
    commitEdit();
    if (editDepth > 0 || side < 0 || side > 1 || side == abNow) return;
    if (abSlots[(size_t) side] == nullptr) abSlots[(size_t) side] = capture();
    const auto& to = *abSlots[(size_t) side];
    auto step = std::make_unique<Step>(); step->before = look(); step->after = to.side; step->after.ab = side; step->replaced = true;
    for (int i = 0; i < getParameters().size(); ++i)
    {
        auto* p = getParameters()[i];
        if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p); q != nullptr && q->paramID == "gen_on") continue;
        const auto [value, plain] = to.values[(size_t) i];
        if (! juce::exactlyEqual (p->getValue(), value) || i == outTrimIndex) step->changes.push_back ({ i, p->getValue(), value, plainOf (i), plain });
    }
    applyStep (*step, false);
    undoSteps.push_back (std::move (step)); redoSteps.clear();
    if ((int) undoSteps.size() > kUndoDepth) undoSteps.pop_front();
}

void WTSynthProcessor::abCopy()
{
    commitEdit();
    if (editDepth == 0) abSlots[(size_t) (1 - abNow)] = capture();
}

// An own preset is the state of a project, with its name and category on top. Of the recordings only those that a slot plays go with it.
bool WTSynthProcessor::saveUserPreset (const juce::String& name, int category, const juce::File& file)
{
    commitEdit();
    auto state = makeState();
    auto sp = state.getChildWithName ("Extra").getChildWithName ("Spectral");
    for (int i = sp.getNumChildren(); --i >= 0;)
        if (const auto c = sp.getChild (i); c.hasType ("Recording") && c["key"].toString() != soundSlot (0).key && c["key"].toString() != soundSlot (1).key) sp.removeChild (i, nullptr);
    state.setProperty ("presetName", name, nullptr); state.setProperty ("presetCategory", category, nullptr);
    const auto xml = state.createXml();
    if (xml == nullptr || ! file.getParentDirectory().createDirectory() || ! file.replaceWithText (xml->toString())) return false;
    userName = name; userShown.store (true);
    return true;
}

// Loading changes what a factory preset would change, and takes own tables, patterns and the tuning along. The project keeps its melodies, its generator
// settings and every own table or pattern place that the preset leaves empty.
bool WTSynthProcessor::loadUserPreset (const juce::File& file)
{
    if (! file.existsAsFile() || file.getSize() > (juce::int64) 64 << 20) return false;
    const auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    const auto tree = juce::ValueTree::fromXml (*xml); const auto extra = tree.getChildWithName ("Extra");
    if (! tree.getChildWithProperty ("id", "cutoff").isValid()) return false;
    commitEdit();
    const Edit step (*this); markReplaced();
    {
        const FxLoad whole (*this, true);
        std::array<SoundSlot, 2> next; readSlots (extra, next, readRecordings (extra)); setSlots (next);
        readRoom (extra);
        for (auto* p : getParameters())
            if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p); q != nullptr && ! staysOnPresetChange (q->paramID))
            {
                const auto c = tree.getChildWithProperty ("id", q->paramID);
                float v = c.isValid() ? (float) (double) c.getProperty ("value", (double) q->convertFrom0to1 (q->getDefaultValue())) : q->convertFrom0to1 (q->getDefaultValue());
                if (! std::isfinite (v)) v = q->convertFrom0to1 (q->getDefaultValue());
                setExactly (*q, c.isValid() ? q->convertTo0to1 (v) : q->getDefaultValue(), v);
            }
    }
    if constexpr (! wts::kFxEdition)
    {
        readTables (extra, true);
        auto wanted = parsePlay (extra); wanted.melodies = play.melodies;
        for (size_t k = 0; k < wanted.arp.size(); ++k) if (wanted.arp[k] == wts::ArpPattern()) wanted.arp[k] = play.arp[k];
        if (wanted.scale.empty()) wanted.scale = play.scale;
        setPlay (wanted); syncWavetable (false);
    }
    userName = tree.getProperty ("presetName", file.getFileNameWithoutExtension()).toString().substring (0, 60); userShown.store (true);
    diceCategory = (int) tree.getProperty ("presetCategory", -1); diceClass = wts::dice::classOfName (userName.toRawUTF8());
    updateHostDisplay();
    return true;
}

// the window goes away in the middle of a gesture: the host must still hear its end
void WTSynthProcessor::endEdits()
{
    for (const auto open = openGestures; const int i : open) getParameters()[i]->endChangeGesture();
    openGestures.clear(); commitEdit();
}
void WTSynthProcessor::clickedWithoutMoving (juce::RangedAudioParameter& q)
{
    if (pending == nullptr) return;
    auto& c = pending->changes; c.erase (std::remove_if (c.begin(), c.end(), [&] (const Change& x) { return x.index == q.getParameterIndex(); }), c.end());
}
void WTSynthProcessor::chooseProgram (int i)
{
    { const Edit step (*this); markReplaced(); setCurrentProgram (i); }
    updateHostDisplay();
}
