// Port check: C++ melody core against docs/melody-generator/golden_vectors.json (given) and
// Tests/melody_extra_golden.json (generated from core.js by Tools/gen_melody_extra.js). Floats to 1e-9.
#include "MelodyCore.h"
#include "Sequencer.h"
#include <juce_core/juce_core.h>
#include <cmath>
#include <cstdio>

using namespace wts::mel;
static int failures = 0, checks = 0;
static void check (bool ok, const juce::String& what)
{
    ++checks;
    if (! ok) { ++failures; if (failures <= 40) std::printf ("  [FAIL] %s\n", what.toRawUTF8()); }
}

static juce::var load (const juce::String& path)
{
    juce::File f (path);
    if (! f.existsAsFile()) { std::printf ("missing file %s\n", path.toRawUTF8()); std::exit (2); }
    return juce::JSON::parse (f);
}

static std::string S (const juce::var& v) { return v.toString().toStdString(); }
static bool near (double a, double b) { return std::abs (a - b) <= 1e-9 * std::max (1.0, std::abs (b)); }

// golden "steps" entries are objects; extra entries are arrays [on,n,pitch,acc,slide,long,gap]
static bool sameStep (const Step& e, const juce::var& w)
{
    if (w.isArray())
        return e.on == ((int) w[0] != 0) && e.n == (int) w[1] && e.pitch == (int) w[2] && e.acc == ((int) w[3] != 0)
            && e.slide == ((int) w[4] != 0) && e.lng == ((int) w[5] != 0) && e.gap == (int) w[6];
    return e.on == (bool) w["on"] && e.n == (int) w["n"] && e.pitch == (int) w["pitch"] && e.acc == (bool) w["acc"]
        && e.slide == (bool) w["slide"] && e.lng == (bool) w["long"] && e.gap == (int) w["gap"];
}
static bool sameSteps (const std::vector<Step>& a, const juce::var& w)
{
    if ((int) a.size() != w.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) if (! sameStep (a[i], w[(int) i])) return false;
    return true;
}
static bool sameInts (const std::vector<int>& a, const juce::var& w)
{
    if ((int) a.size() != w.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) if (a[i] != (int) w[(int) i]) return false;
    return true;
}
static bool sameStab (const Params& p, int base, const juce::var& w)
{
    if (w.size() != p.len) return false;
    for (int s = 0; s < p.len; ++s)
    {
        std::vector<int> out; const bool has = stabPitches (p, base, s, out);
        const auto& x = w[s];
        if (x.isVoid() || x.isUndefined()) { if (has) return false; continue; }
        if (! has || ! sameInts (out, x)) return false;
    }
    return true;
}
static bool sameDrum (const DrumPlan& d, const juce::var& w)
{
    return d.k == (int) w["k"] && d.f0 == (int) w["f0"] && d.f1 == (int) w["f1"] && near (d.tau, (double) w["tau"])
        && d.ha == (int) w["ha"] && d.hb == (int) w["hb"] && d.hm == (int) w["hm"];
}

