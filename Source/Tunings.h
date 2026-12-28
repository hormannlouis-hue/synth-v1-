#pragma once
// Own tunings (order "Hybrid 4"): reads Scala files (.scl) and turns a scale into the pitch of all 128 keys. Written after the description of the format at huygens-fokker.org; no code of others.
// The parser takes whatever a file holds: a line that is no pitch, a wrong number of notes or a pitch out of range refuses the file as a whole. Runs on the message thread, no locale involved.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace wts::tuning
{
struct Scale { std::string name; std::vector<double> cents; bool operator== (const Scale&) const = default; bool empty() const noexcept { return cents.empty(); } };      // cents of the degrees 1 to n; the last one is the period
inline constexpr int kMostTones = 128;
inline constexpr size_t kMostText = 65536;

inline bool number (std::string_view t, size_t& at, double& x, bool& dotted) noexcept      // digits with at most one dot
{
    double v = 0.0, unit = 1.0; int digits = 0; dotted = false; for (; at < t.size(); ++at) { const char c = t[at]; if (c == '.' && ! dotted) { dotted = true; continue; } if (c < '0' || c > '9') break; if (++digits > 15) { if (dotted) continue; return false; } if (dotted) { unit *= 0.1; v += unit * (c - '0'); } else v = 10.0 * v + (c - '0'); }
    x = v; return digits > 0;
}
inline bool pitch (std::string_view line, double& cents) noexcept      // "81/64", "2", "408.", "-5.0 comment"
{
    size_t at = 0; while (at < line.size() && (line[at] == ' ' || line[at] == '\t')) ++at; const bool minus = at < line.size() && line[at] == '-'; if (minus) ++at;
    double a = 0.0, b = 1.0; bool dotted = false; if (! number (line, at, a, dotted)) return false; if (dotted) { cents = minus ? -a : a; return true; }
    if (at < line.size() && line[at] == '/') { ++at; if (! number (line, at, b, dotted) || dotted) return false; } if (minus || a <= 0.0 || b <= 0.0) return false; cents = 1200.0 * std::log2 (a / b); return true;
}
// An empty text = it worked; else what is wrong, for the window
inline std::string read (std::string_view text, Scale& out)
{
    if (text.size() > kMostText) return "Die Datei ist zu gro\xc3\x9f."; Scale s; int want = -1, line = 0; size_t at = 0;
    while (at < text.size() && (want < 0 || (int) s.cents.size() < want))
    {
        size_t end = text.find ('\n', at); if (end == std::string_view::npos) end = text.size(); std::string_view l = text.substr (at, end - at); at = end + 1; if (! l.empty() && l.back() == '\r') l.remove_suffix (1); if (! l.empty() && l.front() == '!') continue;
        if (line++ == 0) { s.name = std::string (l.substr (0, 80)); continue; }
        if (want < 0) { size_t p = 0; while (p < l.size() && (l[p] == ' ' || l[p] == '\t')) ++p; double n = 0.0; bool dotted = false; if (! number (l, p, n, dotted) || dotted || n < 1.0 || n > (double) kMostTones) return "Die Zahl der T\xc3\xb6ne fehlt oder liegt nicht zwischen 1 und 128."; want = (int) n; continue; }
        double c = 0.0; if (! pitch (l, c) || std::abs (c) > 12000.0) return "Zeile mit Ton " + std::to_string (s.cents.size() + 1) + " ist keine Tonh\xc3\xb6he."; s.cents.push_back (c);
    }
    if (want < 0) return "Das ist keine Scala-Datei (.scl)."; if ((int) s.cents.size() < want) return "Es fehlen T\xc3\xb6ne: " + std::to_string (s.cents.size()) + " von " + std::to_string (want) + "."; if (s.cents.back() <= 0.0) return "Der letzte Ton muss \xc3\xbc" "ber dem Grundton liegen.";
    out = std::move (s); return {};
}
// Semitones of all keys. The root in the octave of middle C keeps its usual pitch, from there one key is one tone of the scale.
inline std::array<float, 128> keys (const Scale& s, int root)
{
    std::array<float, 128> k {}; const int n = (int) s.cents.size(), from = 60 + root; for (int i = 0; i < 128; ++i) k[(size_t) i] = (float) i; if (n < 1) return k;
    for (int i = 0; i < 128; ++i) { const int d = i - from, turn = d >= 0 ? d / n : -((n - 1 - d) / n), step = d - turn * n; k[(size_t) i] = (float) std::min (140.0, std::max (-12.0, (double) from + 0.01 * ((double) turn * s.cents.back() + (step > 0 ? s.cents[(size_t) step - 1] : 0.0)))); }
    return k;
}
}
