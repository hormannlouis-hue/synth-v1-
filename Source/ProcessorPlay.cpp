// What the section "Spiel" keeps besides its parameters (order "Hybrid 4"): own arpeggiator patterns, eight melodies, names of the macros, an own tuning. Message thread, under buildMutex; the audio
// thread gets the patterns step by step (SharedArpPattern), the melodies ready made (PlaceExchange) and the tuning with the other tables (syncMoves).
#include "PluginProcessor.h"

#if ! WTSYNTH_FX
void WTSynthProcessor::setPlay (const Play& next)
{
    if constexpr (wts::kFxEdition) { juce::ignoreUnused (next); return; }
    const std::lock_guard<std::recursive_mutex> only (buildMutex); const bool melodies = next.melodies != play.melodies || ! melodiesGiven; play = next;
    for (size_t k = 0; k < play.arp.size(); ++k) arpOwn[k].set (play.arp[k]);
    if (melodies) { auto& w = melodyPlaces->writeSlot(); for (size_t k = 0; k < play.melodies.size(); ++k) { w.p[k] = play.melodies[k] ? wts::makePattern (*play.melodies[k]) : wts::GenPattern(); if (! play.melodies[k]) w.p[k].valid = false; } melodyPlaces->publish(); melodiesGiven = true; }
    syncMoves();
}
void WTSynthProcessor::changePlay (const std::function<void (Play&)>& how) { const Edit step (*this); auto p = play; how (p); if (! (p == play)) setPlay (p); }

bool WTSynthProcessor::bindPoint (int curve, int point, int axis, int source, float depth)
{
    if (curve < 0 || curve > 1 || point < 0 || point >= wts::kCurvePoints || axis < 0 || axis > 2 || source <= 0 || source >= wts::kNumModSources) return false;
    if (! play.points[(size_t) curve][(size_t) point].bound (axis) && pointBindings() >= wts::moves::kMaxPointMods) return false;
    changePlay ([&] (Play& p)
    {
        auto& b = p.points[(size_t) curve][(size_t) point];
        if (b.id == 0) { for (const auto& c : p.points) for (const auto& x : c) b.id = std::max (b.id, x.id); ++b.id; }
        b.src[(size_t) axis] = source; b.depth[(size_t) axis] = juce::jlimit (-PointBinding::kFull, PointBinding::kFull, juce::roundToInt (depth * (float) PointBinding::kFull));
    });
    return true;
}
void WTSynthProcessor::unbindPoint (int curve, int point, int axis)
{
    changePlay ([&] (Play& p) { auto& b = p.points[(size_t) curve][(size_t) point]; b.src[(size_t) axis] = 0; b.depth[(size_t) axis] = 0; if (! b.any()) b = {}; });
}
void WTSynthProcessor::pointInserted (int curve, int at)
{
    changePlay ([&] (Play& p) { auto& c = p.points[(size_t) curve]; for (int k = wts::kCurvePoints - 1; k > at; --k) c[(size_t) k] = c[(size_t) (k - 1)]; c[(size_t) at] = {}; });
}
void WTSynthProcessor::pointRemoved (int curve, int at)
{
    changePlay ([&] (Play& p) { auto& c = p.points[(size_t) curve]; for (int k = at; k < wts::kCurvePoints - 1; ++k) c[(size_t) k] = c[(size_t) (k + 1)]; c[wts::kCurvePoints - 1] = {}; });
}
int WTSynthProcessor::pointBindings() const noexcept
{
    int n = 0; for (const auto& c : play.points) for (const auto& b : c) for (int a = 0; a < 3; ++a) n += b.bound (a) ? 1 : 0; return n;
}

void WTSynthProcessor::dropPointBindings() { const std::lock_guard<std::recursive_mutex> only (buildMutex); if (play.points == CurveBindings {}) return; auto next = play; next.points = {}; setPlay (next); }

