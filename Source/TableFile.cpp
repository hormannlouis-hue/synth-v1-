#include "TableFile.h"
#include "Fft.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace wts::own
{
namespace
{
uint32_t u16 (const uint8_t* p) { return (uint32_t) p[0] | (uint32_t) p[1] << 8; }
uint32_t u32 (const uint8_t* p) { return u16 (p) | u16 (p + 2) << 16; }
bool isId (const uint8_t* p, const char* id) { return std::memcmp (p, id, 4) == 0; }
bool powerOfTwo (int v) { return v > 0 && (v & (v - 1)) == 0; }
float valueAt (const uint8_t* p, int tag, int bytes)      // nothing that is no number, nothing huge
{
    double v = 0.0;
    if (tag == 3 && bytes == 4) { const uint32_t b = u32 (p); float f; std::memcpy (&f, &b, 4); v = (double) f; }
    else if (tag == 3) { const uint64_t b = (uint64_t) u32 (p) | (uint64_t) u32 (p + 4) << 32; std::memcpy (&v, &b, 8); }
    else if (bytes == 1) v = ((double) p[0] - 128.0) / 128.0;
    else { uint32_t b = 0; for (int k = 0; k < bytes; ++k) b |= (uint32_t) p[k] << (8 * (4 - bytes + k)); v = (double) (int32_t) b / 2147483648.0; }
    return std::isfinite (v) ? (float) std::max (-1.0e6, std::min (1.0e6, v)) : 0.0f;
}
}

bool readWaveFile (const uint8_t* d, size_t n, WaveFile& w, std::string& error)
{
    w = {}; auto no = [&] (const char* why) { error = why; return false; };
    if (d == nullptr || n < 12 || ! isId (d, "RIFF") || ! isId (d + 8, "WAVE")) return no ("Das ist keine WAV-Datei.");
    if (n > kMostFileBytes) return no ("Die Datei ist zu gro\xc3\x9f (h\xc3\xb6" "chstens 64 MB).");
    int tag = 0, channels = 0, bits = 0, block = 0, named = 0; size_t data = 0, length = 0; bool format = false, found = false;
    for (size_t at = 12; n - at >= 8;)      // every length counts from here to the end of the file only
    {
        const uint8_t* const p = d + at + 8; const size_t says = u32 (d + at + 4), left = n - at - 8, len = std::min (says, left);
        if (isId (d + at, "fmt ") && ! format)
        {
            if (len < 16) return no ("Die WAV-Datei ist besch\xc3\xa4" "digt: Ihr Format fehlt.");
            tag = (int) u16 (p); channels = (int) u16 (p + 2); block = (int) u16 (p + 12); bits = (int) u16 (p + 14); if (tag == 0xFFFE && len >= 26) tag = (int) u16 (p + 24); format = true;
        }
        else if (isId (d + at, "data") && ! found) { data = at + 8; length = len; found = true; }
        else if (isId (d + at, "clm ") && named == 0)
        {
            size_t k = 0; if (len >= 3 && p[0] == '<' && p[1] == '!' && p[2] == '>') k = 3; int v = 0, digits = 0; while (k < len && p[k] >= '0' && p[k] <= '9' && digits < 6) { v = 10 * v + (p[k++] - '0'); ++digits; } if (powerOfTwo (v) && v >= 64 && v <= 8192) named = v;
        }
        if (len + (len & 1u) >= left) break;
        at += 8 + len + (len & 1u);
    }
    if (! format) return no ("Die WAV-Datei ist besch\xc3\xa4" "digt: Ihr Format fehlt."); if (! found) return no ("In der WAV-Datei ist kein Klang.");
    const bool whole = tag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32), real = tag == 3 && (bits == 32 || bits == 64); const int bytes = bits / 8;
    if (! whole && ! real) return no ("Dieses WAV-Format kann ich nicht lesen (gepackt oder unbekannt)."); if (channels < 1 || channels > 64 || block != channels * bytes) return no ("Die WAV-Datei ist besch\xc3\xa4" "digt: Kan\xc3\xa4le und Bits passen nicht zusammen.");
    const size_t values = length / (size_t) block; const int size = named > 0 ? named : 2048;
    if (values < (size_t) size) return no (named > 0 ? "Die WAV-Datei ist k\xc3\xbcrzer als ein Bild." : "Keine Wavetable: weniger als 2048 Werte.");
    if (named == 0 && values % 2048 != 0) return no ("Keine Wavetable: Die L\xc3\xa4nge ist kein ganzes Vielfaches von 2048. Eine Aufnahme geh\xc3\xb6rt auf die Seite Aufnahme.");
    w.named = named > 0; w.size = size; w.count = (int) (values / (size_t) size); const size_t all = (size_t) w.count * (size_t) size; w.x.resize (all);
    if (channels == 1)
        for (size_t i = 0; i < all; ++i) w.x[i] = valueAt (d + data + i * (size_t) block, tag, bytes);
    else
        for (size_t i = 0; i < all; ++i) { double sum = 0.0; const uint8_t* frame = d + data + i * (size_t) block; for (int ch = 0; ch < channels; ++ch) sum += (double) valueAt (frame + (size_t) (ch * bytes), tag, bytes); w.x[i] = (float) (sum / (double) channels); }
    return true;
}

