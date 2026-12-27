#include "PresetBrowserView.h"
#include <algorithm>

namespace vexel {

PresetBrowserView::PresetBrowserView(VexelAudioProcessor& proc)
    : processor_(proc) {

    // -------------------------------------------------------------------------
    // Left Column: Categories & Tags
    // -------------------------------------------------------------------------
    catHeaderLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    catHeaderLabel_.setColour(juce::Label::textColourId, Colors::neonCyan);
    addAndMakeVisible(catHeaderLabel_);

    const juce::String categories[] = {
        "All", "Favorites", "Basic", "Bass", "Lead", "Pad", "Pluck", "Brass", "Strings", "Keys", "FX & Arp", "User Presets"
    };

    for (const auto& cat : categories) {
        auto* btn = catButtons_.add(new juce::TextButton(cat));
        btn->setButtonText(cat);
        bool initSel = (cat == activeCategory_);
        btn->setColour(juce::TextButton::buttonColourId, initSel ? Colors::panelHeader : Colors::panelBg);
        btn->setColour(juce::TextButton::textColourOffId, initSel ? Colors::neonCyan : (cat == "Favorites" ? Colors::neonYellow : Colors::textSecondary));
        btn->onClick = [this, cat]() {
            activeCategory_ = cat;
            for (auto* b : catButtons_) {
                bool sel = (b->getButtonText() == cat);
                bool isFavBtn = (b->getButtonText() == "Favorites");
                b->setColour(juce::TextButton::buttonColourId, sel ? Colors::panelHeader : Colors::panelBg);
                b->setColour(juce::TextButton::textColourOffId, sel ? (isFavBtn ? Colors::neonYellow : Colors::neonCyan)
                                                                    : (isFavBtn ? Colors::neonYellow.withAlpha(0.75f) : Colors::textSecondary));
            }
            applyFilter();
        };
        addAndMakeVisible(btn);
    }

    tagHeaderLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    tagHeaderLabel_.setColour(juce::Label::textColourId, Colors::neonCyan);
    addAndMakeVisible(tagHeaderLabel_);

    const juce::String tags[] = {
        "All", "Cyber", "Retro", "Lo-Fi", "Ambient", "Acid", "Punchy", "Warm", "FM"
    };

    for (const auto& tag : tags) {
        auto* btn = tagButtons_.add(new juce::TextButton(tag));
        btn->setButtonText(tag);
        bool initSel = (tag == activeTag_);
        btn->setColour(juce::TextButton::buttonColourId, initSel ? Colors::panelHeader : Colors::panelBg);
        btn->setColour(juce::TextButton::textColourOffId, initSel ? Colors::neonGreen : Colors::textSecondary);
        btn->onClick = [this, tag]() {
            activeTag_ = tag;
            for (auto* b : tagButtons_) {
                bool sel = (b->getButtonText() == tag);
                b->setColour(juce::TextButton::buttonColourId, sel ? Colors::panelHeader : Colors::panelBg);
                b->setColour(juce::TextButton::textColourOffId, sel ? Colors::neonGreen : Colors::textSecondary);
            }
            applyFilter();
        };
        addAndMakeVisible(btn);
    }

    // -------------------------------------------------------------------------
    // Center Column: Search & Preset List
    // -------------------------------------------------------------------------
    searchEditor_.setTextToShowWhenEmpty("Search presets, tags, authors...", Colors::textSecondary);
    searchEditor_.setColour(juce::TextEditor::backgroundColourId, Colors::panelBg.darker(0.3f));
    searchEditor_.setColour(juce::TextEditor::outlineColourId, Colors::panelBorder);
    searchEditor_.setColour(juce::TextEditor::focusedOutlineColourId, Colors::neonCyan);
    searchEditor_.setColour(juce::TextEditor::textColourId, Colors::textPrimary);
    searchEditor_.onTextChange = [this]() {
        searchKeyword_ = searchEditor_.getText().trim();
        applyFilter();
    };
    addAndMakeVisible(searchEditor_);

    countLabel_.setFont(juce::FontOptions(10.5f, juce::Font::plain));
    countLabel_.setColour(juce::Label::textColourId, Colors::textSecondary);
    addAndMakeVisible(countLabel_);

    savePresetBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
    savePresetBtn_.setColour(juce::TextButton::textColourOffId, Colors::neonCyan);
    savePresetBtn_.onClick = [this]() { showSaveDialog(true); };
    addAndMakeVisible(savePresetBtn_);

    deletePresetBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelBg);
    deletePresetBtn_.setColour(juce::TextButton::textColourOffId, juce::Colours::red.brighter(0.3f));
    deletePresetBtn_.onClick = [this]() {
        if (selectedPresetIdx_ >= 0 && selectedPresetIdx_ < static_cast<int>(filteredIndices_.size())) {
            int actualIdx = filteredIndices_[static_cast<size_t>(selectedPresetIdx_)];
            auto presets = processor_.getPresets();
            if (actualIdx < 0 || actualIdx >= static_cast<int>(presets.size()) || !presets[static_cast<size_t>(actualIdx)].isUserPreset) {
                return;
            }
            juce::String presetName = presets[static_cast<size_t>(actualIdx)].name;
            juce::File targetFile = presets[static_cast<size_t>(actualIdx)].filePath;
            juce::Component::SafePointer<PresetBrowserView> safeThis(this);
            auto options = juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::WarningIcon)
                .withTitle("Delete User Preset")
                .withMessage("Permanently delete user preset \"" + presetName + "\"? Your current active sound will be kept.")
                .withButton("Delete")
                .withButton("Cancel")
                .withAssociatedComponent(this);
            juce::AlertWindow::showAsync(options, [safeThis, targetFile](int result) {
                if (safeThis != nullptr && result == 1) {
                    if (safeThis->processor_.deleteUserPresetByFile(targetFile)) {
                        safeThis->refreshPresetList();
                    }
                }
            });
        }
    };
    addAndMakeVisible(deletePresetBtn_);

    presetListBox_.setModel(this);
    presetListBox_.setRowHeight(32);
    presetListBox_.setColour(juce::ListBox::backgroundColourId, Colors::panelBg.darker(0.4f));
    presetListBox_.setOutlineThickness(1);
    presetListBox_.setColour(juce::ListBox::outlineColourId, Colors::panelBorder);
    addAndMakeVisible(presetListBox_);

    // -------------------------------------------------------------------------
    // Right Column: Patch Inspector
    // -------------------------------------------------------------------------
    inspectorHeaderLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    inspectorHeaderLabel_.setColour(juce::Label::textColourId, Colors::neonCyan);
    addAndMakeVisible(inspectorHeaderLabel_);

    nameLabel_.setFont(juce::FontOptions(17.0f, juce::Font::bold));
    nameLabel_.setColour(juce::Label::textColourId, Colors::textPrimary);
    addAndMakeVisible(nameLabel_);

    favoriteBtn_.setTooltip("Toggle Favorite preset");
    favoriteBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
    favoriteBtn_.setColour(juce::TextButton::textColourOffId, Colors::textSecondary);
    favoriteBtn_.onClick = [this]() {
        if (selectedPresetIdx_ >= 0 && selectedPresetIdx_ < static_cast<int>(filteredIndices_.size())) {
            int actualIdx = filteredIndices_[static_cast<size_t>(selectedPresetIdx_)];
            auto presets = processor_.getPresets();
            if (actualIdx >= 0 && actualIdx < static_cast<int>(presets.size())) {
                processor_.togglePresetFavorite(presets[static_cast<size_t>(actualIdx)].name);
                applyFilter();
                if (activeCategory_ != "Favorites") {
                    selectPreset(actualIdx);
                }
            }
        }
    };
    addAndMakeVisible(favoriteBtn_);

    catBadgeLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    catBadgeLabel_.setColour(juce::Label::textColourId, Colors::neonCyan);
    addAndMakeVisible(catBadgeLabel_);

    authorLabel_.setFont(juce::FontOptions(11.0f, juce::Font::plain));
    authorLabel_.setColour(juce::Label::textColourId, Colors::textSecondary);
    addAndMakeVisible(authorLabel_);

    ratingLabel_.setFont(juce::FontOptions(13.0f, juce::Font::plain));
    ratingLabel_.setColour(juce::Label::textColourId, Colors::neonYellow);
    addAndMakeVisible(ratingLabel_);

    locationDateLabel_.setFont(juce::FontOptions(10.0f, juce::Font::plain));
    locationDateLabel_.setColour(juce::Label::textColourId, Colors::textSecondary);
    addAndMakeVisible(locationDateLabel_);

    descEditor_.setMultiLine(true);
    descEditor_.setReadOnly(true);
    descEditor_.setCaretVisible(false);
    descEditor_.setColour(juce::TextEditor::backgroundColourId, Colors::panelBg.darker(0.2f));
    descEditor_.setColour(juce::TextEditor::outlineColourId, Colors::panelBorder);
    descEditor_.setColour(juce::TextEditor::textColourId, Colors::textPrimary);
    descEditor_.setFont(juce::FontOptions(11.0f, juce::Font::plain));
    addAndMakeVisible(descEditor_);

    macroHeaderLabel_.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    macroHeaderLabel_.setColour(juce::Label::textColourId, Colors::neonCyan);
    addAndMakeVisible(macroHeaderLabel_);

    auto setupMacroLabel = [this](juce::Label& lbl) {
        lbl.setFont(juce::FontOptions(9.5f, juce::Font::plain));
        lbl.setColour(juce::Label::textColourId, Colors::textSecondary);
        addAndMakeVisible(lbl);
    };
    setupMacroLabel(macro1Label_);
    setupMacroLabel(macro2Label_);
    setupMacroLabel(macro3Label_);
    setupMacroLabel(macro4Label_);

    tagsLabel_.setFont(juce::FontOptions(9.5f, juce::Font::plain));
    tagsLabel_.setColour(juce::Label::textColourId, Colors::neonGreen);
    addAndMakeVisible(tagsLabel_);

    loadBtn_.setColour(juce::TextButton::buttonColourId, Colors::neonCyan);
    loadBtn_.setColour(juce::TextButton::textColourOffId, Colors::bgChassis);
    loadBtn_.onClick = [this]() {
        if (selectedPresetIdx_ >= 0 && selectedPresetIdx_ < static_cast<int>(filteredIndices_.size())) {
            int actualIdx = filteredIndices_[static_cast<size_t>(selectedPresetIdx_)];
            auto commitLoad = [this, actualIdx]() {
                stopAudition(false);
                processor_.loadPresetByIndex(actualIdx);
                if (onPresetLoaded) onPresetLoaded(actualIdx);
            };

            bool hasUnsaved = isAuditioning_ ? preAuditionWasModified_ : processor_.isPatchModified();
            if (hasUnsaved) {
                auto presets = processor_.getPresets();
                juce::String targetName = (actualIdx >= 0 && actualIdx < static_cast<int>(presets.size()))
                    ? presets[static_cast<size_t>(actualIdx)].name : "selected preset";
                juce::Component::SafePointer<PresetBrowserView> safeThis(this);
                auto options = juce::MessageBoxOptions()
                    .withIconType(juce::MessageBoxIconType::QuestionIcon)
                    .withTitle("Discard Unsaved Changes?")
                    .withMessage("Load \"" + targetName + "\" and discard your unsaved edits to the current patch?")
                    .withButton("Load")
                    .withButton("Cancel")
                    .withAssociatedComponent(this);
                juce::AlertWindow::showAsync(options, [safeThis, actualIdx](int result) {
                    if (safeThis != nullptr) {
                        if (result == 1) {
                            safeThis->stopAudition(false);
                            safeThis->processor_.loadPresetByIndex(actualIdx);
                            if (safeThis->onPresetLoaded) safeThis->onPresetLoaded(actualIdx);
                        } else {
                            safeThis->stopAudition(true);
                        }
                    }
                });
            } else {
                commitLoad();
            }
        }
    };
    addAndMakeVisible(loadBtn_);

    closeBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
    closeBtn_.setColour(juce::TextButton::textColourOffId, Colors::textPrimary);
    closeBtn_.onClick = [this]() {
        if (onCloseRequested) onCloseRequested();
    };
    addAndMakeVisible(closeBtn_);

    // -------------------------------------------------------------------------
    // Save Modal Wire-up
    // -------------------------------------------------------------------------
    addChildComponent(saveModal_);
    saveModal_.confirmBtn_.onClick = [this]() {
        juce::String name = saveModal_.nameEditor_.getText().trim();
        juce::String cat = saveModal_.catEditor_.getText().trim();
        juce::String author = saveModal_.authorEditor_.getText().trim();
        juce::String desc = saveModal_.descEditor_.getText().trim();
        juce::String notes = saveModal_.notesEditor_.getText().trim();
        juce::String tags = saveModal_.tagsEditor_.getText().trim();

        if (name.isEmpty()) {
            saveModal_.errorLabel_.setText("Please enter a preset name.", juce::dontSendNotification);
            return;
        }

        auto doSave = [this, name, cat, author, desc, notes, tags]() {
            if (processor_.saveUserPreset(name, cat, author, desc, notes, tags)) {
                saveModal_.errorLabel_.setText("", juce::dontSendNotification);
                showSaveDialog(false);
                refreshPresetList();
                selectPreset(processor_.getActivePresetIndex());
            } else {
                saveModal_.errorLabel_.setText("Could not save preset file. Check filename and folder permissions.", juce::dontSendNotification);
            }
        };

        if (processor_.userPresetExists(name)) {
            juce::Component::SafePointer<PresetBrowserView> safeThis(this);
            auto options = juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::QuestionIcon)
                .withTitle("Overwrite Preset")
                .withMessage("A user preset named \"" + juce::File::createLegalFileName(name) + "\" already exists. Overwrite it?")
                .withButton("Overwrite")
                .withButton("Cancel")
                .withAssociatedComponent(this);
            juce::AlertWindow::showAsync(options, [safeThis, doSave](int result) {
                if (safeThis != nullptr && result == 1) {
                    doSave();
                }
            });
        } else {
            doSave();
        }
    };
    saveModal_.cancelBtn_.onClick = [this]() {
        saveModal_.errorLabel_.setText("", juce::dontSendNotification);
        showSaveDialog(false);
    };

    // Initial state
    refreshPresetList();
}

