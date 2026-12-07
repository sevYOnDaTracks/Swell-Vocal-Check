// Swell Vocal Check — builds reference panels from a manifest, with the plugin's own engine.
// Manifest (UTF-8, one source per line, fields separated by '|'):
//   panelId|panelName|sourceName|genre|intent|artist|year|provenance|reverb(0/1)|delay(0/1)|doubles(0/1)|file1;file2;...
// The files of one source are joined (0.4 s of silence between them) and measured as one take.
// Output: a library XML (measures only, no audio) and a text report.
//
// usage: SwellVocalCheckRefTool <manifest.txt> <out-library.xml> <report.txt>
#include <juce_audio_formats/juce_audio_formats.h>
#include "engine/Reference.h"
#include "engine/Judge.h"

namespace
{
juce::String f1 (float v) { return juce::String (v, 1); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 4) { std::printf ("usage: SwellVocalCheckRefTool <manifest> <library.xml> <report.txt>\n"); return 2; }
    juce::StringArray lines;
    lines.addLines (juce::File (juce::String::fromUTF8 (argv[1])).loadFileAsString());
    juce::AudioFormatManager fm; fm.registerBasicFormats();

    vc::Library lib;
    lib.panels.clear();
    juce::String report;
    report << "source | panel | files | duration s | voiced s | phrases | S | tilt | lowMid | presence | air | crest | sylVar | density | S contrast | S freq | grain | peak dBFS\n";

    for (auto& line : lines)
    {
        if (line.trim().isEmpty() || line.startsWith ("#")) continue;
        juce::StringArray f; f.addTokens (line, "|", "");
        if (f.size() < 12) { std::printf ("bad line: %s\n", line.toRawUTF8()); continue; }
        juce::StringArray files; files.addTokens (f[11], ";", "");

        constexpr double SR = 48000.0;
        vc::VocalEngine e; e.prepare (SR);
        int used = 0;
        for (auto& path : files)
        {
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (path)));
            if (rd == nullptr) { std::printf ("  cannot read %s\n", path.toRawUTF8()); continue; }
            const int n = (int) rd->lengthInSamples;
            juce::AudioBuffer<float> raw ((int) rd->numChannels, n);
            rd->read (&raw, 0, n, 0, true, true);
            juce::AudioBuffer<float> st (2, n);
            for (int c = 0; c < 2; ++c) st.copyFrom (c, 0, raw, std::min (c, (int) rd->numChannels - 1), 0, n);
            if (std::abs (rd->sampleRate - SR) > 1)
            {
                const double ratio = rd->sampleRate / SR; const int m = (int) (n / ratio);
                juce::AudioBuffer<float> o (2, m);
                for (int c = 0; c < 2; ++c) { juce::LagrangeInterpolator li; li.process (ratio, st.getReadPointer (c), o.getWritePointer (c), m); }
                st = o;
            }
            for (int pos = 0; pos < st.getNumSamples(); pos += 4096)
            {
                const int k = std::min (4096, st.getNumSamples() - pos);
                const float* ch[2] { st.getReadPointer (0, pos), st.getReadPointer (1, pos) };
                e.process (ch, 2, k);
            }
            juce::AudioBuffer<float> gap (2, (int) (0.4 * SR)); gap.clear();
            e.process (gap.getArrayOfReadPointers(), 2, gap.getNumSamples());
            e.takeEvents(); std::vector<float> lv; e.takeLevels (lv);
            ++used;
        }
        e.flush();
        const auto s = e.summary();

        vc::Panel* p = lib.find (f[0]);
        if (p == nullptr) { vc::Panel np; np.id = f[0]; np.name = f[1]; lib.panels.push_back (np); p = &lib.panels.back(); }
        vc::Source src;
        src.id = "factory-" + juce::String::toHexString (f[2].hashCode64());
        src.name = f[2]; src.path = {};
        src.meta.genre = f[3]; src.meta.intent = f[4]; src.meta.artist = f[5]; src.meta.year = f[6]; src.meta.provenance = f[7];
        src.meta.reverb = f[8] == "1"; src.meta.delay = f[9] == "1"; src.meta.doubles = f[10] == "1";
        src.meta.origin = vc::Origin::mixedBounce;
        src.status = s.usable() ? vc::Source::Status::ready : vc::Source::Status::failed;
        src.error = s.usable() ? juce::String() : juce::String ("not enough voice");
        src.summary = s;
        p->sources.push_back (src);

        auto v = [&] (vc::Metric m) { return s.valid[(size_t) m] ? f1 (s.value[(size_t) m]) : juce::String ("-"); };
        report << f[2] << " | " << f[0] << " | " << used << " | " << f1 (s.durationSec) << " | " << f1 (s.voicedSec) << " | " << s.phrases << " | " << s.sibilants
               << " | " << v (vc::mTilt) << " | " << v (vc::mLowMid) << " | " << v (vc::mPresence) << " | " << v (vc::mAir) << " | " << v (vc::mCrest)
               << " | " << v (vc::mSylVar) << " | " << v (vc::mDensity) << " | " << v (vc::mSibContrast) << " | " << (s.valid[vc::mSibFreq] ? juce::String (juce::roundToInt (s.value[vc::mSibFreq])) : juce::String ("-"))
               << " | " << v (vc::mGrain) << " | " << f1 (s.peakDb) << (s.usable() ? "" : "  (UNUSABLE)") << "\n";
        std::printf ("%s: %d files, %.1f s voiced%s\n", f[2].toRawUTF8(), used, s.voicedSec, s.usable() ? "" : " UNUSABLE");
    }

    report << "\npanel ranges (lo .. hi, centre, n)\n";
    for (auto& p : lib.panels)
    {
        report << p.name << " (" << p.usableCount() << " sources)\n";
        for (vc::Metric m : { vc::mTilt, vc::mLowMid, vc::mPresence, vc::mAir, vc::mCrest, vc::mSylVar, vc::mSibContrast, vc::mGrain })
        {
            const auto r = p.range (m);
            if (r.valid) report << "  " << vc::metricKey (m) << ": " << f1 (r.lo) << " .. " << f1 (r.hi) << " (centre " << f1 (r.centre) << ", n " << r.n << ")\n";
        }
    }
    // written directly (Library::save leaves factory sources out on purpose)
    juce::ValueTree t ("VocalCheckLibrary");
    t.setProperty ("version", 1, nullptr);
    for (auto& p : lib.panels) t.appendChild (vc::toTree (p), nullptr);
    if (auto xml = t.createXml()) xml->writeTo (juce::File (juce::String::fromUTF8 (argv[2])));
    juce::File (juce::String::fromUTF8 (argv[3])).replaceWithText (report);
    std::printf ("%s", report.toRawUTF8());
    return 0;
}
