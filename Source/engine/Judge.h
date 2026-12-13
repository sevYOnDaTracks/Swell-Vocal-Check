// Swell Vocal Check — compares the live (slow) indicators with the selected panel.
// Hysteresis: a row changes state only after the new state held for a while on active voice;
// nothing moves during silence or breaths. At most one piece of advice at a time.
#pragma once
#include "Reference.h"

namespace vc
{
enum Row { rowEq, rowDyn, rowSib, rowSat, numRows };

struct RowView
{
    enum State { unknown, within, above, below };
    bool hasRef = false, ready = false;
    float dev = 0;            // my voice relative to the panel centre, oriented: right = brighter / denser / more S / more grain
    float lo = 0, hi = 0;     // panel range, same orientation, relative to the centre
    float span = 6;           // axis half-width
    State state = unknown;
    float heldSec = 0;        // time in the current state (active voice)
};

struct Verdict
{
    std::array<RowView, numRows> rows;
    juce::String advice;      // empty = nothing to say
    int adviceRow = -1;
    std::array<Range, numMetrics> ranges;   // copy of the panel ranges used
};

juce::String fmt (float v, int decimals = 1, bool sign = false);   // decimal comma in French and Spanish, point in English
juce::String u8 (const char*);

class Judge
{
public:
    void setRanges (const std::array<Range, numMetrics>&);
    void reset();
    Verdict update (const Snapshot&, double dtSeconds);
    static Metric rowMetric (Row r);

private:
    struct Track { RowView::State state = RowView::unknown, pending = RowView::unknown; float pendingSec = 0, heldSec = 0; };
    juce::String adviceFor (Row, const RowView&, const Snapshot&) const;
    std::array<Range, numMetrics> ranges {};
    std::array<Track, numRows> tracks {};
    int adviceRow = -1; float adviceSec = 0; juce::String advice;
};
}
