#include "VocalEngine.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <cstring>

namespace vc
{
namespace
{
constexpr float kFloorDb = -150.f;
inline float db10 (double p) { return (float) (10.0 * std::log10 (std::max (p, 1.0e-30))); }
inline float db20 (float a) { return 20.f * std::log10 (std::max (a, 1.0e-15f)); }
}

const char* metricKey (Metric m)
{
    static const char* keys[numMetrics] { "body", "lowMid", "mid", "presence", "air", "tilt", "crest", "sylVar", "density",
                                          "phraseSpread", "sibContrast", "sibLevel", "sibFreq", "sibRate", "grain" };
    return keys[(int) m];
}

float median (std::vector<float> v) { return percentile (std::move (v), 0.5f); }
float percentile (std::vector<float> v, float p)
{
    if (v.empty()) return 0.f;
    std::sort (v.begin(), v.end());
    const float pos = p * (float) (v.size() - 1);
    const size_t i = (size_t) pos;
    const float f = pos - (float) i;
    return i + 1 < v.size() ? v[i] * (1 - f) + v[i + 1] * f : v[i];
}
float stddev (const std::vector<float>& v)
{
    if (v.size() < 2) return 0.f;
    const double m = std::accumulate (v.begin(), v.end(), 0.0) / (double) v.size();
    double s = 0; for (float x : v) s += (x - m) * (x - m);
    return (float) std::sqrt (s / (double) (v.size() - 1));
}

VocalEngine::VocalEngine() { prepare (48000.0); }

void VocalEngine::prepare (double sampleRate)
{
    sr = sampleRate > 1000 ? sampleRate : 48000.0;
    fftOrder = sr <= 50000 ? 10 : (sr <= 100000 ? 11 : 12);
    N = 1 << fftOrder; hop = N / 2;
    longOrder = fftOrder + 3; NL = 1 << longOrder; NLwin = N * 4;
    fft = std::make_unique<juce::dsp::FFT> (fftOrder);
    fftLong = std::make_unique<juce::dsp::FFT> (longOrder);

    window.resize ((size_t) N); windowLong.resize ((size_t) NLwin);
    for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);
    for (int i = 0; i < NLwin; ++i) windowLong[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) NLwin);
    ring.assign ((size_t) NLwin, 0.f);
    work.assign ((size_t) N * 2, 0.f); workLong.assign ((size_t) NL * 2, 0.f);
    power.assign ((size_t) N / 2 + 1, 0.f); powerLong.assign ((size_t) NL / 2 + 1, 0.f);

    // autocorrelation of the long window, to unbias the pitch autocorrelation
    std::fill (workLong.begin(), workLong.end(), 0.f);
    for (int i = 0; i < NLwin; ++i) workLong[(size_t) i] = windowLong[(size_t) i];
    fftLong->performRealOnlyForwardTransform (workLong.data(), true);
    for (int k = 0; k <= NL / 2; ++k) { const float re = workLong[(size_t) (2 * k)], im = workLong[(size_t) (2 * k + 1)]; workLong[(size_t) (2 * k)] = re * re + im * im; workLong[(size_t) (2 * k + 1)] = 0; }
    fftLong->performRealOnlyInverseTransform (workLong.data());
    windowAcf.assign ((size_t) NLwin, 0.f);
    for (int i = 0; i < NLwin; ++i) windowAcf[(size_t) i] = workLong[(size_t) i] / std::max (workLong[0], 1.0e-20f);

    // true-peak estimate: 4× windowed-sinc interpolation, 16 taps per phase
    tpTaps.assign (3 * 16, 0.f);
    for (int p = 1; p <= 3; ++p)
        for (int j = -7; j <= 8; ++j)
        {
            const double t = (double) p / 4.0 - (double) j;
            const double s = std::abs (t) < 1e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * t) / (juce::MathConstants<double>::pi * t);
            const double w = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * t / 8.5);
            tpTaps[(size_t) ((p - 1) * 16 + (j + 7))] = (float) (s * w);
        }
    for (auto& h : tpHistory) h.assign (16, 0.f);

    ringPos = 0; sinceHop = 0; filled = 0; totalSamples = 0; frameCount = 0;
    phrasePeakDb = kFloorDb; quietFrames = 1000; inPhrase = false; phraseFrames.clear();
    colTotal.fill (0); colTotalW = 0; grainTotal = 0; grainTotalW = 0; voicedTotalSec = 0;
    spreadSamples = 0; for (auto& v : spread) v.clear();
    allPhrases.clear(); allContrast.clear(); allLevel.clear(); allFreq.clear(); activeTotalSec = 0;
    sInEvent = false; vowelSibDb = kFloorDb; vowelLevelDb = kFloorDb;
    prevAbs.fill (0); runLen.fill (0);
    peakTotal = tpTotal = 0; clipTotalRuns = 0; clipLevelsTotal.clear(); clipTotalVerdict = Snapshot::clipNone;
    events.clear(); levels.clear();
    resetLive();
}

