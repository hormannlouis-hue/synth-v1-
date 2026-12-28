#include "Formula.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>

namespace wts::formula
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
enum Op : uint8_t { oNumber, oX, oW, oY, oZ, oQ, oRand, oNeg, oNot, oAdd, oSub, oMul, oDiv, oMod, oPow, oLt, oLe, oGt, oGe, oEq, oNe, oAnd, oOr, oPick, oMin, oMax,
                  oSin, oCos, oTan, oAsin, oAcos, oAtan, oSinh, oCosh, oTanh, oExp, oLn, oLog2, oLog10, oSqrt, oAbs, oSign, oFloor, oCeil, oRint, oFrac, oAsinh, oAcosh, oAtanh, oAtan2, oClamp, oIn, oSel, oFix };
struct Name { const char* text; uint8_t op; int args; };      // args 2: two or more, -2 and -3: exactly so many, 0: any number
constexpr Name kFunctions[] { { "sin", oSin, 1 }, { "cos", oCos, 1 }, { "tan", oTan, 1 }, { "asin", oAsin, 1 }, { "acos", oAcos, 1 }, { "atan", oAtan, 1 }, { "sinh", oSinh, 1 }, { "cosh", oCosh, 1 }, { "tanh", oTanh, 1 }, { "exp", oExp, 1 },
                              { "ln", oLn, 1 }, { "log", oLn, 1 }, { "log2", oLog2, 1 }, { "log10", oLog10, 1 }, { "sqrt", oSqrt, 1 }, { "abs", oAbs, 1 }, { "sign", oSign, 1 }, { "floor", oFloor, 1 }, { "ceil", oCeil, 1 }, { "rint", oRint, 1 }, { "round", oRint, 1 }, { "frac", oFrac, 1 },
                              { "min", oMin, 2 }, { "max", oMax, 2 }, { "pow", oPow, -2 },
                              { "asinh", oAsinh, 1 }, { "acosh", oAcosh, 1 }, { "atanh", oAtanh, 1 }, { "mod", oMod, -2 }, { "atan2", oAtan2, -2 }, { "clamp", oClamp, -3 }, { "sum", oAdd, 0 }, { "avg", oAdd, 0 } };

// Precedence, loosest first: ? :   ||   &&   == != < <= > >=   + -   * / %   sign   ^ ** (to the right)
struct Parser
{
    const std::string& s; Program& p; size_t at = 0; int depth = 0, high = 0, now = 0; bool failed = false, wave = false;

    void fail (const std::string& why, size_t where) { if (! failed) { failed = true; p.error = why; p.at = (int) std::min (where, s.size()); } }
    void skip() { while (at < s.size() && (s[at] == ' ' || s[at] == '\t' || s[at] == '\n' || s[at] == '\r')) ++at; }
    bool take (const char* t) { skip(); const size_t n = std::strlen (t); if (s.compare (at, n, t) != 0) return false; at += n; return true; }
    char next() { skip(); return at < s.size() ? s[at] : '\0'; }
    void put (uint8_t op, int grows, double v = 0.0)
    {
        now += grows; high = std::max (high, now); if ((int) p.steps.size() >= kMaxSteps || high > kMaxStack) { fail ("Die Formel ist zu lang.", at); return; }
        p.steps.push_back ({ op, v });
    }
    struct Deeper { Parser& q; explicit Deeper (Parser& a) : q (a) { if (++q.depth > kMaxDepth) q.fail ("Zu viele Klammern ineinander.", q.at); } ~Deeper() { --q.depth; } };

