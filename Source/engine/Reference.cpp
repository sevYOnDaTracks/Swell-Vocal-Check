#include "Reference.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include "SwellLang.h"

#include "FactoryPanels.inc"

namespace vc
{
float tolerance (Metric m)
{
    switch (m)
    {
        case mBody: case mLowMid: case mMid: case mPresence: case mAir: return 1.5f;
        case mTilt: return 1.5f;
        case mCrest: return 1.2f;
        case mSylVar: return 1.0f;
        case mDensity: return 6.0f;
        case mPhraseSpread: return 1.0f;
        case mSibContrast: return 2.0f;
        case mSibLevel: return 2.0f;
        case mSibFreq: return 600.0f;
        case mSibRate: return 8.0f;
        case mGrain: return 1.0f;
        case numMetrics: break;
    }
    return 1.0f;
}

int Panel::usableCount() const
{
    return (int) std::count_if (sources.begin(), sources.end(), [] (const Source& s) { return s.counts(); });
}

float Panel::usableSeconds() const
{
    float t = 0; for (auto& s : sources) if (s.counts()) t += s.summary.durationSec;
    return t;
}

Range Panel::range (Metric m) const
{
    std::vector<float> v;
    for (auto& s : sources) if (s.counts() && s.summary.valid[(size_t) m]) v.push_back (s.summary.value[(size_t) m]);
    Range r;
    if (v.empty()) return r;
    r.valid = true; r.n = (int) v.size();
    const float tol = tolerance (m);
    const auto mm = std::minmax_element (v.begin(), v.end());
    r.centre = median (v);
    // up to 7 sources the range spans them all; from 8 on, the central 80 % (10th–90th percentile),
    // so one unusual source does not stretch the whole panel
    float vlo = *mm.first, vhi = *mm.second;
    if (v.size() >= 8)
    {
        std::sort (v.begin(), v.end());
        auto pct = [&] (float p) { const float x = p * (float) (v.size() - 1); const size_t i = (size_t) x; const float fr = x - (float) i;
                                   return i + 1 < v.size() ? v[i] + fr * (v[i + 1] - v[i]) : v[i]; };
        vlo = pct (0.1f); vhi = pct (0.9f);
    }
    r.lo = vlo - tol * 0.5f;
    r.hi = vhi + tol * 0.5f;
    // natural variation inside the takes (10th–90th percentile of the live indicators): a voice moves
    // from phrase to phrase, so a range narrower than that would flag the reference itself
    std::vector<float> lo, hi;
    for (auto& s : sources)
        if (s.counts() && s.summary.spreadValid[(size_t) m]) { lo.push_back (s.summary.spreadLo[(size_t) m]); hi.push_back (s.summary.spreadHi[(size_t) m]); }
    if (! lo.empty()) { r.lo = std::min (r.lo, median (lo)); r.hi = std::max (r.hi, median (hi)); }
    else if (r.n == 1) { r.lo = *mm.first - tol; r.hi = *mm.second + tol; }
    return r;
}

juce::String Panel::period() const
{
    int lo = 99999, hi = 0;
    for (auto& s : sources)
        if (s.counts())
        {
            const int y = s.meta.year.trim().getIntValue();
            if (y >= 1900 && y <= 2200) { lo = std::min (lo, y); hi = std::max (hi, y); }
        }
    if (hi == 0) return {};
    return lo == hi ? juce::String (lo) : juce::String (lo) + juce::String::fromUTF8 ("\xe2\x80\x93") + juce::String (hi);
}

Source* Panel::find (const juce::String& sourceId)
{
    for (auto& s : sources) if (s.id == sourceId) return &s;
    return nullptr;
}

// ───────────────────────── persistence ─────────────────────────
namespace
{
const juce::Identifier tPanel ("Panel"), tSource ("Source"), tSummary ("Summary"), tLibrary ("VocalCheckLibrary");

juce::ValueTree summaryTree (const Summary& s)
{
    juce::ValueTree t (tSummary);
    for (int m = 0; m < numMetrics; ++m)
    {
        if (s.valid[(size_t) m]) t.setProperty (metricKey ((Metric) m), s.value[(size_t) m], nullptr);
        if (s.spreadValid[(size_t) m])
        {
            t.setProperty (juce::String (metricKey ((Metric) m)) + "_lo", s.spreadLo[(size_t) m], nullptr);
            t.setProperty (juce::String (metricKey ((Metric) m)) + "_hi", s.spreadHi[(size_t) m], nullptr);
        }
    }
    t.setProperty ("peakDb", s.peakDb, nullptr); t.setProperty ("truePeakDb", s.truePeakDb, nullptr);
    t.setProperty ("clipRuns", s.clipRuns, nullptr); t.setProperty ("clip", (int) s.clip, nullptr);
    t.setProperty ("durationSec", s.durationSec, nullptr); t.setProperty ("voicedSec", s.voicedSec, nullptr);
    t.setProperty ("phrases", s.phrases, nullptr); t.setProperty ("sibilants", s.sibilants, nullptr);
    return t;
}

Summary summaryFrom (const juce::ValueTree& t)
{
    Summary s;
    for (int m = 0; m < numMetrics; ++m)
    {
        if (t.hasProperty (metricKey ((Metric) m))) { s.value[(size_t) m] = (float) t[metricKey ((Metric) m)]; s.valid[(size_t) m] = true; }
        const juce::Identifier lo (juce::String (metricKey ((Metric) m)) + "_lo"), hi (juce::String (metricKey ((Metric) m)) + "_hi");
        if (t.hasProperty (lo) && t.hasProperty (hi)) { s.spreadLo[(size_t) m] = (float) t[lo]; s.spreadHi[(size_t) m] = (float) t[hi]; s.spreadValid[(size_t) m] = true; }
    }
    s.peakDb = (float) t.getProperty ("peakDb", -150.0f); s.truePeakDb = (float) t.getProperty ("truePeakDb", -150.0f);
    s.clipRuns = (int) t.getProperty ("clipRuns", 0); s.clip = (Snapshot::Clip) (int) t.getProperty ("clip", 0);
    s.durationSec = (float) t.getProperty ("durationSec", 0.0f); s.voicedSec = (float) t.getProperty ("voicedSec", 0.0f);
    s.phrases = (int) t.getProperty ("phrases", 0); s.sibilants = (int) t.getProperty ("sibilants", 0);
    return s;
}
}

juce::ValueTree toTree (const Panel& p)
{
    juce::ValueTree t (tPanel);
    t.setProperty ("id", p.id, nullptr); t.setProperty ("name", p.name, nullptr);
    for (auto& s : p.sources)
    {
        juce::ValueTree st (tSource);
        st.setProperty ("id", s.id, nullptr); st.setProperty ("path", s.path, nullptr); st.setProperty ("name", s.name, nullptr);
        st.setProperty ("genre", s.meta.genre, nullptr); st.setProperty ("intent", s.meta.intent, nullptr);
        st.setProperty ("artist", s.meta.artist, nullptr); st.setProperty ("year", s.meta.year, nullptr);
        st.setProperty ("provenance", s.meta.provenance, nullptr); st.setProperty ("origin", (int) s.meta.origin, nullptr);
        st.setProperty ("reverb", s.meta.reverb, nullptr); st.setProperty ("delay", s.meta.delay, nullptr); st.setProperty ("doubles", s.meta.doubles, nullptr);
        // a source still in analysis is saved as pending and analysed again when reopened
        st.setProperty ("status", s.status == Source::Status::ready ? "ready" : (s.status == Source::Status::failed ? "failed" : "pending"), nullptr);
        st.setProperty ("error", s.error, nullptr);
        if (s.status == Source::Status::ready) st.appendChild (summaryTree (s.summary), nullptr);
        t.appendChild (st, nullptr);
    }
    return t;
}

Panel panelFromTree (const juce::ValueTree& t)
{
    Panel p;
    p.id = t["id"].toString(); p.name = t["name"].toString();
    for (auto st : t)
    {
        if (! st.hasType (tSource)) continue;
        Source s;
        s.id = st["id"].toString(); s.path = st["path"].toString(); s.name = st["name"].toString();
        s.meta.genre = st["genre"].toString(); s.meta.intent = st["intent"].toString(); s.meta.artist = st["artist"].toString();
        s.meta.year = st["year"].toString(); s.meta.provenance = st["provenance"].toString();
        s.meta.origin = (Origin) juce::jlimit (0, 2, (int) st.getProperty ("origin", 0));
        s.meta.reverb = st["reverb"]; s.meta.delay = st["delay"]; s.meta.doubles = st["doubles"];
        const auto status = st["status"].toString();
        s.status = status == "ready" ? Source::Status::ready : (status == "failed" ? Source::Status::failed : Source::Status::pending);
        s.error = st["error"].toString();
        if (auto sum = st.getChildWithName (tSummary); sum.isValid()) s.summary = summaryFrom (sum);
        if (s.status == Source::Status::ready && ! st.getChildWithName (tSummary).isValid()) s.status = Source::Status::pending;
        if (s.id.isNotEmpty()) p.sources.push_back (s);
    }
    return p;
}

namespace
{
// The factory references are written in French in the embedded XML. Their names and provenance are display
// text only (factory sources are never saved), so the French words are swapped for the interface language here.
juce::String localiseFactoryText (juce::String t)
{
    if (swell::language() == swell::Lang::fr) return t;
    struct Words { const char* fr; const char* en; const char* es; };
    static const Words words[] {
        { "lead seule sans r\xc3\xa9verbe", "solo lead without reverb", "lead sola sin reverb" },
        { "lead seule", "solo lead", "lead sola" },
        { "lead s\xc3\xa8" "che", "dry lead", "lead seca" },
        { "voix s\xc3\xa8" "che", "dry vocal", "voz seca" },
        { "couplet et refrain secs", "dry verse and chorus", "estrofa y estribillo secos" },
        { "couplets secs", "dry verses", "estrofas secas" },
        { "hooks trait\xc3\xa9s", "processed hooks", "hooks procesados" },
        { "hooks lents", "slow hooks", "hooks lentos" },
        { "phrases rap", "rap phrases", "frases de rap" },
    };
    const bool es = swell::language() == swell::Lang::es;
    for (auto& w : words)
        t = t.replace (juce::String::fromUTF8 (w.fr), juce::String::fromUTF8 (es ? w.es : w.en));
    return t;
}

// factory sources per panel id, parsed once from the embedded XML
const std::vector<Panel>& factoryPanels()
{
    static const std::vector<Panel> v = []
    {
        juce::String x;
        for (auto* piece : kFactoryPanelsXml) x << juce::String::fromUTF8 (piece);
        std::vector<Panel> out;
        if (auto xml = juce::parseXML (x))
            for (auto c : juce::ValueTree::fromXml (*xml))
                if (c.hasType (tPanel)) out.push_back (panelFromTree (c));
        for (auto& p : out)
            for (auto& src : p.sources) { src.name = localiseFactoryText (src.name); src.meta.provenance = localiseFactoryText (src.meta.provenance); }
        return out;
    }();
    return v;
}

void addFactory (Panel& p, const juce::StringArray& hidden)
{
    p.sources.erase (std::remove_if (p.sources.begin(), p.sources.end(), [] (const Source& s) { return Library::isFactorySource (s.id); }), p.sources.end());
    for (auto& f : factoryPanels())
        if (f.id == p.id)
        {
            std::vector<Source> add;
            for (auto& s : f.sources) if (! hidden.contains (s.id)) add.push_back (s);
            p.sources.insert (p.sources.begin(), add.begin(), add.end());
        }
}
}

Library::Library() : panels (defaultPanels()) {}

bool Library::isDefaultPanel (const juce::String& id)
{
    return id == "mine" || id == "rnb-intimate" || id == "afro-melodic" || id == "rap-dense" || id == "pop-produced";
}

namespace
{
// starting panels: id (stored, never translated) and their name in English, French, Spanish
struct DefaultName { const char* id; const char* names[3]; };
const DefaultName kDefaultNames[] {
    { "mine",         { "My reference", "Ma r\xc3\xa9" "f\xc3\xa9rence", "Mi referencia" } },
    { "rnb-intimate", { "R&B \xc2\xb7 Intimate lead", "R&B \xc2\xb7 Lead intime", "R&B \xc2\xb7 Lead \xc3\xadntima" } },
    { "afro-melodic", { "Afro \xc2\xb7 Melodic lead", "Afro \xc2\xb7 Lead m\xc3\xa9lodique", "Afro \xc2\xb7 Lead mel\xc3\xb3" "dica" } },
    { "rap-dense",    { "Rap \xc2\xb7 Dense lead", "Rap \xc2\xb7 Lead dense", "Rap \xc2\xb7 Lead densa" } },
    { "pop-produced", { "Pop \xc2\xb7 Produced lead", "Pop \xc2\xb7 Lead produite", "Pop \xc2\xb7 Lead producida" } },
};

const DefaultName* defaultName (const juce::String& id)
{
    for (auto& d : kDefaultNames) if (id == d.id) return &d;
    return nullptr;
}

juce::String localName (const DefaultName& d) { return swell::tr (d.names[0], d.names[1], d.names[2]); }
}

std::vector<Panel> Library::defaultPanels()
{
    std::vector<Panel> v;
    for (auto& d : kDefaultNames)
    {
        Panel p; p.id = d.id; p.name = localName (d);
        addFactory (p, {});
        v.push_back (p);
    }
    return v;
}

void Library::removeSource (Panel& p, const juce::String& sourceId)
{
    auto it = std::find_if (p.sources.begin(), p.sources.end(), [&] (const Source& s) { return s.id == sourceId; });
    if (it == p.sources.end()) return;
    if (isFactorySource (sourceId)) hiddenFactory.addIfNotAlreadyThere (sourceId);
    p.sources.erase (it);
}

Panel* Library::find (const juce::String& panelId)
{
    for (auto& p : panels) if (p.id == panelId) return &p;
    return nullptr;
}

juce::ValueTree Library::toTree() const
{
    juce::ValueTree t (tLibrary);
    t.setProperty ("version", 1, nullptr);
    if (! hiddenFactory.isEmpty()) t.setProperty ("hiddenFactory", hiddenFactory.joinIntoString (","), nullptr);
    for (auto& p : panels)
    {
        // factory references are not stored: they come from the plug-in itself, so an update refreshes them
        Panel stored = p;
        stored.sources.erase (std::remove_if (stored.sources.begin(), stored.sources.end(), [] (const Source& s) { return isFactorySource (s.id); }), stored.sources.end());
        t.appendChild (vc::toTree (stored), nullptr);
    }
    return t;
}

void Library::fromTree (const juce::ValueTree& t)
{
    if (! t.hasType (tLibrary)) return;
    hiddenFactory.clear();
    hiddenFactory.addTokens (t["hiddenFactory"].toString(), ",", "");
    hiddenFactory.removeEmptyStrings();
    std::vector<Panel> loaded;
    for (auto c : t) if (c.hasType (tPanel)) { auto p = panelFromTree (c); if (p.id.isNotEmpty()) loaded.push_back (p); }
    // a starting panel still carrying one of its built-in names follows the interface language; a name the user chose stays
    for (auto& p : loaded)
        if (auto* d = defaultName (p.id))
            for (auto* n : d->names)
                if (p.name == juce::String::fromUTF8 (n)) { p.name = localName (*d); break; }
    // the five default panels always exist, in front
    for (auto& d : defaultPanels())
        if (std::none_of (loaded.begin(), loaded.end(), [&] (const Panel& p) { return p.id == d.id; })) loaded.push_back (d);
    std::stable_partition (loaded.begin(), loaded.end(), [] (const Panel& p) { return isDefaultPanel (p.id); });
    for (auto& p : loaded) addFactory (p, hiddenFactory);
    panels = loaded;
}

bool Library::load (const juce::File& f)
{
    if (! f.existsAsFile()) return false;
    if (auto xml = juce::parseXML (f)) { fromTree (juce::ValueTree::fromXml (*xml)); return true; }
    return false;
}

bool Library::save (const juce::File& f) const
{
    f.getParentDirectory().createDirectory();
    if (auto xml = toTree().createXml()) return xml->writeTo (f);
    return false;
}

juce::String errorText (const juce::String& stored)
{
    // errors are stored as first written (in French); shown in the interface language
    struct Err { const char* fr; const char* en; const char* es; };
    static const Err errs[] {
        { "Format non lu (WAV ou AIFF attendu)", "Unreadable format (WAV or AIFF expected)", "Formato no legible (se espera WAV o AIFF)" },
        { "Fichier trop court (moins de 2 s)", "File too short (under 2 s)", "Archivo demasiado corto (menos de 2 s)" },
        { "Trop peu de voix chant\xc3\xa9" "e ou rapp\xc3\xa9" "e d\xc3\xa9tect\xc3\xa9" "e", "Too little sung or rapped voice detected", "Se detect\xc3\xb3 muy poca voz cantada o rapeada" },
        { "Fichier introuvable", "File not found", "Archivo no encontrado" },
        { "Mesure impossible", "Measurement failed", "Medici\xc3\xb3n imposible" },
        { "cancelled", "Cancelled", "Cancelado" },
    };
    for (auto& e : errs)
        if (stored == juce::String::fromUTF8 (e.fr))
            return swell::tr (e.en, e.fr, e.es);
    return stored;
}

juce::String newId() { return juce::Uuid().toString().substring (0, 12); }

bool isSupportedAudioFile (const juce::File& f)
{
    return f.hasFileExtension ("wav;wave;aif;aiff;aifc");
}

// ───────────────────────── file analysis ─────────────────────────
Summary analyseFile (const juce::File& file, const std::function<bool (float)>& progress, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerFormat (new juce::WavAudioFormat(), true);
    fm.registerFormat (new juce::AiffAudioFormat(), false);
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
    if (rd == nullptr) { error = juce::String::fromUTF8 ("Format non lu (WAV ou AIFF attendu)"); return {}; }
    if (rd->lengthInSamples < (juce::int64) (rd->sampleRate * 2)) { error = juce::String::fromUTF8 ("Fichier trop court (moins de 2 s)"); return {}; }

    VocalEngine engine;
    engine.prepare (rd->sampleRate);
    const int nch = (int) std::min (2u, rd->numChannels);
    const int block = 8192;
    juce::AudioBuffer<float> buf (std::max (1, (int) rd->numChannels), block);
    for (juce::int64 pos = 0; pos < rd->lengthInSamples; pos += block)
    {
        const int n = (int) std::min<juce::int64> (block, rd->lengthInSamples - pos);
        buf.clear();
        rd->read (&buf, 0, n, pos, true, true);
        engine.process (buf.getArrayOfReadPointers(), nch, n);
        engine.takeEvents();
        std::vector<float> dropLevels; engine.takeLevels (dropLevels);
        if (progress && ! progress ((float) ((double) (pos + n) / (double) rd->lengthInSamples))) { error = "cancelled"; return {}; }
    }
    engine.flush();
    auto s = engine.summary();
    if (! s.usable()) error = juce::String::fromUTF8 ("Trop peu de voix chant\xc3\xa9" "e ou rapp\xc3\xa9" "e d\xc3\xa9tect\xc3\xa9" "e");
    return s;
}
}
