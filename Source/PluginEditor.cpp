#include "PluginEditor.h"
#include "BinaryData.h"
#include "ui/UiPrefs.h"
#include "SwellLang.h"

using namespace swellui;
using swell::tr;

namespace
{
constexpr int kRowX = 30, kRowY = 58, kRowW = 979, kRowH = 66, kRowStep = 71;
const juce::Rectangle<int> kOverlay { 30, 54, 979, 330 }, kLibrary { 30, 54, 979, 512 }, kHistory { 30, 398, 979, 176 };

juce::String peakText (float db) { return db < -140.f ? utf8 ("\xe2\x80\x94") : vc::fmt (db, 1); }
}

SwellVocalCheckEditor::SwellVocalCheckEditor (SwellVocalCheckProcessor& p)
    : AudioProcessorEditor (p), proc (p), library (p)
{
    setLookAndFeel (&look);
    logo = juce::ImageCache::getFromMemory (BinaryData::swell_mark_png, BinaryData::swell_mark_pngSize);

    panelBox.setTitle (tr ("Reference", "Référence", "Referencia"));
    panelBox.setTooltip (tr ("Reference compared with your voice: your own lead or a panel of leads in the same style.",
                             "Référence comparée à ta voix : ta propre lead ou un panel de leads du même style.",
                             "Referencia comparada con tu voz: tu propia lead o un panel de leads del mismo estilo."));
    panelBox.onChange = [this]
    {
        if (rebuilding) return;
        const int id = panelBox.getSelectedId();
        const auto& panels = proc.getLibrary().panels;
        if (id >= 1 && id <= (int) panels.size()) proc.selectPanel (panels[(size_t) id - 1].id);
        else if (id == 900) { rebuildPanelBox(); showLibrary (true); }
    };
    prev.setName ("Prev"); next.setName ("Next");
    prev.setTitle (tr ("Previous reference", "Référence précédente", "Referencia anterior"));
    next.setTitle (tr ("Next reference", "Référence suivante", "Referencia siguiente"));
    prev.setTooltip (prev.getTitle()); next.setTooltip (next.getTitle());
    prev.onClick = [this] { stepPanel (-1); };
    next.onClick = [this] { stepPanel (1); };
    importButton.setButtonText (tr ("Import", "Importer", "Importar"));
    importButton.setTitle (tr ("Import", "Importer", "Importar"));
    importButton.setTooltip (tr ("Import WAV or AIFF leads into the chosen reference, fill in their details, manage the panels. "
                                 "You can also drop a file onto the window.",
                                 "Importer des leads WAV ou AIFF dans la référence choisie, renseigner leurs infos, gérer les panels. "
                                 "Tu peux aussi glisser un fichier sur la fenêtre.",
                                 "Importa leads WAV o AIFF en la referencia elegida, completa sus datos, gestiona los paneles. "
                                 "También puedes arrastrar un archivo a la ventana."));
    importButton.onClick = [this] { showLibrary (! library.isVisible()); };
    gear.setName ("Gear"); gear.setTitle (tr ("Settings", "Réglages", "Ajustes"));
    gear.setTooltip (tr ("Reset the measurement, references, version.", "Réinitialiser la mesure, références, version.",
                         "Reiniciar la medición, referencias, versión."));
    gear.onClick = [this] { showGearMenu(); };
    zoom.setName ("Zoom"); zoom.setTitle (tr ("Interface size", "Taille de l'interface", "Tamaño de la interfaz"));
    zoom.setTooltip (tr ("Interface size: 75, 100 or 125 %.", "Taille de l'interface : 75, 100 ou 125 %.", "Tamaño de la interfaz: 75, 100 o 125 %."));
    zoom.onClick = [this] { showZoomMenu(); };
    for (auto* c : std::initializer_list<juce::Component*> { &panelBox, &prev, &next, &importButton, &gear, &zoom }) addAndMakeVisible (*c);

    rows[vc::rowEq] = std::make_unique<vcui::RowComponent> (vc::rowEq, "EQ", tr ("COLOUR", "COULEUR", "COLOR"), tr ("DARK", "SOMBRE", "OSCURO"), tr ("BRIGHT", "BRILLANT", "BRILLANTE"));
    rows[vc::rowDyn] = std::make_unique<vcui::RowComponent> (vc::rowDyn, "DYN", tr ("DYNAMICS", "DYNAMIQUE", "DINÁMICA"), tr ("OPEN", "OUVERTE", "ABIERTA"), tr ("DENSE", "DENSE", "DENSA"));
    rows[vc::rowSib] = std::make_unique<vcui::RowComponent> (vc::rowSib, "S", tr ("SIBILANCE", "SIBILANCE", "SIBILANCIA"), tr ("SOFT", "DOUX", "SUAVE"), tr ("HARSH", "MARQUÉ", "MARCADA"));
    rows[vc::rowSat] = std::make_unique<vcui::RowComponent> (vc::rowSat, "SAT", tr ("SATURATION", "SATURATION", "SATURACIÓN"), tr ("CLEAN", "PROPRE", "LIMPIA"), tr ("GRIT", "GRAIN", "GRANO"));
    rows[vc::rowEq]->setTooltip (tr ("Colour: balance of body, low-mids, presence and air on the vowels, compared with the panel. Volume does not change it. Click: details.",
                                     "Couleur : équilibre corps, bas-médium, présence et air sur les voyelles, comparé au panel. Le volume ne le change pas. Clic : détails.",
                                     "Color: equilibrio de cuerpo, medios graves, presencia y aire en las vocales, comparado con el panel. El volumen no lo cambia. Clic: detalles."));
    rows[vc::rowDyn]->setTooltip (tr ("Dynamics at the output of your chain: peak / average level gap, variation between syllables and between phrases. Click: details.",
                                      "Dynamique en sortie de ta chaîne : écart crête / niveau moyen, variation entre syllabes et entre phrases. Clic : détails.",
                                      "Dinámica a la salida de tu cadena: diferencia pico / nivel medio, variación entre sílabas y entre frases. Clic: detalles."));
    rows[vc::rowSib]->setTooltip (tr ("Sibilance: each S compared with the highs of the nearby vowels. The marker lights up on the S you just heard. Click: details.",
                                      "Sibilance : chaque S comparé aux aigus des voyelles voisines. Le marqueur s'allume sur le S entendu. Clic : détails.",
                                      "Sibilancia: cada S comparada con los agudos de las vocales cercanas. El marcador se enciende en la S que oyes. Clic: detalles."));
    rows[vc::rowSat]->setTooltip (tr ("Saturation: peak and true peak (original signal), clipped flat tops, estimated harmonic grit. Click: details.",
                                      "Saturation : crête et true peak (signal d'origine), plateaux d'écrêtage, grain harmonique estimé. Clic : détails.",
                                      "Saturación: pico y true peak (señal original), mesetas de recorte, grano armónico estimado. Clic: detalles."));
    for (auto& r : rows)
    {
        auto* rp = r.get();
        r->onClick = [this, rp] { showDetails (details.isVisible() && details.getRow() == rp->getRow() ? -1 : (int) rp->getRow()); };
        addAndMakeVisible (*r);
    }
    addAndMakeVisible (history);
    addChildComponent (details);
    addChildComponent (library);
    details.onClose = [this] { showDetails (-1); };
    library.onClose = [this] { showLibrary (false); };

    proc.addChangeListener (this);
    rebuildPanelBox();
    setResizable (false, false);
    const int wanted = proc.editorZoom > 0 ? proc.editorZoom : swell::ui::loadZoomPercent();
    applyZoom (fittingZoom (*this, wanted), false);
    refresh();
    startTimerHz (30);
}

