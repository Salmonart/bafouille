// Ressac — moteur de rendu "reverse reverb" (C++ standard uniquement, sans dépendance).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace ressac
{
struct Params
{
    double sampleRate   = 48000.0;
    float riserSeconds  = 2.0f;    // durée de la montée
    float sourceSeconds = 1.0f;    // portion du début de la source envoyée dans la réverb
    float size          = 0.6f;    // 0..1
    float damping       = 0.4f;    // 0..1
    float deEss         = 0.6f;    // 0..1
    float lowCutHz      = 120.0f;
    float highCutHz     = 16000.0f;
    float width         = 1.0f;    // 0..2
    float curve         = 0.3f;    // 0..1
    float tailSeconds   = 0.0f;    // débordement sur la source après le point d'impact
    float gainDb        = 0.0f;
    bool normalize      = true;
    bool fxSweep        = false;
    bool fxShimmer      = false;
    bool fxPulse        = false;
    bool fxPitch        = false;
    bool fxDrive        = false;
    float pulseHz       = 8.0f;
    float pulseDepth    = 0.85f;   // 0..1, intensité de la pulsation
};

struct Stereo
{
    std::vector<float> l, r;
    size_t size() const { return l.size(); }
    void resize (size_t n) { l.assign (n, 0.0f); r.assign (n, 0.0f); }
};

namespace detail
{
constexpr double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void set (bool highPass, double fc, double sr, double q = 0.7071)
    {
        fc = std::clamp (fc, 10.0, sr * 0.45);
        const double w = 2.0 * kPi * fc / sr, c = std::cos (w), s = std::sin (w);
        const double alpha = s / (2.0 * q), a0 = 1.0 + alpha;
        if (highPass) { b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; }
        else          { b0 = (1 - c) / 2 / a0; b1 =  (1 - c) / a0; b2 = b0; }
        a1 = -2 * c / a0; a2 = (1 - alpha) / a0;
    }

    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

struct Allpass
{
    std::vector<float> buf; size_t pos = 0; float g = 0.65f;
    void prepare (size_t len) { buf.assign (std::max<size_t> (1, len), 0.0f); pos = 0; }
    float process (float x)
    {
        const float d = buf[pos];
        const float v = x + g * d;
        buf[pos] = v;
        if (++pos >= buf.size()) pos = 0;
        return d - g * v;
    }
};

// Réverbération FDN à 8 lignes (matrice de Hadamard), lignes modulées, sortie 100 % traitée.
class Reverb
{
public:
    void prepare (double sr, float size, float damping, double rt60)
    {
        static const double baseMs[N] = { 31.3, 37.9, 43.1, 47.3, 53.9, 61.7, 67.1, 73.3 };
        const double scale = 0.6 + 1.6 * size;
        for (int i = 0; i < N; ++i)
        {
            len[i] = baseMs[i] * scale * sr / 1000.0;
            lines[i].assign ((size_t) len[i] + 64, 0.0f);
            gain[i] = (float) std::pow (10.0, -3.0 * len[i] / (rt60 * sr));
            lp[i] = 0.0f;
            phase[i] = i * 0.785;
            rate[i] = 2.0 * kPi * (0.11 + 0.047 * i) / sr;
        }
        modDepth = 5.0 * sr / 48000.0;
        dampCoef = 1.0f - 0.72f * std::clamp (damping, 0.0f, 1.0f);
        static const double apMs[4] = { 4.7, 3.6, 12.7, 9.3 };
        for (int i = 0; i < 4; ++i)
        {
            apL[i].prepare ((size_t) (apMs[i] * sr / 1000.0));
            apR[i].prepare ((size_t) ((apMs[i] + 0.53) * sr / 1000.0));
        }
        w = 0;
    }

    void process (float inL, float inR, float& outL, float& outR)
    {
        for (int i = 0; i < 4; ++i) { inL = apL[i].process (inL); inR = apR[i].process (inR); }

        float v[N];
        for (int i = 0; i < N; ++i)
        {
            const auto& b = lines[i];
            const double sz = (double) b.size();
            double rp = (double) w - (len[i] + modDepth * std::sin (phase[i]));
            phase[i] += rate[i];
            if (phase[i] > 2.0 * kPi) phase[i] -= 2.0 * kPi;
            while (rp < 0) rp += sz;
            const size_t i0 = (size_t) rp % b.size(), i1 = (i0 + 1) % b.size();
            const float fr = (float) (rp - std::floor (rp));
            const float d = b[i0] + fr * (b[i1] - b[i0]);
            lp[i] += dampCoef * (d - lp[i]);
            v[i] = lp[i];
        }

        outL = 0.5f * (v[0] - v[2] + v[4] - v[6]);
        outR = 0.5f * (v[1] - v[3] + v[5] - v[7]);

        // Transformée de Walsh-Hadamard rapide
        for (int h = 1; h < N; h <<= 1)
            for (int i = 0; i < N; i += h << 1)
                for (int j = i; j < i + h; ++j)
                {
                    const float a = v[j], b = v[j + h];
                    v[j] = a + b; v[j + h] = a - b;
                }
        const float norm = 0.35355339f; // 1/sqrt(8)

        for (int i = 0; i < N; ++i)
        {
            const float in = (i & 1) ? inR : inL;
            const float sign = (i & 2) ? -1.0f : 1.0f;
            lines[i][w % lines[i].size()] = sign * in * 0.5f + gain[i] * norm * v[i];
        }
        ++w;
    }

private:
    enum { N = 8 };
    std::vector<float> lines[N];
    double len[N] {}, phase[N] {}, rate[N] {}, modDepth = 0;
    float gain[N] {}, lp[N] {}, dampCoef = 1.0f;
    Allpass apL[4], apR[4];
    size_t w = 0;
};

inline void deEss (Stereo& s, double sr, float amount)
{
    // Détection : part d'énergie au-dessus de 5,5 kHz. Quand elle domine (sifflante),
    // on bascule vers une version filtrée passe-bas (24 dB/oct) du signal.
    if (amount <= 0.001f) return;
    Biquad hpL, hpR, l1, l2, r1, r2;
    hpL.set (true, 5500.0, sr); hpR.set (true, 5500.0, sr);
    l1.set (false, 3800.0, sr); l2.set (false, 3800.0, sr); r1.set (false, 3800.0, sr); r2.set (false, 3800.0, sr);
    const float att = (float) std::exp (-1.0 / (0.001 * sr)), rel = (float) std::exp (-1.0 / (0.040 * sr));
    float envH = 0, envF = 0, red = 0;
    const float smooth = (float) std::exp (-1.0 / (0.003 * sr));
    for (size_t i = 0; i < s.size(); ++i)
    {
        const float hl = hpL.process (s.l[i]), hr = hpR.process (s.r[i]);
        const float lowL = l2.process (l1.process (s.l[i])), lowR = r2.process (r1.process (s.r[i]));
        const float ah = std::abs (hl) + std::abs (hr), af = std::abs (s.l[i]) + std::abs (s.r[i]);
        envH = ah > envH ? att * envH + (1 - att) * ah : rel * envH + (1 - rel) * ah;
        envF = af > envF ? att * envF + (1 - att) * af : rel * envF + (1 - rel) * af;
        const float ratio = envH / (envF + 1.0e-9f);
        float t = std::clamp ((ratio - 0.22f) / 0.33f, 0.0f, 1.0f);
        t = t * t * (3.0f - 2.0f * t);
        red = smooth * red + (1 - smooth) * (amount * t);
        s.l[i] += red * (lowL - s.l[i]);
        s.r[i] += red * (lowR - s.r[i]);
    }
}

inline void addShimmer (Stereo& s, double sr)
{
    const size_t n = s.size(), half = n / 2;
    if (half < 64) return;
    Biquad a, b, c, d;
    a.set (false, sr * 0.2, sr); b.set (false, sr * 0.2, sr); c.set (false, sr * 0.2, sr); d.set (false, sr * 0.2, sr);
    std::vector<float> fl (n), fr (n);
    for (size_t i = 0; i < n; ++i) { fl[i] = b.process (a.process (s.l[i])); fr[i] = d.process (c.process (s.r[i])); }
    const size_t fade = std::min<size_t> (half / 4, (size_t) (0.01 * sr));
    for (size_t rep = 0; rep < 2; ++rep)
        for (size_t i = 0; i < half; ++i)
        {
            float g = 0.55f;
            if (i < fade) g *= (float) i / (float) fade;
            if (i > half - fade) g *= (float) (half - i) / (float) fade;
            s.l[rep * half + i] += g * fl[2 * i];
            s.r[rep * half + i] += g * fr[2 * i];
        }
}
} // namespace detail

/** Rend la montée. Le point d'impact (début de la source) se trouve à l'échantillon
    riserSeconds * sampleRate du résultat ; ce qui suit est le débordement optionnel. */
inline Stereo render (const Stereo& source, const Params& p, const std::function<bool()>& shouldAbort = {})
{
    using namespace detail;
    const double sr = p.sampleRate;
    auto aborted = [&] { return shouldAbort && shouldAbort(); };

    const size_t nSrc = std::min (source.size(), (size_t) (std::max (0.05f, p.sourceSeconds) * sr));
    if (nSrc < 64) return {};

    Stereo src;
    src.l.assign (source.l.begin(), source.l.begin() + (long) nSrc);
    src.r.assign (source.r.begin(), source.r.begin() + (long) nSrc);

    {   // fondus de sécurité
        const size_t fi = std::min<size_t> (nSrc / 8, (size_t) (0.002 * sr));
        const size_t fo = std::min<size_t> (nSrc / 3, (size_t) (0.040 * sr));
        for (size_t i = 0; i < fi; ++i) { const float g = (float) i / (float) fi; src.l[i] *= g; src.r[i] *= g; }
        for (size_t i = 0; i < fo; ++i) { const float g = (float) i / (float) fo; src.l[nSrc - 1 - i] *= g; src.r[nSrc - 1 - i] *= g; }
    }

    deEss (src, sr, p.deEss);
    if (p.fxShimmer) addShimmer (src, sr);

    std::reverse (src.l.begin(), src.l.end());
    std::reverse (src.r.begin(), src.r.end());
    if (aborted()) return {};

    const size_t nR = (size_t) (std::clamp (p.riserSeconds, 0.1f, 60.0f) * sr);
    const size_t nT = std::min (nSrc, (size_t) (std::max (0.0f, p.tailSeconds) * sr));
    const size_t total = nSrc + nR;

    Stereo wet; wet.resize (total);
    {
        Reverb rv;
        rv.prepare (sr, p.size, p.damping, std::max (0.3, (double) p.riserSeconds * 2.2));
        for (size_t i = 0; i < total; ++i)
        {
            const float inL = i < nSrc ? src.l[i] : 0.0f, inR = i < nSrc ? src.r[i] : 0.0f;
            rv.process (inL, inR, wet.l[i], wet.r[i]);
            if ((i & 0xffff) == 0 && aborted()) return {};
        }
    }
    std::reverse (wet.l.begin(), wet.l.end());
    std::reverse (wet.r.begin(), wet.r.end());

    const size_t N = nR + nT;
    Stereo out; out.resize (N);

    if (p.fxPitch)
    {   // montée de hauteur : une octave sous la note au départ, juste à l'impact
        std::vector<double> pos (nR + 1);
        pos[nR] = (double) nR;
        for (size_t i = nR; i-- > 0;)
        {
            const double u = (double) i / (double) nR;
            pos[i] = pos[i + 1] - std::pow (2.0, -std::pow (1.0 - u, 1.5));
        }
        for (size_t i = 0; i < N; ++i)
        {
            const double q = i < nR ? pos[i] : (double) i;
            const size_t i0 = (size_t) q, i1 = std::min (i0 + 1, total - 1);
            const float fr = (float) (q - (double) i0);
            out.l[i] = wet.l[i0] + fr * (wet.l[i1] - wet.l[i0]);
            out.r[i] = wet.r[i0] + fr * (wet.r[i1] - wet.r[i0]);
        }
    }
    else
    {
        std::copy (wet.l.begin(), wet.l.begin() + (long) N, out.l.begin());
        std::copy (wet.r.begin(), wet.r.begin() + (long) N, out.r.begin());
    }
    if (aborted()) return {};

    {   // coupe-bas / coupe-haut
        Biquad hl, hr, ll, lr;
        hl.set (true, p.lowCutHz, sr); hr.set (true, p.lowCutHz, sr);
        ll.set (false, p.highCutHz, sr); lr.set (false, p.highCutHz, sr);
        for (size_t i = 0; i < N; ++i)
        {
            out.l[i] = ll.process (hl.process (out.l[i]));
            out.r[i] = lr.process (hr.process (out.r[i]));
        }
    }

    if (p.fxSweep)
    {   // filtre passe-bas qui s'ouvre (filtre à variable d'état, forme TPT)
        double s1l = 0, s2l = 0, s1r = 0, s2r = 0;
        const double k = 1.0 / 1.1;
        for (size_t i = 0; i < N; ++i)
        {
            const double u = std::min (1.0, (double) i / (double) nR);
            const double fc = std::min (sr * 0.45, 180.0 * std::pow (20000.0 / 180.0, std::pow (u, 1.15)));
            const double g = std::tan (kPi * fc / sr);
            const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
            {
                const double v3 = out.l[i] - s2l, v1 = a1 * s1l + a2 * v3, v2 = s2l + a2 * s1l + a3 * v3;
                s1l = 2 * v1 - s1l; s2l = 2 * v2 - s2l; out.l[i] = (float) v2;
            }
            {
                const double v3 = out.r[i] - s2r, v1 = a1 * s1r + a2 * v3, v2 = s2r + a2 * s1r + a3 * v3;
                s1r = 2 * v1 - s1r; s2r = 2 * v2 - s2r; out.r[i] = (float) v2;
            }
        }
    }

    auto peakOf = [&] { float pk = 0; for (size_t i = 0; i < N; ++i) pk = std::max (pk, std::max (std::abs (out.l[i]), std::abs (out.r[i]))); return pk; };

    {   // enveloppe : courbe de montée, pulsation, fondus de bord
        const float expo = 3.0f * std::clamp (p.curve, 0.0f, 1.0f);
        const size_t fi = std::min<size_t> (N / 4, (size_t) (0.005 * sr));
        const size_t endFade = nT > 0 ? nT : std::min<size_t> (N / 4, (size_t) (0.006 * sr));
        for (size_t i = 0; i < N; ++i)
        {
            float g = 1.0f;
            if (i < nR)
            {
                const float u = (float) i / (float) nR;
                if (expo > 0.0f) g *= std::pow (u, expo);
                if (p.fxPulse)
                {
                    const double t = ((double) i - (double) nR) / sr;
                    g *= 1.0f - std::clamp (p.pulseDepth, 0.0f, 1.0f) * (float) (0.5 + 0.5 * std::cos (2.0 * kPi * p.pulseHz * t + kPi));
                }
            }
            if (i < fi) g *= (float) i / (float) fi;
            if (i >= N - endFade) { const float f = (float) (N - 1 - i) / (float) endFade; g *= f * f; }
            out.l[i] *= g; out.r[i] *= g;
        }
    }

    if (p.fxDrive)
    {
        const float pk = peakOf();
        if (pk > 1.0e-9f)
        {
            const float pre = 3.0f / pk, post = 1.0f / std::tanh (3.0f);
            for (size_t i = 0; i < N; ++i) { out.l[i] = std::tanh (out.l[i] * pre) * post * pk; out.r[i] = std::tanh (out.r[i] * pre) * post * pk; }
        }
    }

    for (size_t i = 0; i < N; ++i)
    {
        const float m = 0.5f * (out.l[i] + out.r[i]), sd = 0.5f * (out.l[i] - out.r[i]) * p.width;
        out.l[i] = m + sd; out.r[i] = m - sd;
    }

    float g = std::pow (10.0f, p.gainDb / 20.0f);
    if (p.normalize) { const float pk = peakOf(); if (pk > 1.0e-9f) g *= 0.891f / pk; }
    for (size_t i = 0; i < N; ++i) { out.l[i] *= g; out.r[i] *= g; }
    return out;
}
} // namespace ressac
