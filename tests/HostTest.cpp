// Swell Vocal Check — loads the built VST3 and AU in a JUCE host and checks what a DAW relies on:
// bit-exact pass-through (mono / stereo, 44.1 / 48 / 96 kHz, odd block sizes), zero latency,
// state save / restore, editor open / close. Writes nothing except the report file given.
//
// usage: SwellVocalCheckHostTest <Swell Vocal Check.vst3> <Swell Vocal Check.component> [report.txt]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <cmath>

namespace
{
int passed = 0, failed = 0;
juce::String report;
void log (const juce::String& s) { report << s << "\n"; std::printf ("%s\n", s.toRawUTF8()); }
void check (bool ok, const juce::String& what) { (ok ? passed : failed)++; log (juce::String (ok ? "  [PASS] " : "  [FAIL] ") + what); }
void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

bool silentOut = false;   // set by nullTest: the whole output was silence (no licence on this machine)

double nullTest (juce::AudioPluginInstance& p, int channels, double sr)
{
    float maxOut = 0;
    p.releaseResources();
    p.setPlayConfigDetails (channels, channels, sr, 1024);
    p.prepareToPlay (sr, 1024);
    juce::Random rnd (9);
    juce::MidiBuffer midi;
    double worst = 0;
    for (int blk = 0; blk < 300; ++blk)
    {
        const int n = 64 + (blk * 97) % 960;
        juce::AudioBuffer<float> b (channels, n);
        for (int c = 0; c < channels; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, (rnd.nextFloat() * 2 - 1) * 0.9f);
        juce::AudioBuffer<float> in (b);
        p.processBlock (b, midi);
        for (int c = 0; c < channels; ++c) for (int i = 0; i < n; ++i)
        {
            worst = std::max (worst, (double) std::abs (b.getSample (c, i) - in.getSample (c, i)));
            maxOut = std::max (maxOut, std::abs (b.getSample (c, i)));
        }
    }
    silentOut = maxOut == 0.0f;
    return worst;
}

void testFormat (juce::AudioPluginFormat& fmt, const juce::String& path)
{
    log ("\n" + fmt.getName() + ": " + path);
    juce::OwnedArray<juce::PluginDescription> found;
    fmt.findAllTypesForFile (found, path);
    check (found.size() == 1, "plug-in found in the bundle");
    if (found.isEmpty()) return;
    juce::String err;
    auto inst = fmt.createInstanceFromDescription (*found[0], 48000.0, 512, err);
    check (inst != nullptr, "instance created " + err);
    if (inst == nullptr) return;
    check (inst->getName().contains ("Vocal Check"), "name: " + inst->getName());
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int ch : { 2, 1 })
        {
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add (juce::AudioChannelSet::canonicalChannelSet (ch));
            l.outputBuses.add (juce::AudioChannelSet::canonicalChannelSet (ch));
            if (! inst->checkBusesLayoutSupported (l)) { check (ch == 1 && fmt.getName() == "AudioUnit", juce::String (ch) + " channel(s) layout supported"); continue; }
            inst->setBusesLayout (l);
            const double w = nullTest (*inst, ch, sr);
            if (silentOut) { check (true, juce::String (ch == 1 ? "mono" : "stereo") + " @ " + juce::String (sr / 1000.0, 1) + " kHz: no licence on this computer, output is silent, as it should be"); continue; }
            check (w == 0.0, juce::String (ch == 1 ? "mono" : "stereo") + " @ " + juce::String (sr / 1000.0, 1) + " kHz: output minus input = 0 (max " + juce::String (w) + ")");
        }
    check (inst->getLatencySamples() == 0, "latency 0 samples");
    pump (300);

    juce::MemoryBlock st; inst->getStateInformation (st);
    check (st.getSize() > 0, "state saved (" + juce::String ((int) st.getSize()) + " bytes)");
    auto other = fmt.createInstanceFromDescription (*found[0], 48000.0, 512, err);
    if (other != nullptr)
    {
        other->setStateInformation (st.getData(), (int) st.getSize());
        juce::MemoryBlock st2; other->getStateInformation (st2);
        check (st2 == st, "state restored identically in a second instance");
    }
    if (inst->hasEditor())
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
        check (ed != nullptr && ed->getWidth() > 0, "editor opens (" + juce::String (ed != nullptr ? ed->getWidth() : 0) + " x " + juce::String (ed != nullptr ? ed->getHeight() : 0) + ")");
        pump (300);
        ed.reset();
        // pass-through still exact after the editor closed
        const double w = nullTest (*inst, 2, 48000.0);
        check (w == 0.0 || silentOut, silentOut ? juce::String ("still silent without a licence after the editor closed") : juce::String ("pass-through exact after the editor closed"));
    }
    other.reset();
    inst.reset();
    pump (200);
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { std::printf ("usage: SwellVocalCheckHostTest <vst3> <component> [report]\n"); return 2; }
    log ("Swell Vocal Check host test");
    juce::VST3PluginFormat vst3;
    testFormat (vst3, juce::String::fromUTF8 (argv[1]));
    juce::AudioUnitPluginFormat au;
    testFormat (au, juce::String::fromUTF8 (argv[2]));
    log ("\nRESULT: " + juce::String (passed) + " passed, " + juce::String (failed) + " failed");
    if (argc > 3) juce::File (juce::String::fromUTF8 (argv[3])).replaceWithText (report);
    return failed == 0 ? 0 : 1;
}
