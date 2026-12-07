#include "Overlays.h"
#include "History.h"

namespace vcui
{
using namespace swellui;

// ───────────────────────── base ─────────────────────────
OverlayBase::OverlayBase()
{
    setWantsKeyboardFocus (true);
    close.setTooltip (utf8 ("Fermer (\xc3\x89" "chap)"));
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
    static const char* titles[] { "EQ \xc2\xb7 COULEUR", "DYN \xc2\xb7 DYNAMIQUE", "S \xc2\xb7 SIBILANCE", "SAT \xc2\xb7 SATURATION / \xc3\x89" "CR\xc3\x8a" "TAGE" };
    std::vector<Line> lines;
    const auto u = [] (const char* s) { return utf8 (s); };
    switch (row)
    {
        case vc::rowEq:
            lines = { { vc::mBody, u ("Corps \xc2\xb7 100\xe2\x80\x93" "250 Hz"), "dB", u ("moins"), u ("plus"), 6.f, false, 1 },
                      { vc::mLowMid, u ("Bas-m\xc3\xa9" "dium \xc2\xb7 250\xe2\x80\x93" "700 Hz"), "dB", u ("moins"), u ("plus"), 6.f, false, 1 },
                      { vc::mMid, u ("M\xc3\xa9" "dium \xc2\xb7 0,7\xe2\x80\x93" "2 kHz"), "dB", u ("moins"), u ("plus"), 6.f, false, 1 },
                      { vc::mPresence, u ("Pr\xc3\xa9sence \xc2\xb7 2\xe2\x80\x93" "6 kHz"), "dB", u ("moins"), u ("plus"), 6.f, false, 1 },
                      { vc::mAir, u ("Air \xc2\xb7 6\xe2\x80\x93" "16 kHz"), "dB", u ("moins"), u ("plus"), 6.f, false, 1 },
                      { vc::mTilt, u ("Pente aigus / graves"), "dB", u ("sombre"), u ("brillant"), 6.f, false, 1 } };
            break;
        case vc::rowDyn:
            lines = { { vc::mCrest, u ("\xc3\x89" "cart cr\xc3\xaa" "te / niveau moyen"), "dB", u ("ouvert"), u ("dense"), 6.f, true, 1 },
                      { vc::mSylVar, u ("Variation entre syllabes"), "dB", u ("r\xc3\xa9guli\xc3\xa8re"), u ("contrast\xc3\xa9" "e"), 4.f, false, 1 },
                      { vc::mDensity, u ("Temps proche du maximum"), "%", u ("a\xc3\xa9r\xc3\xa9" "e"), u ("constante"), 30.f, false, 0 },
                      { vc::mPhraseSpread, u ("\xc3\x89" "carts entre phrases"), "dB", u ("stables"), u ("variables"), 4.f, false, 1 } };
            break;
        case vc::rowSib:
            lines = { { vc::mSibContrast, u ("S vs aigus des voyelles voisines"), "dB", u ("doux"), u ("marqu\xc3\xa9"), 10.f, false, 1 },
                      { vc::mSibLevel, u ("S vs niveau des voyelles"), "dB", u ("bas"), u ("haut"), 10.f, false, 1 },
                      { vc::mSibFreq, u ("Bande dominante (m\xc3\xa9" "diane mesur\xc3\xa9" "e)"), "Hz", u ("plus bas"), u ("plus haut"), 3000.f, false, 0 },
                      { vc::mSibRate, u ("S par minute de voix"), "/min", u ("moins"), u ("plus"), 40.f, false, 0 } };
            break;
        case vc::rowSat:
        default:
            lines = { { vc::mGrain, u ("Grain estim\xc3\xa9 \xc2\xb7 cr\xc3\xaa" "te de l'onde sur voyelles"), "dB", u ("propre"), u ("grain"), 4.f, true, 1 } };
            break;
    }

    paintFrame (g, utf8 (titles[(int) row]), juce::String());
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
        juce::String val = v.ready ? utf8 ("Ma voix ") + unitText (x, l.unit, l.decimals) : utf8 ("Ma voix : en attente");
        juce::String ref = r.valid ? utf8 ("Panel ") + unitText (r.lo, l.unit, l.decimals) + utf8 (" \xc3\xa0 ") + unitText (r.hi, l.unit, l.decimals) : utf8 ("Pas de r\xc3\xa9" "f\xc3\xa9rence");
        text1 (g, val, { 700.f, y + 2.f, 270.f, 18.f }, font (13.f), v.state == vc::RowView::within || ! r.valid ? text : stateColour (v.state), juce::Justification::centredLeft);
        text1 (g, ref, { 700.f, y + 20.f, 270.f, 16.f }, font (12.f), textDim, juce::Justification::centredLeft);
        y += 40.f;
    }

