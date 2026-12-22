#include "../Source/Analyzer.h"
#include <cstdio>
// Sintetiza uma melodia com harmônicos (120 BPM) + acorde de baixo e confere o resultado.
int main()
{
    const double sr = 44100.0; const double bpm = 120.0, beat = 60.0 / bpm;
    struct N { int p; double s, l; };
    std::vector<N> ref = { {72,0,0.5},{75,0.5,0.5},{79,1.0,0.5},{77,1.5,0.5},{75,2.0,1.0},{72,3.0,0.5},{72,3.5,0.5},{67,4.0,1.0},{60,0,2.0},{55,2,2.0} };
    std::vector<float> x ((size_t) (sr * 6));
    for (auto& n : ref)
    {
        double f = 440.0 * std::pow (2.0, (n.p - 69) / 12.0);
        for (size_t i = 0; i < x.size(); ++i)
        {
            double t = i / sr; if (t < n.s || t >= n.s + n.l) continue;
            double env = std::min (1.0, (t - n.s) * 200.0) * std::min (1.0, (n.s + n.l - t) * 100.0);
            double v = 0; for (int h = 1; h <= 5; ++h) v += std::sin (6.2831853 * f * h * t) / h;
            x[i] += (float) (0.25 * env * v);
        }
    }
    // pulsos de percussão para o BPM
    for (double t = 0; t < 6; t += beat) for (int i = 0; i < 800; ++i) { size_t k = (size_t) (t * sr) + i; if (k < x.size()) x[k] += 0.3f * std::sin (i * 0.3f) * (1.f - i / 800.f); }

    auto sp = mg::computeSpectrogram (x.data(), (int) x.size(), sr);
    mg::Settings st;
    auto notes = mg::extractNotes (sp, st);
    std::printf ("%zu notas detectadas (esperado %zu)\n", notes.size(), ref.size());
    for (auto& n : notes) std::printf ("pitch %d  start %.3f  len %.3f  vel %d\n", n.pitch, n.startSec, n.lengthSec, n.velocity);
    std::printf ("BPM: %.1f   Tom: %s\n", mg::estimateBpm (sp), mg::detectKey (notes).c_str());
}
