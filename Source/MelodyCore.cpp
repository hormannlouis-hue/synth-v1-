#include "MelodyCore.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace wts::mel
{
namespace
{
int pmod (int a, int b) { return ((a % b) + b) % b; }
int fdiv (int a, int b) { return (int) std::floor ((double) a / (double) b); }
int gcd (int a, int b) { return b ? gcd (b, a % b) : a; }
int ri (Rng& r, int lo, int hi) { return lo + (int) std::floor (r.next() * (hi - lo + 1)); }
int pickIdx (Rng& r, size_t n) { return (int) std::floor (r.next() * (double) n); }

int coprime (Rng& r, int m)
{
    const int q = std::max (1, m - 1);
    int a = 1 + (int) std::floor (r.next() * q);
    while (gcd (a, m) != 1) a = a % q + 1;
    return a;
}

constexpr int NUM_OFF = 8, NUM_REST = 31, ST_REST = 15, ST_OFF = 7;
}

const Profile& profile (const std::string& id)
{
    for (auto& p : profiles()) if (p.id == id) return p;
    throw std::runtime_error ("unknown profile");
}
const Scale& scale (const std::string& name)
{
    for (auto& s : scales()) if (s.name == name) return s;
    throw std::runtime_error ("unknown scale");
}

double Rng::next() noexcept
{
    a = a + 0x6D2B79F5u;
    uint32_t t = (a ^ (a >> 15)) * (1u | a);
    t = (t + (t ^ (t >> 7)) * (61u | t)) ^ t;
    return (double) (t ^ (t >> 14)) / 4294967296.0;
}

// ---------------------------------------------------------------- BigUInt
void BigUInt::mulAdd (uint32_t mul, uint32_t add)
{
    uint64_t carry = add;
    for (auto& l : limbs) { const uint64_t v = (uint64_t) l * mul + carry; l = (uint32_t) (v % 1000000000u); carry = v / 1000000000u; }
    while (carry) { limbs.push_back ((uint32_t) (carry % 1000000000u)); carry /= 1000000000u; }
}
uint32_t BigUInt::divMod (uint32_t d)
{
    uint64_t rem = 0;
    for (size_t i = limbs.size(); i-- > 0;) { const uint64_t v = rem * 1000000000u + limbs[i]; limbs[i] = (uint32_t) (v / d); rem = v % d; }
    while (! limbs.empty() && limbs.back() == 0) limbs.pop_back();
    return (uint32_t) rem;
}
bool BigUInt::isZero() const { return limbs.empty(); }
std::string BigUInt::toString() const
{
    if (limbs.empty()) return "0";
    std::string s = std::to_string (limbs.back());
    for (size_t i = limbs.size() - 1; i-- > 0;) { std::string c = std::to_string (limbs[i]); s += std::string (9 - c.size(), '0') + c; }
    return s;
}
bool BigUInt::fromString (const std::string& in, BigUInt& out)
{
    std::string t;
    for (char c : in) { if (c == ' ' || c == '\'' || c == '_' || c == '.' || c == ',') continue; t += c; }
    if (t.empty()) return false;
    out = {};
    for (char c : t) { if (c < '0' || c > '9') return false; out.mulAdd (10, (uint32_t) (c - '0')); }
    return true;
}

// ---------------------------------------------------------------- setup / derive / build
Setup pickSetup (const std::string& profId, int64_t seed)
{
    const auto& P = profile (profId);
    Rng r (seed * 31 + 977);
    Setup s;
    s.root = P.roots[(size_t) pickIdx (r, P.roots.size())];
    {   // pickW over scales
        double t = 0; for (auto& e : P.scales) t += e.second;
        double x = r.next() * t; size_t k = P.scales.size() - 1;
        for (size_t i = 0; i < P.scales.size(); ++i) { x -= P.scales[i].second; if (x < 0) { k = i; break; } }
        s.scale = P.scales[k].first;
    }
    s.bpm = ri (r, P.bpm[0], P.bpm[1]);
    s.swing = ri (r, P.swing[0], P.swing[1]);
    return s;
}

namespace
{
const std::vector<int>& rotRange (const Profile& P, int k)
{
    static const std::vector<int> zero { 0, 0 };
    if (! P.rhy.rotIsMap) return P.rhy.rotAll;
    for (auto& e : P.rhy.rotMap) if (e.first == k) return e.second;
    return zero;
}
std::vector<int> chordPool (const Profile& P, const std::string& scaleName, Rng& rn)
{
    std::vector<const std::vector<int>*> pool;
    for (auto& e : P.chords)
    {
        if (e.sc.empty()) pool.push_back (&e.c);
        else if (std::find (e.sc.begin(), e.sc.end(), scaleName) != e.sc.end()) pool.push_back (&e.c);
    }
    static std::vector<int> zeros; zeros.assign ((size_t) P.loop, 0);
    if (pool.empty()) pool.push_back (&zeros);
    return *pool[(size_t) pickIdx (rn, pool.size())];
}
template <typename V> int pickValue (Rng& r, const V& a) { return a[(size_t) pickIdx (r, a.size())]; }
int pickU (Rng& r, const std::vector<U>& list)
{
    double t = 0; for (auto& e : list) t += e.b;
    double x = r.next() * t;
    for (auto& e : list) { x -= e.b; if (x < 0) return e.a; }
    return list.back().a;
}
Mod makeMod (int m, Rng& r)
{
    Mod o; o.m = m;
    o.a = m ? coprime (r, m) : 1;
    o.b = m ? (int) std::floor (r.next() * m) : 0;
    return o;
}
}

Params derive (const std::string& profId, int64_t rs, int64_t ts, const std::string& scaleName)
{
    const auto& P = profile (profId);
    const auto& sc = scale (scaleName).iv;
    const int L = (int) sc.size();
    Params p; p.prof = profId; p.sc = sc; p.L = L;
    if (P.legacy)
    {
        const int ms[6] = { 5, 7, 8, 9, 11, 13 };
        Rng r1 (rs * 7919 + 13);
        const int m = ms[(int) std::floor (r1.next() * 6)];
        const int k = 2 + (int) std::floor (r1.next() * std::floor (m / 2));
        int a = 1 + (int) std::floor (r1.next() * (m - 1));
        while (gcd (a, m) != 1) a = a % (m - 1) + 1;
        const int b = (int) std::floor (r1.next() * m);
        Rng r2 (ts * 104729 + 7);
        const int u = 1 + (int) std::floor (r2.next() * 4), t = (int) std::floor (r2.next() * 4);
        std::vector<int> c { 0 };
        for (int i = 0; i < 3; ++i) c.push_back ((int) std::floor (r2.next() * L));
        p.legacy = true; p.bars = 4; p.len = 64; p.modM = m; p.modK = k; p.modA = a; p.modB = b;
        p.gate = 0.9; p.u = u; p.t = t; p.ch = c; p.M = 2 * L; p.P = 64; p.lp = false; p.bass = "long"; p.hat = false;
        return p;
    }
    Rng rr (rs * 7919 + 13), rn (ts * 104729 + 7);
    const int kk = pickValue (rr, P.rhy.kList);
    const auto& rg = rotRange (P, kk);
    const int rot = ri (rr, rg[0], rg[1]);
    const double gate = std::floor ((P.gate[0] + rr.next() * (P.gate[1] - P.gate[0])) * 20 + 0.5) / 20;   // Math.round
    const int uu = pickU (rn, P.mel.u), tt = pickU (rn, P.mel.t), cell = pickValue (rn, P.mel.P);
    const int M = ri (rn, P.mel.M[0], P.mel.M[1]);
    p.ch = chordPool (P, scaleName, rn);
    const int am = pickValue (rn, P.mel.accM), sm = pickValue (rn, P.mel.slM), om = pickValue (rn, P.mel.octM);
    Rng rl (ts * 7 + rs * 3 + 5);
    const int lm = pickValue (rl, P.mel.longM);
    p.legacy = false; p.bars = P.loop; p.len = P.loop * 16;
    p.euclid = true; p.rhyK = kk; p.rhyR = rot; p.gate = gate; p.u = uu; p.t = tt; p.M = std::max (2, M); p.P = cell; p.lp = P.mel.lp;
    p.acc = makeMod (am, rn);
    p.sld = makeMod (sm, rn);
    p.oct = makeMod (om, rn);
    p.lng = makeMod (lm, rl);
    p.stab = scaleName == "Harmonisch Moll" ? Stab {} : P.stab;
    p.bass = P.bass; p.hat = P.hat; p.bl = P.bassLine;
    return p;
}

int euclidBit (int i, int k, int r)
{
    static const char* tab[] = { nullptr, nullptr, nullptr, nullptr, "1000100010001000", "1001001001001000", nullptr, "1010100101010100", nullptr, "1010101101010110" };
    bool bits[16] {};
    if (k >= 0 && k <= 9 && tab[k]) for (int j = 0; j < 16; ++j) bits[j] = tab[k][j] == '1';
    else for (int j = 0; j < k; ++j) bits[(int) std::floor (16.0 * j / k)] = true;
    return bits[pmod (i - r, 16)] ? 1 : 0;
}

int baseOf (int root) { return 52 + ((root - 4 + 12) % 12); }

static void finishGaps (std::vector<Step>& pat, const Params& p)
{
    const int LEN = (int) pat.size();
    for (int s = 0; s < LEN; ++s)
    {
        pat[(size_t) s].slide = pat[(size_t) s].sg && pat[(size_t) s].on && pat[(size_t) ((s + 1) % LEN)].on;
    }
    for (int s = 0; s < LEN; ++s)
    {
        int g = 1;
        while (g < LEN && ! pat[(size_t) ((s + g) % LEN)].on) ++g;
        pat[(size_t) s].gap = g;
        pat[(size_t) s].lng = p.lng.m > 0 && pat[(size_t) s].on && ((p.lng.a * s + p.lng.b) % p.lng.m == 0);
    }
}

std::vector<Step> build (const Params& p, int base)
{
    const int L = p.L, LEN = p.len;
    std::vector<Step> pat;
    for (int s = 0; s < LEN; ++s)
    {
        Step e;
        if (p.legacy)
        {
            e.on = ((p.modA * s + p.modB) % p.modM) < p.modK;
            e.n = (p.u * s + p.t * (int) std::floor (s / 3.0) + p.ch[(size_t) (s / 16)]) % (2 * L);
            e.acc = (s % 4 == 0);
        }
        else
        {
            const int bar = fdiv (s, 16) % p.bars, cp = s % p.P;
            e.on = euclidBit (p.lp ? cp : (s % 16), p.rhyK, p.rhyR) != 0;
            e.n = pmod (p.u * cp + p.t * fdiv (cp, 3), p.M) + p.ch[(size_t) bar];
            if (p.oct.m > 0 && (p.oct.a * s + p.oct.b) % p.oct.m == 0) e.n += L;
            e.acc = p.acc.m > 0 ? ((p.acc.a * s + p.acc.b) % p.acc.m == 0) : (s % 4 == 0);
        }
        e.pitch = base + 12 * fdiv (e.n, L) + p.sc[(size_t) pmod (e.n, L)];
        pat.push_back (e);
    }
    if (p.sld.m > 0)
        for (int s = 0; s < LEN; ++s) pat[(size_t) s].sg = ((p.sld.a * s + p.sld.b) % p.sld.m == 0);
    finishGaps (pat, p);
    return pat;
}

double noteSteps (const Step& e, double gate, double hold)
{
    const double full = std::max (gate, e.gap * 0.98);
    if (e.lng) return full;
    return gate + (full - gate) * hold;
}

int bassPitch (const Params& p, int base, int bar)
{
    const auto& src = p.bl.empty() ? p.ch : p.bl;
    const int c = src[(size_t) (bar % p.bars)];
    return base - 12 + 12 * fdiv (c, p.L) + p.sc[(size_t) pmod (c, p.L)];
}

bool stabPitches (const Params& p, int base, int s, std::vector<int>& out)
{
    out.clear();
    if (! p.stab.present) return false;
    if (std::find (p.stab.steps.begin(), p.stab.steps.end(), s % 16) == p.stab.steps.end()) return false;
    const int c = p.ch[(size_t) (fdiv (s, 16) % p.bars)], L = p.L;
    if (p.stab.voicing == "plane")
    {
        const int root = base + 12 * fdiv (c, L) + p.sc[(size_t) pmod (c, L)];
        for (int iv : p.stab.ints) out.push_back (root + iv);
    }
    else
        for (int i = 0; i < 4; ++i) { const int n = c + 2 * i; out.push_back (base + 12 * fdiv (n, L) + p.sc[(size_t) pmod (n, L)]); }
    for (auto& x : out) { while (x > base + 12) x -= 12; while (x < base - 5) x += 12; }
    return true;
}

double effSwing (double pct, double bpm)
{
    const double spb = 60.0 / bpm / 4.0, mx = (1.0 - 0.05 / spb) * 100.0;
    return std::max (50.0, std::min (pct, mx));
}

// ---------------------------------------------------------------- number modes
BigUInt encodeNumber (const std::vector<Step>& pat)
{
    BigUInt n;
    for (size_t s = pat.size(); s-- > 0;)
        n.mulAdd (32, (uint32_t) (pat[s].on ? std::max (1, std::min (30, pat[s].n + NUM_OFF)) : NUM_REST));
    return n;
}
std::vector<int> digitsOf (BigUInt n, int len)
{
    std::vector<int> o;
    for (int s = 0; s < len; ++s) o.push_back ((int) n.divMod (32));
    return o;
}
int digitCount (BigUInt n) { int c = 0; while (! n.isZero()) { n.divMod (32); ++c; } return c; }

std::vector<Step> fromNumber (const Params& p, const std::vector<Step>& pat, const BigUInt& n, int base)
{
    const int LEN = (int) pat.size(), L = p.L;
    const auto dg = digitsOf (n, LEN);
    std::vector<Step> out;
    for (int s = 0; s < LEN; ++s)
    {
        const int d = dg[(size_t) s]; const auto& e = pat[(size_t) s];
        Step o; o.on = ! (d == 0 || d == NUM_REST); o.n = o.on ? d - NUM_OFF : e.n;
        o.pitch = base + 12 * fdiv (o.n, L) + p.sc[(size_t) pmod (o.n, L)];
        o.acc = e.acc; o.sg = e.sg;
        out.push_back (o);
    }
    finishGaps (out, p);
    return out;
}
BigUInt randomNumber (int64_t seed, int len, int L)
{
    Rng r (seed);
    std::vector<int> ds; int n = (int) std::floor (L * 0.6);
    for (int s = 0; s < len; ++s)
    {
        if (s > 0 && r.next() < 0.27) { ds.push_back (NUM_REST); continue; }
        const int st = (int) std::floor (r.next() * 5) - 2;
        n = std::max (-2, std::min (L + 3, n + st));
        ds.push_back (std::max (1, std::min (30, n + NUM_OFF)));
    }
    BigUInt N;
    for (int s = len - 1; s >= 0; --s) N.mulAdd (32, (uint32_t) ds[(size_t) s]);
    return N;
}

std::vector<int> digits16 (BigUInt n, int len)
{
    std::vector<int> o;
    for (int s = 0; s < len; ++s) o.push_back ((int) n.divMod (16));
    return o;
}
int count16 (BigUInt n) { int c = 0; while (! n.isZero()) { n.divMod (16); ++c; } return c; }

namespace
{
int foldDeg (int n, int L)
{
    const int lo = -2, hi = 2 * L; int g = 0;
    while ((n < lo || n > hi) && g++ < 8) { if (n > hi) n = 2 * hi - n; if (n < lo) n = 2 * lo - n; }
    return std::max (lo, std::min (hi, n));
}
BigUInt stepsToNumber (const std::vector<int>& ds)
{
    BigUInt n;
    for (size_t s = ds.size(); s-- > 0;) n.mulAdd (16, (uint32_t) ds[s]);
    return n;
}
}

BigUInt encodeSteps (const Params& p, const std::vector<Step>& pat)
{
    int cur = (int) std::floor (p.L * 0.6);
    std::vector<int> ds;
    for (auto& e : pat)
    {
        if (! e.on) { ds.push_back (ST_REST); continue; }
        const int x = std::max (-ST_OFF, std::min (ST_OFF, e.n - cur));
        ds.push_back (x + ST_OFF); cur = foldDeg (cur + x, p.L);
    }
    return stepsToNumber (ds);
}
std::vector<Step> fromSteps (const Params& p, const std::vector<Step>& pat, const BigUInt& n, int base)
{
    const int LEN = (int) pat.size(), L = p.L;
    const auto dg = digits16 (n, LEN);
    int cur = (int) std::floor (L * 0.6);
    std::vector<Step> out;
    for (int s = 0; s < LEN; ++s)
    {
        const int d = dg[(size_t) s]; const auto& e = pat[(size_t) s];
        Step o; o.on = d != ST_REST;
        if (o.on) cur = foldDeg (cur + d - ST_OFF, L);
        o.n = cur; o.pitch = base + 12 * fdiv (o.n, L) + p.sc[(size_t) pmod (o.n, L)];
        o.acc = e.acc; o.sg = e.sg;
        out.push_back (o);
    }
    finishGaps (out, p);
    return out;
}
BigUInt randomSteps (int64_t seed, int len)
{
    Rng r (seed);
    static const int w[8] = { 0, 1, 1, 2, 2, 3, 4, 5 };
    std::vector<int> ds;
    for (int s = 0; s < len; ++s)
    {
        if (s > 0 && r.next() < 0.27) { ds.push_back (ST_REST); continue; }
        const int wi = (int) std::floor (r.next() * 8);          // JS evaluates left to right: index first, then sign
        const int x = w[wi] * (r.next() < 0.5 ? -1 : 1);
        ds.push_back (x + ST_OFF);
    }
    return stepsToNumber (ds);
}

std::string constDigits (const std::string& id) { return constDigitString (id == "pi" ? 0 : id == "e" ? 1 : 2); }

static std::vector<int> primeList()
{
    const int lim = 6000; std::vector<char> sv ((size_t) lim + 1, 1); std::vector<int> out;
    for (int i = 2; i <= lim; ++i) if (sv[(size_t) i]) { out.push_back (i); for (int j = i * i; j <= lim; j += i) sv[(size_t) j] = 0; }
    return out;
}

std::vector<int> sourceDegrees (const std::string& id, int off, int len, int L)
{
    std::vector<int> out;
    off = std::max (0, off);
    if (id == "pi" || id == "e" || id == "w2")
    {
        const std::string d = constDigits (id);
        for (int s = 0; s < len; ++s) out.push_back (d[(size_t) ((off + s) % (int) d.size())] - '0');
    }
    else if (id == "fib")
    {
        int a = 0, b = 1;
        for (int i = 0; i < off; ++i) { const int t = (a + b) % L; a = b; b = t; }
        for (int s = 0; s < len; ++s) { out.push_back (a % L); const int t = (a + b) % L; a = b; b = t; }
    }
    else if (id == "prim")
    {
        static const std::vector<int> pr = primeList();
        for (int s = 0; s < len; ++s) out.push_back (pr[(size_t) ((off + s) % (int) pr.size())] % L);
    }
    return out;
}
BigUInt numberFromSource (const Params& p, const std::vector<Step>& pat, const std::string& id, int off)
{
    const auto dg = sourceDegrees (id, off, (int) pat.size(), p.L);
    BigUInt n;
    for (size_t s = pat.size(); s-- > 0;)
        n.mulAdd (32, (uint32_t) (pat[s].on ? std::max (1, std::min (30, dg[s] + NUM_OFF)) : NUM_REST));
    return n;
}
BigUInt stepsFromSource (const Params& p, const std::vector<Step>& pat, const std::string& id, int off)
{
    const auto dg = sourceDegrees (id, off, (int) pat.size(), p.L);
    const int mid = (id == "fib" || id == "prim") ? (p.L - 1) / 2 : 4;
    std::vector<int> ds;
    for (size_t s = 0; s < pat.size(); ++s)
    {
        if (! pat[s].on) { ds.push_back (ST_REST); continue; }
        ds.push_back (std::max (-ST_OFF, std::min (ST_OFF, dg[s] - mid)) + ST_OFF);
    }
    return stepsToNumber (ds);
}

// ---------------------------------------------------------------- drums
DrumPlan drumPlan (int64_t seed)
{
    Rng r (seed * 13 + 5);
    DrumPlan d;
    d.k = 8 + (int) std::floor (r.next() * 13);
    d.f0 = 140 + (int) std::floor (r.next() * 41);
    d.f1 = 42 + (int) std::floor (r.next() * 9);
    d.tau = 0.09 + r.next() * 0.05;
    d.ha = 1 + 2 * (int) std::floor (r.next() * 4);
    d.hb = (int) std::floor (r.next() * 16);
    d.hm = 5 + (int) std::floor (r.next() * 4);
    return d;
}
double kickFreq (const DrumPlan& dp, double t) { return dp.f1 + (dp.f0 - dp.f1) / (1 + dp.k * t / 0.3); }
bool ghostHat (const DrumPlan& dp, int s) { return s % 4 != 2 && ((dp.ha * s + dp.hb) % dp.hm == 0); }
}