static void runCase (const juce::var& c, const char* tag, bool extra)
{
    const std::string prof = S (c["profile"]), scl = S (c["scale"]);
    const int64_t rs = (int64_t) (juce::int64) c["rs"], ts = (int64_t) (juce::int64) c["ts"];
    const int base = (int) c["base"];
    const juce::String id = juce::String (tag) + " " + prof + " rs " + juce::String ((int) rs) + " ts " + juce::String ((int) ts);
    check (baseOf ((int) c["root"]) == base, id + ": baseOf");
    const auto p = derive (prof, rs, ts, scl);
    const auto pat = build (p, base);
    check ((int) pat.size() == (int) c["len"], id + ": length");
    check (sameSteps (pat, c["steps"]), id + ": steps");
    std::vector<int> bs; for (int b = 0; b < p.bars; ++b) bs.push_back (bassPitch (p, base, b));
    check (sameInts (bs, c["bass"]), id + ": bass");
    check (sameStab (p, base, c["stab"]), id + ": stab");
    check (encodeNumber (pat).toString() == S (c["numTon"]), id + ": numTon");
    check (encodeSteps (p, pat).toString() == S (c["numSchritt"]), id + ": numSchritt");
    check (sameDrum (drumPlan (rs), c["drum"]), id + ": drumPlan");

    BigUInt nt, ns;
    BigUInt::fromString (S (c["numTon"]), nt); BigUInt::fromString (S (c["numSchritt"]), ns);
    if (! extra)
    {
        check (sameSteps (fromNumber (p, pat, nt, base), c["fromNumTon"]), id + ": fromNumber");
        check (sameSteps (fromSteps (p, pat, ns, base), c["fromNumSchritt"]), id + ": fromSteps");
    }
    else
    {
        BigUInt rt, rsn;
        BigUInt::fromString (S (c["randTon"]), rt); BigUInt::fromString (S (c["randSchritt"]), rsn);
        check (randomNumber (rs + 11, (int) pat.size(), p.L).toString() == S (c["randTon"]), id + ": randomNumber");
        check (randomSteps (ts + 13, (int) pat.size()).toString() == S (c["randSchritt"]), id + ": randomSteps");
        check (sameSteps (fromNumber (p, pat, rt, base), c["fromRandTon"]), id + ": fromNumber(random)");
        check (sameSteps (fromSteps (p, pat, rsn, base), c["fromRandSchritt"]), id + ": fromSteps(random)");
        check (digitCount (nt) == (int) c["digitsTon"] && count16 (ns) == (int) c["count16"], id + ": digit counts");
        const auto& ns2 = c["noteSteps"];
        const auto& P = profile (prof);
        bool ok = true;
        for (int i = 0; i < ns2.size(); ++i) ok &= near (noteSteps (pat[(size_t) i], p.gate, P.hold), (double) ns2[i]);
        check (ok && near (p.gate, (double) c["gate"]), id + ": noteSteps and gate");
    }
    if (auto* obj = c["sources"].getDynamicObject())
        for (auto& prop : obj->getProperties())
        {
            const juce::String key = prop.name.toString();
            const std::string sid = key.upToFirstOccurrenceOf ("@", false, false).toStdString();
            const int off = key.fromFirstOccurrenceOf ("@", false, false).getIntValue();
            check (numberFromSource (p, pat, sid, off).toString() == S (prop.value["ton"]), id + ": source " + key + " ton");
            check (stepsFromSource (p, pat, sid, off).toString() == S (prop.value["schritt"]), id + ": source " + key + " schritt");
        }
}

