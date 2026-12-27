// Own wavetables of the order "Hybrid 2: Quellen" (docs/Hybrid-Plan.md, section 5.3): formulas, sounds, freezing, bars, what a project keeps, undo, block size, the page.
// Linked into WTSynthHostTests: every part is one more block at the end. Artificial signals only.
#include "HybridRig.h"
#include "PluginEditor.h"
#include "Formula.h"
#include "TableTest.h"
#include "ArtSignals.h"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <random>

namespace tabletest
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::db; using namespace synthrig; using own::kFrames; using own::kPartials;
static double part (const own::OwnTable& t, int frame, int h) { return own::levelOf (t.level[(size_t) (frame * kPartials + h - 1)]); }
static own::OwnTablePtr made (const char* text) { std::string e; int at = 0; auto t = own::fromFormula (text, e, at); if (t == nullptr) std::printf ("    [info] %s: %s\n", text, e.c_str()); return t; }
static void poll (WTSynthProcessor& p) { ((juce::Timer&) p).timerCallback(); }
static bool wait (WTSynthProcessor& p) { for (int k = 0; k < 4000 && p.tablesBusy(); ++k) { juce::Thread::sleep (2); poll (p); } return ! p.tablesBusy(); }
// The two workers in the background, private in the processor: an explicit instantiation may name them
template <class Tag, typename Tag::Type Member> struct Reach { friend typename Tag::Type reach (Tag) { return Member; } };
struct Tables { using Type = own::TableMaker WTSynthProcessor::*; friend Type reach (Tables); };
struct Sets { using Type = own::SetMaker WTSynthProcessor::*; friend Type reach (Sets); };
template struct Reach<Tables, &WTSynthProcessor::tableMaker>;
template struct Reach<Sets, &WTSynthProcessor::setMaker>;
// Holds one of them: it stands in a job of its own until it is let go. So a test sees what happens meanwhile, however fast the machine is.
class Hold
{
public:
    template <class M> explicit Hold (M& maker)
    {
        maker.drop (kPlace); maker.ask (kPlace, "held by a test", [g = gate] (std::string&) { std::unique_lock<std::mutex> l (g->lock); g->here = true; g->turn.notify_all(); g->turn.wait (l, [&g] { return g->open; }); typename M::Done nothing; return nothing.table; });
        std::unique_lock<std::mutex> l (gate->lock); if (! gate->turn.wait_for (l, std::chrono::seconds (60), [this] { return gate->here; })) report (false, "the worker did not take the job that holds it");
    }
    ~Hold() { letGo(); }
    void letGo() { { const std::lock_guard<std::mutex> l (gate->lock); gate->open = true; } gate->turn.notify_all(); }
private:
    static constexpr int kPlace = 4;      // the place of the preset, and none of the three oscillators: nobody asks for it here
    struct Gate { std::mutex lock; std::condition_variable turn; bool here = false, open = false; };
    std::shared_ptr<Gate> gate = std::make_shared<Gate>();
};
static double tone (const Vec& x, double hz, size_t from, size_t n) { double re = 0, im = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2.0 * fxtest::kPi * (double) i / (double) n), a = 2.0 * fxtest::kPi * hz * (double) i / 48000.0; re += w * x[from + i] * std::cos (a); im += w * x[from + i] * std::sin (a); } return 4.0 / (double) n * std::sqrt (re * re + im * im); }

