#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
class LiveWorker : public juce::Thread
{
public:
    explicit LiveWorker (MelodyGrabberProcessor& p) : juce::Thread ("MelodyGrabber live"), proc (p) {}
    void run() override
    {
        while (! threadShouldExit())
        {
            if (proc.isRecording()) proc.liveStep();
            wait (30);
        }
    }
private:
    MelodyGrabberProcessor& proc;
};
}

juce::AudioProcessorValueTreeState::ParameterLayout MelodyGrabberProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Gain",
           NormalisableRange<float> (-24.f, 36.f, 0.1f), 0.f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "range", 1 }, "Range (limiar)",
           NormalisableRange<float> (-80.f, -20.f, 0.5f), -45.f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "minlen", 1 }, "Nota minima (ms)",
           NormalisableRange<float> (20.f, 400.f, 1.f), 60.f));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "poly", 1 }, "Polifonia", 1, 8, 6));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "precision", 1 }, "Precisao",
           NormalisableRange<float> (0.f, 100.f, 1.f), 65.f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Modo",
           StringArray { "Auto", "Melodia", "Baixo", "Acordes" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "hostbpm", 1 }, "BPM do host no MIDI", false));
    return l;
}

MelodyGrabberProcessor::MelodyGrabberProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    worker = std::make_unique<LiveWorker> (*this);
    worker->startThread();
}

MelodyGrabberProcessor::~MelodyGrabberProcessor()
{
    recording = false;
    worker->stopThread (4000);
    pool.removeAllJobs (true, 10000);
}

bool MelodyGrabberProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != l.getMainInputChannelSet()) return false;
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::mono()
        || l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MelodyGrabberProcessor::prepareToPlay (double sr, int)
{
    sampleRateHz = sr;
    if (recording.load()) recording = false;
    const size_t want = (size_t) (sr * maxRecordSeconds);
    if (recBuf.size() != want) { recBuf.assign (want, 0.f); recPos = 0; }
    {
        const juce::ScopedLock sl (workerLock);
        if (builder == nullptr || builder->sampleRate != sr)
            builder = std::make_unique<mg::SpectrogramBuilder> (sr);
    }
}

mg::Settings MelodyGrabberProcessor::currentSettings() const
{
    mg::Settings s;
    s.gainDb       = apvts.getRawParameterValue ("gain")->load();
    s.thresholdDb  = apvts.getRawParameterValue ("range")->load();
    s.minLengthMs  = apvts.getRawParameterValue ("minlen")->load();
    s.maxPolyphony = (int) std::lround (apvts.getRawParameterValue ("poly")->load());
    switch ((int) std::lround (apvts.getRawParameterValue ("mode")->load()))
    {
        case 1: s.loPitch = 48; s.hiPitch = 96; s.maxPolyphony = std::min (s.maxPolyphony, 2); break;   // Melodia
        case 2: s.loPitch = 24; s.hiPitch = 60; s.maxPolyphony = 1; break;                             // Baixo
        case 3: s.loPitch = 36; s.hiPitch = 96; s.maxPolyphony = std::max (s.maxPolyphony, 4); break;  // Acordes
        default: break;
    }
    return s;
}

float MelodyGrabberProcessor::minConfidence() const
{
    return apvts.getRawParameterValue ("precision")->load() / 100.f * 0.8f;
}

// ---------------------------------------------------------------- piano EP (FM)
void MelodyGrabberProcessor::triggerVoice (const mg::NoteEvent& n)
{
    EPVoice* v = nullptr;
    for (auto& c : voices) if (! c.active) { v = &c; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& c : voices) if (c.age > v->age) v = &c;   // rouba a mais antiga
    }
    *v = EPVoice();
    v->active = true;
    v->pitch = n.pitch;
    v->vel = juce::jlimit (0.05f, 1.f, (float) n.velocity / 127.f);
    v->freq = 440.0 * std::pow (2.0, (n.pitch - 69) / 12.0);
    v->offSample = (long long) ((n.startSec + n.lengthSec) * sampleRateHz);
}