void VocalEngine::resetLive()
{
    colLive.fill (0); colLiveW = 0; grainLive = 0; grainLiveW = 0;
    recentPhrases.clear(); recentContrast.clear(); recentLevel.clear(); recentFreq.clear();
    activeLiveSec = 0; sLiveCount = 0;
    clipRuns.clear(); clipVerdict = Snapshot::clipNone; clipLikelyAt = -1;
    peakHold = tpHold = peakMax = tpMax = 0;
    ++resets;
}

void VocalEngine::discontinuity()
{
    sinceHop = 0; filled = 0;
    std::fill (ring.begin(), ring.end(), 0.f);
    if (inPhrase) endPhrase (true);
    if (sInEvent) finishSibilant();
}

void VocalEngine::flush()
{
    if (sInEvent) finishSibilant();
    if (inPhrase) endPhrase (false);
}

// ───────────────────────── raw signal: peaks, true peak, flat tops ─────────────────────────
void VocalEngine::scanRaw (const float* const* ch, int nch, int n)
{
    const int channels = std::min (nch, 2);
    float blockPeak = 0, blockTp = 0;
    for (int c = 0; c < channels; ++c)
    {
        const float* x = ch[c];
        auto& hist = tpHistory[c];
        for (int i = 0; i < n; ++i)
        {
            const float a = std::abs (x[i]);
            blockPeak = std::max (blockPeak, a);

            // flat tops: identical consecutive magnitudes at a significant level
            if (a >= 0.05f && a == prevAbs[(size_t) c]) ++runLen[(size_t) c];
            else
            {
                const float lv = prevAbs[(size_t) c];
                const int len = runLen[(size_t) c] + 1;
                if (lv >= 0.05f && (len >= 3 || (len >= 2 && lv >= 0.9999f)))
                {
                    const float ldb = db20 (lv);
                    clipRuns.push_back ({ ldb, totalSamples + i });
                    clipLevelsTotal.push_back (ldb);
                    ++clipTotalRuns;
                }
                runLen[(size_t) c] = 0;
            }
            prevAbs[(size_t) c] = a;

            // 4× interpolation between hist[7] and hist[8]
            std::memmove (hist.data(), hist.data() + 1, 15 * sizeof (float));
            hist[15] = x[i];
            float tp = std::abs (hist[7]);
            for (int p = 0; p < 3; ++p)
            {
                const float* t = tpTaps.data() + p * 16;
                float s = 0; for (int j = 0; j < 16; ++j) s += hist[(size_t) j] * t[j];
                tp = std::max (tp, std::abs (s));
            }
            blockTp = std::max (blockTp, tp);
        }
    }
    const juce::int64 now = totalSamples + n;
    const auto hold = (juce::int64) (3.0 * sr);
    if (blockPeak >= peakHold || now - peakHoldAt > hold) { peakHold = blockPeak; peakHoldAt = now; }
    if (blockTp >= tpHold || now - tpHoldAt > hold) { tpHold = blockTp; tpHoldAt = now; }
    peakMax = std::max (peakMax, blockPeak); tpMax = std::max (tpMax, blockTp);
    peakTotal = std::max (peakTotal, blockPeak); tpTotal = std::max (tpTotal, blockTp);
    lastBlockPeak = blockPeak;

    if (blockPeak >= juce::Decibels::decibelsToGain (-1.0f) && totalSamples - lastPeakEvent > (juce::int64) (0.3 * sr))
    {
        Event e; e.type = Event::peak; e.sample = totalSamples; e.value = db20 (blockPeak); e.extra = db20 (blockTp);
        events.push_back (e); lastPeakEvent = totalSamples;
    }
    while (! clipRuns.empty() && now - clipRuns.front().sample > (juce::int64) (4.0 * sr)) clipRuns.pop_front();
    const size_t before = (size_t) clipVerdict;
    updateClipVerdict();
    if (clipVerdict == Snapshot::clipLikely && before != (size_t) Snapshot::clipLikely)
    {
        Event e; e.type = Event::clip; e.sample = totalSamples; e.value = (float) clipRuns.size(); e.extra = clipRuns.back().levelDb;
        events.push_back (e);
    }
}

