// Swell Vocal Check — overlays kept out of the main view:
//  DetailsPanel: every measure behind one row, against the panel (click a row);
//  LibraryPanel: sources of the current panel, metadata, import / remove, panel management.
#pragma once
#include "Rows.h"
#include "PluginProcessor.h"
#include "SwellLang.h"

namespace vcui
{
class OverlayBase : public juce::Component
{
public:
    OverlayBase();
    std::function<void()> onClose;
    void paintFrame (juce::Graphics&, const juce::String& title, const juce::String& subtitle);
    bool keyPressed (const juce::KeyPress&) override;
    void resized() override;
protected:
    juce::TextButton close { swell::tr ("Close", "Fermer", "Cerrar") };
};

class DetailsPanel final : public OverlayBase
{
public:
    void setRow (vc::Row r) { row = r; repaint(); }
    vc::Row getRow() const { return row; }
    void update (const SwellVocalCheckProcessor::UiData&);
    void paint (juce::Graphics&) override;
private:
    vc::Row row = vc::rowEq;
    SwellVocalCheckProcessor::UiData data;
};

class LibraryPanel final : public OverlayBase, private juce::ListBoxModel, private juce::ChangeListener
{
public:
    explicit LibraryPanel (SwellVocalCheckProcessor&);
    ~LibraryPanel() override;
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void chooseFiles();
    void selectSource (int index);

private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void selectedRowsChanged (int) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void loadForm();
    void commitForm();
    void askName (bool create);

    SwellVocalCheckProcessor& proc;
    juce::ListBox list { "Sources", this };
    juce::TextEditor genre, intent, artist, year, provenance;
    juce::ComboBox origin;
    juce::TextButton reverb { "Reverb" }, delay { "Delay" }, doubles { swell::tr ("Doubles", "Doublages", "Dobles") };
    juce::TextButton add { swell::tr ("Add files…", "Ajouter des fichiers…", "Añadir archivos…") },
                     remove { swell::tr ("Remove", "Retirer", "Quitar") },
                     newPanel { swell::tr ("New panel…", "Nouveau panel…", "Nuevo panel…") },
                     rename { swell::tr ("Rename…", "Renommer…", "Renombrar…") },
                     deletePanel { swell::tr ("Delete panel", "Supprimer le panel", "Eliminar panel") };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String formSource;
    bool loading = false;
};
}