int WTSynthProcessor::arpToDraw()      // the own pattern the window draws in: a pattern of the house is copied into the first own place that is still empty
{
    const int now = (int) pPlay[wts::plArpPat]->load(); if (now > wts::kNumArpWorks) return now - wts::kNumArpWorks - 1;
    int place = 0; while (place < wts::kNumArpOwn && play.arp[(size_t) place].sounds (wts::ArpPattern::kMost)) ++place; if (place >= wts::kNumArpOwn) return -1;
    { const Edit step (*this); changePlay ([&] (Play& p) { p.arp[(size_t) place] = now > 0 ? wts::kArpWorks[(size_t) now - 1] : wts::ArpPattern(); }); setPlain ("arp_pat", (float) (wts::kNumArpWorks + 1 + place)); }
    return place;
}
void WTSynthProcessor::takeScale (const wts::tuning::Scale& scale) { const Edit step (*this); changePlay ([&] (Play& p) { p.scale = scale; }); setPlain ("tuning", (float) wts::tnOwn); }
void WTSynthProcessor::melodyToKnobs()
{
    const auto m = shownMelody(); const Edit step (*this); setPlain ("gen_profile", (float) m.profile); setPlain ("gen_rs", (float) m.rs); setPlain ("gen_ts", (float) m.ts); setPlain ("gen_root", (float) (m.root + 1)); setPlain ("gen_scale", (float) (m.scale + 1));
    setPlain ("gen_len", m.hold); setPlain ("gen_source", (float) m.source); setPlain ("gen_reading", (float) m.reading); setPlain ("gen_offset", (float) m.offset); setPlain ("gen_mem", 0.0f);
}
wts::GenSettings WTSynthProcessor::shownMelody() const { const int m = (int) pPlay[wts::plGenMem]->load(); return m > 0 && m <= (int) play.melodies.size() && play.melodies[(size_t) m - 1] ? *play.melodies[(size_t) m - 1] : currentGenSettings(); }