namespace
{
// runs sharing one level at the top of the signal = a ceiling (clipper, overloaded converter)
Snapshot::Clip verdictFor (const std::vector<float>& levels, float peakDb, int minShared)
{
    if (levels.empty()) return Snapshot::clipNone;
    std::vector<int> buckets; buckets.reserve (levels.size());
    for (float l : levels) buckets.push_back ((int) std::lround (l * 50.f));
    std::sort (buckets.begin(), buckets.end());
    int best = 0, bestBucket = 0;
    for (size_t i = 0; i < buckets.size();)
    {
        size_t j = i; while (j < buckets.size() && buckets[j] == buckets[i]) ++j;
        if ((int) (j - i) > best || ((int) (j - i) == best && buckets[i] > bestBucket)) { best = (int) (j - i); bestBucket = buckets[i]; }
        i = j;
    }
    const float level = (float) bestBucket / 50.f;
    const bool atTop = level >= peakDb - 0.2f;
    const int ceiling = (int) std::count_if (levels.begin(), levels.end(), [] (float l) { return l >= -0.001f; });
    if ((best >= minShared && atTop) || ceiling >= minShared) return Snapshot::clipLikely;
    return Snapshot::clipUndetermined;
}
}

void VocalEngine::updateClipVerdict()
{
    std::vector<float> lv; lv.reserve (clipRuns.size());
    for (auto& r : clipRuns) lv.push_back (r.levelDb);
    clipVerdict = verdictFor (lv, db20 (peakHold), 4);
    // a ceiling seen recently stays reported for 8 s, so the advice does not vanish on the next quiet bar
    if (clipVerdict == Snapshot::clipLikely) clipLikelyAt = totalSamples;
    else if (clipLikelyAt >= 0 && totalSamples - clipLikelyAt < (juce::int64) (8.0 * sr)) clipVerdict = Snapshot::clipLikely;
}

// ───────────────────────── framing ─────────────────────────
void VocalEngine::process (const float* const* ch, int nch, int n)
{
    if (nch <= 0 || n <= 0) return;
    scanRaw (ch, nch, n);
    const int channels = std::min (nch, 2);
    const float g = 1.0f / (float) channels;
    for (int i = 0; i < n; ++i)
    {
        float m = 0; for (int c = 0; c < channels; ++c) m += ch[c][i];
        ring[(size_t) ringPos] = m * g;
        ringPos = (ringPos + 1) % NLwin;
        filled = std::min (filled + 1, NLwin);
        if (++sinceHop >= hop)
        {
            sinceHop = 0;
            totalSamples += i + 1; // frame time reference = this sample
            if (filled >= N) analyseFrame();
            totalSamples -= i + 1;
        }
    }
    totalSamples += n;
}