    void choice()
    {
        const Deeper d (*this); if (failed) return; either(); if (failed || ! take ("?")) return;
        choice(); if (failed) return; if (! take (":")) { fail ("Hier fehlt \":\" zu dem \"?\".", at); return; } choice(); put (oPick, -2);
    }
    void either() { both(); while (! failed && take ("||")) { both(); put (oOr, -1); } }
    void both() { compare(); while (! failed && take ("&&")) { compare(); put (oAnd, -1); } }
    void compare()
    {
        sum(); struct C { const char* t; uint8_t op; }; static constexpr C all[] { { "<=", oLe }, { ">=", oGe }, { "==", oEq }, { "!=", oNe }, { "<", oLt }, { ">", oGt } };
        for (bool more = true; more && ! failed;) { more = false; for (auto& c : all) if (take (c.t)) { sum(); put (c.op, -1); more = true; break; } }
        if (! failed && next() == '=') fail ("Zum Vergleichen braucht es \"==\".", at);
    }
    void sum() { product(); while (! failed) { if (take ("+")) { product(); put (oAdd, -1); } else if (take ("-")) { product(); put (oSub, -1); } else return; } }
    void product() { signedOne(); while (! failed) { if (take ("*")) { signedOne(); put (oMul, -1); } else if (take ("/")) { signedOne(); put (oDiv, -1); } else if (take ("%")) { signedOne(); put (oMod, -1); } else return; } }
    void signedOne()
    {
        const Deeper d (*this); if (failed) return; const char c = next(); if (c == '-') { ++at; signedOne(); put (oNeg, 0); return; } if (c == '+') { ++at; signedOne(); return; }
        if (c == '!' && s.compare (at, 2, "!=") != 0) { ++at; signedOne(); put (oNot, 0); return; }
        one(); if (! failed && (take ("^") || take ("**"))) { signedOne(); put (oPow, -1); }
    }
    static bool letter (char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; } static bool digit (char c) { return c >= '0' && c <= '9'; }
    void one()
    {
        const char c = next(); const size_t from = at;
        if (c == '(') { ++at; choice(); if (! failed && ! take (")")) fail ("Hier fehlt eine schlie\xc3\x9f" "ende Klammer.", at); return; }
        if (digit (c) || c == '.')
        {
            double v = 0.0, part = 0.1; int digits = 0; while (at < s.size() && digit (s[at])) { v = v * 10.0 + (s[at++] - '0'); ++digits; }
            if (at < s.size() && s[at] == '.') { ++at; while (at < s.size() && digit (s[at])) { v += part * (s[at++] - '0'); part *= 0.1; ++digits; } }
            if (digits == 0) { fail ("Hier steht ein Punkt ohne Zahl.", from); return; }
            if (at + 1 < s.size() && (s[at] == 'e' || s[at] == 'E') && (digit (s[at + 1]) || ((s[at + 1] == '-' || s[at + 1] == '+') && at + 2 < s.size() && digit (s[at + 2]))))
            { ++at; const bool down = s[at] == '-'; if (s[at] == '-' || s[at] == '+') ++at; int e = 0; while (at < s.size() && digit (s[at])) { e = std::min (999, e * 10 + (s[at++] - '0')); } v *= std::pow (10.0, down ? -e : e); }
            double exact = 0.0; if (std::from_chars (s.data() + from, s.data() + at, exact).ec == std::errc()) v = exact;      // the nearest double, in every language of the system; too large or too small: as counted above
            if (at < s.size() && letter (s[at])) { fail ("Zwischen der Zahl und dem Namen fehlt ein Zeichen, zum Beispiel \"*\".", at); return; }
            put (oNumber, 1, v); return;
        }
        if (letter (c))
        {
            std::string n; while (at < s.size() && (letter (s[at]) || digit (s[at]))) { const char k = s[at++]; n += k >= 'A' && k <= 'Z' ? (char) (k + 32) : k; }
            if (n == "x") { wave = true; put (oX, 1); return; } if (n == "w") { wave = true; put (oW, 1); return; } if (n == "y") { put (oY, 1); return; } if (n == "z") { put (oZ, 1); return; } if (n == "q") { p.partials = true; put (oQ, 1); return; }
            if (n == "pi") { put (oNumber, 1, kPi); return; } if (n == "e") { put (oNumber, 1, 2.71828182845904523536); return; } if (n == "in" || n == "sel") { p.reads = true; put (n == "in" ? oIn : oSel, 1); return; }
            if (n == "rand" || n == "rrnd" || n == "rfix") { if (take ("(") && ! take (")")) fail ("\"" + n + "\" braucht nichts in der Klammer.", at); put (n == "rfix" ? oFix : oRand, 1); return; }      // rrnd is rand under the name it has elsewhere; there `rand` is what is called rfix here
            for (auto& f : kFunctions) if (n == f.text)
            {
                if (! take ("(")) { fail ("Nach \"" + n + "\" fehlt eine Klammer auf.", at); return; }
                const int exact = f.args < 0 ? -f.args : 0; choice(); int args = 1;
                while (! failed && take (","))
                {
                    choice(); ++args; if (f.args == 1) { fail ("\"" + n + "\" nimmt nur einen Wert. Dezimalzahlen schreibt man mit Punkt.", at); return; }
                    if (exact > 0 && args > exact) { fail ("\"" + n + (exact == 3 ? "\" nimmt drei Werte." : "\" nimmt zwei Werte."), at); return; } if (exact == 0) put (f.op, -1);
                }
                if (failed) return; if (args < exact || args < f.args) { fail ("\"" + n + (exact == 3 ? "\" braucht drei Werte, getrennt durch Kommas." : "\" braucht zwei Werte, getrennt durch ein Komma."), at); return; }
                if (! take (")")) { fail ("Hier fehlt eine schlie\xc3\x9f" "ende Klammer.", at); return; }
                if (f.args == 1) put (f.op, 0); else if (exact > 0) put (f.op, 1 - exact); else if (n == "avg" && args > 1) { put (oNumber, 1, (double) args); put (oDiv, -1); }
                return;
            }
            fail ("\"" + n + "\" kenne ich nicht.", from); return;
        }
        fail (c == '\0' ? "Hier h\xc3\xb6rt die Formel zu fr\xc3\xbch auf." : c == ')' ? "Hier fehlt etwas vor der Klammer." : "Dieses Zeichen passt hier nicht.", from);
    }
};
double noise (int frame, int i) noexcept      // 0..1, the same on every machine
{
    uint32_t h = (uint32_t) frame * 0x9E3779B1u + (uint32_t) i * 0x85EBCA77u + 0x27D4EB2Fu; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15; return (double) h / 4294967296.0;
}
}

