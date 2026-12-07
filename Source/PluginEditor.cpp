#include "PluginEditor.h"
#include "BinaryData.h"
#include "ui/UiPrefs.h"

using namespace swellui;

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

    panelBox.setTitle (utf8 ("R\xc3\xa9" "f\xc3\xa9rence"));
    panelBox.setTooltip (utf8 ("R\xc3\xa9" "f\xc3\xa9rence compar\xc3\xa9" "e \xc3\xa0 ta voix : ta propre lead ou un panel de leads du m\xc3\xaame style."));
    panelBox.onChange = [this]
    {
        if (rebuilding) return;
        const int id = panelBox.getSelectedId();
        const auto& panels = proc.getLibrary().panels;
        if (id >= 1 && id <= (int) panels.size()) proc.selectPanel (panels[(size_t) id - 1].id);
        else if (id == 900) { rebuildPanelBox(); showLibrary (true); }
    };
    prev.setName ("Prev"); next.setName ("Next");
    prev.setTitle (utf8 ("R\xc3\xa9" "f\xc3\xa9rence pr\xc3\xa9" "c\xc3\xa9" "dente")); next.setTitle (utf8 ("R\xc3\xa9" "f\xc3\xa9rence suivante"));
    prev.setTooltip (prev.getTitle()); next.setTooltip (next.getTitle());
    prev.onClick = [this] { stepPanel (-1); };
    next.onClick = [this] { stepPanel (1); };
    importButton.setTitle ("Importer");
    importButton.setTooltip (utf8 ("Importer des leads WAV ou AIFF dans la r\xc3\xa9" "f\xc3\xa9rence choisie, renseigner leurs infos, g\xc3\xa9rer les panels. "
                                   "Tu peux aussi glisser un fichier sur la fen\xc3\xaatre."));
    importButton.onClick = [this] { showLibrary (! library.isVisible()); };
    gear.setName ("Gear"); gear.setTitle (utf8 ("R\xc3\xa9glages"));
    gear.setTooltip (utf8 ("R\xc3\xa9initialiser la mesure, r\xc3\xa9" "f\xc3\xa9rences, version."));
    gear.onClick = [this] { showGearMenu(); };
    zoom.setName ("Zoom"); zoom.setTitle (utf8 ("Taille de l'interface"));
    zoom.setTooltip (utf8 ("Taille de l'interface : 75, 100 ou 125 %."));
    zoom.onClick = [this] { showZoomMenu(); };
    for (auto* c : std::initializer_list<juce::Component*> { &panelBox, &prev, &next, &importButton, &gear, &zoom }) addAndMakeVisible (*c);

    rows[vc::rowEq] = std::make_unique<vcui::RowComponent> (vc::rowEq, "EQ", "COULEUR", "SOMBRE", "BRILLANT");
    rows[vc::rowDyn] = std::make_unique<vcui::RowComponent> (vc::rowDyn, "DYN", "DYNAMIQUE", "OUVERTE", "DENSE");
    rows[vc::rowSib] = std::make_unique<vcui::RowComponent> (vc::rowSib, "S", "SIBILANCE", "DOUX", utf8 ("MARQU\xc3\x89"));
    rows[vc::rowSat] = std::make_unique<vcui::RowComponent> (vc::rowSat, "SAT", utf8 ("SATURATION"), "PROPRE", "GRAIN");
    rows[vc::rowEq]->setTooltip (utf8 ("Couleur : \xc3\xa9quilibre corps, bas-m\xc3\xa9" "dium, pr\xc3\xa9sence et air sur les voyelles, compar\xc3\xa9 au panel. Le volume ne le change pas. Clic : d\xc3\xa9tails."));
    rows[vc::rowDyn]->setTooltip (utf8 ("Dynamique en sortie de ta cha\xc3\xae" "ne : \xc3\xa9" "cart cr\xc3\xaa" "te / niveau moyen, variation entre syllabes et entre phrases. Clic : d\xc3\xa9tails."));
    rows[vc::rowSib]->setTooltip (utf8 ("Sibilance : chaque S compar\xc3\xa9 aux aigus des voyelles voisines. Le marqueur s'allume sur le S entendu. Clic : d\xc3\xa9tails."));
    rows[vc::rowSat]->setTooltip (utf8 ("Saturation : cr\xc3\xaa" "te et true peak (signal d'origine), plateaux d'\xc3\xa9" "cr\xc3\xaa" "tage, grain harmonique estim\xc3\xa9. Clic : d\xc3\xa9tails."));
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
        text1 (g, utf8 ("D\xc3\xa9pose ta lead WAV ou AIFF : elle rejoint \xc2\xab ") + data.panelName + utf8 (" \xc2\xbb"),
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
    panelBox.addItem (utf8 ("G\xc3\xa9rer les r\xc3\xa9" "f\xc3\xa9rences\xe2\x80\xa6"), 900);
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
    m.addItem (1, utf8 ("R\xc3\xa9initialiser la mesure"));
    m.addItem (2, utf8 ("R\xc3\xa9" "f\xc3\xa9rences\xe2\x80\xa6"));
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
            case vc::RowView::within: return utf8 ("Dans la plage du panel");
            default: return juce::String();
        }
    };
    auto colourFor = [] (vc::RowView::State st) { return st == vc::RowView::above || st == vc::RowView::below ? caution : text; };
    const juce::String waiting = utf8 ("Analyse\xe2\x80\xa6"), dash = utf8 ("\xe2\x80\x94");

    // EQ
    {
        const auto& rv = v.rows[vc::rowEq];
        juce::String a = noRef ? dash : (! rv.ready ? waiting : stateWord (rv.state, utf8 ("Plus brillante"), utf8 ("Plus sombre")));
        juce::String b = noRef ? juce::String() : (! rv.ready ? utf8 ("plusieurs syllabes n\xc3\xa9" "cessaires") : utf8 ("Pente ") + vc::fmt (rv.dev, 1, true) + utf8 (" dB vs panel"));
        rows[vc::rowEq]->setData (rv, s.paused, a, b, colourFor (rv.state));
    }
    // DYN
    {
        const auto& rv = v.rows[vc::rowDyn];
        juce::String a = noRef ? dash : (! rv.ready ? waiting : stateWord (rv.state, utf8 ("Plus dense"), utf8 ("Plus ouverte")));
        juce::String b = noRef || ! s.ready[vc::mCrest] ? (noRef ? juce::String() : utf8 ("une phrase compl\xc3\xa8te n\xc3\xa9" "cessaire"))
                                                         : utf8 ("Cr\xc3\xaa" "te / moyen ") + vc::fmt (s.value[vc::mCrest], 1) + " dB";
        rows[vc::rowDyn]->setData (rv, s.paused, a, b, colourFor (rv.state));
    }
    // S + fast marker on the S just heard
    {
        const auto& rv = v.rows[vc::rowSib];
        const SwellVocalCheckProcessor::TimedEvent* lastS = nullptr;
        for (auto it = data.events.rbegin(); it != data.events.rend(); ++it) if (it->e.type == vc::Event::sibilant) { lastS = &*it; break; }
        juce::String a = noRef ? dash : (! rv.ready ? waiting : stateWord (rv.state, utf8 ("S plus marqu\xc3\xa9s"), utf8 ("S plus doux")));
        juce::String b = lastS != nullptr ? utf8 ("Dernier S : ") + vc::fmt (lastS->e.freqHz / 1000.f, 1) + utf8 (" kHz \xc2\xb7 ") + vc::fmt (lastS->e.value, 0, true) + " dB" : juce::String();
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
        juce::String a = utf8 ("Cr\xc3\xaa" "te ") + peakText (s.peakHoldDb) + (s.peakHoldDb < -140.f ? juce::String() : juce::String (" dBFS"));
        const char* clip[] { "non", "ind\xc3\xa9termin\xc3\xa9", "probable" };
        juce::String grain = noRef ? dash : (! rv.ready ? utf8 ("ind\xc3\xa9termin\xc3\xa9") : (rv.state == vc::RowView::within ? utf8 ("dans la plage") : (rv.state == vc::RowView::above ? utf8 ("plus") : utf8 ("moins"))));
        juce::String b = utf8 ("\xc3\x89" "cr\xc3\xaa" "tage : ") + utf8 (clip[(int) s.clip]) + utf8 (" \xc2\xb7 grain : ") + grain;
        juce::Colour ac = s.clip == vc::Snapshot::clipLikely ? danger : (s.peakHoldDb > -1.f ? caution : text);
        rows[vc::rowSat]->setData (rv, s.paused, a, b, ac);
        const SwellVocalCheckProcessor::TimedEvent* last = nullptr;
        for (auto it = data.events.rbegin(); it != data.events.rend(); ++it)
            if (it->e.type == vc::Event::peak || it->e.type == vc::Event::clip) { last = &*it; break; }
        if (last != nullptr && data.now - last->t < 0.45)
            rows[vc::rowSat]->setFlash ((float) (1.0 - (data.now - last->t) / 0.45), last->e.type == vc::Event::clip ? danger : caution,
                                        last->e.type == vc::Event::clip ? "CLIP" : "PIC");
        else rows[vc::rowSat]->setFlash (0, caution, "PIC");
        const SwellVocalCheckProcessor::TimedEvent* iso = nullptr;
        for (auto it = data.events.rbegin(); it != data.events.rend(); ++it) if (it->e.type == vc::Event::isolatedPeak) { iso = &*it; break; }
        if (iso != nullptr && data.now - iso->t < 0.8) rows[vc::rowDyn]->setFlash ((float) (1.0 - (data.now - iso->t) / 0.8), caution, "PIC");
        else rows[vc::rowDyn]->setFlash (0, caution, "PIC");
    }
    for (auto& r : rows) r->setNoReference (noRef);

    // advice line
    juce::String newAdvice = v.advice, newStatus;
    adviceColour = v.adviceRow == vc::rowSat && s.clip == vc::Snapshot::clipLikely ? danger : caution;
    bool analysing = false; float progress = 0;
    if (auto* pn = proc.currentPanel())
        for (auto& src : pn->sources) if (src.status == vc::Source::Status::analysing || src.status == vc::Source::Status::pending) { analysing = true; progress = src.progress; }
    if (analysing) newStatus = utf8 ("Analyse de la r\xc3\xa9" "f\xc3\xa9rence en arri\xc3\xa8re-plan\xe2\x80\xa6 ") + juce::String (juce::roundToInt (progress * 100)) + " %";
    else if (noRef) newStatus = utf8 ("Ajouter une r\xc3\xa9" "f\xc3\xa9rence : glisse un WAV ou un AIFF de lead mix\xc3\xa9" "e sur la fen\xc3\xaatre, ou clique sur Importer.");
    else if (s.paused) newStatus = utf8 ("En pause : silence ou respiration, aucune conclusion.");
    else if (newAdvice.isEmpty()) newStatus = utf8 ("Rien \xc3\xa0 signaler sur ce passage.");
    if (newAdvice != advice || newStatus != status) { advice = newAdvice; status = newStatus; repaint (juce::Rectangle<int> (0, juce::roundToInt (336 * scale), getWidth(), juce::roundToInt (40 * scale))); }

    history.setData (data);
    if (details.isVisible() && tick % 4 == 0) details.update (data);
}
