#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SwellLang.h"
#include <deque>

namespace
{
juce::File& libraryOverride() { static juce::File f; return f; }

// host song position at the newest block, written by the audio thread (two slots, no lock)
struct HostClock
{
    struct Slot { juce::int64 sample = 0; double seconds = 0; bool valid = false; };
    Slot slots[2];
    std::atomic<int> current { 0 };
    void write (const Slot& s) { const int next = 1 - current.load (std::memory_order_relaxed); slots[next] = s; current.store (next, std::memory_order_release); }
    Slot read() const { return slots[current.load (std::memory_order_acquire)]; }
};
}

// ───────────────────────── analysis thread ─────────────────────────
class SwellVocalCheckProcessor::AnalysisThread final : public juce::Thread
{
public:
    explicit AnalysisThread (SwellVocalCheckProcessor& p) : juce::Thread ("Swell Vocal Check analysis"), owner (p) {}
    ~AnalysisThread() override { stopThread (2000); }

    void prepare (double sr)
    {
        engine.prepare (sr); judge.reset();
        events.clear(); levels.clear(); lastDropped = owner.dropped.load(); lastPublishedSamples = 0;
    }
    void setRanges (const std::array<vc::Range, vc::numMetrics>& r)
    {
        std::lock_guard<std::mutex> l (rangesLock);
        pendingRanges = r; hasPending = true;
    }
    std::atomic<bool> resetRequest { false };
    HostClock clock;

    void run() override
    {
        constexpr int chunk = 4096;
        juce::AudioBuffer<float> local (2, chunk);
        double lastPublish = juce::Time::getMillisecondCounterHiRes();
        bool wasPlaying = false;
        while (! threadShouldExit())
        {
            bool did = false;
            for (int guard = 0; guard < 64; ++guard)
            {
                const int ready = owner.fifo.getNumReady();
                if (ready <= 0) break;
                const int n = std::min (ready, chunk);
                const int nch = owner.fifoChannels.load();
                int s1, z1, s2, z2;
                owner.fifo.prepareToRead (n, s1, z1, s2, z2);
                for (int c = 0; c < nch; ++c)
                {
                    if (z1 > 0) local.copyFrom (c, 0, owner.fifoBuf, c, s1, z1);
                    if (z2 > 0) local.copyFrom (c, z1, owner.fifoBuf, c, s2, z2);
                }
                owner.fifo.finishedRead (z1 + z2);
                const auto d = owner.dropped.load();
                if (d != lastDropped) { engine.discontinuity(); lastDropped = d; }
                engine.process (local.getArrayOfReadPointers(), nch, z1 + z2);
                did = true;
            }

            const bool pl = owner.playing.load();
            if ((pl && ! wasPlaying) || resetRequest.exchange (false)) { engine.resetLive(); judge.reset(); }
            wasPlaying = pl;
            {
                std::lock_guard<std::mutex> l (rangesLock);
                if (hasPending) { judge.setRanges (pendingRanges); hasPending = false; }
            }

            const double now = juce::Time::getMillisecondCounterHiRes();
            if (now - lastPublish >= 50.0)
            {
                // hysteresis runs on audio time, so it behaves the same whatever the host's block pacing
                const auto done = engine.getSamplesProcessed();
                publish ((double) (done - lastPublishedSamples) / engine.getSampleRate());
                lastPublishedSamples = done;
                lastPublish = now;
            }
            if (! did) wait (8);
        }
    }

private:
    void publish (double dt)
    {
        const auto snap = engine.snapshot();
        const auto verdict = judge.update (snap, dt);
        const double sr = engine.getSampleRate();
        const auto hc = clock.read();
        for (auto& e : engine.takeEvents())
        {
            if (hc.valid) e.hostSeconds = hc.seconds - (double) (hc.sample - e.sample) / sr;
            events.push_back ({ e, (double) e.sample / sr });
        }
        const double t = snap.engineSeconds;
        while (! events.empty() && events.front().t < t - 30.0) events.pop_front();
        engine.takeLevels (levels);
        const size_t maxLevels = (size_t) (20.0 * sr / engine.getHop());
        if (levels.size() > maxLevels) levels.erase (levels.begin(), levels.begin() + (long) (levels.size() - maxLevels));

        std::lock_guard<std::mutex> l (owner.uiLock);
        owner.published.snap = snap;
        owner.published.verdict = verdict;
        owner.published.events.assign (events.begin(), events.end());
        owner.published.levels = levels;
        owner.published.levelHopSec = engine.getHop() / sr;
        owner.published.now = (double) engine.getSamplesProcessed() / sr;
        owner.published.dropped = owner.dropped.load();
    }

