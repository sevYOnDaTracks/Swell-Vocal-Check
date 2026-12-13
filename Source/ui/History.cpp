#include "History.h"
#include "SwellLang.h"

namespace vcui
{
using namespace swellui;

HistoryComponent::HistoryComponent() {}

void HistoryComponent::setData (const SwellVocalCheckProcessor::UiData& d)
{
    events = d.events; levels = d.levels; now = d.now; hop = d.levelHopSec;
    const auto& r = d.verdict.ranges[vc::mSibContrast];
    sibHi = r.valid ? r.hi : 1000.f;
    hovered = -1;
    if (hoveredT >= 0)
        for (int i = 0; i < (int) events.size(); ++i)
            if (events[(size_t) i].t == hoveredT && (int) events[(size_t) i].e.type == hoveredType) hovered = i;
    repaint();
}

juce::Rectangle<float> HistoryComponent::plotArea() const { return getLocalBounds().toFloat().withTrimmedLeft (64.f).withTrimmedBottom (20.f).withTrimmedTop (6.f); }
float HistoryComponent::xFor (double t) const
{
    const auto a = plotArea();
    return a.getRight() - (float) ((now - t) / windowSec) * a.getWidth();
}
float HistoryComponent::laneY (vc::Event::Type t) const
{
    const auto a = plotArea();
    const float h = a.getHeight() / 3.f;
    const int lane = t == vc::Event::sibilant ? 0 : (t == vc::Event::isolatedPeak ? 2 : 1);
    return a.getY() + h * ((float) lane + .5f);
}

juce::String HistoryComponent::describe (const vc::Event& e, double age)
{
    juce::String when;
    if (e.hostSeconds >= 0)
    {
        const int m = (int) (e.hostSeconds / 60.0);
        const double s = e.hostSeconds - 60.0 * m;
        when = swell::tr ("at ", "à ", "en ") + juce::String (m) + ":" + (s < 10 ? "0" : "") + vc::fmt ((float) s, 1);
    }
    else when = swell::tr ("", "il y a ", "hace ") + vc::fmt ((float) age, 1) + swell::tr (" s ago", " s", " s");
    switch (e.type)
    {
        case vc::Event::sibilant:
            return "S " + utf8 ("\xc2\xb7 ") + vc::fmt (e.freqHz / 1000.f, 1) + utf8 (" kHz \xc2\xb7 ") + vc::fmt (e.value, 1, true)
                   + swell::tr (" dB vs vowels · ", " dB vs voyelles · ", " dB vs vocales · ") + juce::String (juce::roundToInt (e.durationMs)) + utf8 (" ms \xe2\x80\x94 ") + when;
        case vc::Event::peak:
            return swell::tr ("Peak ", "Crête ", "Pico ") + vc::fmt (e.value, 1) + utf8 (" dBFS \xc2\xb7 true peak ") + vc::fmt (e.extra, 1) + utf8 (" dBTP \xe2\x80\x94 ") + when;
        case vc::Event::clip:
            return swell::tr ("Clipping flat runs: ", "Plateaux d'écrêtage : ", "Mesetas de recorte: ") + juce::String (juce::roundToInt (e.value)) + swell::tr (" at ", " à ", " a ") + vc::fmt (e.extra, 2)
                   + utf8 (" dBFS \xe2\x80\x94 ") + when;
        case vc::Event::isolatedPeak:
        default:
            return swell::tr ("Isolated peak: ", "Pointe isolée : ", "Pico aislado: ") + vc::fmt (e.value, 1, true)
                   + swell::tr (" dB above the usual peaks — ", " dB au-dessus des crêtes habituelles — ", " dB por encima de los picos habituales — ") + when;
    }
}

void HistoryComponent::paint (juce::Graphics& g)
{
    const auto a = plotArea();
    drawPlotFrame (g, a);
    const float h = a.getHeight() / 3.f;
    const char* lanes[] { "S", "SAT", "DYN" };
    for (int i = 0; i < 3; ++i)
    {
        text1 (g, lanes[i], { 0.f, a.getY() + h * (float) i, 56.f, h }, labelFont (11.5f), textDim, juce::Justification::centredRight);
        if (i > 0) { g.setColour (juce::Colours::white.withAlpha (.05f)); g.drawHorizontalLine (juce::roundToInt (a.getY() + h * (float) i), a.getX(), a.getRight()); }
    }
    // seconds grid
    for (int s = 0; s <= (int) windowSec; s += 4)
    {
        const float x = a.getRight() - (float) s / (float) windowSec * a.getWidth();
        g.setColour (juce::Colours::white.withAlpha (.05f)); g.drawVerticalLine (juce::roundToInt (x), a.getY(), a.getBottom());
        if (s == 0) text1 (g, swell::tr ("now", "maintenant", "ahora"), { x - 90.f, a.getBottom() + 3.f, 90.f, 16.f }, font (11.5f), textFaint, juce::Justification::centredRight);
        else if (s == (int) windowSec) text1 (g, utf8 ("\xe2\x88\x92") + juce::String (s) + " s", { x, a.getBottom() + 3.f, 80.f, 16.f }, font (11.5f), textFaint, juce::Justification::centredLeft);
        else text1 (g, utf8 ("\xe2\x88\x92") + juce::String (s) + " s", { x - 40.f, a.getBottom() + 3.f, 80.f, 16.f }, font (11.5f), textFaint);
    }

    // level of the voice (slate), so an event can be matched to a syllable
    if (! levels.empty())
    {
        g.saveState();
        g.reduceClipRegion (a.toNearestInt());
        juce::Path p;
        const double t0 = now - hop * (double) levels.size();
        bool started = false;
        for (size_t i = 0; i < levels.size(); ++i)
        {
            const double t = t0 + hop * (double) (i + 1);
            if (now - t > windowSec) continue;
            const float lv = juce::jlimit (-70.f, 0.f, std::isfinite (levels[i]) ? levels[i] : -70.f);
            const float y = a.getBottom() - (lv + 70.f) / 70.f * a.getHeight();
            const float x = xFor (t);
            if (! started) { p.startNewSubPath (x, a.getBottom()); started = true; }
            p.lineTo (x, y);
        }
        if (started)
        {
            p.lineTo (a.getRight(), a.getBottom()); p.closeSubPath();
            g.setColour (slate.withAlpha (.28f)); g.fillPath (p);
        }
        g.restoreState();
    }

    // events
    for (int i = 0; i < (int) events.size(); ++i)
    {
        const auto& te = events[(size_t) i];
        if (now - te.t > windowSec || te.t > now + 0.5) continue;
        const float x = xFor (te.t), y = laneY (te.e.type);
        const bool hot = i == hovered;
        juce::Colour c = cyan;
        float r = 4.f;
        switch (te.e.type)
        {
            case vc::Event::sibilant: c = te.e.value > sibHi ? caution : cyan; r = 3.f + juce::jlimit (0.f, 4.f, (te.e.value - 10.f) / 5.f); break;
            case vc::Event::peak: c = te.e.value > -0.3f ? caution : textDim; break;
            case vc::Event::clip: c = danger; r = 5.f; break;
            case vc::Event::isolatedPeak: c = caution.withAlpha (.8f); break;
        }
        if (hot) { g.setColour (c.withAlpha (.25f)); g.fillEllipse (x - r - 5.f, y - r - 5.f, 2.f * r + 10.f, 2.f * r + 10.f); }
        g.setColour (c);
        if (te.e.type == vc::Event::clip)
        {
            juce::Path d; d.addQuadrilateral (x, y - r, x + r, y, x, y + r, x - r, y); g.fillPath (d);
        }
        else if (te.e.type == vc::Event::peak || te.e.type == vc::Event::isolatedPeak)
        {
            juce::Path t; t.addTriangle (x, y - r - 1.f, x + r, y + r - 1.f, x - r, y + r - 1.f); g.fillPath (t);
        }
        else g.fillEllipse (x - r, y - r, 2.f * r, 2.f * r);
    }

    if (events.empty() && levels.empty())
        text1 (g, swell::tr ("Start playback: S sounds, peaks and spikes will show here.", "Lance la lecture : les S, crêtes et pointes s'afficheront ici.",
                             "Inicia la reproducción: las S, los picos y las puntas aparecerán aquí."), a, font (13.f), textFaint);

    // hover bubble next to the event
    if (hovered >= 0)
    {
        const auto& te = events[(size_t) hovered];
        const auto s = describe (te.e, now - te.t);
        const float w = juce::GlyphArrangement::getStringWidth (font (13.f), s) + 22.f;
        const float x = juce::jlimit (a.getX() + 2.f, a.getRight() - w - 2.f, xFor (te.t) - w * .5f);
        const float ly = laneY (te.e.type);
        const float y = ly > a.getCentreY() ? ly - 40.f : ly + 14.f;
        g.setColour (panelHi); g.fillRoundedRectangle (x, y, w, 26.f, 5.f);
        g.setColour (juce::Colours::white.withAlpha (.16f)); g.drawRoundedRectangle (x, y, w, 26.f, 5.f, 1.f);
        text1 (g, s, { x, y, w, 26.f }, font (13.f), text);
    }
}

void HistoryComponent::mouseMove (const juce::MouseEvent& e)
{
    int best = -1; float bestD = 10.f;
    for (int i = 0; i < (int) events.size(); ++i)
    {
        const auto& te = events[(size_t) i];
        if (now - te.t > windowSec) continue;
        const float d = e.position.getDistanceFrom ({ xFor (te.t), laneY (te.e.type) });
        if (d < bestD) { bestD = d; best = i; }
    }
    if (best != hovered)
    {
        hovered = best;
        hoveredT = best >= 0 ? events[(size_t) best].t : -1; hoveredType = best >= 0 ? (int) events[(size_t) best].e.type : -1;
        repaint();
    }
}

void HistoryComponent::mouseExit (const juce::MouseEvent&) { hoveredT = -1; if (hovered >= 0) { hovered = -1; repaint(); } }
}