Program compile (const std::string& text)
{
    Program p; if (text.size() > (size_t) kMaxText) { p.error = "Die Formel ist zu lang (h\xc3\xb6" "chstens 1000 Zeichen)."; p.at = kMaxText; return p; }
    Parser q { text, p }; if (q.next() == '\0') { p.error = "Hier steht noch keine Formel."; return p; }
    q.choice(); if (! q.failed && q.next() != '\0') q.fail (text[q.at] == ')' ? "Hier ist eine Klammer zu viel." : text[q.at] == ',' ? "Hier passt kein Komma. Dezimalzahlen schreibt man mit Punkt." : "Bis hierher ist die Formel fertig, was danach kommt, passt nicht.", q.at);
    if (! q.failed && p.partials && q.wave) q.fail ("Mit \"q\" beschreibt die Formel Teilt\xc3\xb6ne, \"x\" und \"w\" gibt es dann nicht.", 0);
    if (q.failed) { p.steps.clear(); return p; }
    p.ok = true; return p;
}

int evaluate (const Program& p, double y, int frame, int n, double* out, const double* in, const double* sel)
{
    constexpr int B = 128; std::vector<double> stack ((size_t) (kMaxStack * B)); int fine = 0;
    for (int from = 0; from < n; from += B)
    {
        const int m = std::min (B, n - from); int top = 0; auto row = [&] (int k) { return stack.data() + (size_t) (k * B); };
        for (const auto& s : p.steps)
        {
            double* a = row (std::max (0, top - 1)); double* b = row (std::max (0, top - 2)); double* c = row (std::max (0, top - 3)); double* t = row (std::min (top, kMaxStack - 1)); auto each = [m] (double* to, auto f) { for (int i = 0; i < m; ++i) to[i] = f (i); };
            switch (s.op)
            {
                case oNumber: each (t, [&] (int) { return s.value; }); ++top; break;
                case oX: each (t, [&] (int i) { return 2.0 * (from + i) / n - 1.0; }); ++top; break;
                case oW: each (t, [&] (int i) { return (double) (from + i) / n; }); ++top; break;
                case oY: each (t, [&] (int) { return y; }); ++top; break;
                case oZ: each (t, [&] (int) { return 2.0 * y - 1.0; }); ++top; break;
                case oQ: each (t, [&] (int i) { return (double) (from + i + 1); }); ++top; break;
                case oRand: each (t, [&] (int i) { return noise (frame, from + i); }); ++top; break;
                case oFix: each (t, [&] (int i) { return noise (0, from + i); }); ++top; break;
                case oIn: each (t, [&] (int i) { return in != nullptr ? in[from + i] : 0.0; }); ++top; break;
                case oSel: each (t, [&] (int i) { return sel != nullptr ? sel[from + i] : 0.0; }); ++top; break;
                case oAsinh: each (a, [&] (int i) { return std::asinh (a[i]); }); break;
                case oAcosh: each (a, [&] (int i) { return std::acosh (a[i]); }); break;
                case oAtanh: each (a, [&] (int i) { return std::atanh (a[i]); }); break;
                case oAtan2: each (b, [&] (int i) { return std::atan2 (b[i], a[i]); }); --top; break;
                case oClamp: each (c, [&] (int i) { return std::max (b[i], std::min (a[i], c[i])); }); top -= 2; break;      // value, lowest, highest
                case oNeg: each (a, [&] (int i) { return -a[i]; }); break;
                case oNot: each (a, [&] (int i) { return a[i] == 0.0 ? 1.0 : 0.0; }); break;
                case oAdd: each (b, [&] (int i) { return b[i] + a[i]; }); --top; break;
                case oSub: each (b, [&] (int i) { return b[i] - a[i]; }); --top; break;
                case oMul: each (b, [&] (int i) { return b[i] * a[i]; }); --top; break;
                case oDiv: each (b, [&] (int i) { return b[i] / a[i]; }); --top; break;
                case oMod: each (b, [&] (int i) { return std::fmod (b[i], a[i]); }); --top; break;
                case oPow: each (b, [&] (int i) { return std::pow (b[i], a[i]); }); --top; break;
                case oLt: each (b, [&] (int i) { return b[i] < a[i] ? 1.0 : 0.0; }); --top; break;
                case oLe: each (b, [&] (int i) { return b[i] <= a[i] ? 1.0 : 0.0; }); --top; break;
                case oGt: each (b, [&] (int i) { return b[i] > a[i] ? 1.0 : 0.0; }); --top; break;
                case oGe: each (b, [&] (int i) { return b[i] >= a[i] ? 1.0 : 0.0; }); --top; break;
                case oEq: each (b, [&] (int i) { return b[i] == a[i] ? 1.0 : 0.0; }); --top; break;
                case oNe: each (b, [&] (int i) { return b[i] != a[i] ? 1.0 : 0.0; }); --top; break;
                case oAnd: each (b, [&] (int i) { return b[i] != 0.0 && a[i] != 0.0 ? 1.0 : 0.0; }); --top; break;
                case oOr: each (b, [&] (int i) { return b[i] != 0.0 || a[i] != 0.0 ? 1.0 : 0.0; }); --top; break;
                case oPick: each (c, [&] (int i) { return c[i] != 0.0 ? b[i] : a[i]; }); top -= 2; break;
                case oMin: each (b, [&] (int i) { return std::min (b[i], a[i]); }); --top; break;
                case oMax: each (b, [&] (int i) { return std::max (b[i], a[i]); }); --top; break;
                case oSin: each (a, [&] (int i) { return std::sin (a[i]); }); break;
                case oCos: each (a, [&] (int i) { return std::cos (a[i]); }); break;
                case oTan: each (a, [&] (int i) { return std::tan (a[i]); }); break;
                case oAsin: each (a, [&] (int i) { return std::asin (a[i]); }); break;
                case oAcos: each (a, [&] (int i) { return std::acos (a[i]); }); break;
                case oAtan: each (a, [&] (int i) { return std::atan (a[i]); }); break;
                case oSinh: each (a, [&] (int i) { return std::sinh (a[i]); }); break;
                case oCosh: each (a, [&] (int i) { return std::cosh (a[i]); }); break;
                case oTanh: each (a, [&] (int i) { return std::tanh (a[i]); }); break;
                case oExp: each (a, [&] (int i) { return std::exp (a[i]); }); break;
                case oLn: each (a, [&] (int i) { return std::log (a[i]); }); break;
                case oLog2: each (a, [&] (int i) { return std::log2 (a[i]); }); break;
                case oLog10: each (a, [&] (int i) { return std::log10 (a[i]); }); break;
                case oSqrt: each (a, [&] (int i) { return std::sqrt (a[i]); }); break;
                case oAbs: each (a, [&] (int i) { return std::abs (a[i]); }); break;
                case oSign: each (a, [&] (int i) { return a[i] > 0.0 ? 1.0 : a[i] < 0.0 ? -1.0 : a[i]; }); break;
                case oFloor: each (a, [&] (int i) { return std::floor (a[i]); }); break;
                case oCeil: each (a, [&] (int i) { return std::ceil (a[i]); }); break;
                case oRint: each (a, [&] (int i) { return std::nearbyint (a[i]); }); break;
                case oFrac: each (a, [&] (int i) { return a[i] - std::floor (a[i]); }); break;
                default: break;
            }
        }
        for (int i = 0; i < m; ++i) { const double v = stack[(size_t) i]; const bool good = std::isfinite (v); fine += good; out[from + i] = good ? v : std::numeric_limits<double>::quiet_NaN(); }
    }
    // One single point without a value, such as sin(x)/x at 0: the middle of its neighbours, not a needle down to 0. More than one in a row are silent.
    auto good = [&] (int i) { return ! std::isnan (out[(i + n) % n]); };
    if (! p.partials && fine < n && fine > 0) for (int i = 0; i < n; ++i) if (! good (i) && n > 2 && good (i - 1) && good (i + 1)) out[i] = -std::numeric_limits<double>::infinity();
    if (fine < n) for (int i = 0; i < n; ++i) if (std::isinf (out[i])) out[i] = 0.5 * (out[(i + n - 1) % n] + out[(i + 1) % n]); else if (std::isnan (out[i])) out[i] = 0.0;
    return fine;
}