    SwellVocalCheckProcessor& owner;
    vc::VocalEngine engine;
    vc::Judge judge;
    std::mutex rangesLock;
    std::array<vc::Range, vc::numMetrics> pendingRanges {};
    bool hasPending = false;
    std::deque<TimedEvent> events;
    std::vector<float> levels;
    juce::int64 lastDropped = 0, lastPublishedSamples = 0;
};

// ───────────────────────── import job ─────────────────────────
class SwellVocalCheckProcessor::ImportJob final : public juce::ThreadPoolJob
{
public:
    ImportJob (SwellVocalCheckProcessor& p, juce::String panel, juce::String source, juce::File f)
        : juce::ThreadPoolJob ("import"), owner (&p), panelId (std::move (panel)), sourceId (std::move (source)), file (std::move (f)) {}

    JobStatus runJob() override
    {
        juce::String error;
        int lastStep = -1;
        auto summary = vc::analyseFile (file, [this, &lastStep] (float p)
        {
            const int step = (int) (p * 20);
            if (step != lastStep)
            {
                lastStep = step;
                juce::MessageManager::callAsync ([w = owner, pid = panelId, sid = sourceId, p]
                                                 { if (auto* o = w.get()) o->importProgress (pid, sid, p); });
            }
            return ! shouldExit();
        }, error);
        if (shouldExit()) return jobHasFinished;
        juce::MessageManager::callAsync ([w = owner, pid = panelId, sid = sourceId, summary, error]
                                         { if (auto* o = w.get()) o->importDone (pid, sid, summary, error); });
        return jobHasFinished;
    }

private:
    juce::WeakReference<SwellVocalCheckProcessor> owner;
    juce::String panelId, sourceId;
    juce::File file;
};

// ───────────────────────── processor ─────────────────────────
SwellVocalCheckProcessor::SwellVocalCheckProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    library.load (getLibraryFile());
    analysis = std::make_unique<AnalysisThread> (*this);
    analysis->prepare (48000.0);
    rangesChanged();
    analysis->startThread (juce::Thread::Priority::low);
    startPendingAnalyses();
}

SwellVocalCheckProcessor::~SwellVocalCheckProcessor()
{
    importPool.removeAllJobs (true, 4000);
    analysis->stopThread (2000);
}

juce::File SwellVocalCheckProcessor::getLibraryFile()
{
    if (libraryOverride() != juce::File()) return libraryOverride();
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
        .getChildFile ("Application Support")
#endif
        .getChildFile ("Swell-audio").getChildFile ("Swell Vocal Check").getChildFile ("References.xml");
}
void SwellVocalCheckProcessor::setLibraryFileForTesting (const juce::File& f) { libraryOverride() = f; }

bool SwellVocalCheckProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void SwellVocalCheckProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    analysis->stopThread (2000);
    fifo.reset();
    fifoChannels = juce::jlimit (1, 2, getTotalNumInputChannels());
    sampleRateNow = sampleRate;
    doubleScratch.setSize (2, std::max (1, samplesPerBlock), false, true, false);
    analysis->prepare (sampleRate);
    rangesChanged();
    analysis->startThread (juce::Thread::Priority::low);
}

void SwellVocalCheckProcessor::releaseResources() {}

void SwellVocalCheckProcessor::pushAudio (const float* const* ch, int nch, int n)
{
    if (nch <= 0 || n <= 0) return;
    int s1, z1, s2, z2;
    fifo.prepareToWrite (n, s1, z1, s2, z2);
    if (z1 + z2 < n) { dropped.fetch_add (n, std::memory_order_relaxed); return; }
    const int fc = fifoChannels.load (std::memory_order_relaxed);
    for (int c = 0; c < fc; ++c)
    {
        const float* src = ch[std::min (c, nch - 1)];
        if (z1 > 0) fifoBuf.copyFrom (c, s1, src, z1);
        if (z2 > 0) fifoBuf.copyFrom (c, s2, src + z1, z2);
    }
    fifo.finishedWrite (n);
    pushed.fetch_add (n, std::memory_order_relaxed);
}

void SwellVocalCheckProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (! licence->isUnlocked()) { buffer.clear(); return; }   // no valid licence: silence
    // the audio passes through untouched: nothing below writes to the buffer
    const int nIn = getTotalNumInputChannels(), n = buffer.getNumSamples();
    HostClock::Slot slot;
    bool isPlaying = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            isPlaying = pos->getIsPlaying();
            if (auto t = pos->getTimeInSeconds(); t.hasValue() && isPlaying) { slot.seconds = *t; slot.valid = true; }
        }
    slot.sample = pushed.load (std::memory_order_relaxed);
    analysis->clock.write (slot);
    playing.store (isPlaying, std::memory_order_relaxed);
    pushAudio (buffer.getArrayOfReadPointers(), std::min (nIn, buffer.getNumChannels()), n);
}

void SwellVocalCheckProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (! licence->isUnlocked()) { buffer.clear(); return; }   // no valid licence: silence
    const int nIn = std::min (getTotalNumInputChannels(), buffer.getNumChannels());
    HostClock::Slot slot;
    bool isPlaying = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            isPlaying = pos->getIsPlaying();
            if (auto t = pos->getTimeInSeconds(); t.hasValue() && isPlaying) { slot.seconds = *t; slot.valid = true; }
        }
    slot.sample = pushed.load (std::memory_order_relaxed);
    analysis->clock.write (slot);
    playing.store (isPlaying, std::memory_order_relaxed);
    const int cap = doubleScratch.getNumSamples();
    for (int pos = 0; pos < buffer.getNumSamples(); pos += cap)
    {
        const int n = std::min (cap, buffer.getNumSamples() - pos);
        for (int c = 0; c < std::min (nIn, 2); ++c)
        {
            const double* src = buffer.getReadPointer (c, pos);
            float* dst = doubleScratch.getWritePointer (c);
            for (int i = 0; i < n; ++i) dst[i] = (float) src[i];
        }
        pushAudio (doubleScratch.getArrayOfReadPointers(), std::min (nIn, 2), n);
    }
}

void SwellVocalCheckProcessor::getUiData (UiData& d) const
{
    {
        std::lock_guard<std::mutex> l (uiLock);
        d = published;
    }
    if (auto* p = currentPanel()) { d.panelName = p->name; d.sources = p->usableCount(); d.period = p->period(); }
}

void SwellVocalCheckProcessor::resetMeasure() { analysis->resetRequest = true; }

// ───────────────────────── references ─────────────────────────
const vc::Panel* SwellVocalCheckProcessor::currentPanel() const
{
    for (auto& p : library.panels) if (p.id == selectedPanel) return &p;
    return library.panels.empty() ? nullptr : &library.panels.front();
}

void SwellVocalCheckProcessor::rangesChanged()
{
    std::array<vc::Range, vc::numMetrics> r {};
    if (auto* p = currentPanel())
        for (int m = 0; m < vc::numMetrics; ++m) r[(size_t) m] = p->range ((vc::Metric) m);
    analysis->setRanges (r);
}

void SwellVocalCheckProcessor::libraryChanged (bool save)
{
    if (save) library.save (getLibraryFile());
    rangesChanged();
    sendChangeMessage();
}

void SwellVocalCheckProcessor::selectPanel (const juce::String& id)
{
    if (library.find (id) == nullptr || id == selectedPanel) return;
    selectedPanel = id;
    libraryChanged (false);
}

void SwellVocalCheckProcessor::addFiles (const juce::Array<juce::File>& files)
{
    auto* p = library.find (selectedPanel);
    if (p == nullptr) return;
    bool any = false;
    for (auto& f : files)
    {
        if (! vc::isSupportedAudioFile (f) || ! f.existsAsFile()) continue;
        if (std::any_of (p->sources.begin(), p->sources.end(), [&] (const vc::Source& s) { return s.path == f.getFullPathName(); })) continue;
        vc::Source s;
        s.id = vc::newId(); s.path = f.getFullPathName(); s.name = f.getFileNameWithoutExtension();
        s.meta.genre = p->name.upToFirstOccurrenceOf (juce::String::fromUTF8 (" \xc2\xb7"), false, false);
        if (p->id == "mine") s.meta.genre = {};
        s.status = vc::Source::Status::pending;
        p->sources.push_back (s);
        any = true;
    }
    if (! any) return;
    startPendingAnalyses();
    libraryChanged (true);
}

void SwellVocalCheckProcessor::startPendingAnalyses()
{
    for (auto& p : library.panels)
        for (auto& s : p.sources)
            if (s.status == vc::Source::Status::pending)
            {
                if (s.fileMissing()) { s.status = vc::Source::Status::failed; s.error = juce::String::fromUTF8 ("Fichier introuvable"); continue; }
                s.status = vc::Source::Status::analysing; s.progress = 0;
                importPool.addJob (new ImportJob (*this, p.id, s.id, juce::File (s.path)), true);
            }
}

