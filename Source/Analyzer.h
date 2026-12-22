// Motor de análise do MelodyGrabber (C++ puro, sem dependência do JUCE).
// Etapas: 1) espectrograma de Q constante (1 bin por semitom, C1..C8)
//         2) extração de notas (picos + remoção de harmônicos + rastreio no tempo)
//         3) BPM (autocorrelação do fluxo espectral) e tom (Krumhansl-Schmuckler)
#pragma once
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <string>

namespace mg
{
constexpr double kTuneScale = 1.0;   // calibrada por teste com senoides desafinadas
constexpr int kLowNote  = 24;   // C1 (MIDI)
constexpr int kHighNote = 108;  // C8
constexpr int kNumBins  = kHighNote - kLowNote + 1;

struct NoteEvent
{
    int pitch = 60;
    double startSec = 0.0;
    double lengthSec = 0.0;
    int velocity = 90;
    float confidence = 1.f;   // 0..1: quão certa é a nota (estabilidade, nível acima do ruído, harmônicos, duração)
    float amp = 0.f;          // amplitude de pico (escala linear, 1.0 = senoide em fundo de escala)
};

struct Settings
{
    float gainDb = 0.f;          // ganho aplicado ao áudio gravado (antes do limiar)
    float thresholdDb = -45.f;   // limiar absoluto (0 dB = senoide em fundo de escala)
    float minLengthMs = 60.f;    // notas menores que isso são descartadas
    float relativeDb = 24.f;     // notas mais fracas que (mais forte - relativeDb) no frame são ignoradas
    int   maxPolyphony = 6;
    int   loPitch = kLowNote;    // faixa de notas aceita (modos Melodia/Baixo/Acordes)
    int   hiPitch = kHighNote;
};

struct Spectrogram
{
    double sampleRate = 44100.0;
    int hop = 512;
    int numFrames = 0;
    std::vector<float> mag; // numFrames * kNumBins (amplitude: senoide fundo de escala = 1.0)

    float at (int f, int b) const { return mag[(size_t) f * kNumBins + (size_t) b]; }
    double fps() const { return sampleRate / (double) hop; }
};

// ---------------------------------------------------------------- 1) espectrograma
// Gera um frame por vez (permite analisar enquanto grava).
class SpectrogramBuilder
{
public:
    explicit SpectrogramBuilder (double sr, double tuningCents = 0.0) : sampleRate (sr), tuning (tuningCents)
    {
        hopSize = std::max (64, (int) std::lround (sr / 86.0)); // ~11.6 ms
        const int maxWin = (int) (0.23 * sr);
        const double Q = 24.0;
        const double twoPi = 6.283185307179586;
        kc.resize (kNumBins); ks.resize (kNumBins); norm.resize (kNumBins);

        for (int b = 0; b < kNumBins; ++b)
        {
            const double f = 440.0 * std::pow (2.0, (kLowNote + b - 69) / 12.0 + tuning / 1200.0);
            const int N = std::clamp ((int) std::lround (Q * sr / f), 64, maxWin);
            maxHalf = std::max (maxHalf, N / 2);
            kc[(size_t) b].resize ((size_t) N);
            ks[(size_t) b].resize ((size_t) N);
            double sumW = 0.0;
            for (int j = 0; j < N; ++j)
            {
                const double w = 0.5 - 0.5 * std::cos (twoPi * j / (N - 1));
                const double ph = twoPi * f * j / sr;
                kc[(size_t) b][(size_t) j] = (float) (w * std::cos (ph));
                ks[(size_t) b][(size_t) j] = (float) (w * std::sin (ph));
                sumW += w;
            }
            norm[(size_t) b] = (float) (2.0 / sumW);
        }
    }

    int hop() const { return hopSize; }
    int maxHalfWindow() const { return maxHalf; }

    // out[kNumBins]; amostras fora de [0,n) contam como zero
    void computeFrame (const float* x, int n, int frame, float* out) const
    {
        const long long centre = (long long) frame * hopSize;
        for (int b = 0; b < kNumBins; ++b)
        {
            const int N = (int) kc[(size_t) b].size();
            const long long start = centre - N / 2;
            const int j0 = (int) std::max<long long> (0, -start);
            const int j1 = (int) std::min<long long> (N, (long long) n - start);
            float c = 0.f, s = 0.f;
            const float* kcp = kc[(size_t) b].data();
            const float* ksp = ks[(size_t) b].data();
            const float* xp = x + start;
            for (int j = j0; j < j1; ++j)
            {
                c += xp[j] * kcp[j];
                s += xp[j] * ksp[j];
            }
            out[b] = std::sqrt (c * c + s * s) * norm[(size_t) b];
        }
    }