int main()
{
    const juce::String docs = juce::String (WTSYNTH_DOCS_DIR), extra = juce::String (WTSYNTH_TESTS_DIR);

    std::puts ("golden_vectors.json (21 cases from docs/melody-generator)");
    const auto g = load (docs + "/golden_vectors.json");
    for (int i = 0; i < g["cases"].size(); ++i)
    {
        const auto& c = g["cases"][i];
        runCase (c, "golden", false);
    }
    // The same vectors through the plugin path (wts::makePattern / generatorNumber with explicit key and scale), not through the core API.
    {
        const int before = checks; int plugCases = 0;
        for (int i = 0; i < g["cases"].size(); ++i)
        {
            const auto& c = g["cases"][i];
            wts::GenSettings gs; gs.profile = -1;
            for (int k = 0; k < wts::numProfiles(); ++k) if (wts::mel::profiles()[(size_t) k].id == S (c["profile"])) gs.profile = k;
            gs.rs = (int) c["rs"]; gs.ts = (int) c["ts"]; gs.root = (int) c["root"];
            gs.scale = -1; for (int k = 0; k < wts::numScales(); ++k) if (std::string (wts::scaleName (k)) == S (c["scale"])) gs.scale = k;
            const juce::String id = "plugin " + juce::String (S (c["profile"])) + " rs " + juce::String (gs.rs) + " ts " + juce::String (gs.ts);
            check (gs.profile >= 0 && gs.scale >= 0, id + ": profile and scale found");
            const auto pat = wts::makePattern (gs);
            bool ok = pat.valid && pat.len == (int) c["len"];
            for (int st = 0; ok && st < pat.len; ++st)
            {
                const auto& w = c["steps"][st]; const auto& e = pat.steps[st];
                ok &= e.on == (bool) w["on"] && e.pitch == (int) w["pitch"] && e.acc == (bool) w["acc"] && e.slide == (bool) w["slide"] && e.gap == (int) w["gap"];
            }
            check (ok, id + ": plugin pattern steps equal the golden steps");
            bool okb = true; for (int b = 0; b < pat.bars; ++b) okb &= pat.bass[b] == (int) c["bass"][b];
            check (okb && pat.root == (int) c["root"], id + ": bass line and key");
            if (auto* obj = c["sources"].getDynamicObject())
                for (auto& prop : obj->getProperties())
                {
                    const juce::String key = prop.name.toString();
                    const std::string sid = key.upToFirstOccurrenceOf ("@", false, false).toStdString();
                    wts::GenSettings q = gs; q.offset = key.fromFirstOccurrenceOf ("@", false, false).getIntValue();
                    q.source = sid == "pi" ? 1 : sid == "e" ? 2 : sid == "w2" ? 3 : sid == "fib" ? 4 : 5;
                    q.reading = 0; check (wts::generatorNumber (q) == S (prop.value["ton"]), id + ": number " + key + " ton");
                    q.reading = 1; check (wts::generatorNumber (q) == S (prop.value["schritt"]), id + ": number " + key + " schritt");
                }
            ++plugCases;
        }
        std::printf ("  plugin path: %d golden cases, %d checks\n", plugCases, checks - before);
    }
    std::printf ("  cases %d, checks so far %d, failures %d\n", g["cases"].size(), checks, failures);
    for (int i = 0; i < g["effSwing"].size(); ++i)
    {
        const auto& e = g["effSwing"][i];
        check (near (effSwing ((double) e["swing"], (double) e["bpm"]), (double) e["eff"]), "effSwing " + juce::String ((int) e["swing"]) + "/" + juce::String ((int) e["bpm"]));
    }
    for (const auto* nm : { "pi", "e", "w2" })
        check (constDigits (nm).substr (0, S (g["constDigits"][nm]).size()) == S (g["constDigits"][nm]) && constDigits (nm).size() == 600, juce::String ("constDigits ") + nm);
    for (int i = 0; i < g["kickFreq"].size(); ++i)               // golden kickFreq belongs to drumPlan(321) (found by search, see report)
        check (near (kickFreq (drumPlan (321), (double) g["kickFreq"][i]["t"]), (double) g["kickFreq"][i]["f"]), "kickFreq golden t=" + juce::String ((double) g["kickFreq"][i]["t"]));

    std::puts ("extra vectors (generated from core.js)");
    const auto x = load (extra + "/melody_extra_golden.json");
    const int before = checks;
    for (int i = 0; i < x["cases"].size(); ++i) runCase (x["cases"][i], "extra", true);
    for (int i = 0; i < x["setups"].size(); ++i)
    {
        const auto& e = x["setups"][i];
        const auto s = pickSetup (S (e["profile"]), (juce::int64) e["seed"]);
        check (s.root == (int) e["root"] && s.scale == S (e["scale"]) && s.bpm == (int) e["bpm"] && s.swing == (int) e["swing"],
               "pickSetup " + juce::String (S (e["profile"])) + " seed " + juce::String ((int) (juce::int64) e["seed"]));
    }
    for (int i = 0; i < x["euclid"].size(); ++i)
    {
        const auto& e = x["euclid"][i];
        bool ok = true; for (int j = 0; j < 16; ++j) ok &= euclidBit (j, (int) e["k"], (int) e["r"]) == (int) e["bits"][j];
        check (ok, "euclid k " + juce::String ((int) e["k"]) + " r " + juce::String ((int) e["r"]));
    }
    for (int i = 0; i < x["parse"].size(); ++i)
    {
        const auto& e = x["parse"][i]; BigUInt b;
        const bool okp = BigUInt::fromString (S (e["in"]), b);
        if (e["out"].isVoid()) check (! okp, "parse rejects '" + juce::String (S (e["in"])) + "'");
        else check (okp && b.toString() == S (e["out"]), "parse '" + juce::String (S (e["in"])) + "'");
    }
    for (int i = 0; i < x["effSwing"].size(); ++i)
        check (near (effSwing ((double) x["effSwing"][i]["swing"], (double) x["effSwing"][i]["bpm"]), (double) x["effSwing"][i]["eff"]), "effSwing extra");
    for (int i = 0; i < x["kick"].size(); ++i)
        check (near (kickFreq (drumPlan (321), (double) x["kick"][i]["t"]), (double) x["kick"][i]["f"]), "kickFreq extra");
    {
        const auto dp = drumPlan (321); bool ok = true;
        for (int s = 0; s < 64; ++s) ok &= (ghostHat (dp, s) ? 1 : 0) == (int) x["hat"][s];
        check (ok, "ghostHat 64 steps");
    }
    std::printf ("  extra checks %d\n", checks - before);

    std::printf ("%d checks, %d failures\n", checks, failures);
    std::puts (failures ? "FAILED" : "ALL PASSED");
    return failures ? 1 : 0;
}