PresetBrowserView::~PresetBrowserView() {
    stopAudition(true);
}

void PresetBrowserView::visibilityChanged() {
    if (!isVisible()) {
        stopAudition(true);
    }
}

void PresetBrowserView::startAudition(int actualIdx) {
    stopTimer();
    processor_.getKeyboardState().noteOff(1, 60, 0.0f);

    if (!isAuditioning_) {
        preAuditionState_.reset();
        preAuditionWasModified_ = processor_.isPatchModified();
        processor_.getStateInformation(preAuditionState_);
        isAuditioning_ = true;
    }

    processor_.loadPresetByIndex(actualIdx, false);
    processor_.getKeyboardState().noteOn(1, 60, 0.85f);
    startTimer(1200); // 1.2s non-destructive audition
}

void PresetBrowserView::stopAudition(bool restorePreAuditionState) {
    stopTimer();
    processor_.getKeyboardState().noteOff(1, 60, 0.0f);

    if (isAuditioning_) {
        isAuditioning_ = false;
        if (restorePreAuditionState && preAuditionState_.getSize() > 0) {
            processor_.setStateInformation(preAuditionState_.getData(), static_cast<int>(preAuditionState_.getSize()));
        }
        preAuditionState_.reset();
        preAuditionWasModified_ = false;
    }
}