    const double sampleRate;
    const double tuning;      // desvio global de afinação em cents (0 = A4 = 440 Hz)

private:
    int hopSize = 512, maxHalf = 0;
    std::vector<std::vector<float>> kc, ks;
    std::vector<float> norm;
};

// nível (log) em um byte: 0 = -90 dB ... 255 = 0 dB
inline unsigned char levelByte (float mag)
{
    if (mag <= 3.2e-5f) return 0;
    const float db = 20.f * std::log10 (mag);
    return (unsigned char) std::clamp ((int) std::lround ((db + 90.f) * (255.f / 90.f)), 0, 255);
}

inline Spectrogram computeSpectrogram (const float* x, int n, double sr,
                                       std::atomic<float>* progress = nullptr,
                                       const std::atomic<bool>* cancel = nullptr,
                                       double tuningCents = 0.0)
{
    SpectrogramBuilder builder (sr, tuningCents);
    Spectrogram sp;
    sp.sampleRate = sr;
    sp.hop = builder.hop();
    sp.numFrames = n / sp.hop + 1;
    sp.mag.assign ((size_t) sp.numFrames * kNumBins, 0.f);

    for (int fr = 0; fr < sp.numFrames; ++fr)
    {
        if (cancel != nullptr && cancel->load()) return sp;
        builder.computeFrame (x, n, fr, &sp.mag[(size_t) fr * kNumBins]);
        if (progress != nullptr && (fr & 31) == 0)
            progress->store ((float) fr / (float) sp.numFrames);
    }
    if (progress != nullptr) progress->store (1.f);
    return sp;
}

// ---------------------------------------------------------------- 2) notas
// Extrator em fluxo (um frame por vez): permite mostrar as notas nascendo ao vivo sem reprocessar tudo.
// Por frame: picos locais -> escolha por "saliência harmônica" (fundamental + harmônicos) com cancelamento,
// histerese (nota já ativa aceita nível 6 dB menor) e continuidade. Depois: rastreio no tempo por semitom,
// separação de notas repetidas, início/fim no ponto de meia amplitude, poda de harmônicos fantasmas e
// uma NOTA DE CONFIANÇA (0..1) para cada nota.
class NoteExtractor
{
public:
    NoteExtractor (const Settings& s, double framesPerSecond) : st (s), fps (framesPerSecond)
    {
        gain  = std::pow (10.f, st.gainDb / 20.f);
        thr   = std::pow (10.f, st.thresholdDb / 20.f);
        thrLow = thr * 0.5f;                                           // histerese: -6 dB
        relF  = std::pow (10.f, -st.relativeDb / 20.f);
        maxPoly = std::max (1, st.maxPolyphony);
        loBin = std::clamp (st.loPitch - kLowNote, 0, kNumBins - 1);
        hiBin = std::clamp (st.hiPitch - kLowNote, 0, kNumBins - 1);
        gapFrames    = std::max (1, (int) std::lround (0.09 * fps));
        minFrames    = std::max (1, (int) std::lround (st.minLengthMs * 0.001 * fps));
        attackFrames = std::max (2, (int) std::lround (0.15 * fps));
    }

    const Settings& settings() const { return st; }
    int numFrames() const { return frame; }

