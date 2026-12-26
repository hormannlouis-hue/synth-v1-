#pragma once
// Reverb (roadmap step 2): own feedback delay network after the principle of Jot & Chaigne (1991, "Digital delay networks for designing
// artificial reverberators"): 8 delay lines, a Householder feedback matrix (orthogonal, so the loop is lossless before the damping), per-line
// gain from the wanted RT60 (g = 10^(-3 d / (RT60 fs))), a one-pole low-pass per line for the high-frequency decay, slowly modulated read
// positions against metallic ringing, four Schroeder allpass diffusers and a pre-delay in front of the network (Schroeder 1962), a low cut in
// the input so that no deep bass enters the wet path. No third-party code. Allocation only in prepare(); everything runs per sample or on the
// global 16-sample grid, so the output does not depend on the host's block size.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace wts
{
class Reverb
{
public:
    static constexpr int kLines = 8;
    // wet output gain per unit of reverb_mix. 0.35 until round 4 was inaudible (mix 0.3 sat 17 dB under the dry signal); 1.2 puts mix 0.3 at about -7 dB and mix 1.0 above dry.
    static constexpr float kWetGain = 1.2f;
    static constexpr int kGrid = 16;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const double scale = sr / 48000.0;
        static const int base[kLines] = { 1087, 1283, 1471, 1693, 1951, 2203, 2447, 2711 };   // mutually prime, 23..56 ms at 48 kHz
        for (int i = 0; i < kLines; ++i)
        {
            len[i] = std::max (64, (int) std::lround (base[i] * scale));
            lineBuf[i].assign (kLineSize, 0.0f);
            lfoInc[i] = (0.11 + 0.037 * i) / sr;             // 0.11 .. 0.37 Hz, a different rate per line
            lfoDepth[i] = 6.0 * scale + 0.7 * i;              // samples
        }
        static const int apBase[4] = { 142, 107, 379, 277 };
        for (int k = 0; k < 4; ++k) { apLen[k] = std::max (8, (int) std::lround (apBase[k] * scale)); ap[k].assign ((size_t) apLen[k], 0.0f); }
        preBuf.assign ((size_t) (0.12 * sr) + 8, 0.0f);
        mixCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
        reset();
    }

    void reset() noexcept
    {
        for (auto& b : lineBuf) std::fill (b.begin(), b.end(), 0.0f);
        restart();
    }
    template <typename F> void eachLine (F&& f) { for (auto& b : lineBuf) f (b); }
    void restart() noexcept            // everything but the long lines
    {
        for (auto& a : ap) std::fill (a.begin(), a.end(), 0.0f);
        std::fill (preBuf.begin(), preBuf.end(), 0.0f);
        wpos = 0; preW = 0; counter = 0; mixCur = 0.0f; rtLog = std::log (1.0f); rtInit = false;
        for (int i = 0; i < kLines; ++i) { damp[i] = 0.0f; lfoPh[i] = 0.1 * i; }
        for (auto& p : apPos) p = 0;
        hp1 = hp2 = hp3 = hp4 = 0.0f; hpa1 = hpa2 = 0.0f;
        updateCoefs (1.5f, 0.4f, 200.0f);
        gRtCur = 1.5f; dampCur = 0.4f; lowCur = 200.0f;
    }

    bool isActive (float mix) const noexcept { return mix > 1.0e-4f || mixCur > 1.0e-5f; }

    // l/r in place (r may be nullptr). mix: wet level added to the dry signal (0..1), rt60: seconds (0.3 .. 12), dampAmt 0..1 (high-frequency decay),
    // preMs 0..100, lowCutHz of the wet input. mixMod (optional, per sample, read at the grid): added to the mix.
    void process (float* l, float* r, int n, float mix, float rt60, float dampAmt, float preMs, float lowCutHz, const float* mixMod = nullptr, const float* timeMod = nullptr) noexcept
    {
        if (! isActive (mix) && mixMod == nullptr) { return; }
        const float rtT = std::min (12.0f, std::max (0.3f, rt60)), dT = std::min (1.0f, std::max (0.0f, dampAmt)), lcT = std::min (1000.0f, std::max (20.0f, lowCutHz));
        const int preS = std::min ((int) preBuf.size() - 2, std::max (0, (int) std::lround (preMs * 0.001 * sr)));
        const float gridCoef = (float) (1.0 - std::exp (-(double) kGrid / (0.05 * sr)));
        for (int i = 0; i < n; ++i)
        {
            if (counter == 0)
            {
                const float rtM = timeMod == nullptr || timeMod[i] == 0.0f ? rtT : std::min (12.0f, std::max (0.3f, rtT * std::exp2 (2.0f * timeMod[i])));      // matrix target: 2 octaves of time at depth 1
                gRtCur += (rtM - gRtCur) * gridCoef; dampCur += (dT - dampCur) * gridCoef; lowCur += (lcT - lowCur) * gridCoef;
                updateCoefs (gRtCur, dampCur, lowCur);
                tmix = std::min (1.0f, std::max (0.0f, mix + (mixMod != nullptr ? mixMod[i] : 0.0f)));
            }
            counter = (counter + 1) % kGrid;
            mixCur += (tmix - mixCur) * mixCoef; if (tmix == 0.0f && mixCur < 1.0e-6f) mixCur = 0.0f;

            float x = r != nullptr ? 0.5f * (l[i] + r[i]) : l[i];
            preBuf[(size_t) preW] = x;                                          // pre-delay
            { int rp = preW - preS; if (rp < 0) rp += (int) preBuf.size(); x = preBuf[(size_t) rp]; }
            if (++preW >= (int) preBuf.size()) preW = 0;
            hp1 += hpa1 * (x - hp1); x -= hp1; hp2 += hpa1 * (x - hp2); x -= hp2; hp3 += hpa1 * (x - hp3); x -= hp3; hp4 += hpa1 * (x - hp4); x -= hp4;   // low cut, 24 dB/oct (four one-pole stages), in front of the network
            for (int k = 0; k < 4; ++k)                                         // Schroeder allpass diffusers
            {
                const float z = ap[k][(size_t) apPos[k]], w = x - apG[k] * z;
                ap[k][(size_t) apPos[k]] = w; x = z + apG[k] * w;
                if (++apPos[k] >= apLen[k]) apPos[k] = 0;
            }

            float v[kLines], sum = 0.0f;
            for (int j = 0; j < kLines; ++j)
            {
                lfoPh[j] += lfoInc[j]; lfoPh[j] -= std::floor (lfoPh[j]);
                const double d = (double) len[j] + lfoDepth[j] * std::sin (6.283185307179586 * lfoPh[j]);
                double rp = (double) wpos - d; while (rp < 0.0) rp += (double) kLineSize;
                const size_t i0 = (size_t) rp & (kLineSize - 1), i1 = (i0 + 1) & (kLineSize - 1); const float f = (float) (rp - std::floor (rp));
                const float tap = lineBuf[j][i0] + (lineBuf[j][i1] - lineBuf[j][i0]) * f;     // linear interpolation (the damping filter follows anyway)
                float s = (1.0f - dampP) * lineG[j] * tap + dampP * damp[j];
                if (std::abs (s) < 1.0e-20f) s = 0.0f;
                damp[j] = s; v[j] = s; sum += s;
            }
            const float hh = sum * (2.0f / (float) kLines);                    // Householder: v - (2/N) * sum
            for (int j = 0; j < kLines; ++j) lineBuf[j][(size_t) wpos] = (v[j] - hh) + kIn[j] * x;
            wpos = (wpos + 1) & (int) (kLineSize - 1);

            float wl = 0.0f, wr = 0.0f;                                         // decorrelated stereo taps (Hadamard-like sign patterns)
            for (int j = 0; j < kLines; ++j) { wl += kOutL[j] * v[j]; wr += kOutR[j] * v[j]; }
            const float g = mixCur * kWetGain;
            l[i] += wl * g; if (r != nullptr) r[i] += wr * g;
        }
    }

private:
    static constexpr size_t kLineSize = 16384;
    void updateCoefs (float rt60, float dampAmt, float lowHz) noexcept
    {
        for (int j = 0; j < kLines; ++j) lineG[j] = (float) std::pow (10.0, -3.0 * (double) len[j] / ((double) rt60 * sr));
        dampP = 0.9f * dampAmt * dampAmt;
        hpa1 = (float) (1.0 - std::exp (-6.283185307179586 * (double) lowHz / sr));
    }

    double sr = 48000.0;
    int len[kLines] {}; std::vector<float> lineBuf[kLines]; double lfoInc[kLines] {}, lfoDepth[kLines] {}, lfoPh[kLines] {};
    float lineG[kLines] {}, damp[kLines] {};
    std::vector<float> ap[4]; int apLen[4] {}, apPos[4] {}; const float apG[4] { 0.6f, 0.6f, 0.5f, 0.5f };
    std::vector<float> preBuf; int preW = 0;
    int wpos = 0, counter = 0;
    float mixCur = 0.0f, tmix = 0.0f, mixCoef = 0.002f, dampP = 0.3f, hp1 = 0.0f, hp2 = 0.0f, hp3 = 0.0f, hp4 = 0.0f, hpa1 = 0.01f, hpa2 = 0.0f;
    float rtLog = 0.0f, gRtCur = 1.5f, dampCur = 0.4f, lowCur = 200.0f; bool rtInit = false;
    static constexpr float kIn[kLines]   { 0.35f, -0.35f, 0.35f, -0.35f, 0.35f, -0.35f, 0.35f, -0.35f };
    static constexpr float kOutL[kLines] { 1.0f, 1.0f, 1.0f, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f };
    static constexpr float kOutR[kLines] { 1.0f, -1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f, -1.0f };
};
}
