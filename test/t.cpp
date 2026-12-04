#include "../Source/StutterEngine.h"
#include <cstdio>
using namespace bafouille;
static int fails = 0;
static void check (bool ok, const char* w) { printf ("%s %s\n", ok ? "ok   " : "ECHEC", w); if (! ok) ++fails; }
static double rms (const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += x[i] * x[i]; return std::sqrt (s / std::max<size_t> (1, b - a)); }

int main()
{
    const double sr = 48000;
    // 3 mots (sinus 200 Hz) séparés par 0,3 s de silence
    Stereo v; v.resize ((size_t) (sr * 2.5));
    auto word = [&] (double t0, double d, double f) { for (size_t i = (size_t) (t0 * sr); i < (size_t) ((t0 + d) * sr); ++i) { const double t = (double) i / sr - t0; v.l[i] = v.r[i] = (float) (0.5 * std::sin (2 * kPi * f * t) * std::min (1.0, t * 80)); } };
    word (0.1, 0.4, 200); word (0.8, 0.5, 300); word (1.7, 0.3, 250);
    auto w = findWords (v, sr);
    check (w.size() == 3, "3 mots detectes");
    check (w.size() == 3 && std::abs (w[0].first / sr - 0.1) < 0.02 && std::abs (w[1].first / sr - 0.8) < 0.02, "debuts de mots justes (+-20 ms)");
    Stereo tiny; tiny.resize (4800); for (auto& x : tiny.l) x = 0.0f;
    check (findWords (tiny, sr).empty(), "silence : aucun mot");

    Params p; p.sampleRate = sr; p.bpm = 120; p.repeats = 4; p.perBeat = 4; p.fadeMode = 0; p.pan = 0; p.normalize = false;
    auto r = render (v, w[1].first, w[1].second, p);
    check (r.step == 6000 && r.stutterLen == 24000 && (int) r.out.size() == 24000, "4 x 1/16 a 120 BPM = 0,5 s (24000 echantillons)");
    p.perBeat = 2; p.repeats = 8; r = render (v, w[1].first, w[1].second, p);
    check ((int) r.out.size() == 8 * 12000, "8 x 1/8 = 2 s");
    p.perBeat = 3; p.repeats = 2; r = render (v, w[1].first, w[1].second, p);
    check (r.step == 8000, "1/8 triolet = 1/3 de temps");
    p.perBeat = 1; r = render (v, w[1].first, w[1].second, p);
    check (r.step == 24000, "1/4 = un temps");

    // chaque répétition redémarre au début du mot
    p.perBeat = 4; p.repeats = 4; r = render (v, w[1].first, w[1].second, p);
    bool same = true;
    for (int k = 1; k < 4; ++k) for (int i = 100; i < 5000; i += 97) if (std::abs (r.out.l[(size_t) (k * 6000 + i)] - r.out.l[(size_t) i]) > 1.0e-5f) same = false;
    check (same, "les repetitions sont identiques au mot (sans fondu)");
    check (std::abs (r.out.l[2]) < 0.05f && std::abs (r.out.l[6000 + 2]) < 0.05f, "depart sans clic");

    // fondu entrée / sortie
    p.fadeMode = 1; p.fade = 1.0f; r = render (v, w[1].first, w[1].second, p);
    double e0 = rms (r.out.l, 500, 5000), e1 = rms (r.out.l, 6500, 11000), e3 = rms (r.out.l, 18500, 23000);
    check (e0 < e1 && e1 < e3 && std::abs (e0 / e3 - 0.25) < 0.03, "fondu en entree : 1/4, 2/4, 3/4, 4/4");
    p.fadeMode = 2; r = render (v, w[1].first, w[1].second, p);
    e0 = rms (r.out.l, 500, 5000); e3 = rms (r.out.l, 18500, 23000);
    check (e0 > e3 * 3.0, "fondu en sortie : la derniere repetition est la plus faible");
    p.fadeMode = 0;

    // panoramique alterné
    p.pan = 1.0f; r = render (v, w[1].first, w[1].second, p);
    check (rms (r.out.l, 500, 5000) > 10 * rms (r.out.r, 500, 5000) && rms (r.out.r, 6500, 11000) > 10 * rms (r.out.l, 6500, 11000), "pan : gauche puis droite en alternance");
    p.pan = 0.0f; r = render (v, w[1].first, w[1].second, p);
    check (std::abs (rms (r.out.l, 500, 5000) - rms (r.out.r, 500, 5000)) < 1.0e-4, "pan 0 : centre");

    // téléphone : coupe les graves, garde les médiums
    auto tone = [&] (double f) { Stereo t; t.resize ((size_t) sr); for (size_t i = 0; i < t.size(); ++i) t.l[i] = t.r[i] = 0.5f * (float) std::sin (2 * kPi * f * (double) i / sr); return t; };
    p.phone = true; p.repeats = 8; p.perBeat = 2;
    const auto lo = tone (100), mid = tone (1000);
    auto rl = render (lo, 0, 48000, p), rm = render (mid, 0, 48000, p);
    p.phone = false; auto rd = render (mid, 0, 48000, p);
    check (rms (rl.out.l, 3000, 11000) < 0.2 * rms (rd.out.l, 3000, 11000), "telephone : le grave a 100 Hz chute de plus de 14 dB");
    check (rms (rm.out.l, 3000, 11000) > 0.5 * rms (rd.out.l, 3000, 11000), "telephone : le medium a 1 kHz passe");

    // chorus
    p.repeats = 4; p.perBeat = 4; auto base = render (mid, 0, 48000, p);
    p.chorus = true; auto ch = render (mid, 0, 48000, p);
    double diff = 0; for (size_t i = 0; i < base.out.size(); ++i) diff += std::abs (base.out.l[i] - ch.out.l[i]);
    check (diff / (double) base.out.size() > 0.01 && detail::peakOf (ch.out, 0, ch.out.size()) <= 1.0f, "chorus : modifie le signal sans depasser 0 dB");
    p.chorus = false;

    // backverb : finit sur un temps, monte
    p.backverb = true; p.repeats = 4; p.perBeat = 4; p.normalize = true;
    auto bv = render (v, w[1].first, w[1].second, p);
    check ((int) bv.out.size() % 24000 == 0 && (int) bv.out.size() > bv.stutterLen, "backverb : la montee finit pile sur un temps");
    const size_t sw0 = (size_t) bv.stutterLen, swN = bv.out.size();
    const double q1 = rms (bv.out.l, sw0, sw0 + (swN - sw0) / 4), q4 = rms (bv.out.l, swN - (swN - sw0) / 4, swN);
    check (q4 > 3.0 * q1 && q4 > 0.02, "backverb : la montee croit vers le temps suivant");
    check (std::abs (detail::peakOf (bv.out, 0, bv.out.size()) - 0.891f) < 0.002f, "normalisation a -1 dB");
    p.backverb = false; p.repeats = 3;
    p.repeats = 2; p.perBeat = 4; auto s2 = render (v, w[0].first, w[0].second, p);
    check ((int) s2.out.size() == 12000, "2 repetitions = 12000 echantillons");

    printf (fails ? "ECHECS : %d\n" : "TOUT OK\n", fails);
    return fails;
}
