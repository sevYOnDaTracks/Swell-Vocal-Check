// Swell Vocal Check — overlays kept out of the main view:
//  DetailsPanel: every measure behind one row, against the panel (click a row);
//  LibraryPanel: sources of the current panel, metadata, import / remove, panel management.
#pragma once
#include "Rows.h"
#include "PluginProcessor.h"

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
    juce::TextButton close { utf8 ("Fermer") };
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
    juce::TextButton reverb { "Reverb" }, delay { "Delay" }, doubles { "Doublages" };
    juce::TextButton add { utf8 ("Ajouter des fichiers\xe2\x80\xa6") }, remove { "Retirer" }, newPanel { utf8 ("Nouveau panel\xe2\x80\xa6") },
                     rename { utf8 ("Renommer\xe2\x80\xa6") }, deletePanel { utf8 ("Supprimer le panel") };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String formSource;
    bool loading = false;
};
}
