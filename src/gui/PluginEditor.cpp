#include "PluginEditor.h"
#include "PresetBrowserView.h"
#include "VexelIdentity.h"
#include "panels/VexelUiHelpers.h"
#include "panels/OscPanel.h"
#include "panels/FxPagePanel.h"
#include "panels/MatrixPagePanel.h"
#include "panels/ModRackPanel.h"
#include "panels/AboutOverlay.h"
#include <cmath>
#include <map>

namespace vexel {

constexpr int kBaseWidth = 1120;
constexpr int kBaseHeight = 720;

// ==============================================================================
// ContentComponent (Root Scalable Synth Workspace)
// ==============================================================================
class PluginEditor::ContentComponent : public juce::Component,
                                       public juce::DragAndDropContainer {
public:
    ContentComponent(VexelAudioProcessor& proc, PluginEditor& parent)
        : processor_(proc),
          parent_(parent),
          modCallbacks_{
              [this](ModSource src, ModDest dst) { assignModulation(src, dst, 0.50f); },
              [this](ModDest dst, float delta)   { adjustModulationDepth(dst, delta); },
              [this](ModDest dst)                { clearModulationForDest(dst); },
              [this](const juce::String& pid)    { processor_.startMidiLearn(pid); },
              [this]()                           { processor_.cancelMidiLearn(); },
              [this](const juce::String& pid)    { processor_.clearMidiCCBindingForParam(pid); },
              [this](const juce::String& pid, MidiCCMode mode) { processor_.setMidiCCModeForParam(pid, mode); }
          },
          oscAPanel_(proc, 0, Colors::neonCyan, modCallbacks_),
          oscBPanel_(proc, 1, Colors::neonGreen, modCallbacks_),
          fxPage_(proc, modCallbacks_),
          matrixPage_(proc, [this]() {
              lastNonParamVersion_ = processor_.getNonParamStateVersion();
              updateDynamicMacroLabels();
              refreshUndoRedoButtons();
          }),
          modRack_(proc, modCallbacks_,
                   [this]() {
                       lastNonParamVersion_ = processor_.getNonParamStateVersion();
                       refreshUndoRedoButtons();
                   },
                   [this](ModSource src) { toggleHighlightedModSource(src); }),
          keyboardComponent_(proc.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard),
          browserView_(proc),
          aboutOverlay_(proc) {

        setWantsKeyboardFocus(true);
        processor_.ensureUserPresetsScanned();

        setupHeader();
        addAndMakeVisible(oscAPanel_);
        addAndMakeVisible(oscBPanel_);
        setupSubAndNoise();
        setupFilter();
        addChildComponent(fxPage_);
        addChildComponent(matrixPage_);
        setupMacros();
        addAndMakeVisible(modRack_);
        setupVoicingAndKeyboard();

        addChildComponent(browserView_);
        browserView_.onPresetLoaded = [this](int presetIdx) {
            initViewsFromParameters();
            refreshPresetBox();
            presetBox_.setSelectedId(presetIdx + 1, juce::dontSendNotification);
            matrixPage_.updateFromEngine();
            lastNonParamVersion_ = processor_.getNonParamStateVersion();
        };
        browserView_.onCloseRequested = [this]() {
            selectHeaderTab(0);
        };

        // Dismissible warning banner for missing custom wavetables (H3)
        warningLabel_.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        warningLabel_.setColour(juce::Label::textColourId, Colors::neonOrange);
        warningLabel_.setJustificationType(juce::Justification::centredLeft);
        warningBar_.addAndMakeVisible(warningLabel_);
        warningDismissBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
        warningDismissBtn_.setColour(juce::TextButton::textColourOffId, Colors::textPrimary);
        warningDismissBtn_.onClick = [this]() {
            processor_.clearMissingWavetableWarning();
            refreshMissingWavetableBanner();
        };
        warningBar_.addAndMakeVisible(warningDismissBtn_);
        addChildComponent(warningBar_);

        addChildComponent(aboutOverlay_);

        selectHeaderTab(0);
        initViewsFromParameters();
        refreshMissingWavetableBanner();
        updateDynamicMacroLabels();
        refreshUndoRedoButtons();
        lastNonParamVersion_ = processor_.getNonParamStateVersion();
    }

    ~ContentComponent() override {
        releaseAllQwertyNotes();
    }

    void setHighlightedModSource(ModSource src) {
        highlightedModSource_ = src;
        updateModSourceBadgeHighlights();
    }

    ModSource getHighlightedModSource() const noexcept {
        return highlightedModSource_;
    }

    juce::String getMacroDisplayLabel(int macroIndex) const {
        const LabeledKnob* macros[4] = { &macro1_, &macro2_, &macro3_, &macro4_ };
        if (macroIndex >= 0 && macroIndex < 4) {
            return macros[macroIndex]->label.getText();
        }
        return {};
    }

    void updateTelemetry(const VisualSnapshot& snap) {
        // Flush pending audio-thread MIDI Learn / CC / Program Change updates safely on message thread
        processor_.flushPendingMidiUpdates();

        // Safely poll lock-free state version on message thread (eliminates dangling callback UAF)
        uint64_t currentVersion = processor_.getNonParamStateVersion();
        if (currentVersion != lastNonParamVersion_) {
            lastNonParamVersion_ = currentVersion;
            matrixPage_.updateFromEngine();
            initViewsFromParameters();
            modRack_.syncActiveLfoNodesFromEngine();
            refreshMissingWavetableBanner();
            updateDynamicMacroLabels();
            refreshMidiButtonState();
        }
        refreshUndoRedoButtons();

        const auto& matrix = processor_.getSynthEngine().getModMatrix();
        const juce::String learnParamId = processor_.getMidiLearnParamId();
        const auto midiBindings = processor_.getMidiCCBindings();

        oscAPanel_.updateTelemetry(snap.oscA_modPos, matrix, snap, learnParamId, midiBindings, highlightedModSource_);
        oscBPanel_.updateTelemetry(snap.oscB_modPos, matrix, snap, learnParamId, midiBindings, highlightedModSource_);
        fxPage_.updateModRings(matrix, snap, learnParamId, midiBindings, highlightedModSource_);

        filterCurveView_.setModulatedParameters(snap.filter_modCutoff, snap.filter_modRes);
        double sr = processor_.getSampleRate();
        if (std::abs(filterCurveView_.getSampleRate() - sr) > 1.0) {
            filterCurveView_.setSampleRate(sr);
        }

        auto& apvts = processor_.getAPVTS();
        bool fEn  = apvts.getRawParameterValue(ID::filter_enable.getParamID())->load() > 0.5f;
        float fDr = apvts.getRawParameterValue(ID::filter_drive.getParamID())->load();
        filterCurveView_.setEnabledState(fEn);
        filterCurveView_.setDriveDb(fDr);
        bool rSub = apvts.getRawParameterValue(ID::filter_route_sub.getParamID())->load() > 0.5f;
        bool rA   = apvts.getRawParameterValue(ID::filter_route_oscA.getParamID())->load() > 0.5f;
        bool rB   = apvts.getRawParameterValue(ID::filter_route_oscB.getParamID())->load() > 0.5f;
        bool rN   = apvts.getRawParameterValue(ID::filter_route_noise.getParamID())->load() > 0.5f;
        filterCurveView_.setRoutingStates(rSub, rA, rB, rN);

        modRack_.updateTelemetry(snap, learnParamId, midiBindings, matrix, highlightedModSource_);

        miniScope_.updateSamples(snap.scopeSamples);
        voicesLabel_.setText(juce::String(snap.activeVoiceCount) + " / 16", juce::dontSendNotification);

        auto updateSliderMod = [&](VexelSlider& s, ModDest dst) {
            s.setModulation(matrix.getModulationRange(dst), snap.liveModOffsets[static_cast<size_t>(dst)]);
        };
        updateSliderMod(filterCutoff_.slider, ModDest::Filter_Cutoff);
        updateSliderMod(filterRes_.slider,    ModDest::Filter_Resonance);
        updateSliderMod(filterDrive_.slider,  ModDest::Filter_Drive);
        updateSliderMod(subLevel_.slider,     ModDest::Sub_Level);
        updateSliderMod(noiseLevel_.slider,   ModDest::Noise_Level);

        VexelSlider* directSliders[] = {
            &masterVolSlider_,
            &subOct_.slider, &subPan_.slider, &subLevel_.slider,
            &noisePan_.slider, &noiseLevel_.slider,
            &filterCutoff_.slider, &filterRes_.slider, &filterDrive_.slider, &filterKeytrack_.slider,
            &macro1_.slider, &macro2_.slider, &macro3_.slider, &macro4_.slider,
            &voicingPoly_.slider, &voicingPbRange_.slider, &glide_.slider
        };
        for (auto* s : directSliders) {
            syncSliderMidiAndHighlight(*s, learnParamId, midiBindings, matrix, highlightedModSource_);
        }
    }

    void updateScaleBox(float scale) {
        static constexpr float kPresets[6] = { 0.75f, 1.00f, 1.25f, 1.50f, 2.00f, 2.50f };
        int bestId = 2;
        float bestDist = 1e9f;
        for (int i = 0; i < 6; ++i) {
            float d = std::abs(scale - kPresets[i]);
            if (d < bestDist) {
                bestDist = d;
                bestId = i + 1;
            }
        }

        if (scaleBox_.getSelectedId() != bestId) {
            scaleBox_.setSelectedId(bestId, juce::dontSendNotification);
        }
    }

    void setAboutVisible(bool visible) {
        if (visible) {
            aboutOverlay_.refreshHealth();
            aboutOverlay_.setBounds(getLocalBounds());
            aboutOverlay_.setVisible(true);
            aboutOverlay_.toFront(true);
        } else {
            aboutOverlay_.setVisible(false);
        }
    }

    void refreshMissingWavetableBanner() {
        juce::String warn = processor_.getMissingWavetableWarning();
        bool show = warn.isNotEmpty();
        warningLabel_.setText(warn, juce::dontSendNotification);
        warningBar_.setVisible(show);
        if (show) {
            warningBar_.toFront(false);
            if (aboutOverlay_.isVisible()) {
                aboutOverlay_.toFront(true);
            }
        }
    }

    void resized() override {
        auto root = getLocalBounds();

        // 1. Top Header Bar (42 px)
        auto headerArea = root.removeFromTop(42);
        headerBar_.setBounds(headerArea);
        layoutHeaderBar();

        root.removeFromTop(4);

        // 2. Bottom Virtual Keyboard & Performance Wheels (54 px + 6 px margin)
        auto kbArea = root.removeFromBottom(60).reduced(6, 0).withTrimmedBottom(6);
        pitchWheel_.setBounds(kbArea.removeFromLeft(20));
        kbArea.removeFromLeft(4);
        modWheel_.setBounds(kbArea.removeFromLeft(20));
        kbArea.removeFromLeft(6);
        keyboardComponent_.setBounds(kbArea);

        // Full-height Browser overlays both upper and lower synth sections
        auto workspaceArea = root.reduced(6, 0).withTrimmedBottom(6);
        browserView_.setBounds(workspaceArea);

        // 3. Upper Row (330 px): Sub | Osc A | Osc B | Noise | Filter  (or FX / Matrix page)
        auto upperArea = workspaceArea.removeFromTop(330);
        fxPage_.setBounds(upperArea);
        matrixPage_.setBounds(upperArea);

        auto upperRow = upperArea;
        subPanel_.setBounds(upperRow.removeFromLeft(68));
        upperRow.removeFromLeft(4);
        oscAPanel_.setBounds(upperRow.removeFromLeft(328));
        upperRow.removeFromLeft(4);
        oscBPanel_.setBounds(upperRow.removeFromLeft(328));
        upperRow.removeFromLeft(4);
        noisePanel_.setBounds(upperRow.removeFromLeft(68));
        upperRow.removeFromLeft(4);
        filterPanel_.setBounds(upperRow);

        layoutSubAndNoise();
        layoutFilter();

        workspaceArea.removeFromTop(6);

        // 4. Lower Row (272 px): Macros | Modulation Rack | Voicing
        auto lowerRow = workspaceArea;
        macrosPanel_.setBounds(lowerRow.removeFromLeft(114));
        lowerRow.removeFromLeft(4);
        voicingPanel_.setBounds(lowerRow.removeFromRight(138));
        lowerRow.removeFromRight(4);
        modRack_.setBounds(lowerRow);

        layoutMacros();
        layoutVoicing();

        // Floating missing-wavetable banner (directly under header when visible)
        auto bannerBounds = juce::Rectangle<int>(10, 44, getWidth() - 20, 24);
        warningBar_.setBounds(bannerBounds);
        auto bInner = warningBar_.getLocalBounds().reduced(8, 2);
        warningDismissBtn_.setBounds(bInner.removeFromRight(62));
        bInner.removeFromRight(6);
        warningLabel_.setBounds(bInner);

        // Full-window About overlay
        aboutOverlay_.setBounds(getLocalBounds());
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(Colors::bgChassis);
    }

    void focusLost(FocusChangeType) override {
        releaseAllQwertyNotes();
    }

    bool keyPressed(const juce::KeyPress& key) override {
        if (dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()) != nullptr) {
            return false;
        }

        const auto mods = key.getModifiers();
        const int code = key.getKeyCode();

        // Undo / Redo shortcuts
        if (mods.isCommandDown() && !mods.isAltDown()) {
            if (code == 'Z' || code == 'z') {
                if (mods.isShiftDown()) performRedo();
                else                    performUndo();
                return true;
            }
            if (code == 'Y' || code == 'y') {
                performRedo();
                return true;
            }
            return false;
        }
        if (mods.isAltDown()) {
            return false;
        }

        // Escape cancels MIDI learn, clears source highlight, closes About, or triggers Panic
        if (key == juce::KeyPress::escapeKey) {
            if (processor_.getMidiLearnParamId().isNotEmpty()) {
                processor_.cancelMidiLearn();
                refreshMidiButtonState();
            } else if (highlightedModSource_ != ModSource::None) {
                setHighlightedModSource(ModSource::None);
            } else if (aboutOverlay_.isVisible()) {
                setAboutVisible(false);
            } else {
                triggerPanicFromUi();
            }
            return true;
        }

        // QWERTY Octave Shift (Z = down, X = up)
        if (code == 'Z' || code == 'z') {
            releaseAllQwertyNotes();
            qwertyOctave_ = std::max(1, qwertyOctave_ - 1);
            keyboardComponent_.setKeyPressBaseOctave(qwertyOctave_);
            return true;
        }
        if (code == 'X' || code == 'x') {
            releaseAllQwertyNotes();
            qwertyOctave_ = std::min(6, qwertyOctave_ + 1);
            keyboardComponent_.setKeyPressBaseOctave(qwertyOctave_);
            return true;
        }

        // QWERTY Piano Note Entry
        int semitone = mapKeyCodeToSemitone(code);
        if (semitone >= 0) {
            if (heldQwertyNotes_.find(code) == heldQwertyNotes_.end()) {
                int midiNote = std::clamp(qwertyOctave_ * 12 + semitone, 0, 127);
                heldQwertyNotes_[code] = midiNote;
                processor_.getKeyboardState().noteOn(1, midiNote, 0.85f);
            }
            return true;
        }

        return false;
    }

