// Swell Vocal Check — engine and processor tests.
// One real lead-vocal take and controlled variants of it (gain, low-mid bump, treble shelf, heavier
// compression, accented S, de-essed S, soft saturation, clipping), silence, and the processor's
// input/output null test. Synthetic signals are used only for technical checks (true peak, flat tops).
//
// usage: SwellVocalCheckTests <folder with LEAD VOCAL (consolidated)_17..22.wav> <report.txt>
// Writes only the report and temporary files in the system temp folder (removed at the end).
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "ui/History.h"
#include "ui/UiPrefs.h"
#include <cmath>
#include <random>

namespace
{
using Buf = juce::AudioBuffer<float>;
constexpr double SR = 48000.0;
int passed = 0, failed = 0;
juce::String report;
void log (const juce::String& s) { report << s << "\n"; std::printf ("%s\n", s.toRawUTF8()); }
void check (bool ok, const juce::String& what) { (ok ? passed : failed)++; log (juce::String (ok ? "  [PASS] " : "  [FAIL] ") + what); }
juce::String f2 (float v) { return juce::String (v, 2); }

Buf load (const juce::File& f)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr) return {};
    const int n = (int) rd->lengthInSamples;
    Buf raw ((int) rd->numChannels, n);
    rd->read (&raw, 0, n, 0, true, true);
    Buf st (2, n);
    for (int c = 0; c < 2; ++c) st.copyFrom (c, 0, raw, std::min (c, (int) rd->numChannels - 1), 0, n);
    if (std::abs (rd->sampleRate - SR) < 1) return st;
    const double ratio = rd->sampleRate / SR;
    const int m = (int) (n / ratio);
    Buf out (2, m);
    for (int c = 0; c < 2; ++c) { juce::LagrangeInterpolator li; li.process (ratio, st.getReadPointer (c), out.getWritePointer (c), m); }
    return out;
}

float peakDb (const Buf& b)
{
    float p = 0; for (int c = 0; c < b.getNumChannels(); ++c) p = std::max (p, b.getMagnitude (c, 0, b.getNumSamples()));
    return juce::Decibels::gainToDecibels (p, -150.0f);
}

struct Run { vc::Summary sum; std::vector<vc::Event> events; vc::Snapshot snap; };

Run measure (const Buf& b, int block = 512)
{
    vc::VocalEngine e; e.prepare (SR);
    Run r;
    for (int pos = 0; pos < b.getNumSamples(); pos += block)
    {
        const int n = std::min (block, b.getNumSamples() - pos);
        const float* ch[2] { b.getReadPointer (0, pos), b.getReadPointer (1, pos) };
        e.process (ch, 2, n);
        for (auto& ev : e.takeEvents()) r.events.push_back (ev);
    }
    r.snap = e.snapshot();
    e.flush();
    for (auto& ev : e.takeEvents()) r.events.push_back (ev);
    r.sum = e.summary();
    return r;
}

int count (const Run& r, vc::Event::Type t) { return (int) std::count_if (r.events.begin(), r.events.end(), [t] (const vc::Event& e) { return e.type == t; }); }

// ── controlled variants ──
using Filter = juce::dsp::IIR::Filter<float>;
using Coefs = juce::dsp::IIR::Coefficients<float>;
Buf filtered (const Buf& in, Coefs::Ptr c)
{
    Buf out (in);
    for (int ch = 0; ch < 2; ++ch) { Filter f (c); for (int i = 0; i < out.getNumSamples(); ++i) out.setSample (ch, i, f.processSample (out.getSample (ch, i))); }
    return out;
}
Buf gained (const Buf& in, float db) { Buf o (in); o.applyGain (juce::Decibels::decibelsToGain (db)); return o; }

Buf compressed (const Buf& in, float ratio, float thrRelDb, float attMs, float relMs)
{
    Buf o (in);
    const float thr = peakDb (in) + thrRelDb;
    const float aa = std::exp (-1.0f / (float) (attMs * 0.001 * SR)), ar = std::exp (-1.0f / (float) (relMs * 0.001 * SR));
    float env = -120.f;
    for (int i = 0; i < o.getNumSamples(); ++i)
    {
        const float x = std::max (std::abs (o.getSample (0, i)), std::abs (o.getSample (1, i)));
        const float xd = juce::Decibels::gainToDecibels (x, -120.f);
        env = xd > env ? aa * env + (1 - aa) * xd : ar * env + (1 - ar) * xd;
        const float over = env - thr;
        const float gr = over > 0 ? over * (1.f - 1.f / ratio) : 0.f;
        const float g = juce::Decibels::decibelsToGain (-gr);
        for (int c = 0; c < 2; ++c) o.setSample (c, i, o.getSample (c, i) * g);
    }
    o.applyGain (juce::Decibels::decibelsToGain (peakDb (in) - peakDb (o)));   // same peak as the take
    return o;
}

