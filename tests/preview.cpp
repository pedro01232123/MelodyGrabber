// Gera capturas do HUD (sem DAW): simula uma gravação ao vivo, a análise final e a pré-escuta.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <thread>
#include <chrono>

static void feed (MelodyGrabberProcessor& p, double& t, double secs, double sr)
{
    const int bs = 512;
    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;
    struct N { int p; double s, l; };
    static const std::vector<N> melody = { {72,0.0,0.5},{75,0.5,0.5},{79,1.0,0.5},{77,1.5,0.5},{75,2.0,1.0},{72,3.0,0.45},{74,3.5,0.5},{67,4.0,1.0},{60,0,2.0},{55,2,2.0},{63,4,2.0} };
    const double end = t + secs;
    while (t < end)
    {
        for (int i = 0; i < bs; ++i)
        {
            const double tt = t + i / sr; double v = 0;
            for (auto& n : melody)
            {
                if (tt < n.s || tt >= n.s + n.l) continue;
                const double f = 440.0 * std::pow (2.0, (n.p - 69) / 12.0);
                const double env = std::min (1.0, (tt - n.s) * 200.0) * std::min (1.0, (n.s + n.l - tt) * 100.0);
                for (int h = 1; h <= 5; ++h) v += 0.2 * env * std::sin (6.2831853 * f * h * tt) / h;
            }
            buf.setSample (0, i, (float) v); buf.setSample (1, i, (float) v);
        }
        p.processBlock (buf, midi);
        t += bs / sr;
        std::this_thread::sleep_for (std::chrono::milliseconds (11));
    }
}

static void snap (MelodyGrabberEditor& ed, const char* path)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (350);
    auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    juce::File f (path); f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;
    std::fprintf(stderr,"A\n");
    MelodyGrabberProcessor proc;
    std::fprintf(stderr,"B\n");
    proc.prepareToPlay (sr, 512);
    std::fprintf(stderr,"C\n");
    std::unique_ptr<MelodyGrabberEditor> ed (static_cast<MelodyGrabberEditor*> (proc.createEditor()));
    std::fprintf(stderr,"D\n");
    ed->setVisible (false);
    snap (*ed, "/tmp/prev_idle.png");

    std::fprintf(stderr,"E\n");
    double t = 0.0;
    proc.startRecording();
    feed (proc, t, 3.6, sr);
    snap (*ed, "/tmp/prev_recording.png");
    feed (proc, t, 2.6, sr);
    proc.stopRecording();
    for (int i = 0; i < 100 && proc.isAnalyzing(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (50));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    std::printf ("notas=%zu bpm=%.1f tom=%s\n", proc.getNotes().size(), proc.getDetectedBpm(), proc.getKeyName().toRawUTF8());
    for (auto& n : proc.getNotes()) std::printf ("  p%d  %.2f  len %.2f  v%d\n", n.pitch, n.startSec, n.lengthSec, n.velocity);
    snap (*ed, "/tmp/prev_done.png");

    // pré-escuta: renderiza o piano EP e confere o nível
    proc.setPreview (true);
    float peak = 0.f; bool bad = false;
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
    for (int blk = 0; blk < 600; ++blk)
    {
        b.clear(); proc.processBlock (b, m);
        peak = std::max (peak, b.getMagnitude (0, 512));
        for (int i = 0; i < 512; ++i) if (! std::isfinite (b.getSample (0, i))) bad = true;
        if (blk == 200) snap (*ed, "/tmp/prev_play.png");
    }
    std::printf ("preview peak=%.3f nan=%d\n", peak, (int) bad);
    ed.reset();
    return 0;
}
