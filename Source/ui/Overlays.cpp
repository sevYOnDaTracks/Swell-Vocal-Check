#include "Overlays.h"
#include "History.h"

namespace vcui
{
using namespace swellui;
using swell::tr;

// ───────────────────────── base ─────────────────────────
OverlayBase::OverlayBase()
{
    setWantsKeyboardFocus (true);
    close.setTooltip (tr ("Close (Esc)", "Fermer (Échap)", "Cerrar (Esc)"));
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (close);
}

void OverlayBase::resized() { close.setBounds (getWidth() - 96, 12, 80, 26); }

bool OverlayBase::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    return false;
}

void OverlayBase::paintFrame (juce::Graphics& g, const juce::String& title, const juce::String& subtitle)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (.35f)); g.fillRoundedRectangle (b.translated (0, 4), 8.f);
    g.setGradientFill (juce::ColourGradient (panelHi, 0, 0, panel, 0, b.getHeight(), false));
    g.fillRoundedRectangle (b, 8.f);
    g.setColour (juce::Colours::white.withAlpha (.12f)); g.drawRoundedRectangle (b.reduced (.5f), 8.f, 1.f);
    text1 (g, title, { 20.f, 12.f, 600.f, 26.f }, labelFont (15.f), text, juce::Justification::centredLeft);
    if (subtitle.isNotEmpty()) text1 (g, subtitle, { 20.f, 36.f, b.getWidth() - 140.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);
}

// ───────────────────────── details ─────────────────────────
namespace
{
struct Line { vc::Metric m; juce::String name, unit, left, right; float span; bool invert; int decimals; };

juce::String unitText (float v, const juce::String& unit, int dec)
{
    if (unit == "Hz") return vc::fmt (v / 1000.f, 1) + " kHz";
    return vc::fmt (v, dec) + (unit.isEmpty() ? juce::String() : " " + unit);
}

}

void DetailsPanel::update (const SwellVocalCheckProcessor::UiData& d) { data = d; repaint(); }