float VocalEngine::bandEnergy (const std::vector<float>& pw, float binHz, float lo, float hi) const
{
    hi = std::min (hi, (float) (0.45 * sr));
    const int a = std::max (1, (int) std::ceil (lo / binHz)), b = std::min ((int) pw.size() - 1, (int) std::floor (hi / binHz));
    double s = 0; for (int k = a; k <= b; ++k) s += pw[(size_t) k];
    return (float) s;
}

void VocalEngine::analyseFrame()
{
    const float hopSec = (float) hop / (float) sr;
    ++frameCount;

    // last N samples, oldest first
    double ms = 0, msHop = 0; float pk = 0;
    for (int i = 0; i < N; ++i)
    {
        const float x = ring[(size_t) ((ringPos - N + i + NLwin) % NLwin)];
        work[(size_t) i] = x * window[(size_t) i];
        ms += (double) x * x;
        if (i >= N - hop) { msHop += (double) x * x; pk = std::max (pk, std::abs (x)); }
    }
    std::fill (work.begin() + N, work.end(), 0.f);
    const float levelDb = db10 (ms / N);
    fft->performFrequencyOnlyForwardTransform (work.data(), true);
    for (int k = 0; k <= N / 2; ++k) power[(size_t) k] = work[(size_t) k] * work[(size_t) k];
    const float binHz = (float) sr / (float) N;

    phrasePeakDb = std::max (levelDb, phrasePeakDb - 3.0f * hopSec);
    const bool active = levelDb > -65.f && levelDb > phrasePeakDb - 30.f;

    std::array<float, numBands> e {};
    double total = 0;
    for (int b = 0; b < numBands; ++b) { e[(size_t) b] = bandEnergy (power, binHz, bandLoHz[b], bandHiHz[b]); total += e[(size_t) b]; }
    const float sib = bandEnergy (power, binHz, 4500.f, 11000.f), low = bandEnergy (power, binHz, 150.f, 3000.f);
    const float sibDb = db10 (sib), sibRatio = sibDb - db10 (low), totalDb = db10 (total);

    bool voiced = false;
    if (active && levelDb > phrasePeakDb - 25.f && sibRatio < 0.f) voiced = analyseLong();
    const bool vowel = active && voiced && levelDb > phrasePeakDb - 20.f && sibRatio < -6.f;

    if (vowel)
    {
        // colour: shape of the five band levels around their mean (a fader move shifts them all equally)
        std::array<float, numBands> d {};
        float mean = 0;
        for (int b = 0; b < numBands; ++b) { d[(size_t) b] = db10 (e[(size_t) b]); mean += d[(size_t) b] / (float) numBands; }
        const double a = std::exp (-hopSec / 4.0);
        for (int b = 0; b < numBands; ++b)
        {
            colLive[(size_t) b] = colLive[(size_t) b] * a + (d[(size_t) b] - mean);
            colTotal[(size_t) b] += d[(size_t) b] - mean;
        }
        colLiveW = colLiveW * a + 1.0; colTotalW += 1.0;
        voicedTotalSec += hopSec;
        // grain estimate: crest of the waveform inside the frame (saturation and clipping flatten the tops)
        double msN = 0; float pkN = 0;
        for (int i = 0; i < N; ++i) { const float x = ring[(size_t) ((ringPos - N + i + NLwin) % NLwin)]; msN += (double) x * x; pkN = std::max (pkN, std::abs (x)); }
        const float crestN = db20 (pkN) - db10 (msN / N);
        const double ag = std::exp (-hopSec / 4.0);
        grainLive = grainLive * ag + crestN; grainLiveW = grainLiveW * ag + 1.0;
        grainTotal += crestN; grainTotalW += 1.0;
        const float av = std::exp (-hopSec / 1.5f);
        vowelSibDb = vowelSibDb <= kFloorDb + 1 ? sibDb : 10.f * std::log10 (av * std::pow (10.f, vowelSibDb / 10.f) + (1 - av) * std::pow (10.f, sibDb / 10.f));
        vowelLevelDb = vowelLevelDb <= kFloorDb + 1 ? totalDb : 10.f * std::log10 (av * std::pow (10.f, vowelLevelDb / 10.f) + (1 - av) * std::pow (10.f, totalDb / 10.f));
    }

    // sibilants: bursts of high-band energy, clearly above the high band of the neighbouring vowels
    const bool haveVowelRef = vowelSibDb > kFloorDb + 1;
    const bool sCand = levelDb > phrasePeakDb - 45.f && levelDb > -75.f && haveVowelRef
                       && (sInEvent ? (sibRatio > -3.f && sibDb > vowelSibDb + 2.f) : (sibRatio > 0.f && sibDb > vowelSibDb + 3.f));
    sibilantFrame (sCand, sibDb, db10 (low), levelDb);

    // phrases
    const bool any = active || sCand;
    if (active) { activeLiveSec += hopSec; activeTotalSec += hopSec; }
    if (any)
    {
        quietFrames = 0;
        if (! inPhrase) { inPhrase = true; phraseFrames.clear(); }
        phraseFrames.push_back ({ levelDb, db20 (pk), active, voiced, totalSamples });
        if ((float) phraseFrames.size() * hopSec > 4.0f) endPhrase (true);
    }
    else
    {
        ++quietFrames;
        if (inPhrase)
        {
            phraseFrames.push_back ({ levelDb, db20 (pk), false, false, totalSamples });
            if ((float) quietFrames * hopSec > 0.27f) endPhrase (false);
        }
    }
    signalNow = vowel || sInEvent || (voiced && active);
    if (signalNow) quietFrames = std::min (quietFrames, 0);
    levels.push_back (active || sCand ? levelDb : std::max (levelDb, -90.f));
    (void) msHop;

    // spread inside the take: sample the live indicators every 2 s of voice
    if (vowel && (int) (voicedTotalSec / 2.0) > spreadSamples)
    {
        spreadSamples = (int) (voicedTotalSec / 2.0);
        const auto s = snapshot();
        for (int m = 0; m < numMetrics; ++m) if (s.ready[(size_t) m]) spread[(size_t) m].push_back (s.value[(size_t) m]);
    }
}

