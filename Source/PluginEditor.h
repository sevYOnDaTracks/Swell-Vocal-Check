// Swell Vocal Check — editor: navy design space 1040 × 585, zoom 75 / 100 / 125 %.
// Top: reference selector + import. Centre: EQ / DYN / S / SAT. Bottom: short event history.
#pragma once
#include "PluginProcessor.h"
#include "ui/Rows.h"
#include "ui/History.h"
#include "ui/Overlays.h"

class SwellVocalCheckEditor final : public juce::AudioProcessorEditor,
                                    public juce::FileDragAndDropTarget,
                                    private juce::Timer,
                                    private juce::ChangeListener
{
public:
    explicit SwellVocalCheckEditor (SwellVocalCheckProcessor&);
    ~SwellVocalCheckEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragging = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    void applyZoom (int percent, bool remember = true);
    void showDetails (int row);          // -1 = close
    void showLibrary (bool);
    void refresh();                      // one UI tick (also called by the snapshot tool)
    juce::String getAdvice() const { return advice; }
    vcui::RowComponent& getRow (int i) { return *rows[(size_t) i]; }
    vcui::LibraryPanel& getLibraryPanel() { return library; }
    vcui::HistoryComponent& getHistory() { return history; }

private:
    class PanelBox final : public juce::ComboBox {};
    void timerCallback() override { refresh(); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuildPanelBox(); refresh(); }
    void place (juce::Component&, juce::Rectangle<int>);
    void rebuildPanelBox();
    void stepPanel (int delta);
    void showGearMenu();
    void showZoomMenu();

    SwellVocalCheckProcessor& proc;
    swellui::NavyLook look;
    juce::Image logo;
    float scale = 1.0f;

    PanelBox panelBox;
    juce::TextButton prev, next, importButton { "Importer" }, gear, zoom;
    std::array<std::unique_ptr<vcui::RowComponent>, vc::numRows> rows;
    vcui::HistoryComponent history;
    vcui::DetailsPanel details;
    vcui::LibraryPanel library;
    juce::TooltipWindow tips { this, 700 };

    SwellVocalCheckProcessor::UiData data;
    juce::String advice, status;
    juce::Colour adviceColour = swellui::text;
    bool dragging = false, rebuilding = false;
    int tick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwellVocalCheckEditor)
};