    void push (const float* row)
    {
        constexpr int K = kNumBins;
        std::array<float, K> pk {}, base {};
        std::array<char, K> selNow {};
        std::array<float, K> selAmp {}, selSup {}, selSus {};
        float frameMax = 0.f;

        for (int b = 0; b < K; ++b)
        {
            const float v = row[b] * gain;
            const float l = b > 0 ? row[b - 1] * gain : 0.f;
            const float r = b < K - 1 ? row[b + 1] * gain : 0.f;
            pk[(size_t) b] = (v >= l && v > r) ? v : 0.f;
            frameMax = std::max (frameMax, pk[(size_t) b]);
        }
        base = pk;

        int accepted = 0, guard = 0;
        while (accepted < maxPoly && guard++ < 48)
        {
            int k = -1; float bestS = 0.f;
            for (int b = loBin; b <= hiBin; ++b)
            {
                const float v = pk[(size_t) b];
                if (v < (prevSel[(size_t) b] ? thrLow : thr)) continue;
                float sal = std::sqrt (v);                              // amplitude comprimida: conta mais "quantos parciais" do que "quão fortes"
                for (int h = 0; h < 6; ++h)
                {
                    const int idx = b + harmOffs[h];
                    if (idx >= K) break;
                    sal += harmW[h] * std::sqrt (pk[(size_t) idx]);
                }
                if (prevSel[(size_t) b]) sal *= 1.25f;                 // continuidade
                if (sal > bestS) { bestS = sal; k = b; }
            }
            if (k < 0) break;

            const float a = pk[(size_t) k];
            if (a < frameMax * relF) { pk[(size_t) k] = 0.f; continue; }

            bool isHarm = false, suspect = false;                      // harmônico de uma nota mais grave forte?
            for (int h = 0; h < kHarm; ++h)
            {
                const int parent = k - harmOffs[h];
                if (parent < 0 || base[(size_t) parent] < thr) continue;
                const float expected = base[(size_t) parent] / (float) (h + 2);
                if (a <= 1.5f * expected) isHarm = true;
                if (a <= 4.0f * expected) suspect = true;
            }
            if (isHarm) { pk[(size_t) k] = 0.f; continue; }

            int support = 0;                                           // parciais 2..5 presentes
            for (int h = 0; h < 4; ++h)
            {
                const int hb = k + harmOffs[h];
                if (hb < K && base[(size_t) hb] >= 0.15f * a) ++support;
            }
            selNow[(size_t) k] = 1; selAmp[(size_t) k] = a; ++accepted;
            selSup[(size_t) k] = (float) support / 4.f; selSus[(size_t) k] = suspect ? 1.f : 0.f;
            pk[(size_t) k] = 0.f;

            int strong = 0;                                            // parciais 2..5 fortes => timbre rico (um só instrumento)
            for (int h = 0; h < 4; ++h)
            {
                const int hb = k + harmOffs[h];
                if (hb < K && base[(size_t) hb] >= 0.5f * a) ++strong;
            }
            const bool richTimbre = strong >= 3;

            for (int h = 0; h < kHarm; ++h)                            // cancela os harmônicos desta nota
            {
                const int hb = k + harmOffs[h];
                if (hb >= K) break;
                const float sub = richTimbre ? base[(size_t) hb] : a / (float) (h + 2);
                for (int d = -1; d <= 1; ++d)
                {
                    const int idx = hb + d;
                    if (idx < 0 || idx >= K) continue;
                    const float before = base[(size_t) idx];
                    float nv = std::max (0.f, pk[(size_t) idx] - sub * (d == 0 ? 1.f : 0.35f));
                    if (nv < 0.55f * before) nv = 0.f;
                    pk[(size_t) idx] = nv;
                }
            }
        }
        prevSel = selNow;

        for (int b = 0; b < K; ++b)
        {
            Run& r = runs[(size_t) b];
            if (selNow[(size_t) b])
            {
                if (! r.active) { r.active = true; r.start = frame; r.a.clear(); r.sup.clear(); r.sus.clear(); }
                else for (int g = r.lastSel + 1; g < frame; ++g) { r.a.push_back (0.f); r.sup.push_back (0.f); r.sus.push_back (0.f); }
                r.a.push_back (selAmp[(size_t) b]); r.sup.push_back (selSup[(size_t) b]); r.sus.push_back (selSus[(size_t) b]);
                r.lastSel = frame;
            }
            else if (r.active && frame - r.lastSel > gapFrames)
            {
                emitRun (b, r, finished);
                r.active = false; r.a.clear(); r.sup.clear(); r.sus.clear();
            }
        }
        ++frame;
    }

    // notas concluídas + as que ainda estão em andamento (parciais), já podadas
    std::vector<NoteEvent> snapshot() const
    {
        std::vector<NoteEvent> out = finished;
        for (int b = 0; b < kNumBins; ++b)
            if (runs[(size_t) b].active) emitRun (b, runs[(size_t) b], out);
        prune (out);
        std::sort (out.begin(), out.end(), [] (const NoteEvent& l, const NoteEvent& r)
                   { return l.startSec != r.startSec ? l.startSec < r.startSec : l.pitch < r.pitch; });
        return out;
    }