bool VocalEngine::analyseLong()
{
    std::fill (workLong.begin(), workLong.end(), 0.f);
    for (int i = 0; i < NLwin; ++i)
        workLong[(size_t) i] = ring[(size_t) ((ringPos + i) % NLwin)] * windowLong[(size_t) i];
    fftLong->performRealOnlyForwardTransform (workLong.data(), true);
    for (int k = 0; k <= NL / 2; ++k)
    {
        const float re = workLong[(size_t) (2 * k)], im = workLong[(size_t) (2 * k + 1)];
        powerLong[(size_t) k] = re * re + im * im;
        workLong[(size_t) (2 * k)] = powerLong[(size_t) k]; workLong[(size_t) (2 * k + 1)] = 0;
    }
    fftLong->performRealOnlyInverseTransform (workLong.data());
    const float r0 = workLong[0];
    if (r0 <= 1.0e-20f) return false;
    // voiced = clear periodicity between 70 Hz and 1 kHz (window bias removed)
    const int tMin = std::max (2, (int) (sr / 1000.0)), tMax = std::min ((int) (sr / 70.0), NLwin / 2);
    float best = 0;
    for (int t = tMin; t <= tMax; ++t) best = std::max (best, workLong[(size_t) t] / r0 / std::max (windowAcf[(size_t) t], 1.0e-3f));
    return best >= 0.5f;
}

