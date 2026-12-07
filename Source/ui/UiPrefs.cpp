#include "UiPrefs.h"
#include <juce_data_structures/juce_data_structures.h>

namespace swell::ui
{
namespace
{
juce::File& overrideFile() { static juce::File f; return f; }

std::unique_ptr<juce::PropertiesFile> open()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Swell Vocal Check";
    o.folderName = "Swell-audio";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    o.millisecondsBeforeSaving = -1;
    if (overrideFile() != juce::File()) return std::make_unique<juce::PropertiesFile> (overrideFile(), o);
    return std::make_unique<juce::PropertiesFile> (o);
}
}

juce::File getPrefsFile() { return open()->getFile(); }
void setPrefsFileForTesting (const juce::File& f) { overrideFile() = f; }

int loadZoomPercent()
{
    const int z = open()->getIntValue ("zoom", 100);
    return (z == 75 || z == 100 || z == 125) ? z : 100;
}

void saveZoomPercent (int percent)
{
    auto p = open();
    if (p->getIntValue ("zoom", -1) == percent) return;
    p->setValue ("zoom", percent);
    p->saveIfNeeded();
}
}
