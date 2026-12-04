// Bafouille — moteur de bégaiement vocal (C++ standard uniquement).
// Un mot est répété N fois, chaque répétition tombant sur la grille (1/4, 1/8, 1/8T, 1/16).
#pragma once
#include "RiserEngine.h"

namespace bafouille
{
using ressac::Stereo;
constexpr double kPi = 3.14159265358979323846;

struct Params
{
    double sampleRate = 48000.0;
    double bpm        = 120.0;
    int    repeats    = 4;        // 2, 4 ou 8
    float  perBeat    = 4.0f;     // répétitions par temps : 1 (1/4), 2 (1/8), 3 (1/8T), 4 (1/16)
    int    fadeMode   = 1;        // 0 aucun, 1 entrée (crescendo), 2 sortie (decrescendo)
    float  fade       = 0.6f;     // 0..1
    float  pan        = 0.5f;     // 0..1 : écart gauche/droite des répétitions
    bool   phone      = false;
    bool   chorus     = false;
    float  chorusAmt  = 0.5f;
    bool   backverb   = false;
    float  backverbAmt = 0.6f;
    float  gainDb     = 0.0f;
    bool   normalize  = true;
};

struct Result
{
    Stereo out;
    int stutterLen = 0;   // fin des répétitions (le reste est la montée Backverb)
    int step       = 0;   // durée d'une répétition
};

//==============================================================================
// Détecte les mots : zones d'énergie séparées par au moins 90 ms de calme.
inline std::vector<std::pair<int, int>> findWords (const Stereo& s, double sr)
{
    std::vector<std::pair<int, int>> out;
    const int hop = std::max (1, (int) (0.005 * sr));
    const int nh = (int) (s.size() / (size_t) hop);
    if (nh < 4) return out;

    std::vector<float> env ((size_t) nh);
    float peak = 0.0f;
    for (int h = 0; h < nh; ++h)
    {
        double acc = 0.0;
        for (int i = 0; i < hop; ++i)
        {
            const double m = 0.5 * (s.l[(size_t) (h * hop + i)] + s.r[(size_t) (h * hop + i)]);
            acc += m * m;
        }
        env[(size_t) h] = (float) std::sqrt (acc / hop);
        peak = std::max (peak, env[(size_t) h]);
    }
    if (peak < 1.0e-4f) return out;

    const float thr = peak * 0.06f;
    const int maxGap = (int) (0.09 * sr / hop), minLen = (int) (0.06 * sr / hop);
    int h = 0;
    while (h < nh)
    {
        if (env[(size_t) h] <= thr) { ++h; continue; }
        const int start = h;
        int last = h;
        while (h < nh && h - last <= maxGap)
        {
            if (env[(size_t) h] > thr) last = h;
            ++h;
        }
        if (last - start + 1 >= minLen)
            out.emplace_back (std::max (0, start - 1) * hop, std::min ((int) s.size(), (last + 3) * hop));
    }
    return out;
}

//==============================================================================
namespace detail
{
inline void phoneFilter (std::vector<float>& x, double sr)
{
    ressac::detail::Biquad hp1, hp2, lp1, lp2;
    hp1.set (true, 380.0, sr);  hp2.set (true, 380.0, sr);
    lp1.set (false, 3300.0, sr); lp2.set (false, 3300.0, sr);
    for (auto& v : x)
    {
        float y = lp2.process (lp1.process (hp2.process (hp1.process (v))));
        y = std::tanh (1.6f * y) * 1.15f;                 // léger grain de combiné
        v = y;
    }
}

inline void chorusChannel (std::vector<float>& x, double sr, float amt, double phase)
{
    const std::vector<float> in = x;
    const double depth = (0.0035 + 0.0045 * amt) * sr, base = 0.013 * sr;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double d = base + depth * std::sin (2.0 * kPi * 0.8 * (double) i / sr + phase);
        const double pos = (double) i - d;
        float wet = 0.0f;
        if (pos >= 0.0)
        {
            const size_t i0 = (size_t) pos;
            const float f = (float) (pos - (double) i0);
            wet = in[i0] * (1.0f - f) + (i0 + 1 < in.size() ? in[i0 + 1] : 0.0f) * f;
        }
        x[i] = in[i] + wet * amt * 0.85f;
    }
}

inline float peakOf (const Stereo& s, size_t from, size_t to)
{
    float pk = 0.0f;
    for (size_t i = from; i < to && i < s.size(); ++i) pk = std::max ({ pk, std::abs (s.l[i]), std::abs (s.r[i]) });
    return pk;
}
}

