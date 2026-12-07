// Swell Vocal Check — interface captures with audio playing.
// Reference = takes _17.._19 (imported through the real import path); voice = takes _20.._22 with a
// treble shelf, played through processBlock. Captures at 100 % and 75 %, details, references, empty state.
// Temporary library / prefs in the temp folder, removed at the end.
//
// usage: SwellVocalCheckUISnapshot <rendered folder> <output folder>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginEditor.h"
#include "ui/UiPrefs.h"

namespace
{
using Buf = juce::AudioBuffer<float>;
constexpr double SR = 48000.0;

Buf loadJoined (const juce::File& folder, int from, int to)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    juce::Array<Buf> parts; int total = 0;
    for (int k = from; k <= to; ++k)
    {
        juce::File f;
        for (auto& c : folder.findChildFiles (juce::File::findFiles, false, "*.wav"))
            if (c.getFileName().startsWith ("LEAD") && c.getFileName().endsWith ("_" + juce::String (k) + ".wav")) f = c;
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr) continue;
        const int n = (int) rd->lengthInSamples;
        Buf raw ((int) rd->numChannels, n); rd->read (&raw, 0, n, 0, true, true);
        Buf st (2, n); for (int c = 0; c < 2; ++c) st.copyFrom (c, 0, raw, std::min (c, (int) rd->numChannels - 1), 0, n);
        if (std::abs (rd->sampleRate - SR) > 1)
        {
            const double ratio = rd->sampleRate / SR; const int m = (int) (n / ratio);
            Buf o (2, m); for (int c = 0; c < 2; ++c) { juce::LagrangeInterpolator li; li.process (ratio, st.getReadPointer (c), o.getWritePointer (c), m); }
            st = o;
        }
        parts.add (st); total += st.getNumSamples();
    }
    Buf out (2, total); int pos = 0;
    for (auto& p : parts) { for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, p, c, 0, p.getNumSamples()); pos += p.getNumSamples(); }
    return out;
}

void writeWav (const Buf& b, const juce::File& f)
{
    f.deleteFile();
    auto os = f.createOutputStream();
    juce::WavAudioFormat w;
    std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), SR, 2, 24, {}, 0));
    if (wr != nullptr) { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
}

void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

void play (SwellVocalCheckProcessor& p, const Buf& b, double fromSec, double seconds)
{
    juce::MidiBuffer midi;
    const int start = (int) (fromSec * SR), n = (int) (seconds * SR);
    for (int pos = 0; pos < n; pos += 512)
    {
        Buf blk (2, 512);
        for (int c = 0; c < 2; ++c) blk.copyFrom (c, 0, b, c, (start + pos) % (b.getNumSamples() - 512), 512);
        p.processBlock (blk, midi);
        if (pos % (512 * 32) == 0) pump (12);
    }
    pump (300);
}

