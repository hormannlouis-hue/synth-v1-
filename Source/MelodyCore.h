#pragma once
// Port of docs/melody-generator/core.js (pure logic, no UI, no JUCE). Deterministic: same seeds -> same steps.
// Generation allocates (vectors): call it on the message thread, never from the audio thread.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace wts::mel
{
struct Scale { std::string name; std::vector<int> iv; };
struct U { int a, b; };                                   // weighted choice entry [value, weight]
struct Melody { std::vector<int> P, M; std::vector<U> u, t; std::vector<int> longM, accM, slM, octM; bool lp = false; };
struct Stab { bool present = false; std::vector<int> steps; std::string voicing; std::vector<int> ints; };
struct Chord { std::vector<int> c; std::vector<std::string> sc; };   // sc empty = valid for every scale
struct Rhythm { std::vector<int> kList; bool rotIsMap = false; std::vector<int> rotAll; std::vector<std::pair<int, std::vector<int>>> rotMap; };
struct Profile
{
    std::string id, name;
    bool legacy = false;
    int loop = 4;
    std::vector<int> bpm, roots;
    std::vector<std::pair<std::string, double>> scales;
    std::vector<Chord> chords;
    std::vector<int> bassLine;
    Rhythm rhy;
    std::vector<int> swing;
    std::vector<double> gate;
    double hold = 0.0;
    Melody mel;
    std::string bass;
    Stab stab;
    bool hat = false, kick = false;
};

const std::vector<Scale>& scales();                       // MelodyData.cpp (generated)
const std::vector<Profile>& profiles();                   // in the order of profiles.json "order"
const char* constDigitString (int which);                 // 0 pi, 1 e, 2 sqrt(2): 600 digits
const Profile& profile (const std::string& id);
const Scale& scale (const std::string& name);

struct Mod { int m = 0, a = 1, b = 0; };
struct Params
{
    std::string prof;
    bool legacy = false;
    int bars = 4, len = 64, L = 7;
    std::vector<int> sc;
    bool euclid = false; int rhyK = 0, rhyR = 0;          // euclid mode
    int modM = 0, modK = 0, modA = 1, modB = 0;           // legacy "mod" mode
    double gate = 0.9;
    int u = 1, t = 0, M = 2, P = 64;
    std::vector<int> ch;
    bool lp = false;
    Mod acc, sld, oct, lng;
    Stab stab;
    std::string bass;
    bool hat = false;
    std::vector<int> bl;                                  // optional bass line
};
struct Step { bool on = false; int n = 0, pitch = 0; bool acc = false, slide = false, sg = false, lng = false; int gap = 1; };
struct Setup { int root = 0; std::string scale; int bpm = 0, swing = 50; };
struct DrumPlan { int k, f0, f1; double tau; int ha, hb, hm; };

class Rng
{
public:
    explicit Rng (int64_t seed) : a ((uint32_t) seed) {}      // JS: a|=0 -> modulo 2^32
    double next() noexcept;
private:
    uint32_t a;
};

// Big unsigned integer (base 1e9): the number modes need ~130 digits.
class BigUInt
{
public:
    BigUInt() = default;
    void mulAdd (uint32_t mul, uint32_t add);             // *this = *this * mul + add
    uint32_t divMod (uint32_t d);                         // *this /= d, returns remainder
    bool isZero() const;
    std::string toString() const;
    static bool fromString (const std::string& s, BigUInt& out);   // spaces ' _ . , are ignored; false if not a number
private:
    std::vector<uint32_t> limbs;                          // little endian, base 1e9
};

Setup pickSetup (const std::string& profId, int64_t seed);
Params derive (const std::string& profId, int64_t rs, int64_t ts, const std::string& scaleName);
std::vector<Step> build (const Params& p, int base);
int baseOf (int root);
int bassPitch (const Params& p, int base, int bar);
bool stabPitches (const Params& p, int base, int s, std::vector<int>& out);
double noteSteps (const Step& e, double gate, double hold);
double effSwing (double pct, double bpm);
int euclidBit (int i, int k, int r);                      // 1/0

BigUInt encodeNumber (const std::vector<Step>& pat);
std::vector<int> digitsOf (BigUInt n, int len);           // base 32, least significant first
int digitCount (BigUInt n);
std::vector<Step> fromNumber (const Params& p, const std::vector<Step>& pat, const BigUInt& n, int base);
BigUInt randomNumber (int64_t seed, int len, int L);
std::vector<int> digits16 (BigUInt n, int len);
int count16 (BigUInt n);
BigUInt encodeSteps (const Params& p, const std::vector<Step>& pat);
std::vector<Step> fromSteps (const Params& p, const std::vector<Step>& pat, const BigUInt& n, int base);
BigUInt randomSteps (int64_t seed, int len);
std::vector<int> sourceDegrees (const std::string& id, int off, int len, int L);   // id: pi e w2 fib prim
BigUInt numberFromSource (const Params& p, const std::vector<Step>& pat, const std::string& id, int off);
BigUInt stepsFromSource (const Params& p, const std::vector<Step>& pat, const std::string& id, int off);
std::string constDigits (const std::string& id);

DrumPlan drumPlan (int64_t seed);
double kickFreq (const DrumPlan& dp, double t);
bool ghostHat (const DrumPlan& dp, int s);
}