const Example kExamples[] = {
    { "S\xc3\xa4ge aus einer Kurve", "atan(y*sin(2*pi*w)/(1 - y*cos(2*pi*w)))/(2*y)" },
    { "Teilt\xc3\xb6ne kommen dazu", "q <= rint(y*64 + 1) ? 1/q : 0" },
    { "Ungerade zu geraden", "(q % 2 == 1) ? (1/q)*(1 - y) : (1/q)*y" },
    { "Glocke aus zwei Sinus", "sin(2*pi*w + 6*y*sin(2*pi*3*w))" },
    { "Ziffern von Pi", "q <= 15 ? (floor(pi*10^(q - 1)) % 10)/q^(2*y) : 0" },
    { "Welle gefaltet", "sin((1 + 8*y)*sin(2*pi*w))" },
    { "Puls wird schmal", "w < 0.5 - 0.45*y ? 1 : -1" },
    { "Schneller Takt im langsamen", "sin(2*pi*w*(1 + 7*y))*(1 - w)" },
    { "Weich zu hart", "tanh((1 + 20*y)*sin(2*pi*w))" },
    { "Treppe", "rint(sin(2*pi*w)*(8 - 7*y))/(8 - 7*y)" },
    { "Kamm wandert", "abs(sin(pi*q*(0.03 + 0.47*y)))/q" },
    { "Vokal wandert", "exp(-4*(log2(q) - 1 - 4*y)^2) + 0.2/q" },
    { "Rauschen ordnet sich", "(1 - y)*rand/sqrt(q) + y/q" },
    { "Knick wandert", "x < y*1.8 - 0.9 ? (x + 1)/(y*1.8 + 0.1) : (1 - x)/(1.9 - y*1.8)" },
    { "Schwebende Oktaven", "(0.5 + 0.5*cos(2*pi*(log2(q) - y*3)))/q" } };
const int kNumExamples = (int) (sizeof (kExamples) / sizeof (kExamples[0]));
}