    // remove "fantasmas": nota que é harmônico de outra mais grave, simultânea e bem mais fraca
    static void prune (std::vector<NoteEvent>& v)
    {
        if (v.size() < 2) return;
        std::sort (v.begin(), v.end(), [] (const NoteEvent& l, const NoteEvent& r) { return l.startSec < r.startSec; });
        std::vector<char> kill (v.size(), 0);
        for (size_t i = 0; i < v.size(); ++i)
            for (size_t j = i + 1; j < v.size() && v[j].startSec < v[i].startSec + v[i].lengthSec; ++j)
            {
                const NoteEvent& lo = v[i].pitch < v[j].pitch ? v[i] : v[j];
                const NoteEvent& up = v[i].pitch < v[j].pitch ? v[j] : v[i];
                const size_t ui = v[i].pitch < v[j].pitch ? j : i;
                const int diff = up.pitch - lo.pitch;
                int hIdx = -1; for (int h = 0; h < kHarm; ++h) if (diff == harmOffs[h]) hIdx = h;
                if (hIdx < 0) continue;
                const double ov = std::min (lo.startSec + lo.lengthSec, up.startSec + up.lengthSec) - std::max (lo.startSec, up.startSec);
                if (ov < 0.7 * up.lengthSec) continue;
                const bool quieter = lo.velocity - up.velocity >= 8;
                const bool sync = std::abs (up.startSec - lo.startSec) < 0.07
                                  && up.startSec + up.lengthSec <= lo.startSec + lo.lengthSec + 0.12
                                  && up.amp <= 1.3f * lo.amp / (float) (hIdx + 2);
                if (quieter || sync) kill[ui] = 1;
            }
        size_t w = 0;
        for (size_t i = 0; i < v.size(); ++i) if (! kill[i]) v[w++] = v[i];
        v.resize (w);
    }

    static constexpr int kHarm = 9;
    static constexpr int harmOffs[kHarm] = { 12, 19, 24, 28, 31, 34, 36, 38, 40 };   // harmônicos 2..10 em semitons

private:
    struct Run { bool active = false; int start = 0, lastSel = 0; std::vector<float> a, sup, sus; };

    void emitRun (int b, const Run& r, std::vector<NoteEvent>& out) const
    {
        const auto& a = r.a;
        if (a.empty()) return;
        std::vector<int> onsets { 0 };                                 // notas repetidas: queda + novo ataque
        float pkv = a[0], vl = 1e9f; int vlIdx = 0;
        for (int i = 1; i < (int) a.size(); ++i)
        {
            const float v = a[(size_t) i];
            if (v <= 0.f) continue;
            if (vl < repDip * pkv && v > vl * repRise) { onsets.push_back (vlIdx); pkv = v; vl = 1e9f; }
            else if (v > pkv) { pkv = v; vl = 1e9f; }
            else if (v < vl) { vl = v; vlIdx = i; }
        }
        for (size_t k = 0; k < onsets.size(); ++k)
            emitSegment (b, r, onsets[k], k + 1 < onsets.size() ? onsets[k + 1] - 1 : (int) a.size() - 1, out);
    }

