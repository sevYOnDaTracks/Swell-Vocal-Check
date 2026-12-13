#include "Rows.h"
#include "SwellLang.h"

namespace vcui
{
using namespace swellui;

juce::Colour stateColour (vc::RowView::State s)
{
    switch (s)
    {
        case vc::RowView::above: case vc::RowView::below: return caution;
        case vc::RowView::within: return cyan;
        default: return textFaint;
    }
}

void drawTrack (juce::Graphics& g, juce::Rectangle<float> a, const vc::RowView& v, bool paused,
                const juce::String& leftWord, const juce::String& rightWord, float labelSize)
{
    const float cy = a.getY() + 14.f;
    const float x0 = a.getX(), x1 = a.getRight();
    auto toX = [&] (float d) { return juce::jmap (juce::jlimit (-v.span, v.span, d), -v.span, v.span, x0, x1); };

    // axis
    g.setColour (juce::Colours::white.withAlpha (.09f));
    g.fillRoundedRectangle (x0, cy - 1.f, x1 - x0, 2.f, 1.f);
    for (int i = -2; i <= 2; ++i)
    {
        if (i == 0) continue;
        const float x = toX (v.span * (float) i / 2.f);
        g.setColour (juce::Colours::white.withAlpha (.08f));
        g.drawVerticalLine (juce::roundToInt (x), cy - 4.f, cy + 4.f);
    }
    text1 (g, leftWord, { x0, cy + 11.f, 160.f, 15.f }, labelFont (labelSize - 1.f), textFaint, juce::Justification::centredLeft);
    text1 (g, rightWord, { x1 - 160.f, cy + 11.f, 160.f, 15.f }, labelFont (labelSize - 1.f), textFaint, juce::Justification::centredRight);

    if (! v.hasRef) return;

    // panel range: discreet slate band, centre tick
    const float lx = toX (v.lo), hx = toX (v.hi);
    g.setColour (slate.withAlpha (.55f));
    g.fillRoundedRectangle (lx, cy - 7.f, std::max (4.f, hx - lx), 14.f, 7.f);
    g.setColour (juce::Colours::white.withAlpha (.42f));
    g.drawVerticalLine (juce::roundToInt (toX (0.f)), cy - 9.f, cy + 9.f);
    text1 (g, swell::tr ("REF.", "RÉF.", "REF."), { toX (0.f) - 30.f, cy + 11.f, 60.f, 15.f }, labelFont (labelSize - 1.f), textFaint);

    if (! v.ready) return;
    const float x = toX (v.dev);
    const auto col = stateColour (v.state).withMultipliedAlpha (paused ? .45f : 1.f);
    g.setColour (col.withAlpha (paused ? .07f : .16f));
    g.fillEllipse (x - 12.f, cy - 12.f, 24.f, 24.f);
    g.setColour (col);
    g.fillEllipse (x - 6.5f, cy - 6.5f, 13.f, 13.f);
    g.setColour (juce::Colours::white.withAlpha (paused ? .35f : .85f));
    g.drawEllipse (x - 6.5f, cy - 6.5f, 13.f, 13.f, 1.4f);
    // off-scale: small arrow at the edge
    if (std::abs (v.dev) > v.span)
    {
        juce::Path p;
        const float s = v.dev > 0 ? 1.f : -1.f, ex = v.dev > 0 ? x1 + 9.f : x0 - 9.f;
        p.addTriangle (ex + 5.f * s, cy, ex - 2.f * s, cy - 5.f, ex - 2.f * s, cy + 5.f);
        g.fillPath (p);
    }
}

RowComponent::RowComponent (vc::Row r, juce::String t, juce::String s, juce::String l, juce::String rw)
    : row (r), title (std::move (t)), sub (std::move (s)), left (std::move (l)), right (std::move (rw))
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void RowComponent::setData (const vc::RowView& v, bool p, const juce::String& a, const juce::String& b, juce::Colour c)
{
    view = v; paused = p; r1 = a; r2 = b; r1Colour = c;
    repaint();
}

void RowComponent::setFlash (float amount, juce::Colour c, const juce::String& label)
{
    if (std::abs (amount - flash) < 0.01f && label == flashLabel) return;
    flash = amount; flashColour = c; flashLabel = label;
    repaint();
}

void RowComponent::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const bool hot = isMouseOver (true);
    g.setColour (hot ? panelHi.withAlpha (.55f) : panel.withAlpha (.55f));
    g.fillRoundedRectangle (b, 6.f);
    g.setColour (juce::Colours::white.withAlpha (hot ? .12f : .06f));
    g.drawRoundedRectangle (b.reduced (.5f), 6.f, 1.f);

    // name
    text1 (g, title, { 18.f, 12.f, 110.f, 26.f }, labelFont (21.f), hot ? text : text.withAlpha (.92f), juce::Justification::centredLeft);
    text1 (g, sub, { 18.f, 38.f, 120.f, 16.f }, labelFont (11.5f), textDim, juce::Justification::centredLeft);

    // track
    const juce::Rectangle<float> track ((float) trackX, 13.f, (float) trackW, 44.f);
    if (noRef)
    {
        vc::RowView empty; empty.span = view.span;
        drawTrack (g, track, empty, paused, left, right);
        text1 (g, swell::tr ("Add a reference", "Ajouter une référence", "Añade una referencia"), { track.getX(), 2.f, track.getWidth(), 22.f }, font (12.5f), textFaint);
    }
    else drawTrack (g, track, view, paused, left, right);

    // fast marker
    const float fx = (float) (trackX + trackW) + 34.f, fy = 27.f;
    if (flash > 0.01f)
    {
        g.setColour (flashColour.withAlpha (.20f * flash));
        g.fillRoundedRectangle (fx - 22.f, fy - 12.f, 44.f, 24.f, 12.f);
        g.setColour (flashColour.withAlpha (juce::jlimit (0.f, 1.f, .35f + flash)));
        g.drawRoundedRectangle (fx - 22.f, fy - 12.f, 44.f, 24.f, 12.f, 1.2f);
        text1 (g, flashLabel, { fx - 22.f, fy - 12.f, 44.f, 24.f }, font (12.5f, true), flashColour.withAlpha (juce::jlimit (0.f, 1.f, .4f + flash)));
    }
    else
    {
        g.setColour (juce::Colours::white.withAlpha (.06f));
        g.drawRoundedRectangle (fx - 22.f, fy - 12.f, 44.f, 24.f, 12.f, 1.f);
    }

    // readouts
    const float rx = (float) (trackX + trackW) + 74.f, rw = b.getWidth() - rx - 14.f;
    text1 (g, r1, { rx, 12.f, rw, 22.f }, font (15.f), r1Colour, juce::Justification::centredLeft);
    text1 (g, r2, { rx, 36.f, rw, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);
}
}
