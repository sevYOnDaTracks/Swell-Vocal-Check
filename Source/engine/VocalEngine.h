// Swell Vocal Check — measurement engine.
// One engine type, used both on the live signal (analysis thread) and on imported reference files
// (background job), so a reference and your voice are always measured the same way.
// Never runs on the audio thread: the processor only copies samples into a FIFO.
#pragma once
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <deque>
#include <array>

namespace vc
{
// Tonal bands (Hz). Corps / Bas-médium / Médium / Présence / Air.
enum Band { body, lowMid, mid, presence, air, numBands };
inline const float bandLoHz[numBands] { 100.f, 250.f, 700.f, 2000.f, 6000.f };
inline const float bandHiHz[numBands] { 250.f, 700.f, 2000.f, 6000.f, 16000.f };

// Every metric the panels and the live view share.
enum Metric
{
    mBody, mLowMid, mMid, mPresence, mAir,   // band level relative to the mean of the five bands, dB (gain does not move it)
    mTilt,              // (présence + air) − (corps + bas-médium), dB
    mCrest,             // robust peak (95th pct of 21 ms peaks) − mean level of active frames, dB
    mSylVar,            // spread of syllable peak levels inside a phrase, dB (std dev)
    mDensity,           // share of active frames within 6 dB of the phrase maximum, %
    mPhraseSpread,      // spread of phrase levels, dB (std dev)
    mSibContrast,       // S high band vs neighbouring vowels' high band, dB
    mSibLevel,          // S high band vs neighbouring vowels' full level, dB
    mSibFreq,           // dominant frequency of the S, Hz (median)
    mSibRate,           // S per minute of active voice
    mGrain,             // waveform crest on voiced vowels (peak / RMS inside 21 ms), dB: lower = flatter tops = more grain (estimate)
    numMetrics
};

const char* metricKey (Metric);           // stable key for state / library files

struct Event
{
    enum Type { sibilant, peak, clip, isolatedPeak } type = sibilant;
    juce::int64 sample = 0;    // engine sample index (start of event)
    double hostSeconds = -1;   // host song position when known (filled by the caller), else -1
    float value = 0;           // S: contrast dB; peak: dBFS; clip: run count; isolated: dB above the phrase's usual peaks
    float freqHz = 0;          // S: dominant frequency actually measured
    float durationMs = 0;      // S: duration
    float extra = 0;           // S: level vs vowels dB; peak: true peak dBTP
};

struct Snapshot
{
    std::array<float, numMetrics> value {};
    std::array<bool, numMetrics> ready {};
    bool signalNow = false;      // voice present in the last ~100 ms
    bool paused = true;          // silence / breath only: conclusions suspended
    float peakHoldDb = -150;     // sample peak, original signal, held 3 s
    float truePeakHoldDb = -150; // 4× oversampled estimate, held 3 s
    float peakMaxDb = -150;      // since the last reset
    int clipRuns = 0;            // flat-top runs in the last 4 s of voice
    enum Clip { clipNone, clipUndetermined, clipLikely } clip = clipNone;
    double engineSeconds = 0;
    juce::int64 resets = 0;
};

// Whole-file result, one per reference source (each source then weighs the same in a panel).
struct Summary
{
    std::array<float, numMetrics> value {};
    std::array<bool, numMetrics> valid {};
    // spread inside the file: 10th / 90th percentile of the live indicators sampled every 2 s of voice
    std::array<float, numMetrics> spreadLo {}, spreadHi {};
    std::array<bool, numMetrics> spreadValid {};
    float peakDb = -150, truePeakDb = -150;
    int clipRuns = 0;
    Snapshot::Clip clip = Snapshot::clipNone;
    float durationSec = 0, voicedSec = 0;
    int phrases = 0, syllables = 0, sibilants = 0;
    bool usable() const { return voicedSec >= 3.0f && valid[mTilt]; }
};

class VocalEngine
{
public:
    VocalEngine();
    void prepare (double sampleRate);
    void resetLive();              // forget the live window (new pass, transport restart); keeps file totals
    void process (const float* const* channels, int numChannels, int numSamples);
    void discontinuity();          // samples were dropped: restart framing
    void flush();                  // end of a file: close the pending phrase and S