void PresetBrowserView::timerCallback() {
    stopAudition(true);
}

void PresetBrowserView::refreshPresetList() {
    processor_.ensureUserPresetsScanned();
    applyFilter();
    auto presets = processor_.getPresets();
    if (!filteredIndices_.empty()) {
        selectedPresetIdx_ = std::clamp(selectedPresetIdx_, 0, static_cast<int>(filteredIndices_.size()) - 1);
        presetListBox_.selectRow(selectedPresetIdx_);
        int actual = filteredIndices_[static_cast<size_t>(selectedPresetIdx_)];
        if (actual >= 0 && actual < static_cast<int>(presets.size())) {
            updateInspector(&presets[static_cast<size_t>(actual)]);
        }
    }
}

void PresetBrowserView::selectPreset(int actualIndex) {
    auto presets = processor_.getPresets();
    for (size_t i = 0; i < filteredIndices_.size(); ++i) {
        if (filteredIndices_[i] == actualIndex) {
            selectedPresetIdx_ = static_cast<int>(i);
            presetListBox_.selectRow(selectedPresetIdx_);
            presetListBox_.scrollToEnsureRowIsOnscreen(selectedPresetIdx_);
            if (actualIndex >= 0 && actualIndex < static_cast<int>(presets.size())) {
                updateInspector(&presets[static_cast<size_t>(actualIndex)]);
            }
            break;
        }
    }
}

