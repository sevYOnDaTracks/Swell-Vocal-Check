// Swell Vocal Check — short history (last 16 s): level of your voice, and the events on three lanes
// (S, SAT, DYN) to find the syllable again. Hover = measure, unit and moment.
#pragma once
#include "SwellNavyUi.h"
#include "PluginProcessor.h"

namespace vcui
{
class HistoryComponent final : public juce::Component
{
public:
    HistoryComponent();
    void setData (const SwellVocalCheckProcessor::UiData&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static juce::String describe (const vc::Event&, double ageSeconds);   // also used by the tests
    static constexpr double windowSec = 16.0;

private:
    juce::Rectangle<float> plotArea() const;
    float xFor (double t) const;
    float laneY (vc::Event::Type) const;
    std::vector<SwellVocalCheckProcessor::TimedEvent> events;
    std::vector<float> levels;
    double now = 0, hop = 0.0107;
    float sibHi = 1000.f;      // panel upper bound for the S contrast (absolute dB), 1000 = none
    int hovered = -1;
    double hoveredT = -1; int hoveredType = -1;
};
}