    void emitSegment (int b, const Run& r, int o0, int o1, std::vector<NoteEvent>& out) const
    {
        const auto& a = r.a;
        while (o1 > o0 && a[(size_t) o1] <= 0.f) --o1;
        float pkA = 0.f, pkAll = 0.f;
        for (int i = o0; i <= o1; ++i)
        {
            pkAll = std::max (pkAll, a[(size_t) i]);
            if (i <= o0 + attackFrames) pkA = std::max (pkA, a[(size_t) i]);
        }
        int s2 = o0;
        while (s2 < o1 && a[(size_t) s2] < 0.5f * pkA) ++s2;          // início: meia amplitude do ataque
        int e2 = o1;
        while (e2 > s2 && a[(size_t) e2] < tailFrac * pkAll) --e2;    // fim: corta a cauda (reverb/decay)
        const int len = e2 - s2 + 1;
        if (len < minFrames) return;

        int nz = 0; double sSup = 0, sSus = 0;
        for (int i = s2; i <= e2; ++i)
            if (a[(size_t) i] > 0.f) { ++nz; sSup += r.sup[(size_t) i]; sSus += r.sus[(size_t) i]; }
        const float density = (float) nz / (float) len;
        const float support = nz ? (float) (sSup / nz) : 0.f, suspect = nz ? (float) (sSus / nz) : 0.f;
        const float snr = std::clamp (20.f * std::log10 (std::max (pkAll, 1e-9f) / std::max (thr, 1e-9f)) / 24.f, 0.f, 1.f);
        const float lenScore = std::clamp ((float) len / (float) (minFrames * 4), 0.f, 1.f);

        NoteEvent n;
        n.pitch = kLowNote + b;
        n.startSec = (r.start + s2) / fps;
        n.lengthSec = len / fps;
        n.amp = pkAll;
        const float db = 20.f * std::log10 (std::max (pkAll, 1e-9f));
        n.velocity = std::clamp ((int) std::lround (30.f + (db + 50.f) * (97.f / 44.f)), 20, 127);
        n.confidence = std::clamp (0.35f * density + 0.30f * snr + 0.15f * lenScore + 0.10f * (1.f - suspect) + 0.10f * support, 0.f, 1.f);
        out.push_back (n);
    }

    static constexpr float harmW[kHarm]  = { 0.6f, 0.5f, 0.4f, 0.3f, 0.25f, 0.2f, 0.15f, 0.1f, 0.1f };
    static constexpr float tailFrac = 0.45f;
    static constexpr float repDip = 0.5f, repRise = 2.0f;

    Settings st;
    double fps;
    float gain = 1.f, thr = 0.f, thrLow = 0.f, relF = 0.f;
    int maxPoly = 4, gapFrames = 5, minFrames = 5, attackFrames = 12, loBin = 0, hiBin = kNumBins - 1;
    int frame = 0;
    std::array<char, kNumBins> prevSel {};
    std::array<Run, kNumBins> runs {};
    std::vector<NoteEvent> finished;
};

inline std::vector<NoteEvent> extractNotes (const Spectrogram& sp, const Settings& st)
{
    NoteExtractor ex (st, sp.fps());
    for (int f = 0; f < sp.numFrames; ++f) ex.push (&sp.mag[(size_t) f * kNumBins]);
    return ex.snapshot();
}

// ---------------------------------------------------------------- 2b) segunda passada (offline)
// Roda depois de parar a gravação, enxergando o trecho inteiro:
//  1) junta fragmentos do mesmo semitom quando o áudio mostra que a nota não parou (sem novo ataque);
//  2) absorve "gaguejos" de vibrato nos semitons vizinhos;
//  3) verificação por síntese: remove notas explicadas só como harmônicos sincronizados de outra;
//  4) busca candidatas no resíduo (passada mais sensível) e as inclui com confiança menor.
inline void refineNotes (const Spectrogram& sp, std::vector<NoteEvent>& notes, const Settings& st)
{
    if (sp.numFrames <= 0 || notes.empty()) return;
    const double fps = sp.fps();
    const float gain = std::pow (10.f, st.gainDb / 20.f);

    // 1) fragmentos do mesmo semitom, com energia contínua entre eles e sem novo ataque
    std::sort (notes.begin(), notes.end(), [] (const NoteEvent& l, const NoteEvent& r)
               { return l.pitch != r.pitch ? l.pitch < r.pitch : l.startSec < r.startSec; });
    std::vector<NoteEvent> merged;
    for (auto& n : notes)
    {
        if (! merged.empty() && merged.back().pitch == n.pitch)
        {
            NoteEvent& c = merged.back();
            const double gap = n.startSec - (c.startSec + c.lengthSec);
            if (gap >= 0.0 && gap <= 0.15)
            {
                const int bin = n.pitch - kLowNote;
                const int f0 = std::clamp ((int) std::lround ((c.startSec + c.lengthSec) * fps), 0, sp.numFrames - 1);
                const int f1 = std::clamp ((int) std::lround (n.startSec * fps), f0, sp.numFrames - 1);
                double mean = 0; for (int f = f0; f <= f1; ++f) mean += sp.at (f, bin) * gain;
                mean /= (f1 - f0 + 1);
                if (mean >= 0.3f * std::min (c.amp, n.amp) && n.amp < 1.8 * mean)
                {
                    c.lengthSec = n.startSec + n.lengthSec - c.startSec;
                    c.amp = std::max (c.amp, n.amp); c.velocity = std::max (c.velocity, n.velocity);
                    c.confidence = std::min (1.f, 0.5f * (c.confidence + n.confidence) + 0.05f);
                    continue;
                }
            }
        }
        merged.push_back (n);
    }
    notes = std::move (merged);

    // 2) vibrato: nota curta no semitom vizinho, colada numa nota maior, com amplitude parecida
    std::vector<char> drop (notes.size(), 0);
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const NoteEvent& sN = notes[i];
        if (sN.lengthSec >= 0.12) continue;
        for (size_t j = 0; j < notes.size(); ++j)
        {
            if (i == j || drop[j]) continue;
            NoteEvent& lN = notes[j];
            if (std::abs (lN.pitch - sN.pitch) != 1 || lN.lengthSec < 2.0 * sN.lengthSec || sN.amp < 0.5f * lN.amp) continue;
            const double sEnd = sN.startSec + sN.lengthSec, lEnd = lN.startSec + lN.lengthSec;
            const bool touches = sN.startSec <= lEnd + 0.05 && sEnd >= lN.startSec - 0.05;
            if (! touches) continue;
            const double ns = std::min (lN.startSec, sN.startSec), ne = std::max (lEnd, sEnd);
            lN.startSec = ns; lN.lengthSec = ne - ns;
            drop[i] = 1; break;
        }
    }
    { size_t w = 0; for (size_t i = 0; i < notes.size(); ++i) if (! drop[i]) notes[w++] = notes[i]; notes.resize (w); }

