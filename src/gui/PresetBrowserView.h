#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "plugin/PluginProcessor.h"
#include "VexelTheme.h"
#include <functional>
#include <vector>

namespace vexel {

class PresetBrowserView : public juce::Component,
                          public juce::ListBoxModel,
                          public juce::Timer {
public:
    explicit PresetBrowserView(VexelAudioProcessor& proc);
    ~PresetBrowserView() override;

    void refreshPresetList();
    void selectPreset(int index);

    std::function<void(int)> onPresetLoaded;
    std::function<void()> onCloseRequested;

    // juce::ListBoxModel overrides
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent& e) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent& e) override;
    void selectedRowsChanged(int lastRowSelected) override;

    // juce::Timer override for audition timeout (fixes N-1)
    void timerCallback() override;
    void visibilityChanged() override;

    void startAudition(int actualIdx);
    void stopAudition(bool restorePreAuditionState = true);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void applyFilter();
    void updateInspector(const Preset* p);
    void showSaveDialog(bool show);

    VexelAudioProcessor& processor_;

    // Filtering & Selected State
    juce::String activeCategory_ = "All";
    juce::String activeTag_ = "All";
    juce::String searchKeyword_;
    std::vector<int> filteredIndices_;
    int selectedPresetIdx_ = 0;
    int inspectorRating_ = 0;

    // Left Column: Categories & Tags
    juce::Label catHeaderLabel_{ {}, "CATEGORIES" };
    juce::OwnedArray<juce::TextButton> catButtons_;
    juce::Label tagHeaderLabel_{ {}, "TAG FILTERS" };
    juce::OwnedArray<juce::TextButton> tagButtons_;

    // Center Column: Search Bar & Preset List
    juce::TextEditor searchEditor_;
    juce::Label countLabel_;
    juce::TextButton savePresetBtn_{ "+ Save Preset" };
    juce::TextButton deletePresetBtn_{ "Delete" };
    juce::ListBox presetListBox_;

    // Right Column: Metadata Inspector
    juce::Label inspectorHeaderLabel_{ {}, "PATCH INSPECTOR" };
    juce::Label nameLabel_;
    juce::TextButton favoriteBtn_{ "FAV" };
    juce::Label catBadgeLabel_;
    juce::Label authorLabel_;
    juce::Label ratingLabel_;
    juce::Label locationDateLabel_;
    juce::TextEditor descEditor_;

    juce::Label macroHeaderLabel_{ {}, "MACRO ASSIGNMENTS" };
    juce::Label macro1Label_, macro2Label_, macro3Label_, macro4Label_;
    juce::Label tagsLabel_;

    juce::TextButton loadBtn_{ "LOAD PRESET" };
    juce::TextButton closeBtn_{ "BACK TO SYNTH" };

    // In-line Save Modal Overlay
    class SaveModal : public juce::Component {
    public:
        SaveModal();
        void paint(juce::Graphics& g) override;
        void resized() override;

        juce::TextEditor nameEditor_, catEditor_, authorEditor_, descEditor_, notesEditor_, tagsEditor_;
        juce::Label errorLabel_;
        juce::TextButton confirmBtn_{ "Save" }, cancelBtn_{ "Cancel" };
    };
    SaveModal saveModal_;
    bool isSaving_ = false;

    // Non-destructive audition snapshot (restored automatically when audition ends)
    bool isAuditioning_ = false;
    bool preAuditionWasModified_ = false;
    juce::MemoryBlock preAuditionState_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PresetBrowserView)
};

} // namespace vexel
