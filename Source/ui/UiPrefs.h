// Swell Vocal Check — machine preferences (zoom), never stored in presets or sessions.
// Message thread only. Tests redirect the file so they never touch the user's settings folder.
#pragma once
#include <juce_core/juce_core.h>

namespace swell::ui
{
int  loadZoomPercent();                 // 100 when missing or not 75 / 100 / 125
void saveZoomPercent (int percent);
juce::File getPrefsFile();              // ~/Library/Application Support/Swell-audio/Swell Vocal Check.settings
void setPrefsFileForTesting (const juce::File&);
}