//==============================================================================
// src[a, b) est le mot à répéter.
inline Result render (const Stereo& src, int a, int b, const Params& p)
{
    Result res;
    a = std::clamp (a, 0, (int) src.size());
    b = std::clamp (b, a, (int) src.size());
    if (b - a < 32) return res;

    const double sr = p.sampleRate;
    const double beatSec = 60.0 / std::max (20.0, p.bpm);
    const int step = std::max (16, (int) std::lround (sr * beatSec / std::max (1.0f, p.perBeat)));
    const int n = std::max (1, p.repeats);
    const int stutLen = step * n;
    const int L = b - a, cut = std::min (L, step);

    // Mot raccourci à la durée d'une répétition, avec de petits fondus anti-clic.
    std::vector<float> wl (src.l.begin() + a, src.l.begin() + a + cut), wr (src.r.begin() + a, src.r.begin() + a + cut);
    const int fi = std::min (cut / 4, (int) (0.0015 * sr)), fo = std::max (1, std::min (cut / 3, (int) (0.008 * sr)));
    for (int i = 0; i < fi; ++i) { const float g = (float) i / (float) fi; wl[(size_t) i] *= g; wr[(size_t) i] *= g; }
    for (int i = 0; i < fo; ++i) { const float g = (float) i / (float) fo; wl[(size_t) (cut - 1 - i)] *= g; wr[(size_t) (cut - 1 - i)] *= g; }

    Stereo out;
    out.resize ((size_t) stutLen);
    for (int k = 0; k < n; ++k)
    {
        float g = 1.0f;
        if (p.fadeMode == 1)      g = (1.0f - p.fade) + p.fade * (float) (k + 1) / (float) n;
        else if (p.fadeMode == 2) g = (1.0f - p.fade) + p.fade * (float) (n - k) / (float) n;

        const float pos = p.pan * (k % 2 == 0 ? -1.0f : 1.0f);          // gauche, droite, gauche...
        const double th = (pos + 1.0) * kPi / 4.0;
        const float gl = g * (float) (std::cos (th) * std::sqrt (2.0)), gr = g * (float) (std::sin (th) * std::sqrt (2.0));
        const size_t at = (size_t) k * (size_t) step;
        for (int i = 0; i < cut; ++i)
        {
            out.l[at + (size_t) i] += wl[(size_t) i] * gl;
            out.r[at + (size_t) i] += wr[(size_t) i] * gr;
        }
    }

    if (p.phone)  { detail::phoneFilter (out.l, sr); detail::phoneFilter (out.r, sr); }
    if (p.chorus) { detail::chorusChannel (out.l, sr, p.chorusAmt, 0.0); detail::chorusChannel (out.r, sr, p.chorusAmt, kPi * 0.5); }

    // Backverb : une montée de réverb inversée qui finit pile sur le temps suivant.
    if (p.backverb && p.backverbAmt > 0.001f)
    {
        double swell = std::ceil ((double) stutLen / (sr * beatSec) - 1.0e-6) * beatSec - (double) stutLen / sr;
        if (swell < 0.25) swell += beatSec;
        swell = std::min (swell, 2.0 * beatSec);

        Stereo word;
        word.l.assign (src.l.begin() + a, src.l.begin() + b);
        word.r.assign (src.r.begin() + a, src.r.begin() + b);

        ressac::Params rp;
        rp.sampleRate = sr;
        rp.riserSeconds = (float) swell;
        rp.sourceSeconds = std::clamp ((float) ((double) L / sr), 0.1f, 1.5f);
        rp.size = 0.65f; rp.damping = 0.45f; rp.deEss = 0.7f; rp.curve = 0.25f;
        rp.tailSeconds = 0.0f; rp.lowCutHz = 150.0f; rp.highCutHz = 14000.0f; rp.width = 1.3f;
        rp.gainDb = 0.0f; rp.normalize = false;
        const Stereo rv = ressac::render (word, rp);

        const int nR = std::min ((int) rv.size(), (int) std::lround (swell * sr));
        const float pk = detail::peakOf (rv, 0, (size_t) nR), pk0 = detail::peakOf (out, 0, out.size());
        out.l.resize ((size_t) (stutLen + nR), 0.0f);
        out.r.resize ((size_t) (stutLen + nR), 0.0f);
        if (pk > 1.0e-6f && pk0 > 0.0f)
        {
            const float k = p.backverbAmt * pk0 * 0.9f / pk;
            for (int i = 0; i < nR; ++i)
            {
                out.l[(size_t) (stutLen + i)] += rv.l[(size_t) i] * k;
                out.r[(size_t) (stutLen + i)] += rv.r[(size_t) i] * k;
            }
        }
    }

    float gain = std::pow (10.0f, p.gainDb / 20.0f);
    if (p.normalize)
    {
        const float pk = detail::peakOf (out, 0, out.size());
        if (pk > 1.0e-6f) gain *= 0.891f / pk;
    }
    for (size_t i = 0; i < out.size(); ++i) { out.l[i] *= gain; out.r[i] *= gain; }

    res.out = std::move (out);
    res.stutterLen = stutLen;
    res.step = step;
    return res;
}
}
