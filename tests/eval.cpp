// Avaliação de precisão: gera peças sintéticas com timbres variados (vibrato, ruído, bateria, acordes)
// e mede acerto de notas (precisão/recall) do detector.
#include "../Source/Analyzer.h"
#ifdef COMPARE_OLD
#include "/tmp/Analyzer_old.h"
#endif
#ifndef POLY
#define POLY 6
#endif
#include <cstdio>
#include <random>
#include <functional>

struct GT { int p; double s, e; };
struct Timbre { std::vector<float> h; double tau; double vib; };

static std::vector<float> render (std::vector<GT>& gt, unsigned seed, double dur, double sr)
{
    std::mt19937 rng (seed);
    auto U = [&] (double a, double b) { return std::uniform_real_distribution<double> (a, b) (rng); };
    std::vector<Timbre> T = {
        { { 1,.5f,.33f,.25f,.2f,.16f,.14f,.12f,.11f,.1f }, 0.0, 0.0 },       // saw
        { { 1,.12f,.04f }, 0.0, 0.0 },                                           // quase senoide
        { { 1,.7f,.2f,.1f,.05f }, 0.9, 0.0 },                                    // piano EP (decai)
        { { .25f,1,.7f,.5f,.35f,.25f }, 0.0, 0.0 },                              // fundamental fraca
        { { 1,0,.33f,0,.2f,0,.14f,0,.11f }, 0.0, 0.0 } };                        // quadrada
    const int n = (int) (dur * sr);
    std::vector<float> x ((size_t) n, 0.f);
    const int scale[7] = { 0, 2, 3, 5, 7, 8, 10 };      // C menor natural
    auto addNote = [&] (const Timbre& tb, int pitch, double s, double l, double amp, bool vibrato)
    {
        gt.push_back ({ pitch, s, s + l });
        const double f0 = 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
        const double rel = 0.12;                                        // cauda (reverb curto)
        const int i0 = (int) (s * sr), i1 = std::min (n, (int) ((s + l + rel * 2) * sr));
        std::vector<double> ph (tb.h.size(), 0.0);
        const double vibPh = U (0, 6.28);
        for (int i = i0; i < i1; ++i)
        {
            const double t = i / sr - s;
            double env = std::min (1.0, t / 0.01);
            if (tb.tau > 0) env *= std::exp (-t / tb.tau);
            if (t > l) env *= std::exp (-(t - l) / (rel * 0.5));
            const double cents = vibrato && t > 0.15 ? 30.0 * std::sin (6.2831853 * 5.5 * t + vibPh) : 0.0;
            const double f = f0 * std::pow (2.0, cents / 1200.0);
            double v = 0;
            for (size_t h = 0; h < tb.h.size(); ++h)
            {
                ph[h] += 6.2831853 * f * (double) (h + 1) / sr;
                if (f * (double) (h + 1) < sr * 0.45) v += tb.h[h] * std::sin (ph[h]);
            }
            x[(size_t) i] += (float) (amp * env * v);
        }
    };
    // melodia (lead)
    double t = 0.2; int deg = 3;
    while (t < dur - 1.0)
    {
        deg = std::clamp (deg + (int) U (-3, 3.99), -2, 9);
        const int oct = 5 + (deg >= 7 ? 1 : 0), d = ((deg % 7) + 7) % 7;
        const int pitch = 12 * oct + scale[d] + (deg < 0 ? -12 : 0);
        const double l = U (0.15, 0.7);
        addNote (T[(size_t) (seed % 5)], pitch, t, l, 0.22, l > 0.4);
        t += l + U (0.02, 0.25);
    }
    // acordes (pad)
    for (double s = 0.0; s < dur - 2.0; s += 2.0)
    {
        const int root = 48 + scale[(int) U (0, 6.99)];
        for (int k : { 0, 3, 7 }) addNote (T[(size_t) ((seed + 2) % 5)], root + k, s, 1.8, 0.10, false);
    }
    // baixo
    for (double s = 0.0; s < dur - 1.0; s += 0.5)
        if (U (0, 1) < 0.7) addNote (T[1], 36 + scale[(int) U (0, 6.99)], s, 0.4, 0.20, false);
    // ruído + bateria
    std::normal_distribution<float> nd (0.f, 1.f);
    for (int i = 0; i < n; ++i) x[(size_t) i] += 0.004f * nd (rng);
    for (double s = 0.0; s < dur - 0.2; s += 0.5)
        for (int i = (int) (s * sr); i < (int) ((s + 0.08) * sr) && i < n; ++i)
            x[(size_t) i] += 0.25f * nd (rng) * (float) std::exp (-(i / sr - s) / 0.02);
    return x;
}