// S emphasis / de-essing: split-band de-esser with a linear-phase split at 4.5 kHz (255-tap FIR),
// high band changed only while it dominates the band below 3 kHz (fast-attack detector)
Buf sibilanceShaped (const Buf& in, float db)
{
    constexpr int taps = 255, D = taps / 2;
    std::vector<float> h (taps);
    const double fc = 4500.0 / SR;
    for (int i = 0; i < taps; ++i)
    {
        const double n = i - D;
        const double lp = n == 0 ? 2 * fc : std::sin (juce::MathConstants<double>::twoPi * fc * n) / (juce::MathConstants<double>::pi * n);
        const double w = 0.42 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / (taps - 1)) + 0.08 * std::cos (2 * juce::MathConstants<double>::twoPi * i / (taps - 1));
        h[(size_t) i] = (float) ((n == 0 ? 1.0 : 0.0) - lp * w);
    }
    const int len = in.getNumSamples();
    const float* x = in.getReadPointer (0);
    std::vector<float> hp ((size_t) len, 0.f);
    for (int i = 0; i < len; ++i)
    {
        float acc = 0; const int j0 = std::max (0, i - (taps - 1));
        for (int j = j0; j <= i; ++j) acc += x[j] * h[(size_t) (i - j)];
        hp[(size_t) i] = acc;          // high band, delayed by D
    }
    Buf lpB = filtered (in, Coefs::makeLowPass (SR, 3000.0f, 0.707f));
    Buf out (2, len);
    const float a = std::exp (-1.0f / (float) (0.002 * SR));
    const float att = std::exp (-1.0f / (float) (0.001 * SR)), rel = std::exp (-1.0f / (float) (0.030 * SR));
    float eh = 0, el = 0, sm = 0;
    for (int i = 0; i < len; ++i)
    {
        const float dry = i >= D ? x[i - D] : 0.f;
        const float hb = hp[(size_t) i], lb = i >= D ? lpB.getSample (0, i - D) : 0.f;
        eh = a * eh + (1 - a) * std::abs (hb); el = a * el + (1 - a) * std::abs (lb);
        const float target = eh > el ? 1.f : 0.f;
        sm = target > sm ? att * sm + (1 - att) * target : rel * sm + (1 - rel) * target;
        const float g = juce::Decibels::decibelsToGain (db * sm) - 1.0f;
        const float y = dry + g * hb;
        out.setSample (0, i, y); out.setSample (1, i, y);
    }
    return out;
}

Buf saturated (const Buf& in, float drive)
{
    Buf o (in);
    const float pk = juce::Decibels::decibelsToGain (peakDb (in));
    for (int c = 0; c < 2; ++c) for (int i = 0; i < o.getNumSamples(); ++i)
        o.setSample (c, i, std::tanh (drive * o.getSample (c, i) / pk) / std::tanh (drive) * pk);
    return o;
}

Buf clipped (const Buf& in, float boostDb, float ceilingDb)
{
    Buf o = gained (in, boostDb);
    const float cl = juce::Decibels::decibelsToGain (ceilingDb);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < o.getNumSamples(); ++i) o.setSample (c, i, juce::jlimit (-cl, cl, o.getSample (c, i)));
    return o;
}

void writeWav (const Buf& b, const juce::File& f)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    juce::WavAudioFormat w;
    std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), SR, 2, 24, {}, 0));
    if (wr != nullptr) { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
}

std::array<vc::Range, vc::numMetrics> rangesOf (const vc::Summary& s)
{
    vc::Panel p; vc::Source src; src.id = "x"; src.status = vc::Source::Status::ready; src.summary = s; p.sources.push_back (src);
    std::array<vc::Range, vc::numMetrics> r {};
    for (int m = 0; m < vc::numMetrics; ++m) r[(size_t) m] = p.range ((vc::Metric) m);
    return r;
}

// engine + judge, synchronously, like the analysis thread does (publish every 50 ms of audio)
vc::Verdict judged (const Buf& b, const std::array<vc::Range, vc::numMetrics>& ranges, vc::Snapshot* snapOut = nullptr)
{
    vc::VocalEngine e; e.prepare (SR);
    vc::Judge j; j.setRanges (ranges);
    vc::Verdict v;
    const int step = (int) (0.05 * SR);
    for (int pos = 0; pos < b.getNumSamples(); pos += step)
    {
        const int n = std::min (step, b.getNumSamples() - pos);
        const float* ch[2] { b.getReadPointer (0, pos), b.getReadPointer (1, pos) };
        e.process (ch, 2, n);
        v = j.update (e.snapshot(), (double) n / SR);
    }
    if (snapOut != nullptr) *snapOut = e.snapshot();
    return v;
}