// ───────────────────────── phrases: dynamics ─────────────────────────
void VocalEngine::endPhrase (bool forced)
{
    const float hopSec = (float) hop / (float) sr;
    inPhrase = false;
    std::vector<float> peaks, lv; float voicedSec = 0, maxPeak = -200; juce::int64 maxAt = 0;
    double msSum = 0; int act = 0;
    for (auto& f : phraseFrames)
        if (f.active)
        {
            peaks.push_back (f.peakDb); lv.push_back (f.levelDb);
            msSum += std::pow (10.0, f.levelDb / 10.0); ++act;
            if (f.voiced) voicedSec += hopSec;
            if (f.peakDb > maxPeak) { maxPeak = f.peakDb; maxAt = f.sample; }
        }
    if (forced) { inPhrase = true; }   // a long take without pauses continues as a new phrase
    if (voicedSec < 0.4f || act < 10) { phraseFrames.clear(); return; }

    PhraseResult r {};
    const float p95 = percentile (peaks, 0.95f);
    r.loudness = db10 (msSum / act);
    r.crest = p95 - r.loudness;
    r.voicedSec = voicedSec;
    const float lmax = *std::max_element (lv.begin(), lv.end());
    r.density = 100.f * (float) std::count_if (lv.begin(), lv.end(), [lmax] (float l) { return l > lmax - 6.f; }) / (float) lv.size();
    if (maxPeak - p95 > 4.f)
    {
        Event e; e.type = Event::isolatedPeak; e.sample = maxAt; e.value = maxPeak - p95; e.extra = maxPeak;
        events.push_back (e);
    }

    // syllables: peaks of the smoothed level, ≥ 85 ms apart, ≥ 3 dB above the preceding valley
    std::vector<float> s (phraseFrames.size());
    for (size_t i = 0; i < phraseFrames.size(); ++i)
    {
        double a = 0; int n = 0;
        for (size_t j = (i > 0 ? i - 1 : 0); j <= std::min (phraseFrames.size() - 1, i + 1); ++j)
        { a += phraseFrames[j].active ? phraseFrames[j].levelDb : -100.0; ++n; }
        s[i] = (float) (a / n);
    }
    std::vector<float> syl; float valley = 1000; int lastPeak = -1000;
    const int minGap = std::max (2, (int) std::lround (0.085f / hopSec));
    for (int i = 1; i + 1 < (int) s.size(); ++i)
    {
        valley = std::min (valley, s[(size_t) i]);
        if (s[(size_t) i] >= s[(size_t) (i - 1)] && s[(size_t) i] > s[(size_t) (i + 1)] && s[(size_t) i] - valley >= 3.f && phraseFrames[(size_t) i].active)
        {
            if (i - lastPeak < minGap && ! syl.empty()) { if (s[(size_t) i] > syl.back()) syl.back() = s[(size_t) i]; }
            else syl.push_back (s[(size_t) i]);
            lastPeak = i; valley = s[(size_t) i];
        }
    }
    r.sylVar = syl.size() >= 3 ? stddev (syl) : std::numeric_limits<float>::quiet_NaN();
    phraseFrames.clear();
    recentPhrases.push_back (r); while (recentPhrases.size() > 8) recentPhrases.pop_front();
    allPhrases.push_back (r);
}

// ───────────────────────── sibilants ─────────────────────────
void VocalEngine::sibilantFrame (bool isCandidate, float sibDb, float, float)
{
    const float binHz = (float) sr / (float) N;
    if (isCandidate)
    {
        if (! sInEvent)
        {
            sInEvent = true; sFrames = 0; sStart = totalSamples - N / 2; sMaxDb = kFloorDb;
            sVowelSibRef = vowelSibDb; sVowelLevelRef = vowelLevelDb;
            sSpectrum.assign (power.size(), 0.f);
        }
        ++sFrames;
        sMaxDb = std::max (sMaxDb, sibDb);
        for (size_t k = 0; k < power.size(); ++k) sSpectrum[k] += power[k];
        if ((float) sFrames * (float) hop / (float) sr > 0.35f) finishSibilant();
    }
    else if (sInEvent) finishSibilant();
    (void) binHz;
}