void save (juce::Component& c, const juce::File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    f.deleteFile();
    juce::PNGImageFormat png;
    if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
    std::printf ("%s (%dx%d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    swell::Licence::unlockForTesting();   // offline tools run without a licence file
    if (argc < 3) return 2;
    const juce::File folder (juce::String::fromUTF8 (argv[1])), out (juce::String::fromUTF8 (argv[2]));
    out.createDirectory();
    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SwellVocalCheckUI");
    tmp.deleteRecursively(); tmp.createDirectory();
    SwellVocalCheckProcessor::setLibraryFileForTesting (tmp.getChildFile ("References.xml"));
    swell::ui::setPrefsFileForTesting (tmp.getChildFile ("prefs.settings"));

    // empty state first
    {
        SwellVocalCheckProcessor p;
        p.prepareToPlay (SR, 512);
        std::unique_ptr<SwellVocalCheckEditor> ed (dynamic_cast<SwellVocalCheckEditor*> (p.createEditor()));
        ed->applyZoom (100, false);
        pump (200); ed->refresh();
        save (*ed, out.getChildFile ("vocal-check-empty.png"));
    }

    const auto ref = loadJoined (folder, 17, 19);
    auto voice = loadJoined (folder, 20, 22);
    using Coefs = juce::dsp::IIR::Coefficients<float>;
    for (int c = 0; c < 2; ++c)
    {
        juce::dsp::IIR::Filter<float> f (Coefs::makeHighShelf (SR, 5000.f, 0.707f, juce::Decibels::decibelsToGain (4.f)));
        for (int i = 0; i < voice.getNumSamples(); ++i) voice.setSample (c, i, f.processSample (voice.getSample (c, i)));
    }
    const auto refFile = tmp.getChildFile ("LEAD VOCAL ref 17-19.wav");
    writeWav (ref, refFile);

    SwellVocalCheckProcessor p;
    p.prepareToPlay (SR, 512);
    p.addFiles ({ refFile });
    for (int i = 0; i < 300 && p.anyAnalysisRunning(); ++i) pump (100);
    if (auto* pn = p.currentPanel(); pn != nullptr && ! pn->sources.empty())
    {
        vc::SourceMeta m = pn->sources[0].meta;
        m.genre = "R&B"; m.intent = "Lead intime"; m.artist = "Session FL"; m.year = "2026"; m.provenance = "Export FL Studio (consolidated)";
        p.updateMeta (pn->sources[0].id, m);
    }

    std::unique_ptr<SwellVocalCheckEditor> ed (dynamic_cast<SwellVocalCheckEditor*> (p.createEditor()));
    ed->applyZoom (100, false);
    play (p, voice, 0.0, 26.0);
    // stop right after an S so the fast marker is lit
    for (int tries = 0; tries < 60; ++tries)
    {
        play (p, voice, 26.0 + tries * 0.25, 0.25);
        SwellVocalCheckProcessor::UiData d; p.getUiData (d);
        bool fresh = false;
        for (auto& te : d.events) if (te.e.type == vc::Event::sibilant && d.now - te.t < 0.3) fresh = true;
        if (fresh) break;
    }
    ed->refresh();
    save (*ed, out.getChildFile ("vocal-check-100.png"));
    ed->applyZoom (75, false); ed->refresh();
    save (*ed, out.getChildFile ("vocal-check-75.png"));
    ed->applyZoom (100, false);
    ed->showDetails (vc::rowEq); ed->refresh();
    save (*ed, out.getChildFile ("vocal-check-details-eq.png"));
    ed->showDetails (vc::rowSat); ed->refresh();
    save (*ed, out.getChildFile ("vocal-check-details-sat.png"));
    ed->showDetails (-1);
    ed->showLibrary (true); ed->refresh();
    save (*ed, out.getChildFile ("vocal-check-references.png"));
    ed->showLibrary (false);
    std::printf ("advice: %s\n", ed->getAdvice().toRawUTF8());

    // factory R&B panel against the untouched take (shop visuals)
    {
        const auto take = loadJoined (folder, 20, 22);
        p.selectPanel ("rnb-intimate");
        play (p, take, 0.0, 26.0);
        for (int tries = 0; tries < 60; ++tries)
        {
            play (p, take, 26.0 + tries * 0.25, 0.25);
            SwellVocalCheckProcessor::UiData d; p.getUiData (d);
            bool fresh = false;
            for (auto& te : d.events) if (te.e.type == vc::Event::sibilant && d.now - te.t < 0.3) fresh = true;
            if (fresh) break;
        }
        ed->refresh();
        save (*ed, out.getChildFile ("vocal-check-rnb.png"));
        ed->showDetails (vc::rowEq); ed->refresh();
        save (*ed, out.getChildFile ("vocal-check-rnb-details-eq.png"));
        ed->showDetails (-1);
        ed->showLibrary (true); ed->refresh();
        save (*ed, out.getChildFile ("vocal-check-rnb-references.png"));
        ed->showLibrary (false);
        std::printf ("R&B advice: %s\n", ed->getAdvice().toRawUTF8());
    }
    ed.reset();
    tmp.deleteRecursively();
    return 0;
}