float MelodyGrabberProcessor::renderVoice (EPVoice& v) const
{
    const double sr = sampleRateHz;
    const double twoPi = juce::MathConstants<double>::twoPi;
    const double t = (double) v.age / sr;

    const double tau = juce::jlimit (0.5, 5.0, 2.4 * std::pow (2.0, -(v.pitch - 60) / 24.0));
    const double atk = std::min (1.0, t / 0.004);
    const double dec = std::exp (-t / tau);
    const double idx = (0.5 + 2.0 * v.vel) * std::exp (-t / 0.30) + 0.18 * v.vel;   // brilho do "tine"

    const double mod = std::sin (v.phm);
    double out = std::sin (v.ph + idx * mod);
    v.ph  += twoPi * v.freq / sr;
    v.phm += twoPi * v.freq / sr;
    if (v.ph > twoPi) v.ph -= twoPi;
    if (v.phm > twoPi) v.phm -= twoPi;

    if (v.freq * 14.0 < sr * 0.45)       // "sino" do Rhodes: parcial 14x que some rápido
    {
        out += 0.16 * v.vel * std::exp (-t / 0.05) * std::sin (v.phb);
        v.phb += twoPi * v.freq * 14.0 / sr;
        if (v.phb > twoPi) v.phb -= twoPi;
    }

    const double amp = 0.10 + 0.90 * std::pow ((double) v.vel, 1.4);
    double res = out * atk * dec * amp * v.rel;
    if (v.releasing)
    {
        v.rel *= (float) std::exp (-1.0 / (0.14 * sr));
        if (v.rel < 1e-3f) v.active = false;
    }
    ++v.age;
    return (float) res;
}

// ---------------------------------------------------------------- áudio
void MelodyGrabberProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = std::min (getTotalNumInputChannels(), buffer.getNumChannels());

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) hostBpm.store (*b);

    // medidor de nível de entrada
    float blockPeak = 0.f;
    for (int c = 0; c < inCh; ++c) blockPeak = std::max (blockPeak, buffer.getMagnitude (c, 0, n));
    inputPeak.store (std::max (blockPeak, inputPeak.load() * 0.94f));
    if (blockPeak >= 0.99f) clipped = true;

    // 1) gravação (o áudio passa sem alteração)
    if (recording.load() && inCh > 0)
    {
        recordPeak.store (std::max (recordPeak.load(), blockPeak));
        const int p = recPos.load();
        const int cap = (int) recBuf.size();
        const int num = std::min (n, cap - p);
        for (int i = 0; i < num; ++i)
        {
            float s = 0.f;
            for (int c = 0; c < inCh; ++c) s += buffer.getReadPointer (c)[i];
            recBuf[(size_t) (p + i)] = s / (float) inCh;
        }
        recPos.store (p + std::max (0, num));
        if (p + num >= cap) { recording = false; autoStop = true; }
    }

    // 2) pré-escuta com piano EP, somada à saída
    if (previewing.load())
    {
        const long long base = previewSample.load();
        {
            juce::ScopedTryLock sl (previewLock);
            if (sl.isLocked())
            {
                for (int i = 0; i < n; ++i)
                {
                    const long long s = base + i;
                    while (previewIdx < previewNotes.size()
                           && (long long) (previewNotes[previewIdx].startSec * sampleRateHz) <= s)
                        triggerVoice (previewNotes[previewIdx++]);

                    float mix = 0.f;
                    for (auto& v : voices)
                    {
                        if (! v.active) continue;
                        if (! v.releasing && s >= v.offSample) v.releasing = true;
                        mix += renderVoice (v);
                    }
                    mix = std::tanh (mix * 0.55f) * 0.8f;
                    for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.getWritePointer (c)[i] += mix;
                }
            }
        }
        previewSample.store (base + n);
        if (base + n > previewEnd) previewing = false;
    }
}

// ---------------------------------------------------------------- gravação ao vivo
void MelodyGrabberProcessor::startRecording()
{
    if (analyzing.load() || recBuf.empty()) return;
    previewing = false;
    {
        const juce::ScopedLock wl (workerLock);
        if (builder == nullptr) builder = std::make_unique<mg::SpectrogramBuilder> (sampleRateHz);
        live = mg::Spectrogram();
        live.sampleRate = sampleRateHz;
        live.hop = builder->hop();
        liveExtractor = std::make_unique<mg::NoteExtractor> (currentSettings(), live.fps());
        lastPublishedFrames = -1;
        analyzedSec = 0.0;
        {
            const juce::ScopedLock dl (dataLock);
            spectrogram.reset(); notes.clear(); notesAll.clear(); keyName = "-"; durationSec = 0.0;
        }
        detectedBpm = 0.0; tuningCents = 0.0;
        recordPeak = 0.f; clipped = false;
        recPos = 0;
        recording = true;
    }
    ++notesVersion;
    sendChangeMessage();
}