    bool keyStateChanged(bool /*isKeyDown*/) override {
        bool handled = false;
        for (auto it = heldQwertyNotes_.begin(); it != heldQwertyNotes_.end();) {
            if (!juce::KeyPress::isKeyCurrentlyDown(it->first)) {
                processor_.getKeyboardState().noteOff(1, it->second, 0.0f);
                it = heldQwertyNotes_.erase(it);
                handled = true;
            } else {
                ++it;
            }
        }
        return handled;
    }

    void refreshPresetBox() {
        presetBox_.clear(juce::dontSendNotification);
        auto presets = processor_.getPresets();
        int pId = 1;
        for (const auto& pr : presets) {
            presetBox_.addItem(pr.name, pId++);
        }
        int activeIdx = processor_.getActivePresetIndex();
        bool modified = processor_.isPatchModified();
        if (activeIdx >= 0 && activeIdx < static_cast<int>(presets.size())) {
            if (modified) {
                presetBox_.setSelectedId(0, juce::dontSendNotification);
                presetBox_.setTextWhenNothingSelected(presets[static_cast<size_t>(activeIdx)].name + " *");
            } else {
                presetBox_.setSelectedId(activeIdx + 1, juce::dontSendNotification);
            }
            updateMacroTooltips(presets[static_cast<size_t>(activeIdx)].notes);
        } else {
            presetBox_.setSelectedId(0, juce::dontSendNotification);
            presetBox_.setTextWhenNothingSelected("(Modified)");
            updateMacroTooltips({});
        }
    }

