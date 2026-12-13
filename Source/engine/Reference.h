// Swell Vocal Check — references: sources (imported lead vocals), panels (groups of sources),
// library file, and the background analysis of a file with the live engine.
#pragma once
#include "VocalEngine.h"
#include <juce_data_structures/juce_data_structures.h>
#include <functional>

namespace vc
{
enum class Origin { sessionExport, mixedBounce, aiExtraction };   // AI extractions never count in a panel

struct SourceMeta
{
    juce::String genre, intent, artist, year, provenance;
    Origin origin = Origin::sessionExport;
    bool reverb = false, delay = false, doubles = false;
};

struct Source
{
    enum class Status { pending, analysing, ready, failed };
    juce::String id, path, name;
    SourceMeta meta;
    Status status = Status::pending;
    float progress = 0;
    juce::String error;
    Summary summary;

    bool fileMissing() const { return ! juce::File (path).existsAsFile(); }
    bool counts() const { return status == Status::ready && meta.origin != Origin::aiExtraction && summary.usable(); }
};

struct Range
{
    bool valid = false;
    float lo = 0, hi = 0, centre = 0;
    int n = 0;                         // sources behind it
    bool singleSource() const { return n == 1; }
};

float tolerance (Metric);              // half-width used around a single source / added around a panel's spread

struct Panel
{
    juce::String id, name;
    std::vector<Source> sources;

    int usableCount() const;
    Range range (Metric) const;        // across sources, one vote each (a 4-minute file weighs as much as a 20-second one)
    juce::String period() const;       // "2019–2024", "2021" or empty
    float usableSeconds() const;
    Source* find (const juce::String& sourceId);
};

juce::ValueTree toTree (const Panel&);
Panel panelFromTree (const juce::ValueTree&);

class Library
{
public:
    Library();
    std::vector<Panel> panels;

    juce::StringArray hiddenFactory;   // factory sources the user removed (they stay removed)

    // the five starting panels, with the factory references measured from purchased packs
    static std::vector<Panel> defaultPanels();
    static bool isDefaultPanel (const juce::String& panelId);
    static bool isFactorySource (const juce::String& sourceId) { return sourceId.startsWith ("factory-"); }
    void removeSource (Panel&, const juce::String& sourceId);
    Panel* find (const juce::String& panelId);
    juce::ValueTree toTree() const;
    void fromTree (const juce::ValueTree&);
    bool load (const juce::File&);
    bool save (const juce::File&) const;
};

// Reads a WAV / AIFF and measures it with the same engine as the live signal.
// progress(0..1) returning false cancels. Runs on a background thread.
Summary analyseFile (const juce::File&, const std::function<bool (float)>& progress, juce::String& error);

// A source error as shown to the user: errors are stored in French and displayed in the interface language.
juce::String errorText (const juce::String& storedError);

juce::String newId();
bool isSupportedAudioFile (const juce::File&);
}