void WTSynthProcessor::writePlay (juce::ValueTree& extra) const
{
    if (auto old = extra.getChildWithName ("Play"); old.isValid()) extra.removeChild (old, nullptr); if (play == Play()) return; juce::ValueTree t ("Play"); t.setProperty ("v", 1, nullptr);
    for (int k = 0; k < wts::kNumArpOwn; ++k) if (const auto& p = play.arp[(size_t) k]; ! (p == wts::ArpPattern())) { juce::ValueTree c ("Arp"); juce::StringArray s; for (auto w : p.s) s.add (juce::String::toHexString ((juce::int64) w)); c.setProperty ("place", k, nullptr); c.setProperty ("n", p.n, nullptr); c.setProperty ("steps", s.joinIntoString (" "), nullptr); t.appendChild (c, nullptr); }
    for (int k = 0; k < (int) play.melodies.size(); ++k) if (const auto& m = play.melodies[(size_t) k])
    {
        juce::ValueTree c ("Melody"); c.setProperty ("place", k, nullptr); c.setProperty ("profile", m->profile, nullptr); c.setProperty ("rs", m->rs, nullptr); c.setProperty ("ts", m->ts, nullptr); c.setProperty ("root", m->root, nullptr); c.setProperty ("scale", m->scale, nullptr);
        c.setProperty ("hold", m->hold, nullptr); c.setProperty ("source", m->source, nullptr); c.setProperty ("reading", m->reading, nullptr); c.setProperty ("offset", m->offset, nullptr); t.appendChild (c, nullptr);
    }
    for (int k = 0; k < wts::kNumNewMacros; ++k) if (play.macroNames[(size_t) k].isNotEmpty()) { juce::ValueTree c ("Macro"); c.setProperty ("nr", k + 3, nullptr); c.setProperty ("name", play.macroNames[(size_t) k], nullptr); t.appendChild (c, nullptr); }
    for (int c = 0; c < 2; ++c) for (int at = 0; at < wts::kCurvePoints; ++at) if (const auto& b = play.points[(size_t) c][(size_t) at]; b.any())
    {
        juce::ValueTree v ("Point"); v.setProperty ("curve", c, nullptr); v.setProperty ("at", at, nullptr); v.setProperty ("id", (int) b.id, nullptr);
        static const char* const srcs[] { "sx", "sy", "sc" }; static const char* const depths[] { "dx", "dy", "dc" };
        for (int a = 0; a < 3; ++a) if (b.bound (a)) { v.setProperty (srcs[a], b.src[(size_t) a], nullptr); v.setProperty (depths[a], b.depth[(size_t) a], nullptr); }
        t.appendChild (v, nullptr);
    }
    if (! play.scale.empty()) { juce::ValueTree c ("Scale"); juce::StringArray s; for (double x : play.scale.cents) s.add (juce::String (x, 9)); c.setProperty ("name", juce::String::fromUTF8 (play.scale.name.c_str()), nullptr); c.setProperty ("cents", s.joinIntoString (" "), nullptr); t.appendChild (c, nullptr); }
    extra.appendChild (t, nullptr);
}
void WTSynthProcessor::readPlay (const juce::ValueTree& extra) { setPlay (parsePlay (extra)); }
WTSynthProcessor::Play WTSynthProcessor::parsePlay (const juce::ValueTree& extra) const      // whatever a project holds: what cannot be read is left out
{
    Play p; auto in = [] (const juce::ValueTree& c, const char* id, int lo, int hi, int def) { return juce::jlimit (lo, hi, (int) c.getProperty (id, def)); };
    for (const auto& c : extra.getChildWithName ("Play"))
    {
        const int k = c.getProperty ("place", -1);
        if (c.hasType ("Arp") && k >= 0 && k < wts::kNumArpOwn)
        {
            auto& a = p.arp[(size_t) k]; a.n = in (c, "n", 1, wts::ArpPattern::kMost, 16); const auto s = juce::StringArray::fromTokens (c["steps"].toString().substring (0, 1000), " ", {});
            for (int i = 0; i < std::min (s.size(), (int) wts::ArpPattern::kMost); ++i) a.s[(size_t) i] = wts::ArpStep::from ((uint64_t) s[i].getHexValue64()).packed();
        }
        else if (c.hasType ("Melody") && k >= 0 && k < (int) p.melodies.size())
        {
            wts::GenSettings m; auto limit = [&] (const char* id, const char* param, int off) { int v = c.getProperty (id, 0); if (auto* q = apvts.getParameter (param)) { const auto r = q->getNormalisableRange(); v = juce::jlimit ((int) r.start - off, (int) r.end - off, v); } return v; };
            m.profile = limit ("profile", "gen_profile", 0); m.rs = limit ("rs", "gen_rs", 0); m.ts = limit ("ts", "gen_ts", 0); m.root = limit ("root", "gen_root", 1); m.scale = limit ("scale", "gen_scale", 1); m.source = limit ("source", "gen_source", 0); m.reading = limit ("reading", "gen_reading", 0); m.offset = limit ("offset", "gen_offset", 0);
            const float h = (float) (double) c.getProperty ("hold", 0.0); m.hold = std::isfinite (h) ? juce::jlimit (0.0f, 1.0f, h) : 0.0f; p.melodies[(size_t) k] = m;
        }
        else if (c.hasType ("Point"))
        {
            const int curve = c.getProperty ("curve", -1), at = c.getProperty ("at", -1); if (curve < 0 || curve > 1 || at < 0 || at >= wts::kCurvePoints) continue;
            PointBinding b; b.id = (uint32_t) std::max (1, (int) c.getProperty ("id", 1));
            static const char* const srcs[] { "sx", "sy", "sc" }; static const char* const depths[] { "dx", "dy", "dc" };
            for (int a = 0; a < 3; ++a)
            {
                const int s = c.getProperty (srcs[a], 0); if (s <= 0 || s >= wts::kNumModSources) continue;
                b.src[(size_t) a] = s; b.depth[(size_t) a] = juce::jlimit (-PointBinding::kFull, PointBinding::kFull, (int) c.getProperty (depths[a], 0));
            }
            if (b.any()) p.points[(size_t) curve][(size_t) at] = b;
        }
        else if (c.hasType ("Macro")) { if (const int nr = (int) c.getProperty ("nr", 0) - 3; nr >= 0 && nr < wts::kNumNewMacros) p.macroNames[(size_t) nr] = c["name"].toString().substring (0, 24); }
        else if (c.hasType ("Scale"))
        {
            wts::tuning::Scale s; s.name = c["name"].toString().substring (0, 80).toStdString(); bool good = true;
            for (const auto& x : juce::StringArray::fromTokens (c["cents"].toString().substring (0, 4000), " ", {})) { const double v = x.getDoubleValue(); good = good && std::isfinite (v) && std::abs (v) <= 12000.0; s.cents.push_back (v); } if (good && ! s.cents.empty() && s.cents.size() <= (size_t) wts::tuning::kMostTones && s.cents.back() > 0.0) p.scale = s;
        }
    }
    return p;
}
#else
void WTSynthProcessor::setPlay (const Play&) {}
void WTSynthProcessor::changePlay (const std::function<void (Play&)>&) {}
int WTSynthProcessor::arpToDraw() { return -1; }
bool WTSynthProcessor::bindPoint (int, int, int, int, float) { return false; }
void WTSynthProcessor::unbindPoint (int, int, int) {}
void WTSynthProcessor::pointInserted (int, int) {}
void WTSynthProcessor::pointRemoved (int, int) {}
int WTSynthProcessor::pointBindings() const noexcept { return 0; }
void WTSynthProcessor::dropPointBindings() {}
void WTSynthProcessor::takeScale (const wts::tuning::Scale&) {}
void WTSynthProcessor::melodyToKnobs() {}
wts::GenSettings WTSynthProcessor::shownMelody() const { return {}; }
void WTSynthProcessor::writePlay (juce::ValueTree&) const {}
void WTSynthProcessor::readPlay (const juce::ValueTree&) {}
WTSynthProcessor::Play WTSynthProcessor::parsePlay (const juce::ValueTree&) const { return {}; }
#endif
