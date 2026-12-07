#include "Judge.h"
#include <cmath>

namespace vc
{
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

juce::String fmt (float v, int decimals, bool sign)
{
    juce::String s = decimals <= 0 ? juce::String (juce::roundToInt (std::abs (v))) : juce::String (std::abs (v), decimals);
    if (v < 0 && s.getDoubleValue() != 0.0) s = u8 ("\xe2\x88\x92") + s;     // real minus sign
    else if (sign && s.getDoubleValue() != 0.0) s = "+" + s;
    return s.replaceCharacter ('.', ',');
}

namespace
{
const float kSpan[numRows] { 6.f, 6.f, 10.f, 6.f };
const float kMargin[numRows] { 0.5f, 0.5f, 1.0f, 0.8f };
const char* kBandName[numBands] { "Corps", "Bas-m\xc3\xa9" "dium", "M\xc3\xa9" "dium", "Pr\xc3\xa9sence", "Air" };
const char* kBandZone[numBands] { "100\xe2\x80\x93" "250 Hz", "250\xe2\x80\x93" "700 Hz", "0,7\xe2\x80\x93" "2 kHz", "2\xe2\x80\x93" "6 kHz", "6\xe2\x80\x93" "16 kHz" };
}

Metric Judge::rowMetric (Row r)
{
    switch (r) { case rowEq: return mTilt; case rowDyn: return mCrest; case rowSib: return mSibContrast; default: return mGrain; }
}

void Judge::setRanges (const std::array<Range, numMetrics>& r) { ranges = r; reset(); }
void Judge::reset() { tracks = {}; adviceRow = -1; adviceSec = 0; advice = {}; }

Verdict Judge::update (const Snapshot& s, double dt)
{
    Verdict v;
    v.ranges = ranges;
    const float step = s.paused ? 0.f : (float) dt;

    for (int r = 0; r < numRows; ++r)
    {
        auto& rv = v.rows[(size_t) r];
        auto& t = tracks[(size_t) r];
        const Metric m = rowMetric ((Row) r);
        const Range& g = ranges[(size_t) m];
        rv.span = kSpan[r];
        rv.hasRef = g.valid;
        rv.ready = s.ready[(size_t) m];
        if (! rv.hasRef || ! rv.ready) { t = {}; rv.state = RowView::unknown; continue; }

        const float x = s.value[(size_t) m];
        if (r == rowDyn || r == rowSat) { rv.dev = g.centre - x; rv.lo = g.centre - g.hi; rv.hi = g.centre - g.lo; }   // right = denser / more grain (smaller crest)
        else { rv.dev = x - g.centre; rv.lo = g.lo - g.centre; rv.hi = g.hi - g.centre; }

        const float mg = kMargin[r];
        RowView::State raw;
        if (rv.dev > rv.hi + mg) raw = RowView::above;
        else if (rv.dev < rv.lo - mg) raw = RowView::below;
        else if (rv.dev >= rv.lo + 0.5f * mg && rv.dev <= rv.hi - 0.5f * mg) raw = RowView::within;
        else if (rv.hi - rv.lo < mg && std::abs (rv.dev - 0.5f * (rv.lo + rv.hi)) < 0.25f * (rv.hi - rv.lo)) raw = RowView::within;
        else raw = t.state == RowView::unknown ? RowView::within : t.state;   // grey zone: keep the current state

        if (t.state == RowView::unknown) { t.state = raw; t.pending = raw; t.heldSec = 0; }
        else if (raw == t.state) { t.pending = raw; t.pendingSec = 0; }
        else
        {
            if (raw != t.pending) { t.pending = raw; t.pendingSec = 0; }
            t.pendingSec += step;
            const float need = raw == RowView::within ? 1.5f : 1.0f;
            if (t.pendingSec >= need) { t.state = raw; t.heldSec = 0; t.pendingSec = 0; }
        }
        t.heldSec += step;
        rv.state = t.state; rv.heldSec = t.heldSec;
    }

    // one piece of advice: hard evidence first (flat tops), then the clearest stable gap
    int best = -1; float bestScore = 0;
    if (s.clip == Snapshot::clipLikely) { best = rowSat; bestScore = 100; }
    for (int r = 0; r < numRows && bestScore < 100; ++r)
    {
        const auto& rv = v.rows[(size_t) r];
        if ((rv.state != RowView::above && rv.state != RowView::below) || rv.heldSec < 2.0f) continue;
        const float excess = rv.state == RowView::above ? rv.dev - rv.hi : rv.lo - rv.dev;
        const float score = excess / rv.span;
        if (score > bestScore) { bestScore = score; best = r; }
    }
    adviceSec += step;
    const bool currentStillValid = adviceRow >= 0 && (adviceRow == rowSat ? (s.clip == Snapshot::clipLikely || v.rows[rowSat].state == RowView::above || v.rows[rowSat].state == RowView::below)
                                                                          : (v.rows[(size_t) adviceRow].state == RowView::above || v.rows[(size_t) adviceRow].state == RowView::below));
    if (! currentStillValid || (best != adviceRow && adviceSec > 4.0f))
    {
        if (best != adviceRow) adviceSec = 0;
        adviceRow = best;
    }
    if (! s.paused || advice.isEmpty()) advice = adviceRow >= 0 ? adviceFor ((Row) adviceRow, v.rows[(size_t) adviceRow], s) : juce::String();
    v.advice = advice; v.adviceRow = adviceRow;
    return v;
}

juce::String Judge::adviceFor (Row r, const RowView& rv, const Snapshot& s) const
{
    const bool up = rv.state == RowView::above;
    switch (r)
    {
        case rowEq:
        {
            // the band furthest outside its panel range, in the direction of the gap
            int band = -1; float worst = 0;
            for (int b = 0; b < numBands; ++b)
            {
                const Range& g = ranges[(size_t) b];
                if (! g.valid || ! s.ready[(size_t) b]) continue;
                const float x = s.value[(size_t) b];
                const float out = x > g.hi ? x - g.hi : (x < g.lo ? x - g.lo : 0.f);
                if (std::abs (out) > std::abs (worst)) { worst = out; band = b; }
            }
            if (band >= 0)
                return u8 (kBandName[band]) + (worst > 0 ? u8 (" au-dessus") : u8 (" en dessous"))
                       + u8 (" du panel sur ces phrases. \xc3\x89" "coute la zone ") + u8 (kBandZone[band]) + ".";
            return up ? u8 ("Voix plus brillante que le panel. Un choix possible ; sinon, \xc3\xa9" "coute 2\xe2\x80\x93" "6 kHz.")
                      : u8 ("Voix plus sombre que le panel. Un choix possible ; sinon, \xc3\xa9" "coute 2\xe2\x80\x93" "6 kHz.");
        }
        case rowDyn:
        {
            const Range& d = ranges[mDensity];
            const bool dense = d.valid && s.ready[mDensity] && s.value[mDensity] > d.hi;
            if (up) return dense ? u8 ("Voix constamment dense : peu d'\xc3\xa9" "cart entre syllabes, plus que la plupart des r\xc3\xa9" "f\xc3\xa9rences.")
                                 : u8 ("Attaques plus aplaties que la plupart des r\xc3\xa9" "f\xc3\xa9rences. Si elles manquent de vie, all\xc3\xa8ge la compression en amont.");
            return u8 ("Plus d'\xc3\xa9" "cart cr\xc3\xaa" "te / niveau que le panel : des syllabes risquent de passer sous le mix.");
        }
        case rowSib:
        {
            if (up)
            {
                if (s.ready[mSibFreq])
                {
                    const float f = s.value[mSibFreq] / 1000.f;
                    const int lo = std::max (3, (int) std::floor (f - 1.0f)), hi = (int) std::ceil (f + 1.0f);
                    return u8 ("Les S d\xc3\xa9passent r\xc3\xa9guli\xc3\xa8rement la plage du panel. \xc3\x89" "coute la zone ")
                           + juce::String (lo) + u8 ("\xe2\x80\x93") + juce::String (hi) + u8 (" kHz sur le prochain passage.");
                }
                return u8 ("Les S d\xc3\xa9passent r\xc3\xa9guli\xc3\xa8rement la plage du panel.");
            }
            return u8 ("S plus discrets que le panel : le de-esser en fait peut-\xc3\xaatre trop.");
        }
        case rowSat:
        default:
        {
            if (s.clip == Snapshot::clipLikely)
                return u8 ("Sommets \xc3\xa9" "cr\xc3\xaat\xc3\xa9s sur ce passage (") + juce::String (s.clipRuns)
                       + u8 (" plateaux au m\xc3\xaame niveau). V\xc3\xa9rifie le gain avant le dernier plugin.");
            if (up) return u8 ("Plus de grain harmonique que le panel (estimation). Choix artistique ou saturation \xc3\xa0 doser.");
            return u8 ("Moins de grain harmonique que le panel (estimation).");
        }
    }
}
}