void VocalEngine::finishSibilant()
{
    sInEvent = false;
    const float durMs = 1000.f * (float) (sFrames * hop) / (float) sr;
    if (sFrames < 2) return;
    const float binHz = (float) sr / (float) N;
    const int a = (int) std::ceil (4000.f / binHz), b = std::min ((int) sSpectrum.size() - 2, (int) (std::min (12000.0, 0.45 * sr) / binHz));
    int kBest = a; for (int k = a; k <= b; ++k) if (sSpectrum[(size_t) k] > sSpectrum[(size_t) kBest]) kBest = k;
    float kf = (float) kBest;
    if (kBest > a && kBest < b)
    {
        const float l = db10 (sSpectrum[(size_t) (kBest - 1)]), c = db10 (sSpectrum[(size_t) kBest]), r = db10 (sSpectrum[(size_t) (kBest + 1)]);
        const float den = l - 2 * c + r; if (std::abs (den) > 1e-6f) kf += juce::jlimit (-0.5f, 0.5f, 0.5f * (l - r) / den);
    }
    Event e; e.type = Event::sibilant; e.sample = sStart;
    e.value = sMaxDb - sVowelSibRef; e.extra = sMaxDb - sVowelLevelRef;
    e.freqHz = kf * binHz; e.durationMs = durMs;
    events.push_back (e);
    recentContrast.push_back (e.value); recentLevel.push_back (e.extra); recentFreq.push_back (e.freqHz);
    while (recentContrast.size() > 8) { recentContrast.pop_front(); recentLevel.pop_front(); recentFreq.pop_front(); }
    allContrast.push_back (e.value); allLevel.push_back (e.extra); allFreq.push_back (e.freqHz);
    ++sLiveCount;
}

// ───────────────────────── results ─────────────────────────
namespace
{
void colourInto (std::array<float, numMetrics>& v, std::array<bool, numMetrics>& ok, const std::array<double, numBands>& acc, double w, double minW)
{
    const bool ready = w >= minW;
    for (int b = 0; b < numBands; ++b) { v[(size_t) b] = ready ? (float) (acc[(size_t) b] / w) : 0.f; ok[(size_t) b] = ready; }
    v[mTilt] = ready ? 0.5f * (v[mPresence] + v[mAir]) - 0.5f * (v[mBody] + v[mLowMid]) : 0.f;
    ok[mTilt] = ready;
}
}