const char* stateName (vc::RowView::State s)
{
    switch (s) { case vc::RowView::within: return "within"; case vc::RowView::above: return "above"; case vc::RowView::below: return "below"; default: return "unknown"; }
}

void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    swell::Licence::unlockForTesting();   // offline tools run without a licence file
    if (argc < 3) { std::printf ("usage: SwellVocalCheckTests <rendered folder> <report.txt>\n"); return 2; }
    const juce::File folder (juce::String::fromUTF8 (argv[1]));
    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SwellVocalCheckTests");
    tmp.deleteRecursively(); tmp.createDirectory();
    SwellVocalCheckProcessor::setLibraryFileForTesting (tmp.getChildFile ("References.xml"));
    swell::ui::setPrefsFileForTesting (tmp.getChildFile ("prefs.settings"));

    // ── the take: your FL Studio renders LEAD VOCAL _17.._22 (mic not identified), joined
    juce::Array<Buf> parts;
    for (int k = 17; k <= 22; ++k)
    {
        juce::File f;   // the file names use a special space after LEAD: match start and end
        for (auto& c : folder.findChildFiles (juce::File::findFiles, false, "*.wav"))
            if (c.getFileName().startsWith ("LEAD") && c.getFileName().endsWith ("_" + juce::String (k) + ".wav")) f = c;
        auto b = load (f);
        if (b.getNumSamples() > 0) parts.add (b);
    }
    int total = 0; for (auto& p : parts) total += p.getNumSamples();
    if (total == 0) { std::printf ("no take found in %s\n", folder.getFullPathName().toRawUTF8()); return 2; }
    Buf take (2, total);
    { int pos = 0; for (auto& p : parts) { for (int c = 0; c < 2; ++c) take.copyFrom (c, pos, p, c, 0, p.getNumSamples()); pos += p.getNumSamples(); } }
    log ("Swell Vocal Check engine tests");
    log ("Take: FL Studio renders LEAD VOCAL (consolidated)_17.._22, " + juce::String (parts.size()) + " files joined, " + juce::String (total / SR, 1)
         + " s, peak " + f2 (peakDb (take)) + " dBFS (microphone not identified). Synthetic signals: technical checks only.");

    const auto base = measure (take);
    const auto& B = base.sum;
    log ("\n[1] Base take");
    log ("  voiced " + juce::String (B.voicedSec, 1) + " s, phrases " + juce::String (B.phrases) + ", S " + juce::String (B.sibilants)
         + ", bands (dB vs mean of the 5 bands) body " + f2 (B.value[vc::mBody]) + " lowMid " + f2 (B.value[vc::mLowMid]) + " mid " + f2 (B.value[vc::mMid])
         + " presence " + f2 (B.value[vc::mPresence]) + " air " + f2 (B.value[vc::mAir]) + ", tilt " + f2 (B.value[vc::mTilt]));
    log ("  crest " + f2 (B.value[vc::mCrest]) + " dB, syllable var " + f2 (B.value[vc::mSylVar]) + " dB, density " + f2 (B.value[vc::mDensity])
         + " %, phrase spread " + f2 (B.value[vc::mPhraseSpread]) + " dB, S contrast " + f2 (B.value[vc::mSibContrast]) + " dB, S level " + f2 (B.value[vc::mSibLevel])
         + " dB, S freq " + juce::String (B.value[vc::mSibFreq], 0) + " Hz, S/min " + f2 (B.value[vc::mSibRate]) + ", grain " + f2 (B.value[vc::mGrain])
         + " dB, peak " + f2 (B.peakDb) + " dBFS, true peak " + f2 (B.truePeakDb) + " dBTP, flat-top runs " + juce::String (B.clipRuns));
    check (B.usable(), "the take is usable as a reference (voice detected, colour measured)");
    check (B.valid[vc::mCrest] && B.valid[vc::mSylVar] && B.valid[vc::mSibContrast] && B.valid[vc::mGrain], "all four analyses produce a value on the take");
    check (B.clip != vc::Snapshot::clipLikely, "no clipping declared on the untouched take (runs: " + juce::String (B.clipRuns) + ")");

    // ── same engine for an imported file
    log ("\n[2] Imported file = same measurement as the live engine");
    {
        const auto f = tmp.getChildFile ("take.wav");
        writeWav (take, f);
        juce::String err;
        const auto s = vc::analyseFile (f, {}, err);
        float worst = 0; juce::String wn;
        for (int m = 0; m < vc::numMetrics; ++m)
            if (B.valid[(size_t) m] && m != vc::mSibFreq && m != vc::mSibRate)
            {
                const float d = std::abs (s.value[(size_t) m] - B.value[(size_t) m]);
                if (d > worst) { worst = d; wn = vc::metricKey ((vc::Metric) m); }
            }
        check (err.isEmpty() && s.usable(), "WAV import analysed in the background path without error");
        check (worst < 0.25f, "file analysis matches the live engine on every metric (worst " + wn + " " + f2 (worst) + ", 24-bit file)");
    }

    // ── variants
    struct Var { juce::String name; Buf b; };
    std::vector<Var> vars;
    vars.push_back ({ "gain -6 dB", gained (take, -6.f) });
    vars.push_back ({ "gain -12 dB", gained (take, -12.f) });
    vars.push_back ({ "low-mid bump +6 dB @ 400 Hz", filtered (take, Coefs::makePeakFilter (SR, 400.f, 1.0f, juce::Decibels::decibelsToGain (6.f))) });
    vars.push_back ({ "treble shelf +4 dB @ 5 kHz", filtered (take, Coefs::makeHighShelf (SR, 5000.f, 0.707f, juce::Decibels::decibelsToGain (4.f))) });
    vars.push_back ({ "heavier compression 8:1, thr -24 dB, 1 ms / 50 ms", compressed (take, 8.f, -24.f, 1.f, 50.f) });
    vars.push_back ({ "accented S +8 dB", sibilanceShaped (take, 8.f) });
    vars.push_back ({ "de-essed S -8 dB", sibilanceShaped (take, -8.f) });
    vars.push_back ({ "soft saturation tanh, drive 4", saturated (take, 4.f) });
    vars.push_back ({ "clipping: +9 dB into a -1 dBFS ceiling", clipped (take, 9.f, -1.f) });

    log ("\n[3] Controlled variants (difference vs the base take)");
    log ("  variant | tilt | lowMid | crest | sylVar | S contrast | grain | peak | clip verdict | S count");
    std::vector<Run> runs;
    for (auto& v : vars)
    {
        runs.push_back (measure (v.b));
        const auto& s = runs.back().sum;
        auto d = [&] (vc::Metric m) { return f2 (s.value[(size_t) m] - B.value[(size_t) m]); };
        const char* cv[] { "none", "undetermined", "likely" };
        log ("  " + v.name + " | " + d (vc::mTilt) + " | " + d (vc::mLowMid) + " | " + d (vc::mCrest) + " | " + d (vc::mSylVar) + " | " + d (vc::mSibContrast)
             + " | " + d (vc::mGrain) + " | " + f2 (s.peakDb - B.peakDb) + " | " + cv[(int) s.clip] + " | " + juce::String (s.sibilants));
    }
    auto D = [&] (int i, vc::Metric m) { return runs[(size_t) i].sum.value[(size_t) m] - B.value[(size_t) m]; };
    // gain
    for (int i : { 0, 1 })
    {
        float worstCol = 0; for (int m = 0; m <= vc::mTilt; ++m) worstCol = std::max (worstCol, std::abs (D (i, (vc::Metric) m)));
        check (worstCol < 0.15f, vars[(size_t) i].name + ": colour stable (worst band / tilt change " + f2 (worstCol) + " dB)");
        check (std::abs (D (i, vc::mCrest)) < 0.3f && std::abs (D (i, vc::mSibContrast)) < 0.5f && std::abs (D (i, vc::mGrain)) < 0.3f,
               vars[(size_t) i].name + ": dynamics, S and grain stable (crest " + f2 (D (i, vc::mCrest)) + ", S " + f2 (D (i, vc::mSibContrast)) + ", grain " + f2 (D (i, vc::mGrain)) + ")");
        const float expect = i == 0 ? -6.f : -12.f;
        check (std::abs (runs[(size_t) i].sum.peakDb - B.peakDb - expect) < 0.05f, vars[(size_t) i].name + ": peak follows the gain (" + f2 (runs[(size_t) i].sum.peakDb - B.peakDb) + " dB)");
    }
    // low-mid bump
    check (D (2, vc::mLowMid) > 2.f && D (2, vc::mTilt) < -1.f, "low-mid bump: Bas-medium up " + f2 (D (2, vc::mLowMid)) + " dB, tilt " + f2 (D (2, vc::mTilt)) + " dB (darker)");
    check (std::abs (D (2, vc::mSibContrast)) < 1.5f, "low-mid bump: S contrast not affected (" + f2 (D (2, vc::mSibContrast)) + " dB)");
    // treble
    check (D (3, vc::mTilt) > 1.5f && D (3, vc::mAir) > 1.f, "treble shelf: tilt up " + f2 (D (3, vc::mTilt)) + " dB, Air " + f2 (D (3, vc::mAir)) + " dB");
    check (std::abs (D (3, vc::mSibContrast)) < 1.5f, "treble shelf: a brighter voice keeps its S contrast (" + f2 (D (3, vc::mSibContrast)) + " dB)");
    check (std::abs (D (3, vc::mCrest)) < 0.6f, "treble shelf: dynamics stable (" + f2 (D (3, vc::mCrest)) + " dB)");
    // compression
    check (D (4, vc::mCrest) < -1.5f, "heavier compression: crest down " + f2 (D (4, vc::mCrest)) + " dB");
    check (D (4, vc::mSylVar) < -0.5f || D (4, vc::mDensity) > 5.f, "heavier compression: syllables more even (" + f2 (D (4, vc::mSylVar)) + " dB) or denser (" + f2 (D (4, vc::mDensity)) + " %)");
    check (std::abs (D (4, vc::mTilt)) < 0.8f, "heavier compression: colour stable (tilt " + f2 (D (4, vc::mTilt)) + " dB)");
    // S
    check (D (5, vc::mSibContrast) > 3.f, "accented S: S contrast up " + f2 (D (5, vc::mSibContrast)) + " dB");
    check (std::abs (D (5, vc::mTilt)) < 1.0f, "accented S: colour on vowels stable (tilt " + f2 (D (5, vc::mTilt)) + " dB)");
    check (D (6, vc::mSibContrast) < -3.f, "de-essed S: S contrast down " + f2 (D (6, vc::mSibContrast)) + " dB");
    check (D (6, vc::mTilt) > -1.0f, "de-essed S: the voice is not declared darker (tilt " + f2 (D (6, vc::mTilt)) + " dB)");
    // saturation
    check (D (7, vc::mGrain) < -0.5f, "soft saturation: flatter waveform tops on vowels (grain estimate, crest " + f2 (D (7, vc::mGrain)) + " dB)");
    {
        float worst = 0; juce::String wn;
        for (int i : { 0, 1, 2, 3, 5, 6 }) if (std::abs (D (i, vc::mGrain)) > worst) { worst = std::abs (D (i, vc::mGrain)); wn = vars[(size_t) i].name; }
        check (worst < 0.6f, "grain estimate stable on gain / EQ / S variants (worst " + f2 (worst) + " dB, " + wn + ")");
    }
    check (runs[7].sum.clip != vc::Snapshot::clipLikely, "soft saturation: not declared as clipping");
    // clipping
    check (runs[8].sum.clip == vc::Snapshot::clipLikely, "clipping: flat tops at one level detected (" + juce::String (runs[8].sum.clipRuns) + " runs)");
    check (std::abs (runs[8].sum.peakDb + 1.f) < 0.05f, "clipping: peak at the ceiling (" + f2 (runs[8].sum.peakDb) + " dBFS)");
    check (count (runs[8], vc::Event::clip) > 0, "clipping: clip events in the history (" + juce::String (count (runs[8], vc::Event::clip)) + ")");
    // false positives on clean variants
    {
        int fp = 0; juce::String which;
        for (int i : { 0, 1, 2, 3, 4, 5, 6, 7 }) if (runs[(size_t) i].sum.clip == vc::Snapshot::clipLikely) { ++fp; which << vars[(size_t) i].name << "; "; }
        check (fp == 0, "no clipping false positive on the 8 unclipped variants" + (fp ? " (" + which + ")" : juce::String()));
    }

    // ── the judge on your own reference (FL test, scripted)
    log ("\n[4] Comparison with the take as single reference (judge + hysteresis, audio time)");
    {
        const auto ranges = rangesOf (B);
        auto rangeText = [&] (vc::Metric m) { return f2 (ranges[(size_t) m].lo) + ".." + f2 (ranges[(size_t) m].hi); };
        log ("    ranges: tilt " + rangeText (vc::mTilt) + ", crest " + rangeText (vc::mCrest) + ", S contrast " + rangeText (vc::mSibContrast) + ", grain " + rangeText (vc::mGrain));
        vc::Snapshot sn;
        auto v0 = judged (take, ranges, &sn);
        auto rowsText = [] (const vc::Verdict& v)
        {
            juce::String t;
            const char* n[] { "EQ", "DYN", "S", "SAT" };
            for (int r = 0; r < vc::numRows; ++r) t << n[r] << " " << stateName (v.rows[(size_t) r].state) << " " << f2 (v.rows[(size_t) r].dev) << (r < 3 ? ", " : "");
            return t;
        };
        check (v0.rows[vc::rowEq].state == vc::RowView::within && v0.rows[vc::rowDyn].state == vc::RowView::within
               && v0.rows[vc::rowSib].state == vc::RowView::within && v0.rows[vc::rowSat].state == vc::RowView::within,
               "the take against itself: every row within (" + rowsText (v0) + ")");
        auto vT = judged (vars[3].b, ranges);
        const float dEq = vT.rows[vc::rowEq].dev - v0.rows[vc::rowEq].dev;
        check (dEq > 1.2f, "treble +4 dB: the EQ cursor follows towards brighter (+" + f2 (dEq) + " dB, " + stateName (vT.rows[0].state) + ")");
        check (vT.rows[vc::rowSib].state != vc::RowView::above, juce::String ("treble +4 dB: S row not flagged (") + stateName (vT.rows[2].state) + ")");
        auto vD = judged (vars[6].b, ranges);
        const float dS = vD.rows[vc::rowSib].dev - v0.rows[vc::rowSib].dev, dE = vD.rows[vc::rowEq].dev - v0.rows[vc::rowEq].dev;
        check (dS < -1.5f && vD.rows[vc::rowSib].state == vc::RowView::below, "de-esser: the S cursor reacts (" + f2 (dS) + " dB, " + stateName (vD.rows[2].state) + ")");
        check (dE > -0.5f && vD.rows[vc::rowEq].state != vc::RowView::below, "de-esser: the voice is not declared darker (EQ " + f2 (dE) + " dB, " + stateName (vD.rows[0].state) + ")");
        log ("    advice: " + vD.advice);
        auto vA = judged (vars[5].b, ranges);
        check (vA.rows[vc::rowSib].state == vc::RowView::above, juce::String ("accented S: S row above (") + stateName (vA.rows[2].state) + ")");
        log ("    advice: " + vA.advice);
        vc::Snapshot sq;
        auto vQ = judged (gained (take, -10.f), ranges, &sq);
        check (std::abs (vQ.rows[vc::rowEq].dev - v0.rows[vc::rowEq].dev) < 0.05f && vQ.rows[vc::rowEq].state == v0.rows[vc::rowEq].state,
               "volume -10 dB: tonal diagnosis stable (EQ dev " + f2 (v0.rows[0].dev) + " -> " + f2 (vQ.rows[0].dev) + " dB)");
        check (sq.peakMaxDb < sn.peakMaxDb - 9.5f, "volume -10 dB: peak goes down (" + f2 (sn.peakMaxDb) + " -> " + f2 (sq.peakMaxDb) + " dBFS)");
        auto vC = judged (vars[4].b, ranges);
        check (vC.rows[vc::rowDyn].state == vc::RowView::above, "heavier compression: DYN row denser (" + rowsText (vC) + ")");
        log ("    advice: " + vC.advice);
        auto vS = judged (vars[7].b, ranges);
        check (vS.rows[vc::rowSat].dev - v0.rows[vc::rowSat].dev > 0.5f, "soft saturation: SAT cursor towards grain (" + rowsText (vS) + ")");
        auto vX = judged (vars[8].b, ranges);
        check (vX.advice.contains (juce::String::fromUTF8 ("\xc3\xa9" "cr\xc3\xaa" "t")) || vX.advice.containsIgnoreCase ("clipped") || vX.advice.containsIgnoreCase ("recortad"), "clipping: the advice names the clipped tops (" + vX.advice + ")");

        // FL test scripted: a 16 s chorus looped 3 times, treble shelf +6 dB, reference = the whole take
        const int a0 = (int) (20 * SR), len = (int) (16 * SR);
        Buf loop (2, len * 3), loopB (2, len * 3);
        const auto bright = filtered (take, Coefs::makeHighShelf (SR, 5000.f, 0.707f, juce::Decibels::decibelsToGain (6.f)));
        for (int k = 0; k < 3; ++k) for (int c = 0; c < 2; ++c) { loop.copyFrom (c, k * len, take, c, a0, len); loopB.copyFrom (c, k * len, bright, c, a0, len); }
        auto vL = judged (loop, ranges), vLB = judged (loopB, ranges);
        check (vLB.rows[vc::rowEq].state == vc::RowView::above && vLB.rows[vc::rowEq].dev > vL.rows[vc::rowEq].dev + 2.f,
               "looped chorus, treble +6 dB: EQ brighter than the reference (" + f2 (vL.rows[0].dev) + " -> " + f2 (vLB.rows[0].dev) + " dB, " + stateName (vLB.rows[0].state) + ")");
        log ("    advice: " + vLB.advice);
    }

    // ── silence and breaths only
    log ("\n[5] Silence");
    {
        Buf sil (2, (int) (10 * SR)); sil.clear();
        auto r = measure (sil);
        bool anyReady = false; for (bool b : r.snap.ready) anyReady |= b;
        check (r.events.empty() && ! anyReady && r.snap.paused, "10 s of digital silence: no event, no conclusion, paused");
        Buf noise (2, (int) (10 * SR));
        juce::Random rnd (3);
        for (int i = 0; i < noise.getNumSamples(); ++i) { const float x = (rnd.nextFloat() * 2 - 1) * 0.0003f; noise.setSample (0, i, x); noise.setSample (1, i, x); }
        auto rn = measure (noise);
        check (! rn.snap.ready[vc::mTilt] && count (rn, vc::Event::sibilant) == 0, "10 s of -70 dBFS noise: no colour, no S (" + juce::String (count (rn, vc::Event::sibilant)) + ")");
    }

    // ── technical checks on synthetic signals
    log ("\n[6] Technical checks (synthetic)");
    {
        Buf s (2, (int) SR);
        for (int i = 0; i < s.getNumSamples(); ++i) { const float x = 0.99f * (float) std::sin (juce::MathConstants<double>::twoPi * 12000.0 * i / SR + 0.7); s.setSample (0, i, x); s.setSample (1, i, x); }
        auto r = measure (s);
        check (r.sum.truePeakDb > r.sum.peakDb + 0.3f, "true peak above sample peak on a 12 kHz sine (" + f2 (r.sum.peakDb) + " dBFS / " + f2 (r.sum.truePeakDb) + " dBTP)");
        check (r.sum.clip != vc::Snapshot::clipLikely, "a sine near 0 dBFS is not called clipping");
    }

    // ── processor: pass-through, mono / stereo, state recall, missing reference
    log ("\n[7] Processor");
    {
        auto p = std::make_unique<SwellVocalCheckProcessor>();
        for (int layout : { 1, 2 })
        {
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add (layout == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
            l.outputBuses.add (layout == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
            check (p->setBusesLayout (l), juce::String (layout == 1 ? "mono" : "stereo") + " layout accepted");
            p->prepareToPlay (SR, 512);
            juce::Random rnd (11);
            double maxDiff = 0;
            juce::MidiBuffer midi;
            for (int blk = 0; blk < 400; ++blk)
            {
                Buf b (layout, 512 + (blk % 3) * 37);
                for (int c = 0; c < layout; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, rnd.nextFloat() * 2 - 1);
                Buf in (b);
                p->processBlock (b, midi);
                for (int c = 0; c < layout; ++c) for (int i = 0; i < b.getNumSamples(); ++i) maxDiff = std::max (maxDiff, (double) std::abs (b.getSample (c, i) - in.getSample (c, i)));
            }
            check (maxDiff == 0.0, juce::String (layout == 1 ? "mono" : "stereo") + ": output minus input cancels exactly (max difference " + juce::String (maxDiff) + ")");
        }
        // double precision
        {
            juce::AudioBuffer<double> d (2, 300); juce::MidiBuffer midi; juce::Random rnd (5);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 300; ++i) d.setSample (c, i, rnd.nextDouble() * 2 - 1);
            juce::AudioBuffer<double> in (d);
            p->processBlock (d, midi);
            double md = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < 300; ++i) md = std::max (md, std::abs (d.getSample (c, i) - in.getSample (c, i)));
            check (md == 0.0, "double precision: output identical to input");
        }

        // live pipeline: import the take as reference in "Ma reference", play a treble-boosted version
        p->prepareToPlay (SR, 512);
        p->addFiles ({ tmp.getChildFile ("take.wav") });
        for (int i = 0; i < 300 && p->anyAnalysisRunning(); ++i) pump (100);
        check (! p->anyAnalysisRunning() && p->currentPanel() != nullptr && p->currentPanel()->usableCount() == 1, "reference imported and analysed in the background (Ma reference, 1 source)");
        juce::MidiBuffer midi;
        const auto& treble = vars[3].b;
        const int seconds = 30;
        for (int pos = 0; pos < (int) (seconds * SR); pos += 512)
        {
            Buf b (2, 512);
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, treble, c, pos % (treble.getNumSamples() - 512), 512);
            Buf in (b);
            p->processBlock (b, midi);
            if (pos % (512 * 64) == 0) pump (20);      // keeps the FIFO from overflowing
        }
        pump (600);
        SwellVocalCheckProcessor::UiData ui; p->getUiData (ui);
        check (ui.dropped == 0, "no sample dropped between audio thread and analysis thread");
        check (ui.verdict.rows[vc::rowEq].state == vc::RowView::above, juce::String ("live: treble-boosted take shows EQ brighter than the reference (") + stateName (ui.verdict.rows[0].state) + ")");
        check (! ui.events.empty() && ui.levels.size() > 100, "live: history filled (" + juce::String ((int) ui.events.size()) + " events, " + juce::String ((int) ui.levels.size()) + " levels)");
        int withS = 0; juce::String sample;
        for (auto& te : ui.events) if (te.e.type == vc::Event::sibilant) { ++withS; if (sample.isEmpty()) sample = vcui::HistoryComponent::describe (te.e, 0.0); }
        check (withS > 0, "live: S events with a measured frequency, e.g. " + sample);

        // state recall in a fresh instance with the library file gone
        juce::MemoryBlock state; p->getStateInformation (state);
        p.reset();
        SwellVocalCheckProcessor::getLibraryFile().deleteFile();
        auto q = std::make_unique<SwellVocalCheckProcessor>();
        q->setStateInformation (state.getData(), (int) state.getSize());
        check (q->currentPanel() != nullptr && q->currentPanel()->id == "mine" && q->currentPanel()->usableCount() == 1,
               "session recall without the library file: reference and its measures restored");
        // reference file missing: the measures stay, the source is flagged
        tmp.getChildFile ("take.wav").deleteFile();
        check (q->currentPanel()->sources[0].fileMissing() && q->currentPanel()->sources[0].counts(), "reference file missing: kept with its measures, shown as missing");
        // panels: one vote per source
        vc::Panel pn; for (int i = 0; i < 3; ++i) { vc::Source s; s.id = juce::String (i); s.status = vc::Source::Status::ready; s.summary = B; s.summary.value[vc::mTilt] = (float) i * 2.f; s.summary.durationSec = i == 0 ? 240.f : 20.f; s.meta.year = juce::String (2019 + i); pn.sources.push_back (s); }
        { vc::Source ai; ai.id = "ai"; ai.status = vc::Source::Status::ready; ai.summary = B; ai.summary.value[vc::mTilt] = 30.f; ai.meta.origin = vc::Origin::aiExtraction; pn.sources.push_back (ai); }
        const auto rg = pn.range (vc::mTilt);
        check (rg.n == 3 && std::abs (rg.centre - 2.f) < 1e-4f && rg.hi < 10.f, "panel: 3 sources, AI extraction excluded, a 4-minute file weighs as much as a 20-second one (centre " + f2 (rg.centre) + ")");
        check (pn.period() == juce::String::fromUTF8 ("2019\xe2\x80\x93" "2021"), "panel period shown from the years entered (" + pn.period() + ")");

        // factory references (measured from purchased packs, measures only)
        {
            vc::Library lib;
            auto* rnb = lib.find ("rnb-intimate"); auto* rap = lib.find ("rap-dense"); auto* afro = lib.find ("afro-melodic"); auto* mine = lib.find ("mine"); auto* pop = lib.find ("pop-produced");
            check (rnb != nullptr && rnb->usableCount() == 4 && rap != nullptr && rap->usableCount() == 5 && pop != nullptr && pop->usableCount() == 31
                   && afro->usableCount() == 0 && mine->usableCount() == 0 && lib.panels.size() == 5,
                   "factory panels: R&B 4 sources, Rap 5, Pop 31, Afro and Ma reference empty");
            {
                const auto r = pop->range (vc::mCrest);
                float mn = 99, mx = -99; for (auto& s : pop->sources) { mn = std::min (mn, s.summary.value[vc::mCrest]); mx = std::max (mx, s.summary.value[vc::mCrest]); }
                check (r.lo > mn - 0.6f && r.hi < mx + 0.6f && r.hi - r.lo < mx - mn + 1.2f, "a panel of 31 sources uses its central 80 %, not its extremes (crest " + f2 (r.lo) + ".." + f2 (r.hi) + ", sources " + f2 (mn) + ".." + f2 (mx) + ")");
            }
            const auto rt = rnb->range (vc::mTilt), pt = rap->range (vc::mTilt);
            check (rt.valid && pt.valid && rt.centre < pt.centre && rnb->range (vc::mSylVar).centre > rap->range (vc::mSylVar).centre,
                   "factory panels: R&B darker and with more syllable variation than Rap (tilt " + f2 (rt.centre) + " vs " + f2 (pt.centre) + ")");
            const auto saved = lib.toTree();
            bool anyFactoryStored = false;
            for (auto c : saved) for (auto src : c) if (src["id"].toString().startsWith ("factory-")) anyFactoryStored = true;
            check (! anyFactoryStored, "factory sources are not written to the library file (an update refreshes them)");
            const auto gone = rap->sources[0].id;
            lib.removeSource (*rap, gone);
            vc::Library back; back.fromTree (lib.toTree());
            check (back.find ("rap-dense")->usableCount() == 4 && back.find ("rap-dense")->find (gone) == nullptr && back.find ("rnb-intimate")->usableCount() == 4,
                   "a factory source the user removes stays removed after reload");
            auto r = std::make_unique<SwellVocalCheckProcessor>();
            auto libCopy = r->getLibrary();
            check (libCopy.find ("rnb-intimate") != nullptr && libCopy.find ("rnb-intimate")->usableCount() == 4, "processor starts with the R&B factory references");
        }
        q.reset();
    }

    tmp.deleteRecursively();
    log ("\nRESULT: " + juce::String (passed) + " passed, " + juce::String (failed) + " failed");
    juce::File (juce::String::fromUTF8 (argv[2])).replaceWithText (report);
    return failed == 0 ? 0 : 1;
}