void PresetBrowserView::showSaveDialog(bool show) {
    isSaving_ = show;
    saveModal_.setVisible(show);
    if (show) {
        saveModal_.errorLabel_.setText("", juce::dontSendNotification);
        saveModal_.setBounds(getLocalBounds());
        saveModal_.toFront(true);
        saveModal_.nameEditor_.grabKeyboardFocus();
    }
}

void PresetBrowserView::applyFilter() {
    filteredIndices_.clear();
    auto presets = processor_.getPresets();

    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
        const auto& p = presets[static_cast<size_t>(i)];

        // Category filter
        bool catMatch = false;
        if (activeCategory_ == "All") {
            catMatch = true;
        } else if (activeCategory_ == "Favorites") {
            catMatch = processor_.isPresetFavorite(p.name);
        } else if (activeCategory_ == "User Presets") {
            catMatch = p.isUserPreset;
        } else if (activeCategory_ == "FX & Arp") {
            catMatch = (p.category == "FX" || p.category == "Arp" || p.category == "FX & Arp");
        } else {
            catMatch = p.category.equalsIgnoreCase(activeCategory_);
        }

        // Tag filter
        bool tagMatch = (activeTag_ == "All") || p.tags.containsIgnoreCase(activeTag_);

        // Keyword search
        bool searchMatch = true;
        if (searchKeyword_.isNotEmpty()) {
            searchMatch = p.name.containsIgnoreCase(searchKeyword_) ||
                          p.author.containsIgnoreCase(searchKeyword_) ||
                          p.category.containsIgnoreCase(searchKeyword_) ||
                          p.tags.containsIgnoreCase(searchKeyword_) ||
                          p.description.containsIgnoreCase(searchKeyword_);
        }

        if (catMatch && tagMatch && searchMatch) {
            filteredIndices_.push_back(i);
        }
    }

    countLabel_.setText("Showing " + juce::String(filteredIndices_.size()) + " of " + juce::String(presets.size()) + " presets", juce::dontSendNotification);
    presetListBox_.updateContent();

    if (!filteredIndices_.empty()) {
        selectedPresetIdx_ = std::clamp(selectedPresetIdx_, 0, static_cast<int>(filteredIndices_.size()) - 1);
        presetListBox_.selectRow(selectedPresetIdx_);
        updateInspector(&presets[static_cast<size_t>(filteredIndices_[static_cast<size_t>(selectedPresetIdx_)])]);
    } else {
        presetListBox_.deselectAllRows();
        updateInspector(nullptr);
    }
}