void MelodyGrabberProcessor::appendFrames (int upToFrame, int n)
{
    const int old = live.numFrames;
    if (upToFrame <= old || builder == nullptr) return;
    constexpr int K = mg::kNumBins;
    live.mag.resize ((size_t) upToFrame * K);
    for (int f = old; f < upToFrame; ++f)
    {
        float* row = &live.mag[(size_t) f * K];
        builder->computeFrame (recBuf.data(), n, f, row);
        if (liveExtractor != nullptr) liveExtractor->push (row);   // só os frames novos: custo constante por frame
    }
    live.numFrames = upToFrame;
}

void MelodyGrabberProcessor::storeNotes (std::vector<mg::NoteEvent> all)
{
    auto visible = all;
    mg::filterByConfidence (visible, minConfidence());
    const auto key = juce::String (mg::detectKey (visible));
    {
        const juce::ScopedLock dl (dataLock);
        notesAll = std::move (all);
        notes = std::move (visible);
        keyName = key;
    }
    ++notesVersion;
}

void MelodyGrabberProcessor::publishLiveNotes()
{
    storeNotes (liveExtractor->snapshot());
    const juce::ScopedLock dl (dataLock);
    durationSec = analyzedSec.load();
}

void MelodyGrabberProcessor::refilter()
{
    std::vector<mg::NoteEvent> all;
    { const juce::ScopedLock dl (dataLock); all = notesAll; }
    storeNotes (std::move (all));
}

void MelodyGrabberProcessor::liveStep()
{
    const juce::ScopedLock wl (workerLock);
    if (! recording.load() || builder == nullptr) return;

    // se o usuário mexeu nos parâmetros durante a gravação, refaz o extrator com os frames já calculados
    const auto st = currentSettings();
    if (liveExtractor == nullptr
        || st.gainDb != liveExtractor->settings().gainDb || st.thresholdDb != liveExtractor->settings().thresholdDb
        || st.minLengthMs != liveExtractor->settings().minLengthMs || st.maxPolyphony != liveExtractor->settings().maxPolyphony
        || st.loPitch != liveExtractor->settings().loPitch || st.hiPitch != liveExtractor->settings().hiPitch)
    {
        liveExtractor = std::make_unique<mg::NoteExtractor> (st, live.fps());
        for (int f = 0; f < live.numFrames; ++f) liveExtractor->push (&live.mag[(size_t) f * mg::kNumBins]);
        lastPublishedFrames = -1;
    }

    const int n = recPos.load();
    const int hop = builder->hop();
    const int half = builder->maxHalfWindow();
    const int ready = n > half ? (n - half - 1) / hop + 1 : 0;   // frames cuja janela já está toda gravada
    appendFrames (ready, n);
    analyzedSec = (double) live.numFrames * hop / sampleRateHz;

    if (live.numFrames != lastPublishedFrames)
    {
        lastPublishedFrames = live.numFrames;
        publishLiveNotes();
    }
}

void MelodyGrabberProcessor::stopRecording()
{
    if (! recording.exchange (false)) return;
    const int n = recPos.load();
    const double sr = sampleRateHz;
    if (n < (int) (sr * 0.5)) { resetAll(); return; }

    analyzing = true;
    pool.addJob ([this, n, sr]
    {
        {
            const juce::ScopedLock wl (workerLock);
            if (builder != nullptr)
            {
                appendFrames (n / builder->hop() + 1, n);   // frames finais (janela parcial)
                auto sp = std::make_shared<mg::Spectrogram> (live);
                const double cents = mg::estimateTuningCents (*sp);
                tuningCents = 0.0;
                if (std::abs (cents) >= 12.0)       // áudio desafinado (sample, A=432...): refaz a grade de semitons já corrigida
                {
                    sp = std::make_shared<mg::Spectrogram> (mg::computeSpectrogram (recBuf.data(), n, sr, nullptr, nullptr, cents));
                    tuningCents = cents;
                }
                const double bpm = mg::estimateBpm (*sp);
                {
                    const juce::ScopedLock dl (dataLock);
                    spectrogram = sp;
                    durationSec = (double) n / sr;
                }
                detectedBpm = bpm;
            }
        }
        reextract();
        analyzing = false;
        sendChangeMessage();
    });
    sendChangeMessage();
}