    void initViewsFromParameters() {
        oscAPanel_.syncFromParameters();
        oscBPanel_.syncFromParameters();

        auto& apvts = processor_.getAPVTS();
        int fType = static_cast<int>(apvts.getRawParameterValue(ID::filter_type.getParamID())->load());
        float fc  = apvts.getRawParameterValue(ID::filter_cutoff.getParamID())->load();
        float q   = apvts.getRawParameterValue(ID::filter_res.getParamID())->load();
        bool fEn  = apvts.getRawParameterValue(ID::filter_enable.getParamID())->load() > 0.5f;
        float fDr = apvts.getRawParameterValue(ID::filter_drive.getParamID())->load();
        filterCurveView_.setSampleRate(processor_.getSynthEngine().getSampleRate());
        filterCurveView_.setFilterParameters(static_cast<FilterType>(fType), fc, q);
        filterCurveView_.syncModulatedToBase();
        filterCurveView_.setEnabledState(fEn);
        filterCurveView_.setDriveDb(fDr);

        bool sOn = apvts.getRawParameterValue(ID::filter_route_sub.getParamID())->load() > 0.5f;
        bool aOn = apvts.getRawParameterValue(ID::filter_route_oscA.getParamID())->load() > 0.5f;
        bool bOn = apvts.getRawParameterValue(ID::filter_route_oscB.getParamID())->load() > 0.5f;
        bool nOn = apvts.getRawParameterValue(ID::filter_route_noise.getParamID())->load() > 0.5f;
        filterCurveView_.setRoutingStates(sOn, aOn, bOn, nOn);

        modRack_.syncEnvViewFromParams();
        modRack_.updateLfoSyncVisualState();
        updateScaleBox(parent_.getCurrentScale());
        refreshPresetBox();
        updateDynamicMacroLabels();
        refreshMidiButtonState();
        refreshUndoRedoButtons();
    }

    void selectModTab(int modTabIndex) { modRack_.selectTab(modTabIndex); }
    void setOscView3D(int oscIndex, bool is3D) {
        if (oscIndex == 0) oscAPanel_.setView3D(is3D);
        else               oscBPanel_.setView3D(is3D);
    }

    void selectHeaderTab(int tabIndex) {
        activeHeaderTab_ = tabIndex;
        for (int i = 0; i < tabs_.size(); ++i) {
            bool sel = (i == tabIndex);
            tabs_[i]->setColour(juce::TextButton::buttonColourId, sel ? Colors::panelHeader : Colors::panelBg);
            tabs_[i]->setColour(juce::TextButton::textColourOffId, sel ? Colors::neonCyan : Colors::textSecondary);
        }

        bool isBrowser = (tabIndex == 3);
        browserView_.setVisible(isBrowser);

        if (isBrowser) {
            browserView_.toFront(true);
            browserView_.refreshPresetList();
            browserView_.selectPreset(processor_.getActivePresetIndex());

            subPanel_.setVisible(false);
            oscAPanel_.setVisible(false);
            oscBPanel_.setVisible(false);
            noisePanel_.setVisible(false);
            filterPanel_.setVisible(false);
            fxPage_.setVisible(false);
            matrixPage_.setVisible(false);
            macrosPanel_.setVisible(false);
            modRack_.setVisible(false);
            voicingPanel_.setVisible(false);
        } else {
            bool showSynth = (tabIndex == 0);
            bool showFX = (tabIndex == 1);
            bool showMatrix = (tabIndex == 2);

            subPanel_.setVisible(showSynth);
            oscAPanel_.setVisible(showSynth);
            oscBPanel_.setVisible(showSynth);
            noisePanel_.setVisible(showSynth);
            filterPanel_.setVisible(showSynth);

            fxPage_.setVisible(showFX);
            matrixPage_.setVisible(showMatrix);
            if (showMatrix) {
                matrixPage_.updateFromEngine();
            }

            macrosPanel_.setVisible(true);
            modRack_.setVisible(true);
            voicingPanel_.setVisible(true);
        }
    }

private:
    void assignModulation(ModSource src, ModDest dst, float defaultDepth = 0.50f) {
        auto& matrix = processor_.getSynthEngine().getModMatrix();
        for (int i = 0; i < kMaxModRoutes; ++i) {
            auto r = matrix.getRoute(i);
            if (r.active && r.source == src && r.dest == dst) return;
        }
        for (int i = 0; i < kMaxModRoutes; ++i) {
            auto r = matrix.getRoute(i);
            if (!r.active) {
                matrix.setRoute(i, src, dst, defaultDepth);
                processor_.markPatchModified();
                processor_.commitUndoSnapshot();
                lastNonParamVersion_ = processor_.getNonParamStateVersion();
                refreshPresetBox();
                matrixPage_.updateFromEngine();
                updateDynamicMacroLabels();
                refreshUndoRedoButtons();
                return;
            }
        }
    }

    void adjustModulationDepth(ModDest dst, float delta) {
        auto& matrix = processor_.getSynthEngine().getModMatrix();
        for (int i = kMaxModRoutes - 1; i >= 0; --i) {
            auto r = matrix.getRoute(i);
            if (r.active && r.dest == dst) {
                float newDepth = std::clamp(r.depth + delta, -1.0f, 1.0f);
                matrix.setRoute(i, r.source, r.dest, newDepth);
                processor_.markPatchModified();
                processor_.commitUndoSnapshot();
                lastNonParamVersion_ = processor_.getNonParamStateVersion();
                refreshPresetBox();
                matrixPage_.updateFromEngine();
                refreshUndoRedoButtons();
                return;
            }
        }
    }

    void clearModulationForDest(ModDest dst) {
        auto& matrix = processor_.getSynthEngine().getModMatrix();
        auto batch = matrix.getAllRoutes();
        for (auto& r : batch.routes) {
            if (r.active && r.dest == dst) {
                r.source = ModSource::None;
                r.dest = ModDest::None;
                r.depth = 0.0f;
                r.active = false;
            }
        }
        matrix.setRoutes(batch);
        processor_.markPatchModified();
        processor_.commitUndoSnapshot();
        lastNonParamVersion_ = processor_.getNonParamStateVersion();
        refreshPresetBox();
        matrixPage_.updateFromEngine();
        updateDynamicMacroLabels();
        refreshUndoRedoButtons();
    }