    // 4) candidatas do resíduo: passada mais sensível, só entram se o semitom está livre naquele trecho
    Settings relaxed = st;
    relaxed.relativeDb = st.relativeDb + 10.f;
    relaxed.maxPolyphony = std::min (8, st.maxPolyphony + 2);
    relaxed.thresholdDb = st.thresholdDb - 4.f;
    NoteExtractor ex (relaxed, fps);
    for (int f = 0; f < sp.numFrames; ++f) ex.push (&sp.mag[(size_t) f * kNumBins]);
    for (auto c : ex.snapshot())
    {
        double covered = 0.0;
        for (auto& n : notes)
            if (n.pitch == c.pitch)
                covered += std::max (0.0, std::min (n.startSec + n.lengthSec, c.startSec + c.lengthSec) - std::max (n.startSec, c.startSec));
        if (covered > 0.3 * c.lengthSec) continue;
        c.confidence *= 0.7f;
        notes.push_back (c);
    }

    // 3) verificação final por síntese: tira o que é só harmônico sincronizado de outra nota
    NoteExtractor::prune (notes);
    std::sort (notes.begin(), notes.end(), [] (const NoteEvent& l, const NoteEvent& r)
               { return l.startSec != r.startSec ? l.startSec < r.startSec : l.pitch < r.pitch; });
}

inline void filterByConfidence (std::vector<NoteEvent>& notes, float minConfidence)
{
    notes.erase (std::remove_if (notes.begin(), notes.end(), [minConfidence] (const NoteEvent& n) { return n.confidence < minConfidence; }), notes.end());
}

// ---------------------------------------------------------------- 2c) afinação global (cents)
// Mede o desvio médio dos picos em relação à grade de semitons (interpolação parabólica do log da magnitude).
inline double estimateTuningCents (const Spectrogram& sp)
{
    constexpr int K = kNumBins;
    std::vector<double> hist (25, 0.0);   // -50..+50 cents em passos de 4
    int count = 0;
    for (int f = 0; f < sp.numFrames; f += 2)
    {
        float frameMax = 0.f;
        for (int b = 0; b < K; ++b) frameMax = std::max (frameMax, sp.at (f, b));
        if (frameMax < 3e-3f) continue;
        for (int b = 1; b < K - 1; ++b)
        {
            const float m = sp.at (f, b), l = sp.at (f, b - 1), r = sp.at (f, b + 1);
            if (m < 0.25f * frameMax || m <= l || m < r || l <= 0.f || r <= 0.f) continue;
            const double ll = std::log (l), lm = std::log (m), lr = std::log (r);
            const double den = ll - 2 * lm + lr;
            if (den >= -1e-6) continue;
            const double delta = 0.5 * (ll - lr) / den;             // em semitons, ~[-0.5, 0.5]
            if (std::abs (delta) > 0.5) continue;
            const double cents = delta * 100.0 * kTuneScale;
            const int idx = std::clamp ((int) std::lround ((cents + 50.0) / 4.0), 0, 24);
            hist[(size_t) idx] += m; ++count;
        }
    }
    if (count < 150) return 0.0;
    int best = 12; double bv = -1;
    for (int i = 1; i < 24; ++i)
    {
        const double v = hist[(size_t) i - 1] + 2 * hist[(size_t) i] + hist[(size_t) i + 1];
        if (v > bv) { bv = v; best = i; }
    }
    return best * 4.0 - 50.0;
}