void PresetBrowserView::updateInspector(const Preset* p) {
    if (p == nullptr) {
        nameLabel_.setText("No Preset Found", juce::dontSendNotification);
        catBadgeLabel_.setText("", juce::dontSendNotification);
        authorLabel_.setText("", juce::dontSendNotification);
        ratingLabel_.setText("", juce::dontSendNotification);
        inspectorRating_ = 0;
        locationDateLabel_.setText("", juce::dontSendNotification);
        descEditor_.setText("");
        macro1Label_.setText("", juce::dontSendNotification);
        macro2Label_.setText("", juce::dontSendNotification);
        macro3Label_.setText("", juce::dontSendNotification);
        macro4Label_.setText("", juce::dontSendNotification);
        tagsLabel_.setText("", juce::dontSendNotification);
        favoriteBtn_.setEnabled(false);
        favoriteBtn_.setColour(juce::TextButton::textColourOffId, Colors::textSecondary);
        deletePresetBtn_.setEnabled(false);
        repaint();
        return;
    }

    nameLabel_.setText(p->name, juce::dontSendNotification);
    bool isFav = processor_.isPresetFavorite(p->name);
    favoriteBtn_.setEnabled(true);
    favoriteBtn_.setButtonText(isFav ? "FAV *" : "FAV");
    favoriteBtn_.setColour(juce::TextButton::buttonColourId, isFav ? Colors::neonYellow.withAlpha(0.22f) : Colors::panelHeader);
    favoriteBtn_.setColour(juce::TextButton::textColourOffId, isFav ? Colors::neonYellow : Colors::textSecondary);
    catBadgeLabel_.setText(p->category + (p->subCategory.isNotEmpty() ? " // " + p->subCategory : ""), juce::dontSendNotification);
    authorLabel_.setText("By " + p->author, juce::dontSendNotification);

    inspectorRating_ = std::clamp(p->rating, 0, 5);
    ratingLabel_.setText("", juce::dontSendNotification);

    locationDateLabel_.setText(p->location + "  |  " + p->dateModified, juce::dontSendNotification);
    descEditor_.setText(p->description);

    // Parse macro descriptions from notes
    auto notesLines = juce::StringArray::fromTokens(p->notes, ",", "");
    macro1Label_.setText(notesLines.size() > 0 ? notesLines[0].trim() : "M1: Macro 1", juce::dontSendNotification);
    macro2Label_.setText(notesLines.size() > 1 ? notesLines[1].trim() : "M2: Macro 2", juce::dontSendNotification);
    macro3Label_.setText(notesLines.size() > 2 ? notesLines[2].trim() : "M3: Macro 3", juce::dontSendNotification);
    macro4Label_.setText(notesLines.size() > 3 ? notesLines[3].trim() : "M4: Macro 4", juce::dontSendNotification);

    tagsLabel_.setText("TAGS: " + p->tags, juce::dontSendNotification);
    deletePresetBtn_.setEnabled(p->isUserPreset);
    repaint();
}