// ------------------------------------------------ formulas
static void formulas()
{
    double off = 0; const auto adds = made ("q <= rint(y*64 + 1) ? 1/q : 0"); int wrong = 0; if (adds != nullptr) for (int f = 0; f < kFrames; ++f)
    {
        const int top = (int) std::rint (f / 63.0 * 64.0 + 1.0); for (int h = 1; h <= kPartials; ++h) { const double a = part (*adds, f, h); if ((a > 0) != (h <= top)) ++wrong; else if (a > 0) off = std::max (off, std::abs (20.0 * std::log10 (a / part (*adds, f, 1) * h))); }
    }
    report (adds != nullptr && wrong == 0 && off < 0.45, "partials come in one by one: %d at a wrong place, levels off by at most %.2f dB (steps of 0.4 dB)", wrong, off);
    const auto odd = made ("(q % 2 == 1) ? (1/q)*(1 - y) : (1/q)*y"); wrong = 0; if (odd != nullptr) for (int h = 1; h <= kPartials; ++h) wrong += (part (*odd, 0, h) > 0) != (h % 2 == 1) || (part (*odd, 63, h) > 0) != (h % 2 == 0); report (odd != nullptr && wrong == 0, "odd partials turn into even ones (%d wrong)", wrong);
    // 0 / 0 in the whole first frame: right beside it the formula is a sine; behind it the partial n is y^(n-1) / n
    const auto zero = made ("atan(y*sin(2*pi*w)/(1 - y*cos(2*pi*w)))/(2*y)"); double worst = 0, first = 0; if (zero != nullptr) { for (int h = 2; h <= kPartials; ++h) first = std::max (first, part (*zero, 0, h)); for (int f : { 8, 20, 40, 55 }) for (int h = 2; h <= 60; ++h) { const double want = std::pow (f / 63.0, h - 1) / h; if (want > 1.0e-3) worst = std::max (worst, std::abs (20.0 * std::log10 (part (*zero, f, h) / part (*zero, f, 1) / want))); } }
    report (zero != nullptr && part (*zero, 0, 1) > 0.5 && first < 1.0e-4 && worst < 0.45, "0 / 0 in the first frame: a sine (partial 1 %.2f, others %.0f dB), the other frames off by at most %.2f dB", zero != nullptr ? part (*zero, 0, 1) : 0.0, 20.0 * std::log10 (first + 1.0e-9), worst);
    // every example: no silent frame, and the frames equally loud
    int silent = 0, uneven = 0; for (int k = 0; k < formula::kNumExamples; ++k) { const auto t = made (formula::kExamples[k].text); if (t == nullptr) { ++silent; continue; } for (int f = 0; f < kFrames; ++f) { double e = 0; for (int h = 1; h <= kPartials; ++h) e += 0.5 * part (*t, f, h) * part (*t, f, h); if (e == 0) ++silent; else uneven += std::abs (std::sqrt (e) - 0.5) > 0.03; } }
    report (formula::kNumExamples >= 12 && silent == 0 && uneven == 0, "%d examples: %d silent frames, %d of another loudness", formula::kNumExamples, silent, uneven);
    struct Case { const char* text; double y, want; int frame, i, n; }; const double w = 0.25; const Case cases[] {
        { "x", 0, 2 * w - 1, 0, 1, 4 }, { "w", 0, w, 0, 1, 4 }, { "y", 0.5, 0.5, 32, 1, 4 }, { "z", 0.25, -0.5, 16, 1, 4 }, { "2^3^2", 0, 512, 0, 1, 4 }, { "-2^2", 0, -4, 0, 1, 4 }, { "7 % 4", 0, 3, 0, 1, 4 }, { "1 < 2 ? 5 : 6", 0, 5, 0, 1, 4 }, { "1 > 2 ? 5 : 3 >= 3 ? 7 : 8", 0, 7, 0, 1, 4 },
        { "ln(e)", 0, 1, 0, 1, 4 }, { "log2(8) + log10(1000)", 0, 6, 0, 1, 4 }, { "sqrt(16) + abs(-3)", 0, 7, 0, 1, 4 }, { "tan(0.5) - sin(0.5)/cos(0.5)", 0, 0, 0, 1, 4 }, { "asin(1) + acos(1)", 0, fxtest::kPi / 2, 0, 1, 4 }, { "sinh(1) + cosh(1) - exp(1)", 0, 0, 0, 1, 4 }, { "tanh(100)", 0, 1, 0, 1, 4 }, { "min(2, 3) + max(2, 3)", 0, 5, 0, 1, 4 },
        { "floor(2.7) + frac(2.25) + sign(-4)", 0, 1.25, 0, 1, 4 }, { "rint(2.6)", 0, 3, 0, 1, 4 }, { "2 != 2", 0, 0, 0, 1, 4 }, { "2 == 2", 0, 1, 0, 1, 4 }, { "1e-3*1000", 0, 1, 0, 1, 4 } };
    wrong = 0; for (auto& c : cases) { const auto p = formula::compile (c.text); std::vector<double> v ((size_t) c.n); if (p.ok) formula::evaluate (p, c.y, c.frame, c.n, v.data()); if (! p.ok || std::abs (v[(size_t) c.i] - c.want) > 1.0e-9) { ++wrong; std::printf ("    [info] %s gives %g, not %g %s\n", c.text, p.ok ? v[(size_t) c.i] : 0.0, c.want, p.error.c_str()); } }
    report (wrong == 0, "notation: %d of %d cases wrong", wrong, (int) std::size (cases)); const auto a = made ("rand"), b = made ("rand"); report (a != nullptr && *a == *b, "rand is the same every time");
    // found by the independent check: numbers with a point are the nearest double, and one single 0 / 0 is no needle in the wave
    int inexact = 0; for (int k = 1; k < 1000; ++k) { char text[16]; std::snprintf (text, sizeof text, "0.%03d", k); const auto p = formula::compile (text); double v[4] {}; if (p.ok) formula::evaluate (p, 0, 0, 4, v); inexact += v[0] != (double) k / 1000.0; } const auto edge = formula::compile ("w < 0.75 ? 1 : -1"); double e[4] {}; formula::evaluate (edge, 0, 0, 4, e);
    report (inexact == 0 && e[2] == 1.0 && e[3] == -1.0, "numbers with a point: %d of 999 are not the nearest one; \"w < 0.75\" is %g at 0.75", inexact, e[3]);
    std::vector<double> sinc (2048); formula::evaluate (formula::compile ("sin(20*x)/(20*x)"), 0, 0, 2048, sinc.data()); report (std::abs (sinc[1024] - 1.0) < 1.0e-3, "sin(20*x)/(20*x) is %.4f in the middle (1)", sinc[1024]);
}
static void brokenFormulas()
{
    // whatever is typed: an answer in time, never a value that is no number, an error in words for what cannot be read
    const auto t0 = std::chrono::steady_clock::now(); int silent = 0; const std::string deep (400, '('), minus (900, '-'), many = [] { std::string s = "1"; while (s.size() < 990) s += "+1"; return s; }(), towers = [] { std::string s = "x"; while (s.size() < 900) s += "^x"; return s; }(), choices = [] { std::string s; while (s.size() < 900) s += "x?1:"; return s + "0"; }();
    for (const std::string& s : { std::string(), std::string (" "), std::string ("("), std::string (")"), std::string ("sin"), std::string ("sin("), std::string ("sin()"), std::string ("sin(1,2)"), std::string ("min(1)"), std::string ("1 2"), std::string ("x ?"), std::string ("x ? 1"), std::string ("x : 1"), std::string ("*3"), std::string ("3*"), std::string ("foo(x)"), std::string ("1..2"),
                                  std::string ("\xc3\xa4"), std::string ("x;y"), std::string ("x=1"), std::string ("x\0y", 3), deep, minus, many, towers, choices, std::string (5000, 'x'), std::string (100000, '('), deep + "x" + std::string (400, ')') }) { const auto p = formula::compile (s); if (! p.ok && p.error.empty()) ++silent; std::string e; int at = 0; const auto t = own::fromFormula (s, e, at); if (t == nullptr && e.empty()) ++silent; }
    std::mt19937 rnd (5); static const char* const bits[] { "x", "w", "y", "z", "q", "(", ")", "+", "-", "*", "/", "^", "%", "?", ":", "<", ">", "<=", "==", "!=", ",", "sin", "atan", "log", "sqrt", "exp", "min", "rand", "pi", "e", "1", "0", "1e308", ".5", "1e999", " ", "tan(", "cosh(", "floor(", "rint(" }; int read = 0, notNumber = 0; std::vector<double> v (512);
    for (int k = 0; k < 60000; ++k) { std::string s; for (int n = 1 + (int) (rnd() % 14); --n >= 0;) s += bits[rnd() % std::size (bits)]; const auto p = formula::compile (s); if (! p.ok) { silent += p.error.empty(); continue; } ++read; formula::evaluate (p, (double) (rnd() % 64) / 63.0, 3, 64, v.data()); for (int i = 0; i < 64; ++i) notNumber += ! std::isfinite (v[(size_t) i]); }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); report (silent == 0 && notNumber == 0 && read > 100, "60000 random texts, %d of them formulas: %d errors without words, %d values that are no number (%.1f s)", read, silent, notNumber, secs);
    double slowest = 0; for (const std::string& s : { towers, many, std::string ("sin(cosh(tan(x^0.3)^1.7)^0.9)*exp(-abs(log(abs(x)+1)))^sinh(y)") }) { const auto t1 = std::chrono::steady_clock::now(); std::string e; int at = 0; own::fromFormula (s, e, at); slowest = std::max (slowest, std::chrono::duration<double> (std::chrono::steady_clock::now() - t1).count()); }
    report (slowest < 5.0, "the most expensive formulas take %.2f s", slowest);
    for (const char* s : { "0", "1", "1/0", "sqrt(-1)", "q*0" }) { std::string e; int at = 0; const auto t = own::fromFormula (s, e, at); report (t == nullptr && ! e.empty(), "%s: no table, \"%s\"", s, e.c_str()); }
    std::string e; int at = 0; const auto huge = own::fromFormula ("sin(2*pi*w)*1e300 + 1e299*sin(4*pi*w)", e, at); report (huge != nullptr && std::abs (part (*huge, 5, 2) / part (*huge, 5, 1) - 0.1) < 0.01, "huge numbers are only a level");
}
// ------------------------------------------------ one set of phases, frames, a project
static void phases()
{
    double worst = 0, off = 0; int n = 0; std::mt19937 rnd (3); for (const char* text : { "sin(2*pi*w + 6*y*sin(2*pi*3*w))", "w < 0.5 - 0.45*y ? 1 : -1", "atan(y*sin(2*pi*w)/(1 - y*cos(2*pi*w)))/(2*y)" })
    {
        const auto t = made (text); WavetableSet set (false); own::build (*t, set); std::vector<std::complex<double>> a (2048), b (2048), m (2048); std::vector<float> fr; own::toFrames (*t, fr);
        for (int f = 0; f + 1 < kFrames; f += 3) { for (size_t i = 0; i < 2048; ++i) { const double u = fr[(size_t) f * 2048 + i], v = fr[(size_t) (f + 1) * 2048 + i]; a[i] = u; b[i] = v; m[i] = 0.5 * (u + v); } fft (a, false); fft (b, false); fft (m, false); for (size_t h = 1; h <= 60; ++h) { const double want = 0.5 * (std::abs (a[h]) + std::abs (b[h])); if (want > 2.0) { worst = std::max (worst, std::abs (20.0 * std::log10 (std::abs (m[h]) / want))); ++n; } off = std::max (off, std::abs (a[0])); } }
    }
    report (n > 500 && worst < 0.01 && off < 1.0e-3, "half way between two frames no partial is lost: %d partials, at most %.4f dB below the mean of both; DC %.1g", n, worst, off);
}
static void fromSounds()
{
    // a tone that goes from dark to bright, vibrato included: pitch found, levels along the way; noise: unsure, but a table all the same
    const double root = 146.83; const int n = 144000; std::vector<float> x ((size_t) n + 24000, 0.0f); std::vector<double> ph (31, 0.0); for (int i = 0; i < n; ++i) { const double t = i / 48000.0, f = root * std::exp2 (0.15 / 12.0 * std::sin (2 * fxtest::kPi * 5.0 * t)); double s = 0; for (int h = 1; h <= 30; ++h) { ph[(size_t) h] += h * f / 48000.0; s += std::pow (h, -2.5 + 2.0 * i / n) * std::sin (2 * fxtest::kPi * ph[(size_t) h]); } x[(size_t) i + 12000] = (float) (0.1 * s); }
    std::string e; const auto t = own::fromSound (x, 0.0, e); double worst = 0; if (t != nullptr) for (int f = 4; f < 60; f += 5) for (int h = 2; h <= 12; ++h) worst = std::max (worst, std::abs (20.0 * std::log10 (part (*t, f, h) / part (*t, f, 1) / std::pow (h, -2.5 + 2.0 * f / 63.0)))); report (t != nullptr && t->sure > 0.8 && worst < 1.6, "a tone that opens slowly: sure %.2f, the partials 2 to 12 follow it within %.2f dB", t != nullptr ? t->sure : 0.0f, worst);
    art::Noise r; std::vector<float> hiss; for (int i = 0; i < 48000; ++i) hiss.push_back ((float) (0.1 * r.n())); const auto u = own::fromSound (hiss, 220.0, e); report (u != nullptr && u->sure < 0.5f, "noise: a table all the same, and it says how sure it was (%.2f)", u != nullptr ? u->sure : 1.0f);
    for (int len : { 0, 1, 100, 2400, 5000 }) { std::vector<float> s ((size_t) len, 0.1f); e.clear(); const auto q = own::fromSound (s, 0, e); report (q != nullptr || ! e.empty(), "%d samples of nothing: %s", len, q != nullptr ? "a table" : e.c_str()); }
}
static void freezing()
{
    // what is frozen sounds like the oscillators did, shapers included. Played at the note it was frozen at (27): a shaper sounds a little different at every pitch, at A2 the partials below -35 dB are up to 1.7 dB off
    const Settings warped = [] { Settings s = kPlain; for (auto& q : Settings { { "wt_table", 34 }, { "o1_w1", 3 }, { "o1_w1a", 0.45f }, { "o1_w2", 9 }, { "o1_w2a", 0.4f }, { "way_o1", 4 }, { "way_o2", 4 }, { "phase_mode", 1 }, { "voice_spread", 0 }, { "timbre_drift", 0 } }) s.push_back (q); return s; }();
    auto p = make (warped); p->freezeSound (1); report (wait (*p) && p->ownPlace (1).table != nullptr && p->ownPlace (1).table->kind == own::kFrozen, "frozen"); report (p->apvts.getRawParameterValue ("o1_own")->load() == 2.0f, "oscillator 1 plays it at once");
    const auto t = p->ownPlace (1).table; double worst = 0; int n = 0; for (float pos : { 0.0f, 25.0f / 63.0f, 0.4f, 1.0f })      // on a frame and between two
    {
        auto a = make (warped); set (*a, "wt_pos", pos); settle (*a); auto b = make (warped); b->ownTableFromBars (0, own::barsFrom (*t, 1)); { juce::MemoryBlock m; p->getStateInformation (m); b->setStateInformation (m.getData(), (int) m.getSize()); } b->syncWavetable(); for (const char* id : { "o1_w1", "o1_w2" }) set (*b, id, 0); set (*b, "wt_pos", pos); settle (*b);
        const auto u = render (*a, { { 0, 27, 100 } }, 1.0, 512), v = render (*b, { { 0, 27, 100 } }, 1.0, 512); double A[25] {}, B[25] {}, top = 0, sa = 0, sb = 0; for (int h = 1; h <= 24; ++h) { A[h] = tone (u.l, (440.0 * std::exp2 (-42.0 / 12.0)) * h, 12000, 24000); B[h] = tone (v.l, (440.0 * std::exp2 (-42.0 / 12.0)) * h, 12000, 24000); sa += A[h] * A[h]; sb += B[h] * B[h]; } const double k = std::sqrt (sa / sb); for (double q : A) top = std::max (top, q);
        for (int h = 1; h <= 24; ++h) if (A[h] > 0.01 * top) { const double e = 20.0 * std::log10 (B[h] * k / A[h]); if (std::abs (e) > 0.7) std::printf ("    [info] position %.3f, partial %d (%.0f dB below the largest): %+.2f dB\n", pos, h, 20.0 * std::log10 (top / A[h]), e); worst = std::max (worst, std::abs (e)); ++n; }
    }
    report (n > 20 && worst < 1.0, "the frozen table against the shaped oscillator, down to -40 dB: %d partials within %.2f dB", n, worst);
}
static void inProjects()
{
    auto p = make ({}); juce::String err; int at = 0; report (p->ownTableFromFormula (0, "sin(2*pi*w + 6*y*sin(2*pi*3*w))", err, at) && wait (*p), "a formula in place 1"); p->ownTableFromBars (2, p->barsOfOscillator (0, 3)); set (*p, "o1_own", 1); set (*p, "o2_own", 3); set (*p, "osc2_level", 0.6f); set (*p, "o3_own", 1); set (*p, "osc3_level", 0.3f); p->syncWavetable(); settle (*p);
    juce::MemoryBlock state; p->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setPlayConfigDetails (0, 2, 48000.0, 512); q->setStateInformation (state.getData(), (int) state.getSize()); q->prepareToPlay (48000.0, 512); settle (*q);
    const auto a = render (*p, kSong, 0.5, 512), b = render (*q, kSong, 0.5, 512); float pk = 0; report (sound (a, pk) && a == b, "a project with own tables in all three oscillators sounds bit for bit the same (%d KB)", (int) state.getSize() / 1024);
    report (q->ownPlace (0).table != nullptr && *q->ownPlace (0).table == *p->ownPlace (0).table && *q->ownPlace (2).table == *p->ownPlace (2).table && q->ownPlace (1).table == nullptr, "formula, bars and levels come back");
    // nothing chosen: a project without tables says nothing of them, and the choice alone is silent about it
    auto plain = make ({}); juce::MemoryBlock none; plain->getStateInformation (none); auto xml = juce::AudioProcessor::getXmlFromBinary (none.getData(), (int) none.getSize()); report (xml != nullptr && ! xml->toString().contains ("<Tables"), "no tables: nothing of them in the project");
    auto empty = make ({ { "o1_own", 2 }, { "o2_own", 9 }, { "osc2_level", 0.5f } }), list = make ({ { "osc2_level", 0.5f } }); report (render (*empty, kSong, 0.4, 512) == render (*list, kSong, 0.4, 512), "an empty place and a spare entry play the table of the list");
    // damaged data
    int fine = 0; std::mt19937 rnd (9); auto full = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()); for (int k = 0; k < 40; ++k)
    {
        auto x = std::make_unique<juce::XmlElement> (*full); auto* extra = x->getChildByName ("Extra"); auto* tables = extra != nullptr ? extra->getChildByName ("Tables") : nullptr; if (tables == nullptr) break; for (auto* t : tables->getChildIterator()) { auto d = t->getStringAttribute ("data"); const int c = k % 5; if (c == 0) d = d.substring (0, (int) (rnd() % (unsigned) d.length())); else if (c == 1) d = "zzz"; else if (c == 2) d = {}; else if (c == 3) d = d.replaceSection ((int) (rnd() % (unsigned) (d.length() - 8)), 4, "AAAA"); else t->setAttribute ("place", (int) (rnd() % 100) - 50); t->setAttribute ("data", d); }
        juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary (*x, m); auto r = std::make_unique<WTSynthProcessor>(); r->setPlayConfigDetails (0, 2, 48000.0, 512); r->setStateInformation (m.getData(), (int) m.getSize()); r->prepareToPlay (48000.0, 512); const auto o = render (*r, kSong, 0.2, 512); bool ok = true; for (float s : o.l) ok = ok && std::isfinite (s) && std::abs (s) < 4.0f; fine += ok;
    }
    report (fine == 40, "damaged tables in the project: %d of 40 load and play", fine);
}
static void stepsBack()
{
    auto p = make ({}); auto own1 = [&p] { return p->apvts.getRawParameterValue ("o1_own")->load(); }; juce::String err; int at = 0; p->commitEdit(); const int depth = p->undoDepth(); p->ownTableFromFormula (0, "sin(2*pi*w)", err, at); wait (*p); p->commitEdit(); const auto sine = p->ownPlace (0).table; report (sine != nullptr && own1() == 1.0f && p->undoDepth() == depth + 1, "a formula is one step (%d)", p->undoDepth() - depth);
    auto third = [&p] { const auto x = render (*p, { { 0, 45, 100 } }, 0.5, 512); p->reset(); return db ((float) (tone (x.l, 330.0, 9600, 9600) / tone (x.l, 110.0, 9600, 9600))); };      // partial 3: a sine has none, a square a third of the first
    {
        Hold worker ((*p).*reach (Tables())), levels ((*p).*reach (Sets())); p->ownTableFromFormula (0, "sign(x)", err, at); bool old = true; for (int k = 0; k < 5; ++k) { poll (*p); old = old && p->ownPlace (0).table == sine && p->tablesBusy(); } const double before = third(); report (old && before < -60.0, "until the new one is ready the old one goes on (partial 3 at %.0f dB)", before);
        worker.letGo(); for (int k = 0; k < 4000 && p->ownPlace (0).table == sine; ++k) { juce::Thread::sleep (2); poll (*p); } for (int k = 0; k < 5; ++k) poll (*p); const double between = third(); report (p->ownPlace (0).table != nullptr && p->ownPlace (0).table != sine && p->tablesBusy() && between < -60.0, "and it sounds on until the levels of the new one are there too (partial 3 at %.0f dB)", between);
        levels.letGo(); wait (*p); const double after = third(); report (after > -12.0 && after < -7.0, "then the new one sounds (partial 3 at %.0f dB)", after);
    }
    const auto square = p->ownPlace (0).table; report (square != nullptr && square != sine && ! (*square == *sine), "then it is exchanged");
    report (! p->ownTableFromFormula (0, "sin(2*pi*", err, at) && err.isNotEmpty() && p->ownPlace (0).table == square, "a mistake: \"%s\" at %d, the old table stays", err.toRawUTF8(), at + 1); p->ownTableFromFormula (0, "x*0", err, at); wait (*p); report (p->ownPlace (0).table == square && p->takeTableProblem().isNotEmpty(), "a formula that is silent: said, and the old table stays");
    p->undo(); wait (*p); p->undo(); wait (*p); const auto one = p->ownPlace (0).table; report (one != nullptr && *one == *sine, "undo brings the sine back"); p->undo(); wait (*p); report (p->ownPlace (0).table == nullptr && own1() == 0.0f, "and once more: empty, the list plays"); p->redo(); wait (*p); report (p->ownPlace (0).table != nullptr && *p->ownPlace (0).table == *sine && own1() == 1.0f, "redo brings it again"); p->redo(); wait (*p); report (p->ownPlace (0).table != nullptr && *p->ownPlace (0).table == *square, "and the next one");
    p->ownTableFromBars (1, { {} }); report (own1() == 2.0f, "a place nobody plays is taken by oscillator 1"); p->ownTableFromFormula (1, "sin(4*pi*w)", err, at); wait (*p); report (own1() == 2.0f, "one that is played stays where it is"); p->clearOwnTable (1); report (p->ownPlace (1).table == nullptr, "emptied");
    // found by the independent check: two places filled right after each other are two steps
    auto q = make ({}); q->endEdits(); const int before = q->undoDepth(); q->ownTableFromFormula (0, "sin(2*pi*w)", err, at); q->ownTableFromFormula (1, "sin(4*pi*w)", err, at); wait (*q); const int steps = q->undoDepth() - before;
    q->undo(); wait (*q); const bool first = q->ownPlace (0).table != nullptr && q->ownPlace (1).table == nullptr; while (q->undoDepth() > before) { q->undo(); wait (*q); } const bool none = q->ownPlace (0).table == nullptr; for (int k = 0; k < steps; ++k) { q->redo(); wait (*q); }
    report (first && none && q->ownPlace (0).table != nullptr && q->ownPlace (1).table != nullptr, "two places filled at once: %d steps, the first undo keeps place 1 (%d), redo brings both back (%d, %d)", steps, first ? 1 : 0, q->ownPlace (0).table != nullptr ? 1 : 0, q->ownPlace (1).table != nullptr ? 1 : 0);
}
// Tables exchanged under held notes: the same at every block size, silent after the keys are up, no waiting in the audio thread, and an export that waits
static void playing()
{
    float most = 0; Stereo first; int stuck = 0; for (int blk : { 512, 1, 17, 64 })
    {
        auto p = make ({ { "osc2_level", 0.5f }, { "osc3_level", 0.3f } }, 48000.0, blk); juce::String err; int at = 0; p->ownTableFromFormula (0, "sin(2*pi*w + 6*y*sin(2*pi*3*w))", err, at); p->ownTableFromFormula (1, "(1 - y)*rand/sqrt(q) + y/q", err, at); set (*p, "o1_own", 0); p->syncWavetable(); settle (*p); Stereo o; juce::AudioBuffer<float> b (2, blk);
        auto run = [&] (int n, juce::MidiBuffer m) { while (n > 0) { const int k = std::min (blk, n); b.setSize (2, k, false, false, true); p->processBlock (b, m); m.clear(); o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + k); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + k); n -= k; } }; auto on = [] (int note, bool down) { juce::MidiBuffer m; m.addEvent (down ? juce::MidiMessage::noteOn (1, note, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, note), 0); return m; };
        const Settings turns[] { { { "o1_own", 1 } }, { { "o2_own", 2 }, { "wt_pos", 0.3f } }, { { "o3_own", 1 } }, { { "o1_own", 2 }, { "o2_own", 0 } }, { { "o1_own", 0 }, { "o3_own", 0 } }, { { "o1_own", 1 }, { "voice_mode", 1 } }, { { "o1_own", 3 } }, { { "voice_mode", 0 }, { "o1_own", 2 } } };
        for (int note : { 40, 47, 56 }) run (777, on (note, true)); for (auto& t : turns) { putAll (*p, t); p->syncWavetable(); run (2003, {}); } for (int note : { 40, 47, 56 }) run (333, on (note, false)); run (24000, {}); const size_t end = o.l.size(); float late = 0; run (4800, {}); for (size_t i = end; i < o.l.size(); ++i) late = std::max (late, std::abs (o.l[i])); stuck += late > 1.0e-5f;
        if (blk == 512) first = o; else for (size_t i = 0; i < o.l.size(); ++i) most = std::max ({ most, std::abs (o.l[i] - first.l[i]), std::abs (o.r[i] - first.r[i]) });
    }
    report (most == 0.0f && stuck == 0, "tables exchanged under held notes: difference between block sizes %.2g, %d of 4 go on sounding", most, stuck);
    auto live = make ({}); juce::String err; int at = 0; Hold atWork ((*live).*reach (Tables())); live->ownTableFromFormula (0, "sin(1000*pi*w)*cosh(tan(x*0.1)) + 0.001*x", err, at); juce::AudioBuffer<float> b (2, 64); const auto t0 = std::chrono::steady_clock::now(); { juce::MidiBuffer m; live->processBlock (b, m); } const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); report (live->tablesBusy() && live->ownPlace (0).table == nullptr, "a block comes back while the table is still being made (%.2f ms)", ms); atWork.letGo();
    auto ex = make ({}); ex->ownTableFromFormula (0, "sign(x)*(1 - y) + y*x + 0.0001*rand", err, at); ex->setNonRealtime (true); report (! ex->tablesBusy() && ex->ownPlace (0).table != nullptr && ex->ownTablePlays (0), "an export that starts at once has the table");
    // the set for the oscillator is worked out in the background too: until it lies ready the old table plays, and the page does not stand still
    auto page = make ({}); page->setNonRealtime (false); Hold levels ((*page).*reach (Sets())); page->ownTableFromBars (0, page->barsOfOscillator (0, 2)); for (int k = 0; k < 5; ++k) poll (*page); const bool early = page->ownTablePlays (0), busy = page->tablesBusy(); levels.letGo(); const bool came = wait (*page) && page->ownTablePlays (0); report (! early && busy && came, "drawn by hand: not built while the page waits (%d, %d), there a moment later (%d)", early ? 1 : 0, busy ? 1 : 0, came ? 1 : 0);
    juce::MemoryBlock drawn; page->getStateInformation (drawn); auto loaded = make ({}); loaded->setStateInformation (drawn.getData(), (int) drawn.getSize()); report (loaded->ownTablePlays (0) && ! loaded->tablesBusy(), "a loaded project plays its table from the first sample");
    auto save = make ({}); save->ownTableFromFormula (0, "sign(x)*(1 - y) + y*x + 0.0002*rand", err, at); juce::MemoryBlock m; save->getStateInformation (m); auto back = std::make_unique<WTSynthProcessor>(); back->setStateInformation (m.getData(), (int) m.getSize()); report (back->ownPlace (0).table != nullptr, "so has a project that is saved at once");
}
template <int K> static void everywhereOwn()
{
    const Given g ([] (WTSynthProcessor& p) { juce::String e; int at = 0; p.ownTableFromFormula (0, "sin(2*pi*w + 6*y*sin(2*pi*3*w))", e, at); p.ownTableFromFormula (1, "(1 - y)*rand/sqrt(q) + y/q", e, at); set (p, "o1_own", 0); });
    if (K == 0) everywhere ("oscillator 1 with an own table", { { "o1_own", 1 }, { "wt_pos", 0.6f }, { "unison", 2 }, { "detune", 12 } }); else everywhere ("oscillators 2 and 3 with own tables", { { "o1_own", 2 }, { "o2_own", 1 }, { "osc2_level", 0.7f }, { "o3_own", 2 }, { "osc3_level", 0.5f }, { "o1_w1", 3 }, { "o1_w1a", 0.4f } });
}
// ------------------------------------------------ the page
static juce::Component* byId (juce::Component& c, const juce::String& id) { if (c.getComponentID() == id) return &c; for (auto* k : c.getChildren()) if (auto* r = byId (*k, id)) return r; return nullptr; }
static juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> at, juce::Point<float> down) { const auto now = juce::Time::getCurrentTime(); return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &c, &c, now, down, now, 1, at != down }; }
static void page()
{
    WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); set (p, "wt_table", 34); p.uiPage.store (17); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto now = [&] { poll (p); dynamic_cast<WTSynthEditor*> (ed.get())->updateNow(); }; now();
    auto shot = [&] (const char* name) { if (const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR")) { juce::File f = juce::File (dir).getChildFile (juce::String (name) + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), o); } };
    auto click = [&] (const juce::String& id) { auto* c = byId (*ed, id); if (c == nullptr) { report (false, "no %s", id.toRawUTF8()); return; } const juce::Point<float> a (5, 5); c->mouseDown (mouseAt (*c, a, a)); c->mouseUp (mouseAt (*c, a, a)); now(); wait (p); now(); };
    auto* f = dynamic_cast<juce::TextEditor*> (byId (*ed, "tblFormula")); report (f != nullptr, "the field for the formula"); if (f == nullptr) return;
    int made1 = 0; for (int k = 0; k < formula::kNumExamples; ++k) { click ("tblExample" + juce::String (k)); const auto t = p.ownPlace (0).table; made1 += t != nullptr && t->text == formula::kExamples[k].text; } report (made1 == formula::kNumExamples, "%d of %d examples make a table with one click", made1, formula::kNumExamples); shot ("table_formel");
    f->setText ("sin(2*pi*w) + ", false); const auto old = p.ownPlace (0).table; click ("tblCompute"); report (p.ownPlace (0).table == old, "a mistake in the field: the old table stays"); shot ("table_fehler"); f->setText ("sin(2*pi*w)", false); click ("tblCompute"); report (p.ownPlace (0).table != nullptr && p.ownPlace (0).table->text == "sin(2*pi*w)", "corrected");
    // bars: in an empty place they start from what oscillator 1 plays; a stroke, then the buttons
    click ("tblPlace1"); auto* b = byId (*ed, "tblBars"); const juce::Point<float> a (100, 60), c (300, 120); b->mouseDown (mouseAt (*b, a, a)); b->mouseDrag (mouseAt (*b, c, a)); b->mouseUp (mouseAt (*b, c, a)); now(); auto t = p.ownPlace (1).table; report (t != nullptr && t->kind == own::kDrawn && (int) t->keys.size() == 4 && t->keys[0] != t->keys[1], "a stroke over the bars of an empty place makes a drawn table of %d pictures", t != nullptr ? (int) t->keys.size() : 0);
    click ("tblNoFund"); t = p.ownPlace (1).table; bool gone = true; for (auto& k : t->keys) gone = gone && k[0] == 0; for (int fr = 0; fr < kFrames; ++fr) gone = gone && t->level[(size_t) (fr * kPartials)] == 0; report (gone, "without the fundamental"); click ("tblOdd"); t = p.ownPlace (1).table; bool odd = true; for (auto& k : t->keys) for (size_t i = 1; i < 64; i += 2) odd = odd && k[i] == 0; report (odd, "odd ones only");
    const auto before = t->keys[0]; click ("tblLight"); t = p.ownPlace (1).table; int up = 0; for (size_t i = 2; i < 64; ++i) up += t->keys[0][i] > before[i]; click ("tblDark"); report (up > 5, "brighter raises %d of the bars", up);
    auto tab = [&] (int k) { const juce::Point<float> q (14.0f + 26.0f * (float) k + 8.0f, 14.0f); b->mouseDown (mouseAt (*b, q, q)); b->mouseUp (mouseAt (*b, q, q)); now(); return (int) p.ownPlace (1).table->keys.size(); }; int n = tab (4); report (n == 5, "one picture more (%d)", n); while (n < 8) n = tab (n); report (tab (8) == 8, "not more than 8"); n = tab (9); report (n == 7, "one less (%d)", n); shot ("table_hand");
    click ("tblPlace2"); click ("tblFromA"); report (p.ownPlace (2).table == nullptr, "no sound in slot A: nothing happens"); auto s = std::make_shared<spec::Sound>(); spec::Model m; { const auto voice = art::artVoice (1.5, 180.0); spec::AnalysisInfo info; report (spec::analyse (voice.data(), (int) voice.size(), 48000.0, m, info), "a sound"); } s->zones.push_back (std::move (m)); p.addRecording (0, "Kunststimme", s); now(); click ("tblFromA"); t = p.ownPlace (2).table; report (t != nullptr && t->kind == own::kSound && t->name == "Kunststimme", "from sound A (sure %.2f)", t != nullptr ? t->sure : 0.0f); shot ("table_klang");
    click ("tblPlace3"); click ("tblFreeze"); t = p.ownPlace (3).table; report (t != nullptr && t->kind == own::kFrozen, "frozen into place 4"); shot ("table_eingefroren"); click ("tblPlace4"); click ("tblCompute"); report (p.ownPlace (4).table == nullptr, "the place of the preset is not written on"); click ("tblPlace3"); click ("tblClear"); report (p.ownPlace (3).table == nullptr, "emptied"); click ("tblPlace4"); click ("tblCompute"); report (p.ownPlace (3).table != nullptr, "from the place of the preset a new table goes to the first empty one");
}

struct Part { void (*run)(); };
static const Part parts[] = { { formulas }, { brokenFormulas }, { phases }, { fromSounds }, { freezing }, { inProjects }, { stepsBack }, { playing }, { everywhereOwn<0> }, { everywhereOwn<1> }, { page } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