void DetailsPanel::paint (juce::Graphics& g)
{
    const juce::String titles[] { tr ("EQ · COLOUR", "EQ · COULEUR", "EQ · COLOR"), tr ("DYN · DYNAMICS", "DYN · DYNAMIQUE", "DYN · DINÁMICA"),
                                  tr ("S · SIBILANCE", "S · SIBILANCE", "S · SIBILANCIA"),
                                  tr ("SAT · SATURATION / CLIPPING", "SAT · SATURATION / ÉCRÊTAGE", "SAT · SATURACIÓN / RECORTE") };
    std::vector<Line> lines;
    const juce::String less = tr ("less", "moins", "menos"), more = tr ("more", "plus", "más");
    switch (row)
    {
        case vc::rowEq:
            lines = { { vc::mBody, tr ("Body · 100–250 Hz", "Corps · 100–250 Hz", "Cuerpo · 100–250 Hz"), "dB", less, more, 6.f, false, 1 },
                      { vc::mLowMid, tr ("Low-mids · 250–700 Hz", "Bas-médium · 250–700 Hz", "Medios graves · 250–700 Hz"), "dB", less, more, 6.f, false, 1 },
                      { vc::mMid, tr ("Mids · 0.7–2 kHz", "Médium · 0,7–2 kHz", "Medios · 0,7–2 kHz"), "dB", less, more, 6.f, false, 1 },
                      { vc::mPresence, tr ("Presence · 2–6 kHz", "Présence · 2–6 kHz", "Presencia · 2–6 kHz"), "dB", less, more, 6.f, false, 1 },
                      { vc::mAir, tr ("Air · 6–16 kHz", "Air · 6–16 kHz", "Aire · 6–16 kHz"), "dB", less, more, 6.f, false, 1 },
                      { vc::mTilt, tr ("Treble / bass tilt", "Pente aigus / graves", "Pendiente agudos / graves"), "dB",
                        tr ("dark", "sombre", "oscura"), tr ("bright", "brillant", "brillante"), 6.f, false, 1 } };
            break;
        case vc::rowDyn:
            lines = { { vc::mCrest, tr ("Peak / average level gap", "Écart crête / niveau moyen", "Diferencia pico / nivel medio"), "dB",
                        tr ("open", "ouvert", "abierta"), tr ("dense", "dense", "densa"), 6.f, true, 1 },
                      { vc::mSylVar, tr ("Variation between syllables", "Variation entre syllabes", "Variación entre sílabas"), "dB",
                        tr ("even", "régulière", "regular"), tr ("contrasted", "contrastée", "contrastada"), 4.f, false, 1 },
                      { vc::mDensity, tr ("Time near the maximum", "Temps proche du maximum", "Tiempo cerca del máximo"), "%",
                        tr ("airy", "aérée", "aireada"), tr ("constant", "constante", "constante"), 30.f, false, 0 },
                      { vc::mPhraseSpread, tr ("Gaps between phrases", "Écarts entre phrases", "Diferencias entre frases"), "dB",
                        tr ("steady", "stables", "estables"), tr ("variable", "variables", "variables"), 4.f, false, 1 } };
            break;
        case vc::rowSib:
            lines = { { vc::mSibContrast, tr ("S vs treble of nearby vowels", "S vs aigus des voyelles voisines", "S vs agudos de las vocales cercanas"), "dB",
                        tr ("soft", "doux", "suave"), tr ("harsh", "marqué", "marcada"), 10.f, false, 1 },
                      { vc::mSibLevel, tr ("S vs vowel level", "S vs niveau des voyelles", "S vs nivel de las vocales"), "dB",
                        tr ("low", "bas", "bajo"), tr ("high", "haut", "alto"), 10.f, false, 1 },
                      { vc::mSibFreq, tr ("Dominant band (measured median)", "Bande dominante (médiane mesurée)", "Banda dominante (mediana medida)"), "Hz",
                        tr ("lower", "plus bas", "más bajo"), tr ("higher", "plus haut", "más alto"), 3000.f, false, 0 },
                      { vc::mSibRate, tr ("S per minute of voice", "S par minute de voix", "S por minuto de voz"), "/min", less, more, 40.f, false, 0 } };
            break;
        case vc::rowSat:
        default:
            lines = { { vc::mGrain, tr ("Estimated grit · waveform crest on vowels", "Grain estimé · crête de l'onde sur voyelles", "Grano estimado · cresta de la onda en vocales"), "dB",
                        tr ("clean", "propre", "limpio"), tr ("grit", "grain", "grano"), 4.f, true, 1 } };
            break;
    }

    paintFrame (g, titles[(int) row], juce::String());
    const auto& snap = data.snap;
    float y = 50.f;
    for (auto& l : lines)
    {
        const auto& r = data.verdict.ranges[(size_t) l.m];
        vc::RowView v; v.span = l.span; v.hasRef = r.valid; v.ready = snap.ready[(size_t) l.m];
        const float x = snap.value[(size_t) l.m];
        if (l.invert) { v.dev = r.centre - x; v.lo = r.centre - r.hi; v.hi = r.centre - r.lo; }
        else { v.dev = x - r.centre; v.lo = r.lo - r.centre; v.hi = r.hi - r.centre; }
        v.state = ! (v.hasRef && v.ready) ? vc::RowView::unknown : (v.dev > v.hi ? vc::RowView::above : (v.dev < v.lo ? vc::RowView::below : vc::RowView::within));
        text1 (g, l.name, { 20.f, y + 4.f, 260.f, 20.f }, font (13.5f), text, juce::Justification::centredLeft);
        drawTrack (g, { 290.f, y, 380.f, 40.f }, v, snap.paused, l.left, l.right, 12.f);
        juce::String val = v.ready ? tr ("My voice ", "Ma voix ", "Mi voz ") + unitText (x, l.unit, l.decimals) : tr ("My voice: waiting", "Ma voix : en attente", "Mi voz: en espera");
        juce::String ref = r.valid ? "Panel " + unitText (r.lo, l.unit, l.decimals) + tr (" to ", " à ", " a ") + unitText (r.hi, l.unit, l.decimals)
                                   : tr ("No reference", "Pas de référence", "Sin referencia");
        text1 (g, val, { 700.f, y + 2.f, 270.f, 18.f }, font (13.f), v.state == vc::RowView::within || ! r.valid ? text : stateColour (v.state), juce::Justification::centredLeft);
        text1 (g, ref, { 700.f, y + 20.f, 270.f, 16.f }, font (12.f), textDim, juce::Justification::centredLeft);
        y += 40.f;
    }

    if (row == vc::rowSat)
    {
        // absolute levels on the original signal, before any comparison of timbres
        const juce::String clipWord[] { tr ("no sign", "aucun indice", "ningún indicio"),
                                        tr ("undetermined (isolated flat runs)", "indéterminé (plateaux isolés)", "indeterminado (mesetas aisladas)"),
                                        tr ("likely (repeated flat runs at the same level)", "probable (plateaux répétés au même niveau)", "probable (mesetas repetidas al mismo nivel)") };
        const auto pk = [] (float db) { return db < -140 ? utf8 ("\xe2\x80\x94") : vc::fmt (db, 1); };
        const juce::String l1 = tr ("Peak (3 s) ", "Crête (3 s) ", "Pico (3 s) ") + pk (snap.peakHoldDb) + utf8 (" dBFS \xc2\xb7 true peak ") + pk (snap.truePeakHoldDb)
                                + tr (" dBTP · maximum ", " dBTP · maximum ", " dBTP · máximo ") + pk (snap.peakMaxDb) + " dBFS";
        const juce::String l2 = tr ("Clipping: ", "Écrêtage : ", "Recorte: ") + clipWord[(int) snap.clip]
                                + (snap.clipRuns > 0 ? utf8 (" \xc2\xb7 ") + juce::String (snap.clipRuns) + tr (" flat run(s) in 4 s", " plateau(x) sur 4 s", " meseta(s) en 4 s") : juce::String());
        text1 (g, l1, { 20.f, y + 6.f, 940.f, 20.f }, font (13.5f), snap.peakHoldDb > -1.f ? caution : text, juce::Justification::centredLeft);
        text1 (g, l2, { 20.f, y + 30.f, 940.f, 20.f }, font (13.5f), snap.clip == vc::Snapshot::clipLikely ? danger : text, juce::Justification::centredLeft);
        text1 (g, tr ("A peak near 0 dBFS does not prove distortion, and a husky voice can have a rich spectrum: grit remains an estimate.",
                      "Une crête proche de 0 dBFS ne prouve pas une distorsion, et une voix rauque peut avoir un spectre riche : le grain reste une estimation.",
                      "Un pico cerca de 0 dBFS no prueba una distorsión, y una voz ronca puede tener un espectro rico: el grano sigue siendo una estimación."),
               { 20.f, y + 58.f, 940.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);
    }
    if (row == vc::rowSib)
        text1 (g, tr ("The frequencies shown are measured on your S sounds. A bright voice can stay in range: each S is compared with the treble of nearby vowels.",
                      "Les fréquences affichées sont mesurées sur tes S. Une voix brillante peut rester dans la plage : le S est comparé aux aigus des voyelles voisines.",
                      "Las frecuencias mostradas se miden en tus S. Una voz brillante puede seguir en el rango: la S se compara con los agudos de las vocales cercanas."),
               { 20.f, y + 4.f, 940.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);
    if (row == vc::rowDyn)
        text1 (g, tr ("Result observed at the output of your chain: the compressor's ratio, threshold and gain reduction remain unknown.",
                      "Résultat observé en sortie de ta chaîne : le ratio, le seuil et la réduction de gain du compresseur restent inconnus.",
                      "Resultado observado a la salida de tu cadena: el ratio, el umbral y la reducción de ganancia del compresor siguen siendo desconocidos."),
               { 20.f, y + 4.f, 940.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);

    juce::String info;
    if (data.sources == 0) info = tr ("No analysed reference in this panel: add a mixed lead (Import button or drag and drop).",
                                      "Aucune référence analysée dans ce panel : ajoute une lead mixée (bouton Importer ou glisser-déposer).",
                                      "Ninguna referencia analizada en este panel: añade una lead mezclada (botón Importar o arrastrar y soltar).");
    else info = tr ("Panel “", "Panel « ", "Panel «") + data.panelName + tr ("” — ", " » — ", "» — ") + juce::String (data.sources)
                + (data.sources > 1 ? tr (" sources", " sources", " fuentes") : tr (" source", " source", " fuente"))
                + (data.sources == 1 ? tr (" · range = variation seen from one phrase to the next in the reference",
                                           " · plage = variation observée d'une phrase à l'autre dans la référence",
                                           " · rango = variación observada de una frase a otra en la referencia")
                                     : tr (" · range = spread seen across sources and within takes",
                                           " · plage = écart observé entre les sources et dans les prises",
                                           " · rango = diferencia observada entre las fuentes y dentro de las tomas"));
    if (data.period.isNotEmpty()) info << utf8 (" \xc2\xb7 ") << data.period;
    text1 (g, info, { 20.f, (float) getHeight() - 30.f, 940.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);
}

// ───────────────────────── library ─────────────────────────
namespace
{
void styleEditor (juce::TextEditor& e, const juce::String& tip)
{
    e.setColour (juce::TextEditor::backgroundColourId, boxFill);
    e.setColour (juce::TextEditor::textColourId, text);
    e.setColour (juce::TextEditor::outlineColourId, juce::Colours::white.withAlpha (.14f));
    e.setColour (juce::TextEditor::focusedOutlineColourId, cyan.withAlpha (.7f));
    e.setColour (juce::TextEditor::highlightColourId, cyan.withAlpha (.3f));
    e.setColour (juce::CaretComponent::caretColourId, cyan);
    e.setFont (font (13.5f));
    e.setIndents (8, 5);
    e.setTooltip (tip);
}

juce::String durationText (float sec)
{
    const int s = juce::roundToInt (sec);
    return s >= 60 ? juce::String (s / 60) + " min " + juce::String (s % 60).paddedLeft ('0', 2) + " s" : juce::String (s) + " s";
}
}

LibraryPanel::LibraryPanel (SwellVocalCheckProcessor& p) : proc (p)
{
    list.setRowHeight (44);
    list.setColour (juce::ListBox::backgroundColourId, plotBottom);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::white.withAlpha (.1f));
    list.setOutlineThickness (1);
    list.setTooltip (tr ("Panel sources. Each source counts as one voice, whatever its length.",
                         "Sources du panel. Chaque source compte pour une voix, quelle que soit sa durée.",
                         "Fuentes del panel. Cada fuente cuenta como una voz, sea cual sea su duración."));
    addAndMakeVisible (list);

    styleEditor (genre, tr ("Genre (R&B, afro, rap...)", "Genre (R&B, afro, rap...)", "Género (R&B, afro, rap...)"));
    styleEditor (intent, tr ("Intent: intimate, melodic, dense lead...", "Intention : lead intime, mélodique, dense...", "Intención: lead íntima, melódica, densa..."));
    styleEditor (artist, tr ("Artist or session", "Artiste ou session", "Artista o sesión"));
    styleEditor (year, tr ("Year of the session or release", "Année de la session ou de la sortie", "Año de la sesión o del lanzamiento"));
    styleEditor (provenance, tr ("Provenance: studio, engineer, pack, session export...", "Provenance : studio, ingénieur, pack, export de session...",
                                 "Procedencia: estudio, ingeniero, pack, exportación de sesión..."));
    year.setInputRestrictions (4, "0123456789");
    origin.addItem (tr ("Lead exported separately (session)", "Lead exportée séparément (session)", "Lead exportada por separado (sesión)"), 1);
    origin.addItem (tr ("Mixed lead bounce", "Bounce de lead mixée", "Bounce de lead mezclada"), 2);
    origin.addItem (tr ("AI-extracted from a song (excluded)", "Extraite d'un morceau par IA (exclue)", "Extraída de una canción por IA (excluida)"), 3);
    origin.setTooltip (tr ("Origin of the file. Vocals extracted from a song by AI never count in a panel.",
                           "Origine du fichier. Les voix extraites d'un morceau par IA ne comptent jamais dans un panel.",
                           "Origen del archivo. Las voces extraídas de una canción por IA nunca cuentan en un panel."));
    reverb.setTooltip (tr ("This lead contains reverb", "Cette lead contient de la reverb", "Esta lead contiene reverb"));
    delay.setTooltip (tr ("This lead contains delay", "Cette lead contient du delay", "Esta lead contiene delay"));
    doubles.setTooltip (tr ("This lead contains doubles", "Cette lead contient des doublages", "Esta lead contiene dobles"));
    for (auto* e : { &genre, &intent, &artist, &year, &provenance })
    {
        e->onTextChange = [this] { commitForm(); };
        addAndMakeVisible (*e);
    }
    origin.onChange = [this] { commitForm(); };
    addAndMakeVisible (origin);
    for (auto* b : { &reverb, &delay, &doubles })
    {
        b->setClickingTogglesState (true);
        b->onClick = [this] { commitForm(); };
        addAndMakeVisible (*b);
    }

    add.setName ("Primary");
    add.setTooltip (tr ("Add WAV or AIFF leads to this panel (analysed in the background). You can also drop the files onto the window.",
                        "Ajouter des leads WAV ou AIFF à ce panel (analyse en arrière-plan). Tu peux aussi glisser les fichiers sur la fenêtre.",
                        "Añade leads WAV o AIFF a este panel (análisis en segundo plano). También puedes arrastrar los archivos a la ventana."));
    remove.setTooltip (tr ("Remove the selected source from the panel (the file is not deleted).",
                           "Retirer la source sélectionnée du panel (le fichier n'est pas supprimé).",
                           "Quita la fuente seleccionada del panel (el archivo no se elimina)."));
    newPanel.setTooltip (tr ("Create an empty panel (one genre, one intent).", "Créer un panel vide (un genre, une intention).",
                             "Crea un panel vacío (un género, una intención)."));
    rename.setTooltip (tr ("Rename this panel.", "Renommer ce panel.", "Renombra este panel."));
    deletePanel.setTooltip (tr ("Delete this panel (the five starting panels stay).", "Supprimer ce panel (les cinq panels de départ restent).",
                                "Elimina este panel (los cinco paneles iniciales se mantienen)."));
    add.onClick = [this] { chooseFiles(); };
    remove.onClick = [this]
    {
        const int r = list.getSelectedRow();
        if (auto* pn = proc.currentPanel(); pn != nullptr && r >= 0 && r < (int) pn->sources.size()) proc.removeSource (pn->sources[(size_t) r].id);
    };
    newPanel.onClick = [this] { askName (true); };
    rename.onClick = [this] { askName (false); };
    deletePanel.onClick = [this] { proc.deletePanel(); };
    for (auto* b : { &add, &remove, &newPanel, &rename, &deletePanel }) addAndMakeVisible (*b);

    proc.addChangeListener (this);
    refresh();
}

LibraryPanel::~LibraryPanel() { proc.removeChangeListener (this); }

void LibraryPanel::resized()
{
    OverlayBase::resized();
    list.setBounds (20, 64, 470, 330);
    const int fx = 610, fw = getWidth() - fx - 20;
    int y = 64;
    for (auto* e : { &genre, &intent, &artist, &year, &provenance }) { e->setBounds (fx, y, fw, 28); y += 36; }
    origin.setBounds (fx, y, fw, 28); y += 38;
    const int bw = (fw - 16) / 3;
    reverb.setBounds (fx, y, bw, 28); delay.setBounds (fx + bw + 8, y, bw, 28); doubles.setBounds (fx + 2 * (bw + 8), y, bw, 28);
    const int by = 410;
    add.setBounds (20, by, 200, 30); remove.setBounds (230, by, 100, 30);
    newPanel.setBounds (fx - 100, by, 150, 30); rename.setBounds (fx + 58, by, 120, 30); deletePanel.setBounds (fx + 186, by, 170, 30);
}

void LibraryPanel::refresh()
{
    list.updateContent();
    auto* pn = proc.currentPanel();
    const int n = pn != nullptr ? (int) pn->sources.size() : 0;
    if (list.getSelectedRow() >= n) list.deselectAllRows();
    if (list.getSelectedRow() < 0 && n > 0) list.selectRow (0);
    bool isDefault = false;
    if (pn != nullptr && vc::Library::isDefaultPanel (pn->id)) isDefault = true;
    deletePanel.setEnabled (! isDefault);
    loadForm();
    list.repaint();
    repaint();
}

void LibraryPanel::selectSource (int i) { list.selectRow (i); }

int LibraryPanel::getNumRows()
{
    auto* pn = proc.currentPanel();
    return pn != nullptr ? (int) pn->sources.size() : 0;
}

void LibraryPanel::paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool selected)
{
    auto* pn = proc.currentPanel();
    if (pn == nullptr || r < 0 || r >= (int) pn->sources.size()) return;
    const auto& s = pn->sources[(size_t) r];
    if (selected) { g.setColour (cyan.withAlpha (.13f)); g.fillRect (0, 0, w, h); g.setColour (cyan); g.fillRect (0, 0, 2, h); }
    g.setColour (juce::Colours::white.withAlpha (.05f)); g.drawHorizontalLine (h - 1, 0.f, (float) w);
    text1 (g, s.name, { 12.f, 4.f, (float) w - 24.f, 20.f }, font (13.5f), text, juce::Justification::centredLeft);
    juce::String st; juce::Colour c = textDim;
    using S = vc::Source::Status;
    if (s.status == S::analysing || s.status == S::pending) { st = tr ("Analysing… ", "Analyse en cours… ", "Analizando… ") + juce::String (juce::roundToInt (s.progress * 100)) + " %"; c = cyan; }
    else if (s.status == S::failed) { st = tr ("Failed: ", "Échec : ", "Error: ") + vc::errorText (s.error); c = danger; }
    else
    {
        st = durationText (s.summary.durationSec) + utf8 (" \xc2\xb7 ") + durationText (s.summary.voicedSec) + tr (" of voice · ", " de voix · ", " de voz · ") + juce::String (s.summary.sibilants) + " S";
        if (s.meta.year.isNotEmpty()) st << utf8 (" \xc2\xb7 ") << s.meta.year;
        if (s.meta.origin == vc::Origin::aiExtraction) { st = tr ("AI extraction: excluded from the panel", "Extraction IA : exclue du panel", "Extracción IA: excluida del panel"); c = caution; }
        else if (vc::Library::isFactorySource (s.id)) st << tr (" · Swell reference (built-in measurements)", " · référence Swell (mesures intégrées)", " · referencia Swell (mediciones integradas)");
        else if (s.fileMissing()) { st << tr (" · file not found (measurements kept)", " · fichier introuvable (mesures conservées)", " · archivo no encontrado (mediciones conservadas)"); c = caution; }
    }
    text1 (g, st, { 12.f, 23.f, (float) w - 24.f, 16.f }, font (12.f), c, juce::Justification::centredLeft);
    if (s.status == S::analysing)
    {
        g.setColour (juce::Colours::white.withAlpha (.08f)); g.fillRect (12.f, (float) h - 4.f, (float) w - 24.f, 2.f);
        g.setColour (cyan); g.fillRect (12.f, (float) h - 4.f, ((float) w - 24.f) * s.progress, 2.f);
    }
}

void LibraryPanel::selectedRowsChanged (int) { loadForm(); }

void LibraryPanel::loadForm()
{
    auto* pn = proc.currentPanel();
    const int r = list.getSelectedRow();
    const vc::Source* s = (pn != nullptr && r >= 0 && r < (int) pn->sources.size()) ? &pn->sources[(size_t) r] : nullptr;
    const juce::String id = s != nullptr ? s->id : juce::String();
    for (auto* c : std::initializer_list<juce::Component*> { &genre, &intent, &artist, &year, &provenance, &origin, &reverb, &delay, &doubles, &remove })
        c->setEnabled (s != nullptr);
    if (id == formSource && s != nullptr) return;     // do not reset what is being typed
    formSource = id;
    loading = true;
    genre.setText (s ? s->meta.genre : juce::String(), false); intent.setText (s ? s->meta.intent : juce::String(), false);
    artist.setText (s ? s->meta.artist : juce::String(), false); year.setText (s ? s->meta.year : juce::String(), false);
    provenance.setText (s ? s->meta.provenance : juce::String(), false);
    origin.setSelectedId (s ? (int) s->meta.origin + 1 : 1, juce::dontSendNotification);
    reverb.setToggleState (s && s->meta.reverb, juce::dontSendNotification);
    delay.setToggleState (s && s->meta.delay, juce::dontSendNotification);
    doubles.setToggleState (s && s->meta.doubles, juce::dontSendNotification);
    loading = false;
}

void LibraryPanel::commitForm()
{
    if (loading || formSource.isEmpty()) return;
    vc::SourceMeta m;
    m.genre = genre.getText(); m.intent = intent.getText(); m.artist = artist.getText(); m.year = year.getText(); m.provenance = provenance.getText();
    m.origin = (vc::Origin) juce::jlimit (0, 2, origin.getSelectedId() - 1);
    m.reverb = reverb.getToggleState(); m.delay = delay.getToggleState(); m.doubles = doubles.getToggleState();
    proc.updateMeta (formSource, m);
}

void LibraryPanel::chooseFiles()
{
    chooser = std::make_unique<juce::FileChooser> (tr ("Reference leads (WAV, AIFF)", "Leads de référence (WAV, AIFF)", "Leads de referencia (WAV, AIFF)"), juce::File(), "*.wav;*.wave;*.aif;*.aiff;*.aifc");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe = juce::Component::SafePointer<LibraryPanel> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && ! fc.getResults().isEmpty()) safe->proc.addFiles (fc.getResults());
                          });
}

