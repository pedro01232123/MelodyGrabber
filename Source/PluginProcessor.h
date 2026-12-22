#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include "Analyzer.h"

class MelodyGrabberProcessor : public juce::AudioProcessor,
                               public juce::ChangeBroadcaster
{
public:
    MelodyGrabberProcessor();
    ~MelodyGrabberProcessor() override;

    // --- AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MelodyGrabber"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- gravação / análise ao vivo
    void startRecording();
    void stopRecording();
    bool isRecording() const { return recording.load(); }
    bool isAnalyzing() const { return analyzing.load(); }
    double getRecordedSeconds() const { return sampleRateHz > 0 ? recPos.load() / sampleRateHz : 0.0; }
    bool consumeAutoStop() { return autoStop.exchange (false); }
    void resetAll();
    void reextract();                         // refaz as notas (síncrono; usado ao finalizar a análise)
    void requestReextract();                  // pede para refazer em segundo plano (não trava a interface)
    void refilter();                          // só reaplica o filtro de confiança ("Precisão")
    void liveStep();                          // chamado pela thread de análise ao vivo

    // --- pré-escuta (piano EP)
    void setPreview (bool on);
    bool isPreviewing() const { return previewing.load(); }
    double getPreviewPosition() const { return sampleRateHz > 0 ? (double) previewSample.load() / sampleRateHz : 0.0; }

    // --- dados para a interface
    std::vector<mg::NoteEvent> getNotes() const;
    int getNotesVersion() const { return notesVersion.load(); }
    double getDetectedBpm() const { return detectedBpm.load(); }
    double getTuningCents() const { return tuningCents.load(); }
    bool isBusy() const { return reextractRunning.load() || reextractPending.load(); }
    juce::String getKeyName() const;
    double getDurationSeconds() const;
    double getAnalyzedSeconds() const { return analyzedSec.load(); }          // até onde a análise ao vivo já chegou
    float getInputPeakDb() const;
    bool hasClipped() const { return clipped.load(); }
    float getRecordPeakDb() const;
    juce::File exportMidi();                  // grava um .mid temporário e devolve o arquivo

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    mg::Settings currentSettings() const;
    void appendFrames (int upToFrame, int n);
    void publishLiveNotes();
    void storeNotes (std::vector<mg::NoteEvent> all);
    float minConfidence() const;

    static constexpr int maxRecordSeconds = 180;
    double sampleRateHz = 44100.0;
    std::vector<float> recBuf;
    std::atomic<int> recPos { 0 };
    std::atomic<bool> recording { false }, analyzing { false }, autoStop { false }, clipped { false };
    std::atomic<float> inputPeak { 0.f }, recordPeak { 0.f };
    std::atomic<double> hostBpm { 0.0 }, detectedBpm { 0.0 }, tuningCents { 0.0 };
    std::atomic<bool> reextractPending { false }, reextractRunning { false };
    std::atomic<int> notesVersion { 0 };
    std::atomic<double> analyzedSec { 0.0 };

    // análise incremental
    juce::CriticalSection workerLock;
    std::unique_ptr<mg::SpectrogramBuilder> builder;
    mg::Spectrogram live;
    std::unique_ptr<mg::NoteExtractor> liveExtractor;   // análise em fluxo (só processa frames novos)
    int lastPublishedFrames = -1;

    mutable juce::CriticalSection dataLock;
    std::shared_ptr<const mg::Spectrogram> spectrogram;
    std::vector<mg::NoteEvent> notes;       // visíveis (já filtradas pela "Precisão")
    std::vector<mg::NoteEvent> notesAll;    // todas, com nota de confiança
    juce::String keyName { "-" };
    double durationSec = 0.0;

    // --- sintetizador de Electric Piano (FM) para a pré-escuta
    struct EPVoice
    {
        bool active = false, releasing = false;
        int pitch = 60;
        float vel = 0.7f, rel = 1.f;
        double ph = 0.0, phm = 0.0, phb = 0.0, freq = 440.0;
        long long age = 0, offSample = 0;
    };
    float renderVoice (EPVoice&) const;
    void triggerVoice (const mg::NoteEvent&);

    juce::CriticalSection previewLock;
    std::vector<mg::NoteEvent> previewNotes;
    size_t previewIdx = 0;
    long long previewEnd = 0;
    EPVoice voices[24];
    std::atomic<bool> previewing { false };
    std::atomic<long long> previewSample { 0 };

    std::unique_ptr<juce::Thread> worker;
    juce::ThreadPool pool { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MelodyGrabberProcessor)
};