struct Score { int gt = 0, det = 0, hit = 0; double onsetErr = 0, offErr = 0; };

template <typename Notes>
static void score (const std::vector<GT>& gt, const Notes& det, Score& sc)
{
    std::vector<char> used (det.size(), 0);
    sc.gt += (int) gt.size(); sc.det += (int) det.size();
    for (auto& g : gt)
    {
        int best = -1; double bd = 1e9;
        for (size_t i = 0; i < det.size(); ++i)
        {
            if (used[i] || det[i].pitch != g.p) continue;
            const double d = std::abs (det[i].startSec - g.s);
            if (d < 0.08 && d < bd) { bd = d; best = (int) i; }
        }
        if (best >= 0)
        {
            used[(size_t) best] = 1; ++sc.hit; sc.onsetErr += bd;
            sc.offErr += std::abs (det[(size_t) best].startSec + det[(size_t) best].lengthSec - g.e);
        }
    }
}

int main()
{
    const double sr = 44100.0;
    const float thresholds[] = { 0.f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f };
    Score live, ref[6];
    for (unsigned seed = 1; seed <= 10; ++seed)
    {
        std::vector<GT> gt;
        auto x = render (gt, seed, 12.0, sr);
        auto sp = mg::computeSpectrogram (x.data(), (int) x.size(), sr);
        mg::Settings st; st.maxPolyphony = POLY;
        auto notes = mg::extractNotes (sp, st);
        score (gt, notes, live);
        auto r = notes; mg::refineNotes (sp, r, st);
        for (int i = 0; i < 6; ++i) { auto f = r; mg::filterByConfidence (f, thresholds[i]); score (gt, f, ref[i]); }
    }
    auto pr = [] (const char* n, const Score& s)
    {
        const double rec = s.hit / (double) std::max (1, s.gt), prec = s.hit / (double) std::max (1, s.det);
        std::printf ("%-22s det=%4d acertos=%d  recall=%.1f%%  precisao=%.1f%%  F1=%.1f%%  erro inicio=%.0f ms  erro fim=%.0f ms\n",
                     n, s.det, s.hit, rec * 100, prec * 100, 200 * rec * prec / std::max (1e-9, rec + prec),
                     1000 * s.onsetErr / std::max (1, s.hit), 1000 * s.offErr / std::max (1, s.hit));
    };
    std::printf ("GT=%d notas\n", live.gt);
    pr ("ao vivo (sem 2a passada)", live);
    for (int i = 0; i < 6; ++i) { char b[64]; std::snprintf (b, sizeof b, "2a passada, conf>=%.1f", thresholds[i]); pr (b, ref[i]); }

    // calibração da afinação: senoides com harmônicos, desafinadas de -40 a +40 cents
    std::printf ("\nAfinação (esperado -> medido):\n");
    for (int c = -40; c <= 40; c += 20)
    {
        std::vector<float> y ((size_t) (sr * 4));
        for (int p : { 57, 62, 64, 69 })
        {
            const double f = 440.0 * std::pow (2.0, (p - 69) / 12.0 + c / 1200.0);
            for (size_t i = 0; i < y.size(); ++i) { double t = i / sr; y[i] += (float) (0.1 * (std::sin (6.2831853 * f * t) + 0.4 * std::sin (6.2831853 * 2 * f * t))); }
        }
        auto sp = mg::computeSpectrogram (y.data(), (int) y.size(), sr);
        std::printf ("  %+4d -> %+.0f cents\n", c, mg::estimateTuningCents (sp));
    }
}