void LibraryPanel::askName (bool create)
{
    auto* w = new juce::AlertWindow (create ? tr ("New panel", "Nouveau panel", "Nuevo panel") : tr ("Rename panel", "Renommer le panel", "Renombrar panel"),
                                     tr ("Example: R&B · Airy lead", "Exemple : R&B · Lead aérienne", "Ejemplo: R&B · Lead aérea"), juce::MessageBoxIconType::NoIcon, this);
    auto* pn = proc.currentPanel();
    w->addTextEditor ("name", create || pn == nullptr ? juce::String() : pn->name);
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (tr ("Cancel", "Annuler", "Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<LibraryPanel> (this), w, create] (int r)
    {
        if (safe == nullptr || r != 1) return;
        const auto name = w->getTextEditorContents ("name");
        if (create) safe->proc.newPanel (name); else safe->proc.renamePanel (name);
    }), true);
}

void LibraryPanel::paint (juce::Graphics& g)
{
    auto* pn = proc.currentPanel();
    juce::String sub;
    if (pn != nullptr)
    {
        const int n = pn->usableCount();
        sub = n == 0 ? tr ("No analysed source", "Aucune source analysée", "Ninguna fuente analizada")
                     : juce::String (n) + (n > 1 ? tr (" sources used", " sources utilisées", " fuentes usadas") : tr (" source used", " source utilisée", " fuente usada"));
        if (pn->period().isNotEmpty()) sub << utf8 (" \xc2\xb7 ") << pn->period();
        if (n > 0) sub << utf8 (" \xc2\xb7 ") << durationText (pn->usableSeconds()) << tr (" in total, each source weighs the same", " au total, chaque source pèse autant", " en total, cada fuente pesa lo mismo");
    }
    paintFrame (g, tr ("REFERENCES · ", "RÉFÉRENCES · ", "REFERENCIAS · ") + (pn != nullptr ? pn->name : juce::String()), sub);
    if (getNumRows() == 0)
        text1 (g, tr ("Add a reference: drop a WAV or AIFF of a mixed lead here.", "Ajouter une référence : glisse un WAV ou un AIFF de lead mixée ici.",
                      "Añade una referencia: arrastra aquí un WAV o AIFF de una lead mezclada."), list.getBounds().toFloat(), font (13.5f), textDim);
    const int fx = 610;
    const juce::StringArray labels = tr ({ { "Genre", "Genre", "Género" }, { "Intent", "Intention", "Intención" },
                                           { "Artist / session", "Artiste / session", "Artista / sesión" }, { "Year", "Année", "Año" },
                                           { "Provenance", "Provenance", "Procedencia" }, { "Origin", "Origine", "Origen" },
                                           { "Contains", "Contient", "Contiene" } });
    for (int i = 0; i < 7; ++i)
        text1 (g, labels[i], { (float) fx - 106.f, 64.f + 36.f * (float) i + (i == 6 ? 2.f : 0.f), 98.f, 28.f }, font (12.5f), textDim, juce::Justification::centredRight);
    text1 (g, tr ("Ideal: studio leads exported separately, after EQ, compression, de-essing and saturation, with backing vocals and effect returns kept apart.",
                  "Idéal : leads studio exportées séparément, après EQ, compression, de-essing et saturation, backs et retours d'effets séparés.",
                  "Ideal: leads de estudio exportadas por separado, tras EQ, compresión, de-essing y saturación, con coros y retornos de efectos aparte."),
           { 20.f, 450.f, (float) getWidth() - 40.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);
    text1 (g, tr ("A panel's ranges come only from the files analysed here. An AI-extracted vocal never counts.",
                  "Les plages d'un panel viennent uniquement des fichiers analysés ici. Une voix extraite par IA ne compte jamais.",
                  "Los rangos de un panel provienen solo de los archivos analizados aquí. Una voz extraída por IA nunca cuenta."),
           { 20.f, 470.f, (float) getWidth() - 40.f, 18.f }, font (12.5f), textFaint, juce::Justification::centredLeft);
}
}
