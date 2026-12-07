// Swell Vocal Check — the four rows (EQ, DYN, S, SAT): a discreet panel range, a cursor for your voice,
// a fast marker for the event you just heard, two short readouts. Click = details.
#pragma once
#include "SwellNavyUi.h"
#include "engine/Judge.h"

namespace vcui
{
using swellui::utf8;

// track shared by the rows and the details panel
void drawTrack (juce::Graphics&, juce::Rectangle<float> area, const vc::RowView&, bool paused,
                const juce::String& leftWord, const juce::String& rightWord, float labelSize = 12.f);
juce::Colour stateColour (vc::RowView::State);

class RowComponent final : public juce::Component, public juce::SettableTooltipClient
{
public:
    RowComponent (vc::Row, juce::String title, juce::String sub, juce::String leftWord, juce::String rightWord);
    void setData (const vc::RowView&, bool paused, const juce::String& readout1, const juce::String& readout2, juce::Colour readout1Colour);
    void setFlash (float amount, juce::Colour c, const juce::String& label);   // fast marker, 0 = off
    void setNoReference (bool b) { if (noRef != b) { noRef = b; repaint(); } }
    std::function<void()> onClick;
    vc::Row getRow() const { return row; }

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }

    static constexpr int trackX = 150, trackW = 500;

private:
    vc::Row row;
    juce::String title, sub, left, right, r1, r2, flashLabel;
    juce::Colour r1Colour = swellui::text, flashColour = swellui::cyan;
    vc::RowView view;
    bool paused = true, noRef = true;
    float flash = 0;
};
}
