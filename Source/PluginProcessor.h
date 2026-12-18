#pragma once
#include "Model.h"
#include "Engine.h"

class AfinadorProcessor : public AudioProcessor,
                          public ChangeBroadcaster,
                          private AsyncUpdater,
                          private AudioProcessorValueTreeState::Listener
{
public:
    enum State { Idle = 0, Waiting, Capturing, Finishing, Analysing, Ready };
    static constexpr int maxCaptureSeconds = 300;
    static constexpr int maxVoices = 8;

    AfinadorProcessor();
    ~AfinadorProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (AudioBuffer<float>&, MidiBuffer&) override;

    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const String getName() const override { return "Afinador de Voces"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}

    void getStateInformation (MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    AudioProcessorValueTreeState apvts;

    // Datos del proyecto. Solo se modifican desde el hilo de mensajes (con dataLock).
    CriticalSection dataLock;
    std::vector<Note>  notes;
    std::vector<Voice> voices;

    std::atomic<int>    state { Idle };
    std::atomic<int64>  hostPos { 0 };
    std::atomic<bool>   hostPlaying { false };
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<int>    hostNum { 4 };
    std::atomic<bool>   rendering { false };

    std::shared_ptr<const Capture>    getCapture() const { ScopedLock sl (dataLock); return capture; }
    std::shared_ptr<const PitchTrack> getTrack()   const { ScopedLock sl (dataLock); return track; }

    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    // --- acciones (hilo de mensajes)
    void startTransfer();
    void stopTransfer();
    void reanalyse();
    void autoTune();
    int  newId() { return nextId++; }
    bool splitAt (int noteId, int64 at);

    template <typename F> void edit (F&& f)
    {
        { ScopedLock sl (dataLock); f (notes); }
        requestRender();
    }
    template <typename F> void editVoices (F&& f)
    {
        { ScopedLock sl (dataLock); f (voices); }
        requestRender();
    }
    void addVoice (int semitones);
    void removeVoice (int index);

    void pushUndo();
    void undo();
    void redo();

    void requestRender();

    // --- escucha de referencia al editar una nota (tono sintético en el tono objetivo)
    void setAudition (float midi)  { if (pAudition->load() > 0.5f) auditionMidi = midi; }
    void stopAudition()            { auditionMidi = -1.f; }

    // --- trabajo en segundo plano (lo llama el hilo de trabajo)
    void runAnalysis();
    void runRender();
    void runRestore();

private:
    //==========================================================================
    class Worker : public Thread
    {
    public:
        explicit Worker (AfinadorProcessor& o) : Thread ("Afinador worker"), owner (o) {}
        void run() override;
        std::atomic<bool> analyseReq { false }, renderReq { false }, restoreReq { false };
        AfinadorProcessor& owner;
    };

    void handleAsyncUpdate() override;
    void parameterChanged (const String& id, float) override;
    void processMain (AudioBuffer<float>&);
    void mixAudition (AudioBuffer<float>&);
    void publishRender (std::shared_ptr<const Rendered>);
    Engine::Settings currentSettings() const;
    void clearRendered();
    void encodeFlac();

    struct Snapshot { std::vector<Note> notes; std::vector<Voice> voices; };
    std::vector<Snapshot> undoStack, redoStack;

    // captura en el hilo de audio
    HeapBlock<float> capL, capR;
    int64 capLen = 0;
    double captureSr = 44100.0;
    std::atomic<int64> capLast { -1 };

    std::shared_ptr<const Capture>    capture;
    std::shared_ptr<const PitchTrack> track;

    SpinLock renderLock;
    std::shared_ptr<const Rendered> currentRender;
    std::shared_ptr<const Rendered> audioRender;          // solo hilo de audio
    std::vector<std::shared_ptr<const Rendered>> graveyard;

    MemoryBlock flacBlock;                                // audio capturado codificado (para guardar)
    MemoryBlock pendingFlac;
    std::vector<Note> pendingNotes;
    double pendingSr = 44100.0;
    int64  pendingLength = 0;

    std::atomic<int> nextId { 1 };

    Worker worker { *this };

    std::atomic<float> *pVoice, *pHarm, *pOut, *pHarmOn, *pAuto, *pAudition;

    // solo hilo de audio
    int64 expectedPos = 0;
    bool  wasPlaying = false;
    float audGain = 0.f, audHz = 220.f;
    double audPhase = 0.0;
    std::atomic<float> auditionMidi { -1.f };

    JUCE_DECLARE_WEAK_REFERENCEABLE (AfinadorProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AfinadorProcessor)
};