    if (row == vc::rowSat)
    {
        // absolute levels on the original signal, before any comparison of timbres
        const char* clipWord[] { "aucun indice", "ind\xc3\xa9termin\xc3\xa9 (plateaux isol\xc3\xa9s)", "probable (plateaux r\xc3\xa9p\xc3\xa9t\xc3\xa9s au m\xc3\xaame niveau)" };
        const auto pk = [] (float db) { return db < -140 ? utf8 ("\xe2\x80\x94") : vc::fmt (db, 1); };
        const juce::String l1 = utf8 ("Cr\xc3\xaa" "te (3 s) ") + pk (snap.peakHoldDb) + utf8 (" dBFS \xc2\xb7 true peak ") + pk (snap.truePeakHoldDb)
                                + utf8 (" dBTP \xc2\xb7 maximum ") + pk (snap.peakMaxDb) + " dBFS";
        const juce::String l2 = utf8 ("\xc3\x89" "cr\xc3\xaa" "tage : ") + utf8 (clipWord[(int) snap.clip]) + (snap.clipRuns > 0 ? utf8 (" \xc2\xb7 ") + juce::String (snap.clipRuns) + utf8 (" plateau(x) sur 4 s") : juce::String());
        text1 (g, l1, { 20.f, y + 6.f, 940.f, 20.f }, font (13.5f), snap.peakHoldDb > -1.f ? caution : text, juce::Justification::centredLeft);
        text1 (g, l2, { 20.f, y + 30.f, 940.f, 20.f }, font (13.5f), snap.clip == vc::Snapshot::clipLikely ? danger : text, juce::Justification::centredLeft);
        text1 (g, utf8 ("Une cr\xc3\xaa" "te proche de 0 dBFS ne prouve pas une distorsion, et une voix rauque peut avoir un spectre riche : le grain reste une estimation."),
               { 20.f, y + 58.f, 940.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);
    }
    if (row == vc::rowSib)
        text1 (g, utf8 ("Les fr\xc3\xa9quences affich\xc3\xa9" "es sont mesur\xc3\xa9" "es sur tes S. Une voix brillante peut rester dans la plage : le S est compar\xc3\xa9 aux aigus des voyelles voisines."),
               { 20.f, y + 4.f, 940.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);
    if (row == vc::rowDyn)
        text1 (g, utf8 ("R\xc3\xa9sultat observ\xc3\xa9 en sortie de ta cha\xc3\xae" "ne : le ratio, le seuil et la r\xc3\xa9" "duction de gain du compresseur restent inconnus."),
               { 20.f, y + 4.f, 940.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);

    juce::String info;
    if (data.sources == 0) info = utf8 ("Aucune r\xc3\xa9" "f\xc3\xa9rence analys\xc3\xa9" "e dans ce panel : ajoute une lead mix\xc3\xa9" "e (bouton Importer ou glisser-d\xc3\xa9poser).");
    else info = utf8 ("Panel \xc2\xab ") + data.panelName + utf8 (" \xc2\xbb \xe2\x80\x94 ") + juce::String (data.sources) + (data.sources > 1 ? " sources" : " source")
                + (data.sources == 1 ? utf8 (" \xc2\xb7 plage = variation observ\xc3\xa9" "e d'une phrase \xc3\xa0 l'autre dans la r\xc3\xa9" "f\xc3\xa9rence")
                                     : utf8 (" \xc2\xb7 plage = \xc3\xa9" "cart observ\xc3\xa9 entre les sources et dans les prises"));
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
    list.setTooltip (utf8 ("Sources du panel. Chaque source compte pour une voix, quelle que soit sa dur\xc3\xa9" "e."));
    addAndMakeVisible (list);

    styleEditor (genre, utf8 ("Genre (R&B, afro, rap...)"));
    styleEditor (intent, utf8 ("Intention : lead intime, m\xc3\xa9lodique, dense..."));
    styleEditor (artist, utf8 ("Artiste ou session"));
    styleEditor (year, utf8 ("Ann\xc3\xa9" "e de la session ou de la sortie"));
    styleEditor (provenance, utf8 ("Provenance : studio, ing\xc3\xa9nieur, pack, export de session..."));
    year.setInputRestrictions (4, "0123456789");
    origin.addItem (utf8 ("Lead export\xc3\xa9" "e s\xc3\xa9par\xc3\xa9ment (session)"), 1);
    origin.addItem (utf8 ("Bounce de lead mix\xc3\xa9" "e"), 2);
    origin.addItem (utf8 ("Extraite d'un morceau par IA (exclue)"), 3);
    origin.setTooltip (utf8 ("Origine du fichier. Les voix extraites d'un morceau par IA ne comptent jamais dans un panel."));
    reverb.setTooltip (utf8 ("Cette lead contient de la reverb"));
    delay.setTooltip (utf8 ("Cette lead contient du delay"));
    doubles.setTooltip (utf8 ("Cette lead contient des doublages"));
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
    add.setTooltip (utf8 ("Ajouter des leads WAV ou AIFF \xc3\xa0 ce panel (analyse en arri\xc3\xa8re-plan). Tu peux aussi glisser les fichiers sur la fen\xc3\xaatre."));
    remove.setTooltip (utf8 ("Retirer la source s\xc3\xa9lectionn\xc3\xa9" "e du panel (le fichier n'est pas supprim\xc3\xa9)."));
    newPanel.setTooltip (utf8 ("Cr\xc3\xa9" "er un panel vide (un genre, une intention)."));
    rename.setTooltip (utf8 ("Renommer ce panel."));
    deletePanel.setTooltip (utf8 ("Supprimer ce panel (les cinq panels de d\xc3\xa9part restent)."));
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
    if (s.status == S::analysing || s.status == S::pending) { st = utf8 ("Analyse en cours\xe2\x80\xa6 ") + juce::String (juce::roundToInt (s.progress * 100)) + " %"; c = cyan; }
    else if (s.status == S::failed) { st = utf8 ("\xc3\x89" "chec : ") + s.error; c = danger; }
    else
    {
        st = durationText (s.summary.durationSec) + utf8 (" \xc2\xb7 ") + durationText (s.summary.voicedSec) + utf8 (" de voix \xc2\xb7 ") + juce::String (s.summary.sibilants) + " S";
        if (s.meta.year.isNotEmpty()) st << utf8 (" \xc2\xb7 ") << s.meta.year;
        if (s.meta.origin == vc::Origin::aiExtraction) { st = utf8 ("Extraction IA : exclue du panel"); c = caution; }
        else if (vc::Library::isFactorySource (s.id)) st << utf8 (" \xc2\xb7 r\xc3\xa9" "f\xc3\xa9rence Swell (mesures int\xc3\xa9gr\xc3\xa9" "es)");
        else if (s.fileMissing()) { st << utf8 (" \xc2\xb7 fichier introuvable (mesures conserv\xc3\xa9" "es)"); c = caution; }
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
    chooser = std::make_unique<juce::FileChooser> (utf8 ("Leads de r\xc3\xa9" "f\xc3\xa9rence (WAV, AIFF)"), juce::File(), "*.wav;*.wave;*.aif;*.aiff;*.aifc");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe = juce::Component::SafePointer<LibraryPanel> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && ! fc.getResults().isEmpty()) safe->proc.addFiles (fc.getResults());
                          });
}

void LibraryPanel::askName (bool create)
{
    auto* w = new juce::AlertWindow (create ? utf8 ("Nouveau panel") : utf8 ("Renommer le panel"),
                                     utf8 ("Exemple : R&B \xc2\xb7 Lead a\xc3\xa9rienne"), juce::MessageBoxIconType::NoIcon, this);
    auto* pn = proc.currentPanel();
    w->addTextEditor ("name", create || pn == nullptr ? juce::String() : pn->name);
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (utf8 ("Annuler"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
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
        sub = n == 0 ? utf8 ("Aucune source analys\xc3\xa9" "e") : juce::String (n) + (n > 1 ? utf8 (" sources utilis\xc3\xa9" "es") : utf8 (" source utilis\xc3\xa9" "e"));
        if (pn->period().isNotEmpty()) sub << utf8 (" \xc2\xb7 ") << pn->period();
        if (n > 0) sub << utf8 (" \xc2\xb7 ") << durationText (pn->usableSeconds()) << utf8 (" au total, chaque source p\xc3\xa8se autant");
    }
    paintFrame (g, utf8 ("R\xc3\x89" "F\xc3\x89" "RENCES \xc2\xb7 ") + (pn != nullptr ? pn->name : juce::String()), sub);
    if (getNumRows() == 0)
        text1 (g, utf8 ("Ajouter une r\xc3\xa9" "f\xc3\xa9rence : glisse un WAV ou un AIFF de lead mix\xc3\xa9" "e ici."), list.getBounds().toFloat(), font (13.5f), textDim);
    const int fx = 610;
    const char* labels[] { "Genre", "Intention", "Artiste / session", "Ann\xc3\xa9" "e", "Provenance", "Origine", "Contient" };
    for (int i = 0; i < 7; ++i)
        text1 (g, utf8 (labels[i]), { (float) fx - 106.f, 64.f + 36.f * (float) i + (i == 6 ? 2.f : 0.f), 98.f, 28.f }, font (12.5f), textDim, juce::Justification::centredRight);
    text1 (g, utf8 ("Id\xc3\xa9" "al : leads studio export\xc3\xa9" "es s\xc3\xa9par\xc3\xa9ment, apr\xc3\xa8s EQ, compression, de-essing et saturation, backs et retours d'effets s\xc3\xa9par\xc3\xa9s."),
           { 20.f, 450.f, (float) getWidth() - 40.f, 18.f }, font (12.5f), textDim, juce::Justification::centredLeft);
    text1 (g, utf8 ("Les plages d'un panel viennent uniquement des fichiers analys\xc3\xa9s ici. Une voix extraite par IA ne compte jamais."),
           { 20.f, 470.f, (float) getWidth() - 40.f, 18.f }, font (12.5f), textFaint, juce::Justification::centredLeft);
}
}