void MelodyGrabberProcessor::resetAll()
{
    recording = false; previewing = false;
    pool.removeAllJobs (true, 10000);
    analyzing = false;
    {
        const juce::ScopedLock wl (workerLock);
        live = mg::Spectrogram();
        liveExtractor.reset();
        const juce::ScopedLock dl (dataLock);
        spectrogram.reset(); notes.clear(); notesAll.clear(); keyName = "-"; durationSec = 0.0;
    }
    recPos = 0; detectedBpm = 0.0; tuningCents = 0.0; clipped = false; recordPeak = 0.f;
    analyzedSec = 0.0;
    ++notesVersion;
    sendChangeMessage();
}

void MelodyGrabberProcessor::reextract()
{
    std::shared_ptr<const mg::Spectrogram> sp;
    { const juce::ScopedLock sl (dataLock); sp = spectrogram; }
    if (sp == nullptr) return;

    const auto st = currentSettings();
    auto result = mg::extractNotes (*sp, st);
    mg::refineNotes (*sp, result, st);          // 2a passada: enxerga o trecho inteiro
    storeNotes (std::move (result));
}

void MelodyGrabberProcessor::requestReextract()
{
    reextractPending = true;
    if (reextractRunning.exchange (true)) return;
    pool.addJob ([this]
    {
        for (;;)
        {
            while (reextractPending.exchange (false)) reextract();
            reextractRunning = false;
            if (! reextractPending.load() || reextractRunning.exchange (true)) break;
        }
    });
}

void MelodyGrabberProcessor::setPreview (bool on)
{
    if (! on) { previewing = false; return; }
    auto list = getNotes();
    if (list.empty() || recording.load()) return;
    previewing = false;
    {
        const juce::ScopedLock sl (previewLock);
        previewNotes = std::move (list);
        previewIdx = 0;
        for (auto& v : voices) v = EPVoice();
        double end = 0.0;
        for (auto& n : previewNotes) end = std::max (end, n.startSec + n.lengthSec);
        previewEnd = (long long) ((end + 1.2) * sampleRateHz);
        previewSample = 0;
    }
    previewing = true;
}

// ---------------------------------------------------------------- acesso aos dados
std::vector<mg::NoteEvent> MelodyGrabberProcessor::getNotes() const
{
    const juce::ScopedLock sl (dataLock);
    return notes;
}

juce::String MelodyGrabberProcessor::getKeyName() const
{
    const juce::ScopedLock sl (dataLock);
    return keyName;
}

double MelodyGrabberProcessor::getDurationSeconds() const
{
    const juce::ScopedLock sl (dataLock);
    return durationSec;
}

float MelodyGrabberProcessor::getInputPeakDb() const
{
    return 20.f * std::log10 (std::max (inputPeak.load(), 1e-5f));
}

float MelodyGrabberProcessor::getRecordPeakDb() const
{
    return 20.f * std::log10 (std::max (recordPeak.load(), 1e-5f));
}

juce::File MelodyGrabberProcessor::exportMidi()
{
    if (isBusy()) { reextractPending = false; reextract(); }   // garante que o MIDI reflete os controles atuais
    auto list = getNotes();
    if (list.empty()) return {};

    double bpm = detectedBpm.load();
    if (apvts.getRawParameterValue ("hostbpm")->load() > 0.5f && hostBpm.load() > 0.0) bpm = hostBpm.load();
    if (bpm <= 0.0) bpm = 120.0;

    const int ppq = 960;
    const double ticksPerSecond = bpm / 60.0 * 960.0;
    auto toTicks = [ticksPerSecond] (double sec) -> double { return std::round (sec * ticksPerSecond); };

    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / bpm)), 0.0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);
    for (auto& n : list)
    {
        const double t0 = toTicks (n.startSec);
        const double t1 = std::max (t0 + 1.0, toTicks (n.startSec + n.lengthSec));
        auto on = juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) n.velocity);
        auto off = juce::MidiMessage::noteOff (1, n.pitch);
        on.setTimeStamp (t0);
        off.setTimeStamp (t1);
        seq.addEvent (on);
        seq.addEvent (off);
    }
    seq.updateMatchedPairs();

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (seq);

    const auto key = getKeyName().replace (" ", "_").replace ("#", "s");
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getChildFile ("MelodyGrabber_" + juce::String (bpm, 1) + "bpm_" + key + ".mid");
    file.deleteFile();
    juce::FileOutputStream os (file);
    if (! os.openedOk()) return {};
    mf.writeTo (os);
    return file;
}

// ---------------------------------------------------------------- estado / editor
void MelodyGrabberProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void MelodyGrabberProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* MelodyGrabberProcessor::createEditor() { return new MelodyGrabberEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MelodyGrabberProcessor(); }