    void requestPresetLoad(int targetIdx) {
        auto presets = processor_.getPresets();
        if (targetIdx < 0 || targetIdx >= static_cast<int>(presets.size())) return;

        auto commit = [this, targetIdx]() {
            processor_.loadPresetByIndex(targetIdx);
            refreshPresetBox();
            initViewsFromParameters();
            matrixPage_.updateFromEngine();
            modRack_.syncActiveLfoNodesFromEngine();
            refreshMissingWavetableBanner();
            lastNonParamVersion_ = processor_.getNonParamStateVersion();
        };

        if (processor_.isPatchModified()) {
            juce::String targetName = presets[static_cast<size_t>(targetIdx)].name;
            juce::Component::SafePointer<ContentComponent> safeThis(this);
            auto options = juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::QuestionIcon)
                .withTitle("Discard Unsaved Changes?")
                .withMessage("Load \"" + targetName + "\" and discard your unsaved edits to the current patch?")
                .withButton("Load")
                .withButton("Cancel")
                .withAssociatedComponent(this);
            juce::AlertWindow::showAsync(options, [safeThis, targetIdx](int result) {
                if (safeThis != nullptr) {
                    if (result == 1) {
                        safeThis->processor_.loadPresetByIndex(targetIdx);
                        safeThis->refreshPresetBox();
                        safeThis->initViewsFromParameters();
                        safeThis->matrixPage_.updateFromEngine();
                        safeThis->modRack_.syncActiveLfoNodesFromEngine();
                        safeThis->refreshMissingWavetableBanner();
                        safeThis->lastNonParamVersion_ = safeThis->processor_.getNonParamStateVersion();
                    } else {
                        safeThis->refreshPresetBox();
                    }
                }
            });
        } else {
            commit();
        }
    }

    static int mapKeyCodeToSemitone(int keyCode) noexcept {
        switch (keyCode) {
            case 'A': case 'a': return 0;  // C
            case 'W': case 'w': return 1;  // C#
            case 'S': case 's': return 2;  // D
            case 'E': case 'e': return 3;  // D#
            case 'D': case 'd': return 4;  // E
            case 'F': case 'f': return 5;  // F
            case 'T': case 't': return 6;  // F#
            case 'G': case 'g': return 7;  // G
            case 'Y': case 'y': return 8;  // G#
            case 'H': case 'h': return 9;  // A
            case 'U': case 'u': return 10; // A#
            case 'J': case 'j': return 11; // B
            case 'K': case 'k': return 12; // C+1
            case 'O': case 'o': return 13; // C#+1
            case 'L': case 'l': return 14; // D+1
            case 'P': case 'p': return 15; // D#+1
            case ';':           return 16; // E+1
            case '\'':          return 17; // F+1
            default:            return -1;
        }
    }

    void releaseAllQwertyNotes() {
        for (const auto& [code, midiNote] : heldQwertyNotes_) {
            processor_.getKeyboardState().noteOff(1, midiNote, 0.0f);
        }
        heldQwertyNotes_.clear();
    }

    void triggerPanicFromUi() {
        releaseAllQwertyNotes();
        processor_.triggerPanic();
    }

    void performUndo() {
        if (processor_.undo()) {
            initViewsFromParameters();
            matrixPage_.updateFromEngine();
            modRack_.syncActiveLfoNodesFromEngine();
            lastNonParamVersion_ = processor_.getNonParamStateVersion();
        }
    }

    void performRedo() {
        if (processor_.redo()) {
            initViewsFromParameters();
            matrixPage_.updateFromEngine();
            modRack_.syncActiveLfoNodesFromEngine();
            lastNonParamVersion_ = processor_.getNonParamStateVersion();
        }
    }

    void refreshUndoRedoButtons() {
        const bool canU = processor_.canUndo();
        const bool canR = processor_.canRedo();
        if (undoBtn_.isEnabled() != canU) {
            undoBtn_.setEnabled(canU);
            undoBtn_.setAlpha(canU ? 1.0f : 0.42f);
        }
        if (redoBtn_.isEnabled() != canR) {
            redoBtn_.setEnabled(canR);
            redoBtn_.setAlpha(canR ? 1.0f : 0.42f);
        }
    }

    void refreshMidiButtonState() {
        bool learning = processor_.getMidiLearnParamId().isNotEmpty();
        midiBtn_.setColour(juce::TextButton::buttonColourId, learning ? Colors::neonOrange : Colors::panelBg);
        midiBtn_.setColour(juce::TextButton::textColourOffId, learning ? Colors::bgChassis : Colors::textSecondary);
        midiBtn_.setTooltip("MIDI CC Map: " + processor_.getActiveMidiMapProfileName()
            + " (" + juce::String(processor_.getMidiCCBindings().size()) + " bindings)");
    }

    void toggleHighlightedModSource(ModSource src) {
        if (highlightedModSource_ == src) {
            setHighlightedModSource(ModSource::None);
        } else {
            setHighlightedModSource(src);
        }
    }

    void updateModSourceBadgeHighlights() {
        modRack_.setHighlightedModSource(highlightedModSource_);
        for (auto* mb : macroDragBtns_) {
            mb->setHighlightActive(highlightedModSource_ != ModSource::None && mb->getModSource() == highlightedModSource_);
        }
    }

    void updateDynamicMacroLabels() {
        const auto allRoutes = processor_.getSynthEngine().getModMatrix().getAllRoutes();
        const auto& destNames = getModDestNames();
        LabeledKnob* macros[4] = { &macro1_, &macro2_, &macro3_, &macro4_ };
        const ModSource macroSources[4] = { ModSource::Macro1, ModSource::Macro2, ModSource::Macro3, ModSource::Macro4 };

        for (int m = 0; m < 4; ++m) {
            std::vector<ModDest> uniqueDests;
            for (const auto& r : allRoutes.routes) {
                if (r.active && r.source == macroSources[m] && r.dest != ModDest::None) {
                    if (std::find(uniqueDests.begin(), uniqueDests.end(), r.dest) == uniqueDests.end()) {
                        uniqueDests.push_back(r.dest);
                    }
                }
            }

            juce::String shortLbl = "M" + juce::String(m + 1);
            juce::String tip;
            if (uniqueDests.size() == 1) {
                shortLbl = getShortModDestLabel(uniqueDests[0]);
                tip = "M" + juce::String(m + 1) + ": " + destNames[static_cast<size_t>(uniqueDests[0])];
            } else if (uniqueDests.size() > 1) {
                shortLbl = "MULTI";
                juce::StringArray names;
                for (auto d : uniqueDests) {
                    names.add(destNames[static_cast<size_t>(d)]);
                }
                tip = "M" + juce::String(m + 1) + " (Multi): " + names.joinIntoString(", ");
            } else {
                tip = (m < cachedMacroNotes_.size() && cachedMacroNotes_[m].trim().isNotEmpty())
                    ? cachedMacroNotes_[m].trim()
                    : ("Macro " + juce::String(m + 1) + " - drag M" + juce::String(m + 1) + " onto any knob");
            }

            macros[m]->label.setText(shortLbl, juce::dontSendNotification);
            macros[m]->slider.setTooltip(tip);
            if (m < macroDragBtns_.size()) {
                macroDragBtns_[m]->setTooltip("Click to highlight targets | Drag onto any knob (" + tip + ")");
            }
        }
    }

    void showMidiMenu() {
        juce::PopupMenu menu;
        const auto curProfile = processor_.getActiveMidiMapProfile();
        const bool learning = processor_.getMidiLearnParamId().isNotEmpty();

        if (learning) {
            menu.addItem(1, "Cancel MIDI Learn (" + processor_.getMidiLearnParamId() + ")");
            menu.addSeparator();
        }

        menu.addSectionHeader("Controller Profiles");
        menu.addItem(10, "Factory Default (GM / Synth CCs)", true, curProfile == MidiMapProfile::FactoryDefault);
        menu.addItem(11, "Akai MPK Mini Mk3 (CC 70-77 Absolute)", true, curProfile == MidiMapProfile::MpkMiniMk3Absolute);
        menu.addItem(12, "Akai MPK Mini Mk3 (CC 70-77 Relative)", true, curProfile == MidiMapProfile::MpkMiniMk3Relative);
        menu.addItem(13, "Akai MPK Mini Mk3 (Prog 1 CC 1-8)", true, curProfile == MidiMapProfile::MpkMiniMk3Prog1CC1To8);
        menu.addItem(14, "PreSonus ATOM (CC 14-17 Macros 1-4)", true, curProfile == MidiMapProfile::PreSonusAtom);
        menu.addItem(15, "MPK Mini Mk3 + PreSonus ATOM", true, curProfile == MidiMapProfile::MpkMiniAndAtom);
        menu.addSeparator();

        menu.addItem(20, "Save MIDI Map (.vexelmidimap)...");
        menu.addItem(21, "Load MIDI Map (.vexelmidimap)...");
        menu.addItem(22, "Clear All CC Mappings");
        menu.addSeparator();

        menu.addItem(30, "MIDI Program Change Switches Presets", true, processor_.isProgramChangeEnabled());

        juce::Component::SafePointer<ContentComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&midiBtn_), [safeThis](int res) {
            if (safeThis == nullptr) return;
            switch (res) {
                case 1:  safeThis->processor_.cancelMidiLearn(); break;
                case 10: safeThis->processor_.loadMidiMapProfile(MidiMapProfile::FactoryDefault, true); break;
                case 11: safeThis->processor_.loadMidiMapProfile(MidiMapProfile::MpkMiniMk3Absolute, true); break;
                case 12: safeThis->processor_.loadMidiMapProfile(MidiMapProfile::MpkMiniMk3Relative, true); break;
                case 13: safeThis->processor_.loadMidiMapProfile(MidiMapProfile::MpkMiniMk3Prog1CC1To8, true); break;
                case 14: safeThis->processor_.loadMidiMapProfile(MidiMapProfile::PreSonusAtom, true); break;
                case 15: safeThis->processor_.loadMidiMapProfile(MidiMapProfile::MpkMiniAndAtom, true); break;
                case 20: {
                    auto defDir = safeThis->processor_.getDefaultMidiMapFile().getParentDirectory();
                    if (!defDir.exists()) defDir.createDirectory();
                    safeThis->fileChooser_ = std::make_unique<juce::FileChooser>(
                        "Save Vexel MIDI Map",
                        defDir.getChildFile("custom.vexelmidimap"),
                        "*.vexelmidimap"
                    );
                    safeThis->fileChooser_->launchAsync(
                        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                        [safeThis](const juce::FileChooser& fc) {
                            if (safeThis == nullptr) return;
                            auto f = fc.getResult();
                            if (f != juce::File()) {
                                if (!f.hasFileExtension(".vexelmidimap")) f = f.withFileExtension(".vexelmidimap");
                                safeThis->processor_.saveMidiMapToFile(f);
                            }
                        }
                    );
                    break;
                }
                case 21: {
                    auto defDir = safeThis->processor_.getDefaultMidiMapFile().getParentDirectory();
                    safeThis->fileChooser_ = std::make_unique<juce::FileChooser>(
                        "Load Vexel MIDI Map",
                        defDir,
                        "*.vexelmidimap"
                    );
                    safeThis->fileChooser_->launchAsync(
                        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                        [safeThis](const juce::FileChooser& fc) {
                            if (safeThis == nullptr) return;
                            auto f = fc.getResult();
                            if (f.existsAsFile()) {
                                safeThis->processor_.loadMidiMapFromFile(f, true);
                                safeThis->refreshMidiButtonState();
                            }
                        }
                    );
                    break;
                }
                case 22: safeThis->processor_.clearAllMidiCCBindings(true); break;
                case 30: safeThis->processor_.setProgramChangeEnabled(!safeThis->processor_.isProgramChangeEnabled(), true); break;
                default: break;
            }
            safeThis->refreshMidiButtonState();
        });
    }

    void triggerWavOneShotExport(int midiNote = 60, double holdSeconds = 1.0) {
        juce::String presetName = "VexelPatch";
        int activeIdx = processor_.getActivePresetIndex();
        auto presets = processor_.getPresets();
        if (activeIdx >= 0 && activeIdx < static_cast<int>(presets.size())) {
            presetName = juce::File::createLegalFileName(presets[static_cast<size_t>(activeIdx)].name);
        }
        juce::String noteName = juce::MidiMessage::getMidiNoteName(midiNote, true, true, 4);
        auto defaultFile = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile(presetName + "_" + noteName + ".wav");

        juce::Component::SafePointer<ContentComponent> safeThis(this);
        fileChooser_ = std::make_unique<juce::FileChooser>(
            "Export 24-bit Stereo One-Shot WAV (" + noteName + ")",
            defaultFile,
            "*.wav"
        );
        fileChooser_->launchAsync(
            juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis, midiNote, holdSeconds](const juce::FileChooser& fc) {
                if (safeThis == nullptr) return;
                auto f = fc.getResult();
                if (f != juce::File()) {
                    if (!f.hasFileExtension(".wav")) f = f.withFileExtension(".wav");
                    safeThis->processor_.exportOneShotToWav(f, midiNote, 0.85f, holdSeconds, 6.0);
                }
            }
        );
    }

    void updateMacroTooltips(const juce::String& notes) {
        cachedMacroNotes_ = juce::StringArray::fromTokens(notes, ",", "");
        updateDynamicMacroLabels();
    }

    void setupHeader() {
        addAndMakeVisible(headerBar_);
        headerBar_.setInterceptsMouseClicks(false, true);

        logoLabel_.setText(identity::kHeaderBrand, juce::dontSendNotification);
        logoLabel_.setTooltip(juce::String(identity::kAppName) + " v" + identity::kVersion + " - " + identity::kCompanyName);
        logoLabel_.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        logoLabel_.setColour(juce::Label::textColourId, Colors::textPrimary);
        headerBar_.addAndMakeVisible(logoLabel_);

        const char* tabNames[] = { "SYNTH", "FX", "MATRIX", "BROWSER" };
        for (int i = 0; i < 4; ++i) {
            auto* btn = tabs_.add(new juce::TextButton(tabNames[i]));
            btn->setButtonText(tabNames[i]);
            btn->setColour(juce::TextButton::buttonColourId, (i == 0) ? Colors::panelHeader : Colors::panelBg);
            btn->setColour(juce::TextButton::textColourOffId, (i == 0) ? Colors::neonCyan : Colors::textSecondary);
            btn->onClick = [this, i]() { selectHeaderTab(i); };
            headerBar_.addAndMakeVisible(btn);
        }

        aboutBtn_.setButtonText("ABOUT");
        aboutBtn_.setTooltip("About " + juce::String(identity::kAppName) + " v" + identity::kVersion);
        aboutBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelBg);
        aboutBtn_.setColour(juce::TextButton::textColourOffId, Colors::textSecondary);
        aboutBtn_.onClick = [this]() { setAboutVisible(!aboutOverlay_.isVisible()); };
        headerBar_.addAndMakeVisible(aboutBtn_);

        midiBtn_.setButtonText("MIDI");
        midiBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelBg);
        midiBtn_.setColour(juce::TextButton::textColourOffId, Colors::textSecondary);
        midiBtn_.onClick = [this]() { showMidiMenu(); };
        headerBar_.addAndMakeVisible(midiBtn_);

        wavExportBtn_.setButtonText("WAV");
        wavExportBtn_.setTooltip("Render a 24-bit stereo C4 one-shot note to WAV (with full release & FX tail)");
        wavExportBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelBg);
        wavExportBtn_.setColour(juce::TextButton::textColourOffId, Colors::neonGreen);
        wavExportBtn_.onClick = [this]() { triggerWavOneShotExport(60, 1.0); };
        headerBar_.addAndMakeVisible(wavExportBtn_);

        undoBtn_.setButtonText("UNDO");
        undoBtn_.setTooltip("Undo (Ctrl+Z)");
        undoBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelBg);
        undoBtn_.setColour(juce::TextButton::textColourOffId, Colors::textPrimary);
        undoBtn_.onClick = [this]() { performUndo(); };
        headerBar_.addAndMakeVisible(undoBtn_);

        redoBtn_.setButtonText("REDO");
        redoBtn_.setTooltip("Redo (Ctrl+Shift+Z)");
        redoBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelBg);
        redoBtn_.setColour(juce::TextButton::textColourOffId, Colors::textPrimary);
        redoBtn_.onClick = [this]() { performRedo(); };
        headerBar_.addAndMakeVisible(redoBtn_);

        panicBtn_.setButtonText("!");
        panicBtn_.setTooltip("Panic: All Sound Off & Clear FX Tails (Esc)");
        panicBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
        panicBtn_.setColour(juce::TextButton::textColourOffId, Colors::neonOrange);
        panicBtn_.onClick = [this]() { triggerPanicFromUi(); };
        headerBar_.addAndMakeVisible(panicBtn_);

        presetPrevBtn_.setButtonText("<");
        presetPrevBtn_.onClick = [this]() {
            int cur = processor_.getActivePresetIndex();
            int total = processor_.getTotalPresetCount();
            if (total <= 0) return;
            requestPresetLoad((cur > 0) ? (cur - 1) : 0);
        };
        headerBar_.addAndMakeVisible(presetPrevBtn_);

        refreshPresetBox();
        presetBox_.onChange = [this]() {
            int selected = presetBox_.getSelectedId();
            if (selected > 0) {
                requestPresetLoad(selected - 1);
            }
        };
        headerBar_.addAndMakeVisible(presetBox_);

        presetNextBtn_.setButtonText(">");
        presetNextBtn_.onClick = [this]() {
            int cur = processor_.getActivePresetIndex();
            int total = processor_.getTotalPresetCount();
            if (total <= 0) return;
            int target = (cur < 0) ? 0 : std::min(cur + 1, total - 1);
            requestPresetLoad(target);
        };
        headerBar_.addAndMakeVisible(presetNextBtn_);

        headerBar_.addAndMakeVisible(miniScope_);

        scaleBox_.addItem("75%", 1);
        scaleBox_.addItem("100%", 2);
        scaleBox_.addItem("125%", 3);
        scaleBox_.addItem("150%", 4);
        scaleBox_.addItem("200%", 5);
        scaleBox_.addItem("250%", 6);
        scaleBox_.setSelectedId(2, juce::dontSendNotification);
        scaleBox_.onChange = [this]() {
            float s = 1.0f;
            switch (scaleBox_.getSelectedId()) {
                case 1: s = 0.75f; break;
                case 2: s = 1.00f; break;
                case 3: s = 1.25f; break;
                case 4: s = 1.50f; break;
                case 5: s = 2.00f; break;
                case 6: s = 2.50f; break;
            }
            parent_.applyGuiScale(s);
        };
        headerBar_.addAndMakeVisible(scaleBox_);

        voicesLabel_.setText("0 / 16", juce::dontSendNotification);
        voicesLabel_.setTooltip("Active Voices (out of 16)");
        voicesLabel_.setFont(juce::FontOptions(10.5f, juce::Font::plain));
        voicesLabel_.setJustificationType(juce::Justification::centred);
        voicesLabel_.setColour(juce::Label::textColourId, Colors::textSecondary);
        headerBar_.addAndMakeVisible(voicesLabel_);

        masterLabel_.setText("MASTER", juce::dontSendNotification);
        masterLabel_.setFont(juce::FontOptions(9.0f, juce::Font::bold));
        masterLabel_.setJustificationType(juce::Justification::centredRight);
        masterLabel_.setColour(juce::Label::textColourId, Colors::textSecondary);
        headerBar_.addAndMakeVisible(masterLabel_);

        masterVolSlider_.setRange(-36.0f, 12.0f, 0.1f);
        masterVolSlider_.setAccentColour(Colors::neonCyan);
        masterVolSlider_.setParamId(ID::master_vol.getParamID());
        masterVolSlider_.onMidiLearnRequested = modCallbacks_.onMidiLearn;
        masterVolSlider_.onMidiLearnCancelled = modCallbacks_.onMidiLearnCancel;
        masterVolSlider_.onMidiCCCleared = modCallbacks_.onMidiClear;
        masterVolSlider_.onMidiCCModeChanged = modCallbacks_.onMidiModeChange;
        masterVolSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 16);
        masterVolSlider_.setTextValueSuffix(" dB");
        masterVolAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            processor_.getAPVTS(), ID::master_vol.getParamID(), masterVolSlider_
        );
        headerBar_.addAndMakeVisible(masterVolSlider_);
    }

    void layoutHeaderBar() {
        auto r = headerBar_.getLocalBounds().reduced(10, 0);
        logoLabel_.setBounds(r.removeFromLeft(130).withSizeKeepingCentre(130, 26));
        r.removeFromLeft(4);

        const int tabWidths[4] = { 50, 32, 52, 62 };
        for (int i = 0; i < tabs_.size(); ++i) {
            int w = tabWidths[i];
            tabs_[i]->setBounds(r.removeFromLeft(w).withSizeKeepingCentre(w, 24));
            r.removeFromLeft(3);
        }
        aboutBtn_.setBounds(r.removeFromLeft(48).withSizeKeepingCentre(48, 24));
        r.removeFromLeft(3);
        midiBtn_.setBounds(r.removeFromLeft(40).withSizeKeepingCentre(40, 24));
        r.removeFromLeft(3);
        wavExportBtn_.setBounds(r.removeFromLeft(38).withSizeKeepingCentre(38, 24));
        r.removeFromLeft(3);
        undoBtn_.setBounds(r.removeFromLeft(42).withSizeKeepingCentre(42, 24));
        r.removeFromLeft(2);
        redoBtn_.setBounds(r.removeFromLeft(42).withSizeKeepingCentre(42, 24));
        r.removeFromLeft(4);

        // Right-aligned telemetry + Panic + snug MASTER knob & readout
        masterVolSlider_.setBounds(r.removeFromRight(82).withSizeKeepingCentre(82, 34));
        r.removeFromRight(2);
        masterLabel_.setBounds(r.removeFromRight(42).withSizeKeepingCentre(42, 20));
        r.removeFromRight(4);
        panicBtn_.setBounds(r.removeFromRight(24).withSizeKeepingCentre(24, 24));
        r.removeFromRight(4);
        voicesLabel_.setBounds(r.removeFromRight(44).withSizeKeepingCentre(44, 24));
        r.removeFromRight(4);
        scaleBox_.setBounds(r.removeFromRight(64).withSizeKeepingCentre(64, 24));
        r.removeFromRight(4);
        miniScope_.setBounds(r.removeFromRight(56).withSizeKeepingCentre(56, 24));
        r.removeFromRight(6);

        // Centered Preset selector
        auto presetGroup = r.withSizeKeepingCentre(std::min(r.getWidth(), 196), 24);
        presetPrevBtn_.setBounds(presetGroup.removeFromLeft(22));
        presetGroup.removeFromLeft(2);
        presetNextBtn_.setBounds(presetGroup.removeFromRight(22));
        presetGroup.removeFromRight(2);
        presetBox_.setBounds(presetGroup);
    }

    void setupSubAndNoise() {
        auto& apvts = processor_.getAPVTS();

        addAndMakeVisible(subPanel_);
        subToggle_.setButtonText("SUB");
        subToggleAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::sub_enable.getParamID(), subToggle_
        );
        subPanel_.addAndMakeVisible(subToggle_);

        populateChoiceBox(subShapeBox_, apvts, ID::sub_shape);
        subShapeAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, ID::sub_shape.getParamID(), subShapeBox_
        );
        subPanel_.addAndMakeVisible(subShapeBox_);

        subOct_.init(subPanel_, apvts, ID::sub_oct, Colors::neonCyan, "OCT", modCallbacks_, ModDest::None, true);
        subPan_.init(subPanel_, apvts, ID::sub_pan, Colors::neonCyan, "PAN", modCallbacks_, ModDest::None, true);
        subLevel_.init(subPanel_, apvts, ID::sub_level, Colors::neonCyan, "LEVEL", modCallbacks_, ModDest::Sub_Level, false);

        addAndMakeVisible(noisePanel_);
        noiseToggle_.setButtonText("NOISE");
        noiseToggleAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::noise_enable.getParamID(), noiseToggle_
        );
        noisePanel_.addAndMakeVisible(noiseToggle_);

        populateChoiceBox(noiseTypeBox_, apvts, ID::noise_type);
        noiseTypeAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, ID::noise_type.getParamID(), noiseTypeBox_
        );
        noisePanel_.addAndMakeVisible(noiseTypeBox_);

        noisePan_.init(noisePanel_, apvts, ID::noise_pan, Colors::neonCyan, "PAN", modCallbacks_, ModDest::None, true);
        noiseLevel_.init(noisePanel_, apvts, ID::noise_level, Colors::neonCyan, "LEVEL", modCallbacks_, ModDest::Noise_Level, false);
    }

    void layoutSubAndNoise() {
        auto subA = subPanel_.getLocalBounds().reduced(4, 6);
        subToggle_.setBounds(subA.removeFromTop(20));
        subA.removeFromTop(8);
        subShapeBox_.setBounds(subA.removeFromTop(18));
        subA.removeFromTop(10);
        subOct_.layout(subA.removeFromTop(54).withSizeKeepingCentre(46, 54), &subPanel_);
        subA.removeFromTop(8);
        subPan_.layout(subA.removeFromTop(54).withSizeKeepingCentre(46, 54), &subPanel_);
        subA.removeFromTop(16);
        subLevel_.layout(subA.removeFromTop(68).withSizeKeepingCentre(54, 68), &subPanel_);

        auto noiseA = noisePanel_.getLocalBounds().reduced(4, 6);
        noiseToggle_.setBounds(noiseA.removeFromTop(20));
        noiseA.removeFromTop(8);
        noiseTypeBox_.setBounds(noiseA.removeFromTop(18));
        noiseA.removeFromTop(72);
        noisePan_.layout(noiseA.removeFromTop(54).withSizeKeepingCentre(46, 54), &noisePanel_);
        noiseA.removeFromTop(16);
        noiseLevel_.layout(noiseA.removeFromTop(68).withSizeKeepingCentre(54, 68), &noisePanel_);
    }

    void setupFilter() {
        auto& apvts = processor_.getAPVTS();

        addAndMakeVisible(filterPanel_);
        filterToggle_.setButtonText("FILTER 1");
        filterToggleAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::filter_enable.getParamID(), filterToggle_
        );
        filterToggle_.onClick = [this]() {
            filterCurveView_.setEnabledState(filterToggle_.getToggleState());
        };
        filterPanel_.addAndMakeVisible(filterToggle_);

        populateChoiceBox(filterTypeBox_, apvts, ID::filter_type);
        filterTypeAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, ID::filter_type.getParamID(), filterTypeBox_
        );
        auto syncFilterCurve = [this]() {
            filterCurveView_.setFilterParameters(
                static_cast<FilterType>(filterTypeBox_.getSelectedId() - 1),
                static_cast<float>(filterCutoff_.slider.getValue()),
                static_cast<float>(filterRes_.slider.getValue())
            );
        };
        filterTypeBox_.onChange = syncFilterCurve;
        filterPanel_.addAndMakeVisible(filterTypeBox_);

        filterCurveView_.onGestureStarted = [this]() {
            if (auto* p = processor_.getAPVTS().getParameter(ID::filter_cutoff.getParamID())) p->beginChangeGesture();
            if (auto* p = processor_.getAPVTS().getParameter(ID::filter_res.getParamID())) p->beginChangeGesture();
        };
        filterCurveView_.onGestureEnded = [this]() {
            if (auto* p = processor_.getAPVTS().getParameter(ID::filter_cutoff.getParamID())) p->endChangeGesture();
            if (auto* p = processor_.getAPVTS().getParameter(ID::filter_res.getParamID())) p->endChangeGesture();
        };
        filterCurveView_.onFilterChanged = [this](float fc, float q) {
            auto& tree = processor_.getAPVTS();
            if (auto* pFc = tree.getParameter(ID::filter_cutoff.getParamID()))
                pFc->setValueNotifyingHost(tree.getParameterRange(ID::filter_cutoff.getParamID()).convertTo0to1(fc));
            if (auto* pQ = tree.getParameter(ID::filter_res.getParamID()))
                pQ->setValueNotifyingHost(tree.getParameterRange(ID::filter_res.getParamID()).convertTo0to1(q));
        };
        filterCurveView_.onRoutingToggled = [this](int idx, bool enabled) {
            const juce::ParameterID ids[4] = {
                ID::filter_route_sub, ID::filter_route_oscA, ID::filter_route_oscB, ID::filter_route_noise
            };
            if (idx >= 0 && idx < 4) {
                if (auto* p = processor_.getAPVTS().getParameter(ids[idx].getParamID())) {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost(enabled ? 1.0f : 0.0f);
                    p->endChangeGesture();
                }
            }
        };
        filterPanel_.addAndMakeVisible(filterCurveView_);

        filterCutoff_.init(filterPanel_, apvts, ID::filter_cutoff, Colors::neonCyan, "CUTOFF", modCallbacks_, ModDest::Filter_Cutoff);
        filterCutoff_.slider.onValueChange = syncFilterCurve;

        filterRes_.init(filterPanel_, apvts, ID::filter_res, Colors::neonCyan, "RES", modCallbacks_, ModDest::Filter_Resonance);
        filterRes_.slider.onValueChange = syncFilterCurve;

        filterDrive_.init(filterPanel_, apvts, ID::filter_drive, Colors::neonOrange, "DRIVE", modCallbacks_, ModDest::Filter_Drive);
        filterDrive_.slider.onValueChange = [this]() {
            filterCurveView_.setDriveDb(static_cast<float>(filterDrive_.slider.getValue()));
        };
        filterKeytrack_.init(filterPanel_, apvts, ID::filter_keytrack, Colors::neonCyan, "KEYTRACK", modCallbacks_);
    }

    void layoutFilter() {
        auto area = filterPanel_.getLocalBounds().reduced(8, 6);
        auto top = area.removeFromTop(20);
        filterToggle_.setBounds(top.removeFromLeft(86));
        filterTypeBox_.setBounds(top.removeFromRight(126));

        area.removeFromTop(4);
        filterCurveView_.setBounds(area.removeFromTop(138));
        area.removeFromTop(14);

        auto kRow = area.removeFromTop(74);
        LabeledKnob* knobs[4] = { &filterCutoff_, &filterRes_, &filterDrive_, &filterKeytrack_ };
        int cellW = kRow.getWidth() / 4;
        for (int i = 0; i < 4; ++i) {
            knobs[i]->layout(juce::Rectangle<int>(kRow.getX() + i * cellW + 2, kRow.getY(), cellW - 4, 72), &filterPanel_);
        }
    }

    void setupMacros() {
        auto& apvts = processor_.getAPVTS();
        addAndMakeVisible(macrosPanel_);
        macrosPanel_.setTitle("MACROS");

        macro1_.init(macrosPanel_, apvts, ID::macro1, Colors::neonCyan, "M1", modCallbacks_, ModDest::None, true);
        macro2_.init(macrosPanel_, apvts, ID::macro2, Colors::neonCyan, "M2", modCallbacks_, ModDest::None, true);
        macro3_.init(macrosPanel_, apvts, ID::macro3, Colors::neonCyan, "M3", modCallbacks_, ModDest::None, true);
        macro4_.init(macrosPanel_, apvts, ID::macro4, Colors::neonCyan, "M4", modCallbacks_, ModDest::None, true);

        const ModSource macroSources[4] = { ModSource::Macro1, ModSource::Macro2, ModSource::Macro3, ModSource::Macro4 };
        const char* macroDragNames[4] = { "M1", "M2", "M3", "M4" };
        for (int m = 0; m < 4; ++m) {
            auto* dragBtn = macroDragBtns_.add(new ModSourceButton(macroDragNames[m], macroSources[m]));
            dragBtn->setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
            dragBtn->setColour(juce::TextButton::textColourOffId, Colors::neonCyan);
            dragBtn->onSourceClicked = [this](ModSource src) { toggleHighlightedModSource(src); };
            macrosPanel_.addAndMakeVisible(dragBtn);
        }
    }

    void layoutMacros() {
        auto area = macrosPanel_.getLocalBounds().reduced(6, 22);
        LabeledKnob* knobs[4] = { &macro1_, &macro2_, &macro3_, &macro4_ };
        int colW = area.getWidth() / 2;
        int rowH = area.getHeight() / 2;
        for (int m = 0; m < 4; ++m) {
            int col = m % 2;
            int row = m / 2;
            auto cell = juce::Rectangle<int>(area.getX() + col * colW, area.getY() + row * rowH, colW, rowH).reduced(2);
            auto dragArea = cell.removeFromBottom(18);
            macroDragBtns_[m]->setBounds(dragArea.withSizeKeepingCentre(44, 16));
            cell.removeFromBottom(2);
            knobs[m]->layout(cell.withSizeKeepingCentre(48, 62), &macrosPanel_);
        }
    }

    void setupVoicingAndKeyboard() {
        auto& apvts = processor_.getAPVTS();

        addAndMakeVisible(voicingPanel_);
        voicingPanel_.setTitle("VOICING");

        voicingMonoToggle_.setButtonText("MONO");
        voicingMonoAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::voicing_mono.getParamID(), voicingMonoToggle_
        );
        voicingPanel_.addAndMakeVisible(voicingMonoToggle_);

        voicingLegatoToggle_.setButtonText("LEGATO");
        voicingLegatoAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::voicing_legato.getParamID(), voicingLegatoToggle_
        );
        voicingPanel_.addAndMakeVisible(voicingLegatoToggle_);

        voicingPoly_.init(voicingPanel_, apvts, ID::voicing_poly, Colors::neonCyan, "POLY", modCallbacks_);
        voicingPbRange_.init(voicingPanel_, apvts, ID::voicing_pb_range, Colors::neonOrange, "BEND", modCallbacks_);
        glide_.init(voicingPanel_, apvts, ID::glide_time, Colors::neonCyan, "PORTA", modCallbacks_);

        pitchWheel_.setSliderStyle(juce::Slider::LinearVertical);
        pitchWheel_.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        pitchWheel_.setRange(-1.0f, 1.0f, 0.01f);
        pitchWheel_.setValue(0.0f);
        pitchWheel_.onValueChange = [this]() {
            processor_.getSynthEngine().setPitchBend(static_cast<float>(pitchWheel_.getValue()));
        };
        pitchWheel_.onDragEnd = [this]() {
            pitchWheel_.setValue(0.0, juce::sendNotificationSync);
        };
        addAndMakeVisible(pitchWheel_);

        modWheel_.setSliderStyle(juce::Slider::LinearVertical);
        modWheel_.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        modWheel_.setRange(0.0f, 1.0f, 0.01f);
        modWheel_.setValue(0.0f);
        modWheel_.onValueChange = [this]() {
            processor_.getSynthEngine().setModWheel(static_cast<float>(modWheel_.getValue()));
        };
        addAndMakeVisible(modWheel_);

        keyboardComponent_.setKeyWidth(18.0f);
        keyboardComponent_.setBlackNoteLengthProportion(0.65f);
        keyboardComponent_.setWantsKeyboardFocus(false);
        keyboardComponent_.setKeyPressBaseOctave(qwertyOctave_);
        addAndMakeVisible(keyboardComponent_);
    }

    void layoutVoicing() {
        auto area = voicingPanel_.getLocalBounds().reduced(6, 22);
        auto toggleRow = area.removeFromTop(20);
        int halfW = toggleRow.getWidth() / 2;
        voicingMonoToggle_.setBounds(toggleRow.removeFromLeft(halfW));
        voicingLegatoToggle_.setBounds(toggleRow);

        area.removeFromTop(10);
        auto topKnobs = area.removeFromTop(68);
        int kHalf = topKnobs.getWidth() / 2;
        voicingPoly_.layout(topKnobs.removeFromLeft(kHalf).withSizeKeepingCentre(56, 66), &voicingPanel_);
        voicingPbRange_.layout(topKnobs.withSizeKeepingCentre(56, 66), &voicingPanel_);

        area.removeFromTop(14);
        glide_.layout(area.removeFromTop(78).withSizeKeepingCentre(72, 76), &voicingPanel_);
    }

    VexelAudioProcessor& processor_;
    PluginEditor& parent_;
    ModCallbacks modCallbacks_;

    // Header
    juce::Component headerBar_;
    juce::Label logoLabel_;
    juce::OwnedArray<juce::TextButton> tabs_;
    juce::TextButton aboutBtn_;
    juce::TextButton midiBtn_;
    juce::TextButton wavExportBtn_;
    juce::TextButton undoBtn_;
    juce::TextButton redoBtn_;
    juce::TextButton panicBtn_;
    int activeHeaderTab_ = 0;
    juce::TextButton presetPrevBtn_, presetNextBtn_;
    juce::ComboBox presetBox_;
    MiniScope miniScope_;
    juce::ComboBox scaleBox_;
    juce::Label voicesLabel_;
    juce::Label masterLabel_;
    VexelSlider masterVolSlider_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterVolAttach_;

    // Extracted Modular Panels
    OscPanel oscAPanel_;
    OscPanel oscBPanel_;
    FxPagePanel fxPage_;
    MatrixPagePanel matrixPage_;
    ModRackPanel modRack_;

    // Sub & Noise
    PanelComponent subPanel_, noisePanel_;
    juce::ToggleButton subToggle_, noiseToggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> subToggleAttach_, noiseToggleAttach_;
    juce::ComboBox subShapeBox_, noiseTypeBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> subShapeAttach_, noiseTypeAttach_;
    LabeledKnob subOct_, subPan_, subLevel_, noisePan_, noiseLevel_;

    // Filter
    PanelComponent filterPanel_;
    juce::ToggleButton filterToggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> filterToggleAttach_;
    juce::ComboBox filterTypeBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> filterTypeAttach_;
    FilterCurveView filterCurveView_;
    LabeledKnob filterCutoff_, filterRes_, filterDrive_, filterKeytrack_;

    // Macros
    PanelComponent macrosPanel_;
    LabeledKnob macro1_, macro2_, macro3_, macro4_;
    juce::OwnedArray<ModSourceButton> macroDragBtns_;

    // Voicing
    PanelComponent voicingPanel_;
    juce::ToggleButton voicingMonoToggle_, voicingLegatoToggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> voicingMonoAttach_, voicingLegatoAttach_;
    LabeledKnob voicingPoly_, voicingPbRange_, glide_;

    // Performance & Keyboard
    juce::Slider pitchWheel_, modWheel_;
    juce::MidiKeyboardComponent keyboardComponent_;
    PresetBrowserView browserView_;
    PanelComponent warningBar_;
    juce::Label warningLabel_;
    juce::TextButton warningDismissBtn_{ "Dismiss" };
    AboutOverlay aboutOverlay_;
    juce::TooltipWindow tooltipWindow_{ this, 450 };

    uint64_t lastNonParamVersion_ = 0;
    ModSource highlightedModSource_ = ModSource::None;
    juce::StringArray cachedMacroNotes_;
    int qwertyOctave_ = 3;
    std::map<int, int> heldQwertyNotes_;
    std::unique_ptr<juce::FileChooser> fileChooser_;
};