OwnTablePtr fromFile (const uint8_t* d, size_t n, std::string& error)
{
    WaveFile w; if (! readWaveFile (d, n, w, error)) return {};
    using C = std::complex<double>; const int H = std::min (kPartials, w.size / 2 - 1); std::vector<C> s ((size_t) w.size), all ((size_t) (kFrames * kPartials)); int have = -1; std::vector<C> one ((size_t) H);
    auto load = [&] (int f) { if (f == have) return; have = f; for (int i = 0; i < w.size; ++i) s[(size_t) i] = { (double) w.x[(size_t) f * (size_t) w.size + (size_t) i], 0.0 }; fft (s, false); for (int h = 1; h <= H; ++h) one[(size_t) h - 1] = s[(size_t) h] * (2.0 / w.size); };
    for (int f = 0; f < kFrames; ++f)
    {
        const double at = (double) f * (w.count - 1) / (kFrames - 1); C* const to = all.data() + (size_t) f * (size_t) kPartials;
        if (w.count >= kFrames) { load ((int) std::lround (at)); std::copy (one.begin(), one.end(), to); continue; }
        const int a = std::min ((int) at, w.count - 1), b = std::min (a + 1, w.count - 1); const double m = at - a; load (a); for (int h = 0; h < H; ++h) to[h] = one[(size_t) h] * (1.0 - m); if (m > 0.0) { load (b); for (int h = 0; h < H; ++h) to[h] += one[(size_t) h] * m; }
    }
    auto t = fromWaves (std::move (all), false, kFile); if (t == nullptr) { error = "In der WAV-Datei ist nur Stille."; return {}; }
    auto named = std::make_shared<OwnTable> (*t); named->text = std::to_string (w.count); return named;
}

std::vector<uint8_t> toFile (const OwnTable& t)
{
    std::vector<float> x; toFrames (t, x); float top = 0.0f; for (float v : x) top = std::max (top, std::abs (v)); const float g = top > 0.0f ? 1.0f / top : 0.0f; std::vector<uint8_t> b; b.reserve (x.size() * 4 + 100);
    auto id = [&] (const char* s) { b.insert (b.end(), s, s + 4); }; auto put = [&] (uint32_t v, int bytes) { for (int k = 0; k < bytes; ++k) b.push_back ((uint8_t) (v >> (8 * k))); };
    static constexpr char kClm[] = "<!>2048 00000000 wavetable "; constexpr uint32_t clm = (uint32_t) sizeof (kClm) - 1; const uint32_t clmAll = clm + (clm & 1u), data = (uint32_t) x.size() * 4u;      // the same words in every such file, no names
    id ("RIFF"); put (4 + 8 + 18 + 8 + 4 + 8 + clmAll + 8 + data, 4); id ("WAVE"); id ("fmt "); put (18, 4); put (3, 2); put (1, 2); put (44100, 4); put (44100 * 4, 4); put (4, 2); put (32, 2); put (0, 2);
    id ("fact"); put (4, 4); put ((uint32_t) x.size(), 4); id ("clm "); put (clm, 4); b.insert (b.end(), kClm, kClm + clm); if ((clm & 1u) != 0) b.push_back (0); id ("data"); put (data, 4);
    for (float v : x) { const float y = v * g; uint32_t u; std::memcpy (&u, &y, 4); put (u, 4); } return b;
}
}