// ---------------------------------------------------------------- 3) BPM
inline double estimateBpm (const Spectrogram& sp)
{
    const int F = sp.numFrames;
    const double fps = sp.fps();
    if (F < (int) (3.0 * fps)) return 0.0;

    std::vector<float> env ((size_t) F, 0.f);
    for (int f = 1; f < F; ++f)
    {
        float s = 0.f;
        for (int b = 0; b < kNumBins; ++b)
        {
            const float d = std::log1p (100.f * sp.at (f, b)) - std::log1p (100.f * sp.at (f - 1, b));
            if (d > 0.f) s += d;
        }
        env[(size_t) f] = s;
    }
    // remove tendência local (média móvel de ~0.5 s)
    const int w = std::max (1, (int) (0.25 * fps));
    std::vector<float> e2 ((size_t) F, 0.f);
    for (int f = 0; f < F; ++f)
    {
        const int lo = std::max (0, f - w), hi = std::min (F - 1, f + w);
        double m = 0.0; for (int i = lo; i <= hi; ++i) m += env[(size_t) i];
        e2[(size_t) f] = std::max (0.f, env[(size_t) f] - (float) (m / (hi - lo + 1)));
    }

    const int maxLag = std::min (F - 2, (int) (4.5 * fps));
    std::vector<double> acf ((size_t) maxLag + 2, 0.0);
    for (int L = 1; L <= maxLag; ++L)
    {
        double s = 0.0;
        for (int i = 0; i + L < F; ++i) s += (double) e2[(size_t) i] * e2[(size_t) (i + L)];
        acf[(size_t) L] = s / (double) (F - L);
    }
    auto A = [&] (double lag) -> double
    {
        if (lag < 1.0 || lag >= maxLag) return 0.0;
        const int i = (int) lag; const double fr = lag - i;
        return acf[(size_t) i] * (1.0 - fr) + acf[(size_t) i + 1] * fr;
    };

    double bestBpm = 0.0, bestScore = -1.0;
    for (double bpm = 60.0; bpm <= 200.0; bpm += 0.1)
    {
        const double L = fps * 60.0 / bpm;
        const double lg = std::log2 (bpm / 125.0) / 0.7;
        const double prior = std::exp (-0.5 * lg * lg);
        const double sc = (A (L) + 0.5 * A (2 * L) + 0.33 * A (3 * L) + 0.25 * A (4 * L)) * prior;
        if (sc > bestScore) { bestScore = sc; bestBpm = bpm; }
    }
    return std::round (bestBpm * 10.0) / 10.0;
}

// ---------------------------------------------------------------- 4) tom
inline std::string detectKey (const std::vector<NoteEvent>& notes)
{
    if (notes.empty()) return "-";
    static const char* names[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    static const double maj[12] = { 6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88 };
    static const double mnr[12] = { 6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17 };

    double chroma[12] = {};
    for (auto& n : notes) chroma[n.pitch % 12] += n.lengthSec * n.velocity;

    auto corr = [&] (const double* prof, int tonic)
    {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += chroma[i]; my += prof[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double x = chroma[i] - mx, y = prof[(i - tonic + 12) % 12] - my;
            sxy += x * y; sxx += x * x; syy += y * y;
        }
        return sxy / (std::sqrt (sxx * syy) + 1e-12);
    };

    double best = -2; int bt = 0; bool minor = false;
    for (int t = 0; t < 12; ++t)
    {
        const double cM = corr (maj, t), cm = corr (mnr, t);
        if (cM > best) { best = cM; bt = t; minor = false; }
        if (cm > best) { best = cm; bt = t; minor = true; }
    }
    return std::string (names[bt]) + (minor ? " minor" : " major");
}
} // namespace mg