// ==============================================================================
// PluginEditor Implementation
// ==============================================================================

PluginEditor::PluginEditor(VexelAudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p) {
    setLookAndFeel(&lookAndFeel_);

    content_ = std::make_unique<ContentComponent>(processor_, *this);
    addAndMakeVisible(*content_);

    setResizable(true, false);
    setConstrainer(&constrainer_);
    constrainer_.setFixedAspectRatio(static_cast<double>(kBaseWidth) / static_cast<double>(kBaseHeight));
    constrainer_.setSizeLimits(
        static_cast<int>(kBaseWidth * 0.75), static_cast<int>(kBaseHeight * 0.75),
        static_cast<int>(kBaseWidth * 2.50), static_cast<int>(kBaseHeight * 2.50)
    );
    addAndMakeVisible(resizer_);

    applyGuiScale(processor_.getGuiScale());
    startTimerHz(60);
}

PluginEditor::~PluginEditor() {
    stopTimer();
    processor_.setGuiScale(currentScale_, true);
    content_.reset();
    setLookAndFeel(nullptr);
}

void PluginEditor::selectTab(int tabIndex) {
    if (content_ != nullptr) {
        content_->selectHeaderTab(tabIndex);
    }
}

void PluginEditor::selectModTab(int modTabIndex) {
    if (content_ != nullptr) {
        content_->selectModTab(modTabIndex);
    }
}

