#include "Judge.h"
#include "SwellLang.h"
#include <cmath>

namespace vc
{
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

juce::String fmt (float v, int decimals, bool sign)
{
    juce::String s = decimals <= 0 ? juce::String (juce::roundToInt (std::abs (v))) : juce::String (std::abs (v), decimals);
    if (v < 0 && s.getDoubleValue() != 0.0) s = u8 ("\xe2\x88\x92") + s;     // real minus sign
    else if (sign && s.getDoubleValue() != 0.0) s = "+" + s;
    return swell::language() == swell::Lang::en ? s : s.replaceCharacter ('.', ',');   // decimal comma in French and Spanish
}

namespace
{
const float kSpan[numRows] { 6.f, 6.f, 10.f, 6.f };
const float kMargin[numRows] { 0.5f, 0.5f, 1.0f, 0.8f };
juce::String bandName (int b)
{
    switch (b)
    {
        case 0:  return swell::tr ("Body", "Corps", "Cuerpo");
        case 1:  return swell::tr ("Low-mids", "Bas-médium", "Medios graves");
        case 2:  return swell::tr ("Mids", "Médium", "Medios");
        case 3:  return swell::tr ("Presence", "Présence", "Presencia");
        default: return swell::tr ("Air", "Air", "Aire");
    }
}
juce::String bandZone (int b)
{
    switch (b)
    {
        case 0:  return u8 ("100\xe2\x80\x93" "250 Hz");
        case 1:  return u8 ("250\xe2\x80\x93" "700 Hz");
        case 2:  return swell::tr ("0.7–2 kHz", "0,7–2 kHz", "0,7–2 kHz");
        case 3:  return u8 ("2\xe2\x80\x93" "6 kHz");
        default: return u8 ("6\xe2\x80\x93" "16 kHz");
    }
}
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
                return bandName (band)
                       + (worst > 0 ? swell::tr (" above the panel on these phrases. Check the ", " au-dessus du panel sur ces phrases. Écoute la zone ",
                                                 " por encima del panel en estas frases. Escucha la zona ")
                                    : swell::tr (" below the panel on these phrases. Check the ", " en dessous du panel sur ces phrases. Écoute la zone ",
                                                 " por debajo del panel en estas frases. Escucha la zona "))
                       + bandZone (band) + swell::tr (" area.", ".", ".");
            return up ? swell::tr ("Voice brighter than the panel. Could be a choice; if not, check 2–6 kHz.",
                                   "Voix plus brillante que le panel. Un choix possible ; sinon, écoute 2–6 kHz.",
                                   "Voz más brillante que el panel. Puede ser una elección; si no, escucha 2–6 kHz.")
                      : swell::tr ("Voice darker than the panel. Could be a choice; if not, check 2–6 kHz.",
                                   "Voix plus sombre que le panel. Un choix possible ; sinon, écoute 2–6 kHz.",
                                   "Voz más oscura que el panel. Puede ser una elección; si no, escucha 2–6 kHz.");
        }
        case rowDyn:
        {
            const Range& d = ranges[mDensity];
            const bool dense = d.valid && s.ready[mDensity] && s.value[mDensity] > d.hi;
            if (up) return dense ? swell::tr ("Constantly dense voice: little difference between syllables, more than most references.",
                                              "Voix constamment dense : peu d'écart entre syllabes, plus que la plupart des références.",
                                              "Voz constantemente densa: poca diferencia entre sílabas, más que la mayoría de las referencias.")
                                 : swell::tr ("Attacks flatter than most references. If they lack life, ease off the compression upstream.",
                                              "Attaques plus aplaties que la plupart des références. Si elles manquent de vie, allège la compression en amont.",
                                              "Ataques más aplanados que la mayoría de las referencias. Si les falta vida, suaviza la compresión previa.");
            return swell::tr ("More peak-to-level gap than the panel: some syllables may drop under the mix.",
                              "Plus d'écart crête / niveau que le panel : des syllabes risquent de passer sous le mix.",
                              "Más diferencia pico / nivel que el panel: algunas sílabas pueden quedar bajo la mezcla.");
        }
        case rowSib:
        {
            if (up)
            {
                if (s.ready[mSibFreq])
                {
                    const float f = s.value[mSibFreq] / 1000.f;
                    const int lo = std::max (3, (int) std::floor (f - 1.0f)), hi = (int) std::ceil (f + 1.0f);
                    return swell::tr ("The S sounds regularly go past the panel range. Check the ",
                                      "Les S dépassent régulièrement la plage du panel. Écoute la zone ",
                                      "Las S superan regularmente el rango del panel. Escucha la zona de ")
                           + juce::String (lo) + u8 ("\xe2\x80\x93") + juce::String (hi)
                           + swell::tr (" kHz area on the next passage.", " kHz sur le prochain passage.", " kHz en el próximo pasaje.");
                }
                return swell::tr ("The S sounds regularly go past the panel range.", "Les S dépassent régulièrement la plage du panel.",
                                  "Las S superan regularmente el rango del panel.");
            }
            return swell::tr ("S sounds softer than the panel: the de-esser may be doing too much.",
                              "S plus discrets que le panel : le de-esser en fait peut-être trop.",
                              "S más discretas que el panel: puede que el de-esser actúe demasiado.");
        }
        case rowSat:
        default:
        {
            if (s.clip == Snapshot::clipLikely)
                return swell::tr ("Clipped tops on this passage (", "Sommets écrêtés sur ce passage (", "Picos recortados en este pasaje (") + juce::String (s.clipRuns)
                       + swell::tr (" flat runs at the same level). Check the gain before the last plugin.",
                                    " plateaux au même niveau). Vérifie le gain avant le dernier plugin.",
                                    " mesetas al mismo nivel). Revisa la ganancia antes del último plugin.");
            if (up) return swell::tr ("More harmonic grit than the panel (estimate). An artistic choice, or saturation to dial back.",
                                      "Plus de grain harmonique que le panel (estimation). Choix artistique ou saturation à doser.",
                                      "Más grano armónico que el panel (estimación). Elección artística o saturación a dosificar.");
            return swell::tr ("Less harmonic grit than the panel (estimate).", "Moins de grain harmonique que le panel (estimation).",
                              "Menos grano armónico que el panel (estimación).");
        }
    }
}
}