    Snapshot snapshot() const;     // live view (slow indicators + absolute levels)
    Summary summary() const;       // totals since prepare (for files)
    std::vector<Event> takeEvents();
    // level history for the timeline: one value per hop, dB re. full scale, NaN = no data
    void takeLevels (std::vector<float>& dest);
    double getSampleRate() const { return sr; }
    int getHop() const { return hop; }
    juce::int64 getSamplesProcessed() const { return totalSamples; }

private:
    struct Frame { float levelDb, peakDb; bool active, voiced; juce::int64 sample; };
    struct PhraseResult { float crest, sylVar, density, loudness, voicedSec; };

    void analyseFrame();
    bool analyseLong();   // pitch: true when voiced
    void endPhrase (bool forced);
    void sibilantFrame (bool isCandidate, float sibDb, float lowDb, float levelDb);
    void finishSibilant();
    float bandEnergy (const std::vector<float>& pw, float binHz, float lo, float hi) const;
    void scanRaw (const float* const* ch, int nch, int n);
    void updateClipVerdict();

    double sr = 48000;
    int fftOrder = 10, N = 1024, hop = 512, longOrder = 13, NL = 8192, NLwin = 4096;
    std::unique_ptr<juce::dsp::FFT> fft, fftLong;
    std::vector<float> window, windowLong, windowAcf, ring, work, workLong, power, powerLong;
    int ringPos = 0, sinceHop = 0, filled = 0;
    juce::int64 totalSamples = 0, frameCount = 0;

    // gating
    float phrasePeakDb = -150;           // running loudness peak, falls 3 dB/s
    int quietFrames = 1000;
    bool inPhrase = false;
    std::vector<Frame> phraseFrames;

    // colour: live (decaying) and total accumulators of per-frame band shares
    std::array<double, numBands> colLive {}, colTotal {};
    double colLiveW = 0, colTotalW = 0, grainLive = 0, grainLiveW = 0, grainTotal = 0, grainTotalW = 0;
    double voicedTotalSec = 0;
    int spreadSamples = 0;
    std::array<std::vector<float>, numMetrics> spread;
    juce::int64 clipLikelyAt = -1;

    // dynamics
    std::deque<PhraseResult> recentPhrases;     // live: last 8
    std::vector<PhraseResult> allPhrases;       // totals

    // sibilance
    bool sInEvent = false; int sFrames = 0; juce::int64 sStart = 0; float sMaxDb = -150, sVowelSibRef = -150, sVowelLevelRef = -150;
    std::vector<float> sSpectrum;               // summed power 4–12 kHz over the event
    float vowelSibDb = -150, vowelLevelDb = -150;   // running references from recent vowels
    std::deque<float> recentContrast, recentLevel, recentFreq;
    std::vector<float> allContrast, allLevel, allFreq;
    double activeLiveSec = 0, activeTotalSec = 0; int sLiveCount = 0;

    // absolute levels & clipping, on the raw signal
    struct ClipRun { float levelDb; juce::int64 sample; };
    std::array<float, 2> prevAbs {}; std::array<int, 2> runLen {};
    std::deque<ClipRun> clipRuns;               // last 4 s
    std::vector<float> tpHistory[2];
    std::vector<float> tpTaps;
    float peakHold = 0, tpHold = 0, peakMax = 0, tpMax = 0, peakTotal = 0, tpTotal = 0;
    juce::int64 peakHoldAt = 0, tpHoldAt = 0, lastPeakEvent = -1000000;
    int clipTotalRuns = 0; Snapshot::Clip clipVerdict = Snapshot::clipNone, clipTotalVerdict = Snapshot::clipNone;
    std::vector<float> clipLevelsTotal;

    std::vector<Event> events;
    std::vector<float> levels;
    float lastBlockPeak = 0;
    bool signalNow = false;
    juce::int64 resets = 0;
};

// Median / percentile helpers (copy, no side effects)
float median (std::vector<float> v);
float percentile (std::vector<float> v, float p);
float stddev (const std::vector<float>& v);
}
