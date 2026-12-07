// Swell Vocal Check — processor.
// Audio thread: leaves the audio untouched and copies it into a lock-free FIFO (nothing else).
// Analysis thread: runs the measurement engine and the panel comparison.
// Message thread: library of references, imports (analysed on a background pool), state.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "engine/Judge.h"
#include "Licence/SwellLicence.h"
#include <atomic>
#include <mutex>

class SwellVocalCheckProcessor final : public juce::AudioProcessor, public juce::ChangeBroadcaster
{
public:
    SwellVocalCheckProcessor();
    ~SwellVocalCheckProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Swell Vocal Check"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ── live data for the UI (copied under a short lock, never touched by the audio thread)
    struct TimedEvent { vc::Event e; double t = 0; };   // t = engine seconds
    struct UiData
    {
        vc::Snapshot snap;
        vc::Verdict verdict;
        std::vector<TimedEvent> events;   // last 30 s
        std::vector<float> levels;        // one per hop, oldest first, last ~20 s
        double levelHopSec = 0.0107;
        double now = 0;                   // engine seconds at the newest level
        juce::int64 dropped = 0;
        juce::String panelName, period;
        int sources = 0;
    };
    void getUiData (UiData&) const;
    void resetMeasure();                  // start a fresh live window

    // ── references (message thread)
    const vc::Library& getLibrary() const { return library; }
    const vc::Panel* currentPanel() const;
    juce::String getSelectedPanelId() const { return selectedPanel; }
    void selectPanel (const juce::String& panelId);
    void addFiles (const juce::Array<juce::File>&);         // to the current panel, analysed in the background
    void removeSource (const juce::String& sourceId);
    void updateMeta (const juce::String& sourceId, const vc::SourceMeta&);
    juce::String newPanel (const juce::String& name);
    void renamePanel (const juce::String& name);
    void deletePanel();
    bool anyAnalysisRunning() const;

    static juce::File getLibraryFile();
    static void setLibraryFileForTesting (const juce::File&);

    int editorZoom = 0;                   // last zoom of this instance (not saved)

private:
    class AnalysisThread;
    class ImportJob;
    void pushAudio (const float* const* ch, int nch, int n);
    void rangesChanged();
    void libraryChanged (bool save);
    void startPendingAnalyses();
    void importProgress (const juce::String& panelId, const juce::String& sourceId, float p);
    void importDone (const juce::String& panelId, const juce::String& sourceId, const vc::Summary&, const juce::String& error);

    // FIFO audio → analysis
    static constexpr int fifoSize = 1 << 18;
    juce::AbstractFifo fifo { fifoSize };
    juce::AudioBuffer<float> fifoBuf { 2, fifoSize };
    std::atomic<int> fifoChannels { 2 };
    std::atomic<juce::int64> pushed { 0 }, dropped { 0 };
    std::atomic<bool> playing { false };
    std::atomic<double> sampleRateNow { 48000.0 };
    juce::AudioBuffer<float> doubleScratch;

    // Swell licence (key, trial or pass); without it the plugin outputs silence, like the rest of the range.
    juce::SharedResourcePointer<swell::Licence> licence;

    std::unique_ptr<AnalysisThread> analysis;
    mutable std::mutex uiLock;
    UiData published;

    vc::Library library;
    juce::String selectedPanel { "mine" };
    juce::ThreadPool importPool { juce::ThreadPoolOptions().withThreadName ("Swell Vocal Check import").withNumberOfThreads (1) };

    JUCE_DECLARE_WEAK_REFERENCEABLE (SwellVocalCheckProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwellVocalCheckProcessor)
};