void PluginEditor::setOscView3D(int oscIndex, bool is3D) {
    if (content_ != nullptr) {
        content_->setOscView3D(oscIndex, is3D);
    }
}

void PluginEditor::setAboutVisible(bool visible) {
    if (content_ != nullptr) {
        content_->setAboutVisible(visible);
    }
}

void PluginEditor::pumpTelemetryOnce() {
    timerCallback();
}

void PluginEditor::setHighlightedModSource(ModSource src) {
    if (content_ != nullptr) {
        content_->setHighlightedModSource(src);
    }
}

ModSource PluginEditor::getHighlightedModSource() const noexcept {
    return (content_ != nullptr) ? content_->getHighlightedModSource() : ModSource::None;
}

juce::String PluginEditor::getMacroDisplayLabel(int macroIndex) const {
    return (content_ != nullptr) ? content_->getMacroDisplayLabel(macroIndex) : juce::String{};
}

void PluginEditor::applyGuiScale(float newScale) {
    currentScale_ = std::clamp(newScale, 0.75f, 2.5f);
    processor_.setGuiScale(currentScale_, true);

    int targetW = static_cast<int>(kBaseWidth * currentScale_);
    int targetH = static_cast<int>(kBaseHeight * currentScale_);
    setSize(targetW, targetH);
}

void PluginEditor::resized() {
    float scaleX = static_cast<float>(getWidth()) / static_cast<float>(kBaseWidth);
    float scaleY = static_cast<float>(getHeight()) / static_cast<float>(kBaseHeight);
    float scale = std::min(scaleX, scaleY);
    currentScale_ = scale;
    processor_.setGuiScale(currentScale_, false);

    if (content_ != nullptr) {
        content_->setBounds(0, 0, kBaseWidth, kBaseHeight);
        content_->setTransform(juce::AffineTransform::scale(scale));
        content_->updateScaleBox(scale);
    }

    resizer_.setBounds(getWidth() - 16, getHeight() - 16, 16, 16);
}

void PluginEditor::paint(juce::Graphics& g) {
    g.fillAll(Colors::bgChassis);
}

void PluginEditor::timerCallback() {
    if (content_ != nullptr) {
        auto snapshot = processor_.getSynthEngine().getVisualSnapshot();
        content_->updateTelemetry(snapshot);
    }
}

} // namespace vexel