void SwellVocalCheckProcessor::importProgress (const juce::String& panelId, const juce::String& sourceId, float pr)
{
    if (auto* p = library.find (panelId))
        if (auto* s = p->find (sourceId))
            if (s->status == vc::Source::Status::analysing) { s->progress = pr; sendChangeMessage(); }
}

void SwellVocalCheckProcessor::importDone (const juce::String& panelId, const juce::String& sourceId, const vc::Summary& sum, const juce::String& error)
{
    auto* p = library.find (panelId);
    auto* s = p != nullptr ? p->find (sourceId) : nullptr;
    if (s == nullptr) return;
    s->summary = sum;
    s->progress = 1;
    if (sum.usable() && error.isEmpty()) { s->status = vc::Source::Status::ready; s->error = {}; }
    else { s->status = vc::Source::Status::failed; s->error = error.isNotEmpty() ? error : juce::String::fromUTF8 ("Mesure impossible"); }
    libraryChanged (true);
}

bool SwellVocalCheckProcessor::anyAnalysisRunning() const
{
    for (auto& p : library.panels)
        for (auto& s : p.sources)
            if (s.status == vc::Source::Status::analysing || s.status == vc::Source::Status::pending) return true;
    return false;
}

void SwellVocalCheckProcessor::removeSource (const juce::String& sourceId)
{
    auto* p = library.find (selectedPanel);
    if (p == nullptr) return;
    if (p->find (sourceId) == nullptr) return;
    library.removeSource (*p, sourceId);
    libraryChanged (true);
}

void SwellVocalCheckProcessor::updateMeta (const juce::String& sourceId, const vc::SourceMeta& m)
{
    auto* p = library.find (selectedPanel);
    if (p == nullptr) return;
    if (auto* s = p->find (sourceId)) { s->meta = m; libraryChanged (true); }
}

juce::String SwellVocalCheckProcessor::newPanel (const juce::String& name)
{
    vc::Panel p; p.id = vc::newId(); p.name = name.trim().isEmpty() ? swell::tr ("New panel", "Nouveau panel", "Nuevo panel") : name.trim();
    library.panels.push_back (p);
    selectedPanel = p.id;
    libraryChanged (true);
    return p.id;
}

void SwellVocalCheckProcessor::renamePanel (const juce::String& name)
{
    if (auto* p = library.find (selectedPanel); p != nullptr && name.trim().isNotEmpty()) { p->name = name.trim(); libraryChanged (true); }
}

void SwellVocalCheckProcessor::deletePanel()
{
    if (vc::Library::isDefaultPanel (selectedPanel)) return;   // the five default panels stay
    auto it = std::find_if (library.panels.begin(), library.panels.end(), [&] (const vc::Panel& p) { return p.id == selectedPanel; });
    if (it == library.panels.end()) return;
    library.panels.erase (it);
    selectedPanel = "mine";
    libraryChanged (true);
}

// ───────────────────────── state ─────────────────────────
void SwellVocalCheckProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree t ("SwellVocalCheck");
    t.setProperty ("version", 1, nullptr);
    t.setProperty ("panel", selectedPanel, nullptr);
    if (auto* p = currentPanel()) t.appendChild (vc::toTree (*p), nullptr);   // the session keeps its reference even without the library file
    if (auto xml = t.createXml()) copyXmlToBinary (*xml, dest);
}

void SwellVocalCheckProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto t = juce::ValueTree::fromXml (*xml);
    if (! t.hasType ("SwellVocalCheck")) return;
    const auto id = t["panel"].toString();
    if (auto saved = t.getChildWithName ("Panel"); saved.isValid())
    {
        auto p = vc::panelFromTree (saved);
        if (auto* existing = library.find (p.id))
        {
            // sources the library lost (other machine, deleted library) come back from the session
            for (auto& s : p.sources)
                if (! vc::Library::isFactorySource (s.id) && existing->find (s.id) == nullptr) existing->sources.push_back (s);
        }
        else if (p.id.isNotEmpty()) library.panels.push_back (p);
    }
    if (library.find (id) != nullptr) selectedPanel = id;
    startPendingAnalyses();
    libraryChanged (false);
}

juce::AudioProcessorEditor* SwellVocalCheckProcessor::createEditor() { return swell::LicenceGuard::attach (new SwellVocalCheckEditor (*this)); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SwellVocalCheckProcessor(); }