// -------------------------------------------------------------------------
// ListBoxModel Implementation
// -------------------------------------------------------------------------
int PresetBrowserView::getNumRows() {
    return static_cast<int>(filteredIndices_.size());
}

static void drawVectorStars(juce::Graphics& g, float startX, float centerY, int rating, float outerR = 4.6f) {
    for (int s = 0; s < 5; ++s) {
        juce::Path star;
        star.addStar({ startX + static_cast<float>(s) * (outerR * 2.5f) + outerR, centerY }, 5, outerR * 0.45f, outerR, 0.0f);
        if (s < rating) {
            g.setColour(Colors::neonYellow);
            g.fillPath(star);
        } else {
            g.setColour(Colors::panelBorder.brighter(0.2f));
            g.strokePath(star, juce::PathStrokeType(1.0f));
        }
    }
}

void PresetBrowserView::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) {
    if (rowNumber < 0 || rowNumber >= static_cast<int>(filteredIndices_.size())) return;

    auto presets = processor_.getPresets();
    int actualIdx = filteredIndices_[static_cast<size_t>(rowNumber)];
    if (actualIdx < 0 || actualIdx >= static_cast<int>(presets.size())) return;
    const auto& p = presets[static_cast<size_t>(actualIdx)];

    auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));

    if (rowIsSelected) {
        g.setColour(Colors::panelHeader.brighter(0.22f));
        g.fillRect(r);
        g.setColour(Colors::neonCyan);
        g.fillRect(0.0f, 0.0f, 3.0f, static_cast<float>(height));
    } else {
        if (rowNumber % 2 == 1) {
            g.setColour(Colors::panelBg.darker(0.2f));
            g.fillRect(r);
        }
    }

    // Play icon at x = 10
    g.setColour(rowIsSelected ? Colors::neonCyan : Colors::textSecondary);
    juce::Path playIcon;
    playIcon.addTriangle(10.0f, height * 0.5f - 4.5f, 10.0f, height * 0.5f + 4.5f, 17.0f, height * 0.5f);
    g.fillPath(playIcon);

    // Clickable Favorite Star at x = 28
    bool isFav = processor_.isPresetFavorite(p.name);
    juce::Path favStar;
    favStar.addStar({ 31.0f, static_cast<float>(height) * 0.5f }, 5, 2.7f, 6.0f, 0.0f);
    if (isFav) {
        g.setColour(Colors::neonYellow);
        g.fillPath(favStar);
    } else {
        g.setColour(Colors::panelBorder.brighter(0.35f));
        g.strokePath(favStar, juce::PathStrokeType(1.1f));
    }

    // Name at x = 44
    g.setColour(rowIsSelected ? Colors::textPrimary : Colors::textPrimary.withAlpha(0.9f));
    g.setFont(juce::FontOptions(11.5f, rowIsSelected ? juce::Font::bold : juce::Font::plain));
    g.drawText(p.name, 44, 0, 210, height, juce::Justification::centredLeft, true);

    // Category Badge at x = 260
    auto badgeArea = juce::Rectangle<float>(260.0f, height * 0.5f - 8.0f, 75.0f, 16.0f);
    g.setColour(Colors::panelBorder);
    g.fillRoundedRectangle(badgeArea, 3.0f);
    g.setColour(rowIsSelected ? Colors::neonCyan : Colors::textSecondary);
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(p.category, badgeArea, juce::Justification::centred, true);

    // Author at x = 345
    g.setColour(Colors::textSecondary);
    g.setFont(juce::FontOptions(10.5f, juce::Font::plain));
    g.drawText(p.author, 345, 0, 140, height, juce::Justification::centredLeft, true);

    // Vector Star Rating at x = 498 (fixes N-15)
    drawVectorStars(g, 498.0f, static_cast<float>(height) * 0.5f, p.rating, 4.5f);
}