SwellVocalCheckEditor::~SwellVocalCheckEditor()
{
    stopTimer();
    proc.removeChangeListener (this);
    juce::PopupMenu::dismissAllActiveMenus();
    setLookAndFeel (nullptr);
}

void SwellVocalCheckEditor::place (juce::Component& c, juce::Rectangle<int> r)
{
    c.setTransform (juce::AffineTransform());
    c.setBounds (r);
    c.setTransform (juce::AffineTransform::scale (scale));
}

void SwellVocalCheckEditor::resized()
{
    scale = (float) getWidth() / designW;
    place (prev, { 376, 9, 28, 28 });
    place (panelBox, { 410, 11, 220, 25 });
    place (next, { 636, 9, 28, 28 });
    place (importButton, { 680, 10, 104, 27 });
    place (gear, { 938, 9, 30, 30 });
    place (zoom, { 993, 9, 30, 30 });
    for (int i = 0; i < vc::numRows; ++i) place (*rows[(size_t) i], { kRowX, kRowY + i * kRowStep, kRowW, kRowH });
    place (history, kHistory);
    place (details, kOverlay);
    place (library, kLibrary);
}

void SwellVocalCheckEditor::applyZoom (int percent, bool remember)
{
    const auto s = sizeForZoom (percent);
    setSize (s.getWidth(), s.getHeight());
    proc.editorZoom = percent;
    if (remember) swell::ui::saveZoomPercent (percent);
}

void SwellVocalCheckEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, designH, false));
    g.fillRect (0.f, 0.f, designW, designH);
    g.setColour (juce::Colours::white.withAlpha (.07f));
    g.drawHorizontalLine (headerH, 0, designW);
    g.setColour (juce::Colours::white.withAlpha (.12f));
    g.drawVerticalLine (981, 14.f, 34.f);
    drawHeader (g, logo, "Vocal Check");

    // one piece of advice at a time, or the current state
    const juce::Rectangle<float> line (40.f, 342.f, 960.f, 26.f);
    if (advice.isNotEmpty())
    {
        g.setColour (adviceColour);
        g.fillEllipse (line.getX() + 2.f, line.getCentreY() - 3.5f, 7.f, 7.f);
        text1 (g, advice, line.withTrimmedLeft (18.f), font (14.5f), text, juce::Justification::centredLeft);
    }
    else text1 (g, status, line.withTrimmedLeft (18.f), font (13.5f), textFaint, juce::Justification::centredLeft);

    if (dragging)
    {
        g.setColour (cyan.withAlpha (.08f)); g.fillRect (0.f, 0.f, designW, designH);
        g.setColour (cyan.withAlpha (.8f)); g.drawRoundedRectangle (6.f, 6.f, designW - 12.f, designH - 12.f, 10.f, 2.f);
        text1 (g, tr ("Drop your WAV or AIFF lead: it joins \xe2\x80\x9c", "Dépose ta lead WAV ou AIFF : elle rejoint « ", "Suelta tu lead WAV o AIFF: se une a \xc2\xab ")
                      + data.panelName + tr ("\xe2\x80\x9d", " »", " \xc2\xbb"),
               { 0.f, designH * .5f - 20.f, designW, 40.f }, font (20.f), text);
    }
}

void SwellVocalCheckEditor::rebuildPanelBox()
{
    rebuilding = true;
    panelBox.clear (juce::dontSendNotification);
    const auto& panels = proc.getLibrary().panels;
    int selected = 1;
    for (int i = 0; i < (int) panels.size(); ++i)
    {
        const int n = panels[(size_t) i].usableCount();
        panelBox.addItem (panels[(size_t) i].name + (n > 0 ? utf8 ("  \xc2\xb7  ") + juce::String (n) : juce::String()), i + 1);
        if (panels[(size_t) i].id == proc.getSelectedPanelId()) selected = i + 1;
    }
    panelBox.addSeparator();
    panelBox.addItem (tr ("Manage references…", "Gérer les références…", "Gestionar referencias…"), 900);
    panelBox.setSelectedId (selected, juce::dontSendNotification);
    rebuilding = false;
}

void SwellVocalCheckEditor::stepPanel (int delta)
{
    const auto& panels = proc.getLibrary().panels;
    if (panels.empty()) return;
    int i = 0;
    for (int k = 0; k < (int) panels.size(); ++k) if (panels[(size_t) k].id == proc.getSelectedPanelId()) i = k;
    i = (i + delta + (int) panels.size()) % (int) panels.size();
    proc.selectPanel (panels[(size_t) i].id);
}

void SwellVocalCheckEditor::showDetails (int row)
{
    if (row >= 0) { library.setVisible (false); details.setRow ((vc::Row) row); details.update (data); details.setVisible (true); details.grabKeyboardFocus(); }
    else details.setVisible (false);
}

void SwellVocalCheckEditor::showLibrary (bool show)
{
    if (show) { details.setVisible (false); library.refresh(); library.setVisible (true); library.grabKeyboardFocus(); }
    else library.setVisible (false);
    importButton.setToggleState (show, juce::dontSendNotification);
}

bool SwellVocalCheckEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (vc::isSupportedAudioFile (juce::File (f))) return true;
    return false;
}

void SwellVocalCheckEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragging = false;
    juce::Array<juce::File> list;
    for (auto& f : files) list.add (juce::File (f));
    proc.addFiles (list);
    repaint();
}