Snapshot VocalEngine::snapshot() const
{
    Snapshot s;
    colourInto (s.value, s.ready, colLive, colLiveW, 45.0);
    if (grainLiveW >= 30.0) { s.value[mGrain] = (float) (grainLive / grainLiveW); s.ready[mGrain] = true; }

    if (! recentPhrases.empty())
    {
        const auto& last = recentPhrases.back();
        auto blend = [&] (float PhraseResult::* m)
        {
            if (recentPhrases.size() == 1) return last.*m;
            const auto& prev = recentPhrases[recentPhrases.size() - 2];
            if (std::isnan (prev.*m)) return last.*m;
            if (std::isnan (last.*m)) return prev.*m;
            return 0.65f * (last.*m) + 0.35f * (prev.*m);
        };
        s.value[mCrest] = blend (&PhraseResult::crest); s.ready[mCrest] = true;
        s.value[mDensity] = blend (&PhraseResult::density); s.ready[mDensity] = true;
        const float sv = blend (&PhraseResult::sylVar);
        if (! std::isnan (sv)) { s.value[mSylVar] = sv; s.ready[mSylVar] = true; }
        if (recentPhrases.size() >= 3)
        {
            std::vector<float> l; for (size_t i = recentPhrases.size() > 6 ? recentPhrases.size() - 6 : 0; i < recentPhrases.size(); ++i) l.push_back (recentPhrases[i].loudness);
            s.value[mPhraseSpread] = stddev (l); s.ready[mPhraseSpread] = true;
        }
    }
    if (recentContrast.size() >= 3)
    {
        s.value[mSibContrast] = median ({ recentContrast.begin(), recentContrast.end() });
        s.value[mSibLevel] = median ({ recentLevel.begin(), recentLevel.end() });
        s.value[mSibFreq] = median ({ recentFreq.begin(), recentFreq.end() });
        s.ready[mSibContrast] = s.ready[mSibLevel] = s.ready[mSibFreq] = true;
    }
    if (activeLiveSec >= 5.0) { s.value[mSibRate] = (float) (sLiveCount / (activeLiveSec / 60.0)); s.ready[mSibRate] = true; }

    s.signalNow = signalNow;
    s.paused = ! signalNow;
    s.peakHoldDb = db20 (peakHold); s.truePeakHoldDb = db20 (tpHold); s.peakMaxDb = db20 (peakMax);
    s.clipRuns = (int) clipRuns.size(); s.clip = clipVerdict;
    s.engineSeconds = (double) totalSamples / sr;
    s.resets = resets;
    return s;
}

Summary VocalEngine::summary() const
{
    Summary r;
    colourInto (r.value, r.valid, colTotal, colTotalW, 45.0);
    if (grainTotalW >= 30.0) { r.value[mGrain] = (float) (grainTotal / grainTotalW); r.valid[mGrain] = true; }
    std::vector<float> crest, dens, syl, loud;
    for (auto& p : allPhrases) { crest.push_back (p.crest); dens.push_back (p.density); loud.push_back (p.loudness); if (! std::isnan (p.sylVar)) syl.push_back (p.sylVar); }
    if (! crest.empty()) { r.value[mCrest] = median (crest); r.value[mDensity] = median (dens); r.valid[mCrest] = r.valid[mDensity] = true; }
    if (! syl.empty()) { r.value[mSylVar] = median (syl); r.valid[mSylVar] = true; }
    if (loud.size() >= 3) { r.value[mPhraseSpread] = stddev (loud); r.valid[mPhraseSpread] = true; }
    if (allContrast.size() >= 3)
    {
        r.value[mSibContrast] = median (allContrast); r.value[mSibLevel] = median (allLevel); r.value[mSibFreq] = median (allFreq);
        r.valid[mSibContrast] = r.valid[mSibLevel] = r.valid[mSibFreq] = true;
    }
    if (activeTotalSec >= 5.0) { r.value[mSibRate] = (float) (allContrast.size() / (activeTotalSec / 60.0)); r.valid[mSibRate] = true; }
    for (int m = 0; m < numMetrics; ++m)
        if (spread[(size_t) m].size() >= 5)
        {
            r.spreadLo[(size_t) m] = percentile (spread[(size_t) m], 0.1f);
            r.spreadHi[(size_t) m] = percentile (spread[(size_t) m], 0.9f);
            r.spreadValid[(size_t) m] = true;
        }
    r.peakDb = db20 (peakTotal); r.truePeakDb = db20 (tpTotal);
    r.clipRuns = clipTotalRuns;
    r.clip = verdictFor (clipLevelsTotal, r.peakDb, 6);
    r.durationSec = (float) ((double) totalSamples / sr); r.voicedSec = (float) voicedTotalSec;
    r.phrases = (int) allPhrases.size(); r.sibilants = (int) allContrast.size();
    return r;
}

std::vector<Event> VocalEngine::takeEvents() { std::vector<Event> e; e.swap (events); return e; }
void VocalEngine::takeLevels (std::vector<float>& dest) { dest.insert (dest.end(), levels.begin(), levels.end()); levels.clear(); }
}