void PresetBrowserView::listBoxItemClicked(int row, const juce::MouseEvent& e) {
    if (row >= 0 && row < static_cast<int>(filteredIndices_.size())) {
        selectedPresetIdx_ = row;
        auto presets = processor_.getPresets();
        int actualIdx = filteredIndices_[static_cast<size_t>(row)];
        if (actualIdx >= 0 && actualIdx < static_cast<int>(presets.size())) {
            updateInspector(&presets[static_cast<size_t>(actualIdx)]);
        }

        // Click on play triangle triggers audition load & sound (fixes N-1)
        if (e.x < 22) {
            startAudition(actualIdx);
        } else if (e.x >= 22 && e.x < 42) {
            if (actualIdx >= 0 && actualIdx < static_cast<int>(presets.size())) {
                processor_.togglePresetFavorite(presets[static_cast<size_t>(actualIdx)].name);
                applyFilter();
                if (activeCategory_ != "Favorites") {
                    selectPreset(actualIdx);
                }
            }
        }
    }
}

void PresetBrowserView::listBoxItemDoubleClicked(int row, const juce::MouseEvent&) {
    if (row >= 0 && row < static_cast<int>(filteredIndices_.size())) {
        int actualIdx = filteredIndices_[static_cast<size_t>(row)];
        startAudition(actualIdx);
    }
}

void PresetBrowserView::selectedRowsChanged(int lastRowSelected) {
    if (lastRowSelected >= 0 && lastRowSelected < static_cast<int>(filteredIndices_.size())) {
        selectedPresetIdx_ = lastRowSelected;
        auto presets = processor_.getPresets();
        int actualIdx = filteredIndices_[static_cast<size_t>(lastRowSelected)];
        if (actualIdx >= 0 && actualIdx < static_cast<int>(presets.size())) {
            updateInspector(&presets[static_cast<size_t>(actualIdx)]);
        }
    }
}

void PresetBrowserView::paint(juce::Graphics& g) {
    g.fillAll(Colors::panelBg);
    if (inspectorRating_ > 0) {
        auto rBounds = ratingLabel_.getBounds().toFloat();
        drawVectorStars(g, rBounds.getX() + 4.0f, rBounds.getCentreY(), inspectorRating_, 5.2f);
    }
}

void PresetBrowserView::resized() {
    int totalW = getWidth();
    int totalH = getHeight();

    // Column 1: Categories & Tags (x = 8, w = 180)
    int col1X = 8;
    int col1W = 180;
    catHeaderLabel_.setBounds(col1X, 8, col1W, 20);

    int btnY = 30;
    for (auto* btn : catButtons_) {
        btn->setBounds(col1X, btnY, col1W, 21);
        btnY += 23;
    }

    btnY += 8;
    tagHeaderLabel_.setBounds(col1X, btnY, col1W, 18);
    btnY += 22;

    int tagCol = 0;
    int tagX0 = col1X;
    int tagY = btnY;
    for (auto* btn : tagButtons_) {
        btn->setBounds(tagX0 + tagCol * 88, tagY, 84, 20);
        tagCol = 1 - tagCol;
        if (tagCol == 0) tagY += 24;
    }

    // Column 2: Search Bar & Preset List (x = 196, w = 590)
    int col2X = 196;
    int col2W = 590;

    searchEditor_.setBounds(col2X, 8, 255, 26);
    countLabel_.setBounds(col2X + 262, 8, 152, 26);
    savePresetBtn_.setBounds(col2X + col2W - 170, 8, 100, 24);
    deletePresetBtn_.setBounds(col2X + col2W - 65, 8, 60, 24);

    presetListBox_.setBounds(col2X, 40, col2W, totalH - 48);

    // Column 3: Patch Inspector (x = 794, w = totalW - 802)
    int col3X = 794;
    int col3W = totalW - col3X - 8;

    inspectorHeaderLabel_.setBounds(col3X, 8, col3W, 20);
    nameLabel_.setBounds(col3X, 32, col3W - 54, 24);
    favoriteBtn_.setBounds(col3X + col3W - 50, 32, 50, 22);
    catBadgeLabel_.setBounds(col3X, 58, col3W, 18);
    authorLabel_.setBounds(col3X, 78, col3W, 16);
    ratingLabel_.setBounds(col3X, 96, col3W, 18);
    locationDateLabel_.setBounds(col3X, 116, col3W, 14);

    descEditor_.setBounds(col3X, 136, col3W, 140);

    macroHeaderLabel_.setBounds(col3X, 286, col3W, 18);
    macro1Label_.setBounds(col3X, 306, col3W, 16);
    macro2Label_.setBounds(col3X, 324, col3W, 16);
    macro3Label_.setBounds(col3X, 342, col3W, 16);
    macro4Label_.setBounds(col3X, 360, col3W, 16);

    tagsLabel_.setBounds(col3X, 386, col3W, 30);

    loadBtn_.setBounds(col3X, totalH - 80, col3W, 32);
    closeBtn_.setBounds(col3X, totalH - 42, col3W, 28);

    // Modal covers the full browser area (never 0x0 size, fixes N-2)
    saveModal_.setBounds(getLocalBounds());
}