void SwellVocalCheckEditor::showGearMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&look);
    m.addItem (1, tr ("Reset measurement", "Réinitialiser la mesure", "Reiniciar la medición"));
    m.addItem (2, tr ("References…", "Références…", "Referencias…"));
    m.addSeparator();
    m.addItem (juce::PopupMenu::Item (juce::String ("Swell Vocal Check ") + JucePlugin_VersionString).setEnabled (false));
    showHeaderMenu (gear, m, 240, [safe = juce::Component::SafePointer<SwellVocalCheckEditor> (this)] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->proc.resetMeasure();
        if (r == 2) safe->showLibrary (true);
    });
}

void SwellVocalCheckEditor::showZoomMenu()
{
    showHeaderMenu (zoom, zoomMenu (*this, look), 108, [safe = juce::Component::SafePointer<SwellVocalCheckEditor> (this)] (int r)
    {
        if (safe != nullptr && r >= 1 && r <= 3) safe->applyZoom (zoomLevels[r - 1]);
    });
}

void SwellVocalCheckEditor::refresh()
{
    proc.getUiData (data);
    const auto& s = data.snap;
    const auto& v = data.verdict;
    const bool noRef = data.sources == 0;
    ++tick;

    auto stateWord = [] (vc::RowView::State st, const juce::String& above, const juce::String& below)
    {
        switch (st)
        {
            case vc::RowView::above: return above;
            case vc::RowView::below: return below;
            case vc::RowView::within: return tr ("Within the panel range", "Dans la plage du panel", "Dentro del rango del panel");
            default: return juce::String();
        }
    };
    auto colourFor = [] (vc::RowView::State st) { return st == vc::RowView::above || st == vc::RowView::below ? caution : text; };
    const juce::String waiting = tr ("Analysing…", "Analyse…", "Analizando…"), dash = utf8 ("\xe2\x80\x94");

    // EQ
    {
        const auto& rv = v.rows[vc::rowEq];
        juce::String a = noRef ? dash : (! rv.ready ? waiting : stateWord (rv.state, tr ("Brighter", "Plus brillante", "Más brillante"), tr ("Darker", "Plus sombre", "Más oscura")));
        juce::String b = noRef ? juce::String() : (! rv.ready ? tr ("several syllables needed", "plusieurs syllabes nécessaires", "se necesitan varias sílabas")
                                                              : tr ("Tilt ", "Pente ", "Pendiente ") + vc::fmt (rv.dev, 1, true) + " dB vs panel");
        rows[vc::rowEq]->setData (rv, s.paused, a, b, colourFor (rv.state));
    }
    // DYN
    {
        const auto& rv = v.rows[vc::rowDyn];
        juce::String a = noRef ? dash : (! rv.ready ? waiting : stateWord (rv.state, tr ("Denser", "Plus dense", "Más densa"), tr ("More open", "Plus ouverte", "Más abierta")));
        juce::String b = noRef || ! s.ready[vc::mCrest] ? (noRef ? juce::String() : tr ("one full phrase needed", "une phrase complète nécessaire", "se necesita una frase completa"))
                                                         : tr ("Peak / average ", "Crête / moyen ", "Pico / media ") + vc::fmt (s.value[vc::mCrest], 1) + " dB";
        rows[vc::rowDyn]->setData (rv, s.paused, a, b, colourFor (rv.state));
    }
    // S + fast marker on the S just heard
    {
        const auto& rv = v.rows[vc::rowSib];
        const SwellVocalCheckProcessor::TimedEvent* lastS = nullptr;
        for (auto it = data.events.rbegin(); it != data.events.rend(); ++it) if (it->e.type == vc::Event::sibilant) { lastS = &*it; break; }
        juce::String a = noRef ? dash : (! rv.ready ? waiting : stateWord (rv.state, tr ("Harsher S", "S plus marqués", "S más marcadas"), tr ("Softer S", "S plus doux", "S más suaves")));
        juce::String b = lastS != nullptr ? tr ("Last S: ", "Dernier S : ", "Última S: ") + vc::fmt (lastS->e.freqHz / 1000.f, 1) + utf8 (" kHz \xc2\xb7 ") + vc::fmt (lastS->e.value, 0, true) + " dB" : juce::String();
        rows[vc::rowSib]->setData (rv, s.paused, a, b, colourFor (rv.state));
        const auto& range = v.ranges[vc::mSibContrast];
        if (lastS != nullptr && data.now - lastS->t < 0.45)
        {
            const float amt = (float) (1.0 - (data.now - lastS->t) / 0.45);
            rows[vc::rowSib]->setFlash (amt, range.valid && lastS->e.value > range.hi ? caution : cyan, "S");
        }
        else rows[vc::rowSib]->setFlash (0, cyan, "S");
    }
    // SAT: absolute levels, flat tops, grain
    {
        const auto& rv = v.rows[vc::rowSat];
        const juce::String peakWord = tr ("PEAK", "PIC", "PICO");
        juce::String a = tr ("Peak ", "Crête ", "Pico ") + peakText (s.peakHoldDb) + (s.peakHoldDb < -140.f ? juce::String() : juce::String (" dBFS"));
        const juce::String undetermined = tr ("undetermined", "indéterminé", "indeterminado");
        const juce::String clip[] { tr ("no", "non", "no"), undetermined, tr ("likely", "probable", "probable") };
        juce::String grain = noRef ? dash : (! rv.ready ? undetermined : (rv.state == vc::RowView::within ? tr ("in range", "dans la plage", "en rango")
                                                          : (rv.state == vc::RowView::above ? tr ("more", "plus", "más") : tr ("less", "moins", "menos"))));
        juce::String b = tr ("Clipping: ", "Écrêtage : ", "Recorte: ") + clip[(int) s.clip] + tr (" · grit: ", " · grain : ", " · grano: ") + grain;
        juce::Colour ac = s.clip == vc::Snapshot::clipLikely ? danger : (s.peakHoldDb > -1.f ? caution : text);
        rows[vc::rowSat]->setData (rv, s.paused, a, b, ac);
        const SwellVocalCheckProcessor::TimedEvent* last = nullptr;
        for (auto it = data.events.rbegin(); it != data.events.rend(); ++it)
            if (it->e.type == vc::Event::peak || it->e.type == vc::Event::clip) { last = &*it; break; }
        if (last != nullptr && data.now - last->t < 0.45)
            rows[vc::rowSat]->setFlash ((float) (1.0 - (data.now - last->t) / 0.45), last->e.type == vc::Event::clip ? danger : caution,
                                        last->e.type == vc::Event::clip ? juce::String ("CLIP") : peakWord);
        else rows[vc::rowSat]->setFlash (0, caution, peakWord);
        const SwellVocalCheckProcessor::TimedEvent* iso = nullptr;
        for (auto it = data.events.rbegin(); it != data.events.rend(); ++it) if (it->e.type == vc::Event::isolatedPeak) { iso = &*it; break; }
        if (iso != nullptr && data.now - iso->t < 0.8) rows[vc::rowDyn]->setFlash ((float) (1.0 - (data.now - iso->t) / 0.8), caution, peakWord);
        else rows[vc::rowDyn]->setFlash (0, caution, peakWord);
    }
    for (auto& r : rows) r->setNoReference (noRef);

    // advice line
    juce::String newAdvice = v.advice, newStatus;
    adviceColour = v.adviceRow == vc::rowSat && s.clip == vc::Snapshot::clipLikely ? danger : caution;
    bool analysing = false; float progress = 0;
    if (auto* pn = proc.currentPanel())
        for (auto& src : pn->sources) if (src.status == vc::Source::Status::analysing || src.status == vc::Source::Status::pending) { analysing = true; progress = src.progress; }
    if (analysing) newStatus = tr ("Analysing the reference in the background… ", "Analyse de la référence en arrière-plan… ", "Analizando la referencia en segundo plano… ") + juce::String (juce::roundToInt (progress * 100)) + " %";
    else if (noRef) newStatus = tr ("Add a reference: drop a WAV or AIFF of a mixed lead onto the window, or click Import.",
                                    "Ajouter une référence : glisse un WAV ou un AIFF de lead mixée sur la fenêtre, ou clique sur Importer.",
                                    "Añade una referencia: arrastra un WAV o AIFF de una lead mezclada a la ventana, o haz clic en Importar.");
    else if (s.paused) newStatus = tr ("Paused: silence or breath, no conclusion.", "En pause : silence ou respiration, aucune conclusion.",
                                       "En pausa: silencio o respiración, sin conclusión.");
    else if (newAdvice.isEmpty()) newStatus = tr ("Nothing to report on this passage.", "Rien à signaler sur ce passage.", "Nada que señalar en este pasaje.");
    if (newAdvice != advice || newStatus != status) { advice = newAdvice; status = newStatus; repaint (juce::Rectangle<int> (0, juce::roundToInt (336 * scale), getWidth(), juce::roundToInt (40 * scale))); }

    history.setData (data);
    if (details.isVisible() && tick % 4 == 0) details.update (data);
}