// -------------------------------------------------------------------------
// SaveModal Implementation
// -------------------------------------------------------------------------
PresetBrowserView::SaveModal::SaveModal() {
    setInterceptsMouseClicks(true, true);

    auto setupEditor = [this](juce::TextEditor& ed, const juce::String& placeholder) {
        ed.setTextToShowWhenEmpty(placeholder, Colors::textSecondary);
        ed.setColour(juce::TextEditor::backgroundColourId, Colors::panelBg.darker(0.3f));
        ed.setColour(juce::TextEditor::outlineColourId, Colors::panelBorder);
        ed.setColour(juce::TextEditor::textColourId, Colors::textPrimary);
        addAndMakeVisible(ed);
    };

    setupEditor(nameEditor_, "Preset Name (required)");
    setupEditor(catEditor_, "Category (e.g. Bass, Lead, Pad)");
    setupEditor(authorEditor_, "Sound Designer / Author");
    setupEditor(descEditor_, "Description / Sound design notes");
    setupEditor(notesEditor_, "Macro Notes (M1:..., M2:...)");
    setupEditor(tagsEditor_, "Tags (comma separated)");

    errorLabel_.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    errorLabel_.setColour(juce::Label::textColourId, juce::Colours::red.brighter(0.35f));
    errorLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(errorLabel_);

    confirmBtn_.setColour(juce::TextButton::buttonColourId, Colors::neonCyan);
    confirmBtn_.setColour(juce::TextButton::textColourOffId, Colors::bgChassis);
    addAndMakeVisible(confirmBtn_);

    cancelBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
    cancelBtn_.setColour(juce::TextButton::textColourOffId, Colors::textPrimary);
    addAndMakeVisible(cancelBtn_);
}

void PresetBrowserView::SaveModal::paint(juce::Graphics& g) {
    // Dim the background across entire view to block underlying clicks and draw focus
    g.fillAll(juce::Colours::black.withAlpha(0.65f));

    auto card = getLocalBounds().withSizeKeepingCentre(440, 384).toFloat();
    g.setColour(Colors::bgChassis.withAlpha(0.98f));
    g.fillRoundedRectangle(card, 8.0f);
    g.setColour(Colors::neonCyan);
    g.drawRoundedRectangle(card.reduced(0.5f), 8.0f, 1.5f);

    g.setColour(Colors::textPrimary);
    g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    g.drawText("SAVE AS NEW PRESET", juce::Rectangle<float>(card.getX() + 16.0f, card.getY() + 12.0f, card.getWidth() - 32.0f, 24.0f), juce::Justification::centred);
}

void PresetBrowserView::SaveModal::resized() {
    auto card = getLocalBounds().withSizeKeepingCentre(440, 384);
    int cx = card.getX();
    int cy = card.getY();
    int w = card.getWidth() - 32;
    int y = cy + 44;
    int gap = 36;

    nameEditor_.setBounds(cx + 16, y, w, 28); y += gap;
    catEditor_.setBounds(cx + 16, y, w, 28); y += gap;
    authorEditor_.setBounds(cx + 16, y, w, 28); y += gap;
    descEditor_.setBounds(cx + 16, y, w, 44); y += gap + 16;
    notesEditor_.setBounds(cx + 16, y, w, 28); y += gap;
    tagsEditor_.setBounds(cx + 16, y, w, 28); y += gap + 2;
    errorLabel_.setBounds(cx + 16, y, w, 18);

    confirmBtn_.setBounds(cx + 16, cy + card.getHeight() - 40, w / 2 - 6, 28);
    cancelBtn_.setBounds(cx + 16 + w / 2 + 6, cy + card.getHeight() - 40, w / 2 - 6, 28);
}

} // namespace vexel
