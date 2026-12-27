#pragma once

#include "VexelUiHelpers.h"
#include "gui/EnvelopeEditorView.h"
#include "gui/LFOEditorView.h"
#include "plugin/PluginProcessor.h"

namespace vexel {

class ModRackPanel : public PanelComponent {
public:
    ModRackPanel(VexelAudioProcessor& proc, const ModCallbacks& modCb,
                 std::function<void()> onLfoEdited,
                 std::function<void(ModSource)> onModSourceClicked = {})
        : processor_(proc),
          onLfoEdited_(std::move(onLfoEdited)),
          onModSourceClicked_(std::move(onModSourceClicked)) {
        auto& apvts = processor_.getAPVTS();

        const char* mTabs[] = { "ENV 1", "ENV 2", "ENV 3", "LFO 1", "LFO 2", "LFO 3" };
        const ModSource tabSources[] = {
            ModSource::Env1, ModSource::Env2, ModSource::Env3,
            ModSource::LFO1, ModSource::LFO2, ModSource::LFO3
        };
        for (int i = 0; i < 6; ++i) {
            auto* b = modTabs_.add(new ModSourceButton(mTabs[i], tabSources[i]));
            b->setColour(juce::TextButton::buttonColourId, (i == 0) ? Colors::panelHeader : Colors::panelBg);
            b->setColour(juce::TextButton::textColourOffId, (i == 0) ? Colors::neonCyan : Colors::textSecondary);
            b->onClick = [this, i]() { selectTab(i); };
            b->onSourceClicked = [this](ModSource src) {
                if (onModSourceClicked_) onModSourceClicked_(src);
            };
            addAndMakeVisible(b);
        }

        // Performance modulation source drag badges (Velocity, Aftertouch / Pad Pressure, Mod Wheel)
        struct PerfSrcSpec { const char* label; const char* tip; ModSource src; };
        const PerfSrcSpec perfSpecs[] = {
            { "VEL", "Velocity - click to highlight targets | drag onto any knob", ModSource::Velocity },
            { "AT",  "Aftertouch / Pad Pressure (Mono & Poly) - click to highlight | drag onto any knob", ModSource::Aftertouch },
            { "MW",  "Mod Wheel (CC1) - click to highlight targets | drag onto any knob", ModSource::ModWheel }
        };
        for (const auto& spec : perfSpecs) {
            auto* pb = perfSrcBtns_.add(new ModSourceButton(spec.label, spec.src));
            pb->setTooltip(spec.tip);
            pb->setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
            pb->setColour(juce::TextButton::textColourOffId, (spec.src == ModSource::Aftertouch) ? Colors::neonOrange : Colors::neonYellow);
            pb->onSourceClicked = [this](ModSource src) {
                if (onModSourceClicked_) onModSourceClicked_(src);
            };
            addAndMakeVisible(pb);
        }

        // Envelope Editor
        envEditorView_.onGestureStarted = [this]() { forEachActiveEnvParam([](auto* p) { p->beginChangeGesture(); }); };
        envEditorView_.onGestureEnded   = [this]() { forEachActiveEnvParam([](auto* p) { p->endChangeGesture(); }); };
        envEditorView_.onParametersChanged = [this](float a, float h, float d, float s, float r, float tension) {
            auto& tree = processor_.getAPVTS();
            auto setP = [&tree](const juce::ParameterID& id, float val) {
                if (auto* p = tree.getParameter(id.getParamID()))
                    p->setValueNotifyingHost(tree.getParameterRange(id.getParamID()).convertTo0to1(val));
            };
            auto ids = getActiveEnvIds();
            setP(ids[0], a); setP(ids[1], h); setP(ids[2], d);
            setP(ids[3], s); setP(ids[4], r); setP(ids[5], tension);
        };
        addAndMakeVisible(envEditorView_);

        addAndMakeVisible(envKnobsHolder_);
        envAtk_.init(envKnobsHolder_, apvts, ID::env1_a, Colors::neonCyan, "ATTACK", modCb);
        envHold_.init(envKnobsHolder_, apvts, ID::env1_h, Colors::neonCyan, "HOLD", modCb);
        envDec_.init(envKnobsHolder_, apvts, ID::env1_d, Colors::neonCyan, "DECAY", modCb);
        envSus_.init(envKnobsHolder_, apvts, ID::env1_s, Colors::neonCyan, "SUSTAIN", modCb);
        envRel_.init(envKnobsHolder_, apvts, ID::env1_r, Colors::neonCyan, "RELEASE", modCb);
        envCurve_.init(envKnobsHolder_, apvts, ID::env1_tension, Colors::neonYellow, "CURVE", modCb);

        auto onEnvSliderChange = [this]() {
            envEditorView_.setParameters(
                static_cast<float>(envAtk_.slider.getValue()),
                static_cast<float>(envHold_.slider.getValue()),
                static_cast<float>(envDec_.slider.getValue()),
                static_cast<float>(envSus_.slider.getValue()),
                static_cast<float>(envRel_.slider.getValue()),
                static_cast<float>(envCurve_.slider.getValue())
            );
        };
        envAtk_.slider.onValueChange = onEnvSliderChange;
        envHold_.slider.onValueChange = onEnvSliderChange;
        envDec_.slider.onValueChange = onEnvSliderChange;
        envSus_.slider.onValueChange = onEnvSliderChange;
        envRel_.slider.onValueChange = onEnvSliderChange;
        envCurve_.slider.onValueChange = onEnvSliderChange;

        // LFO Editor
        lfoEditorView_.onNodesChanged = [this](const std::vector<LFONode>& nodes) {
            processor_.getSynthEngine().getLFO(std::max(0, activeTab_ - 3)).setNodes(nodes);
            processor_.markPatchModified();
            if (onLfoEdited_) onLfoEdited_();
        };
        lfoEditorView_.onEditGestureEnded = [this]() {
            processor_.commitUndoSnapshot();
        };
        addChildComponent(lfoEditorView_);

        addChildComponent(lfoControlsHolder_);
        modeLabel_.setText("MODE", juce::dontSendNotification);
        modeLabel_.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        modeLabel_.setJustificationType(juce::Justification::centred);
        modeLabel_.setColour(juce::Label::textColourId, Colors::textSecondary);
        lfoControlsHolder_.addAndMakeVisible(modeLabel_);

        populateChoiceBox(lfoModeBox_, apvts, ID::lfo1_mode);
        lfoModeAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, ID::lfo1_mode.getParamID(), lfoModeBox_
        );
        lfoControlsHolder_.addAndMakeVisible(lfoModeBox_);

        lfoSyncToggle_.setButtonText("BPM SYNC");
        lfoSyncAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::lfo1_sync.getParamID(), lfoSyncToggle_
        );
        lfoSyncToggle_.onClick = [this]() { updateLfoSyncVisualState(); };
        lfoControlsHolder_.addAndMakeVisible(lfoSyncToggle_);

        lfoRate_.init(lfoControlsHolder_, apvts, ID::lfo1_rate, Colors::neonGreen, "RATE", modCb);

        divLabel_.setText("SYNC DIV", juce::dontSendNotification);
        divLabel_.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        divLabel_.setJustificationType(juce::Justification::centred);
        divLabel_.setColour(juce::Label::textColourId, Colors::textSecondary);
        lfoControlsHolder_.addAndMakeVisible(divLabel_);

        populateChoiceBox(lfoDivBox_, apvts, ID::lfo1_div);
        lfoDivAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, ID::lfo1_div.getParamID(), lfoDivBox_
        );
        lfoControlsHolder_.addAndMakeVisible(lfoDivBox_);

        selectTab(0);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(12, 6);

        auto tabRow = area.removeFromTop(22);
        for (int i = 0; i < modTabs_.size(); ++i) {
            modTabs_[i]->setBounds(tabRow.removeFromLeft(68));
            tabRow.removeFromLeft(4);
        }
        for (int i = perfSrcBtns_.size() - 1; i >= 0; --i) {
            perfSrcBtns_[i]->setBounds(tabRow.removeFromRight(46));
            tabRow.removeFromRight(4);
        }

        area.removeFromTop(4);
        auto displayArea = area.removeFromTop(150);
        envEditorView_.setBounds(displayArea);
        lfoEditorView_.setBounds(displayArea);

        area.removeFromTop(4);
        envKnobsHolder_.setBounds(area);
        lfoControlsHolder_.setBounds(area);

        // 6 Envelope knobs evenly spaced
        {
            auto kRow = envKnobsHolder_.getLocalBounds();
            LabeledKnob* knobs[6] = { &envAtk_, &envHold_, &envDec_, &envSus_, &envRel_, &envCurve_ };
            int cellW = kRow.getWidth() / 6;
            for (int i = 0; i < 6; ++i) {
                knobs[i]->layout(juce::Rectangle<int>(kRow.getX() + i * cellW, kRow.getY(), cellW, kRow.getHeight()).withSizeKeepingCentre(72, 74), &envKnobsHolder_);
            }
        }

        // LFO control strip centered nicely
        {
            auto lRow = lfoControlsHolder_.getLocalBounds();
            int startX = (lRow.getWidth() - 480) / 2;
            modeLabel_.setBounds(startX, 10, 110, 12);
            lfoModeBox_.setBounds(startX, 26, 110, 24);
            lfoSyncToggle_.setBounds(startX + 132, 26, 95, 24);
            lfoRate_.layout(juce::Rectangle<int>(startX + 252, 2, 76, 74), &lfoControlsHolder_);
            divLabel_.setBounds(startX + 356, 10, 104, 12);
            lfoDivBox_.setBounds(startX + 356, 26, 104, 24);
        }
    }

    void selectTab(int index) {
        activeTab_ = std::clamp(index, 0, 5);
        for (int t = 0; t < modTabs_.size(); ++t) {
            bool sel = (t == activeTab_);
            juce::Colour tabAccent = (t < 3) ? Colors::neonCyan : Colors::neonGreen;
            modTabs_[t]->setColour(juce::TextButton::buttonColourId, sel ? Colors::panelHeader : Colors::panelBg);
            modTabs_[t]->setColour(juce::TextButton::textColourOffId, sel ? tabAccent : Colors::textSecondary);
        }

        bool isEnv = (activeTab_ < 3);
        envEditorView_.setVisible(isEnv);
        envKnobsHolder_.setVisible(isEnv);
        lfoEditorView_.setVisible(!isEnv);
        lfoControlsHolder_.setVisible(!isEnv);

        auto& apvts = processor_.getAPVTS();
        if (isEnv) {
            auto ids = getActiveEnvIds();
            envAtk_.slider.setParamId(ids[0].getParamID());
            envHold_.slider.setParamId(ids[1].getParamID());
            envDec_.slider.setParamId(ids[2].getParamID());
            envSus_.slider.setParamId(ids[3].getParamID());
            envRel_.slider.setParamId(ids[4].getParamID());
            envCurve_.slider.setParamId(ids[5].getParamID());
            envAtk_.attachment   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ids[0].getParamID(), envAtk_.slider);
            envHold_.attachment  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ids[1].getParamID(), envHold_.slider);
            envDec_.attachment   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ids[2].getParamID(), envDec_.slider);
            envSus_.attachment   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ids[3].getParamID(), envSus_.slider);
            envRel_.attachment   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ids[4].getParamID(), envRel_.slider);
            envCurve_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ids[5].getParamID(), envCurve_.slider);
            syncEnvViewFromParams();
        } else {
            int lfoIdx = activeTab_ - 3;
            juce::ParameterID pRate = (lfoIdx == 0) ? ID::lfo1_rate : ((lfoIdx == 1) ? ID::lfo2_rate : ID::lfo3_rate);
            juce::ParameterID pMode = (lfoIdx == 0) ? ID::lfo1_mode : ((lfoIdx == 1) ? ID::lfo2_mode : ID::lfo3_mode);
            juce::ParameterID pSync = (lfoIdx == 0) ? ID::lfo1_sync : ((lfoIdx == 1) ? ID::lfo2_sync : ID::lfo3_sync);
            juce::ParameterID pDiv  = (lfoIdx == 0) ? ID::lfo1_div  : ((lfoIdx == 1) ? ID::lfo2_div  : ID::lfo3_div);

            lfoRate_.slider.setParamId(pRate.getParamID());
            lfoRate_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, pRate.getParamID(), lfoRate_.slider);
            lfoModeAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, pMode.getParamID(), lfoModeBox_);
            lfoSyncAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, pSync.getParamID(), lfoSyncToggle_);
            lfoDivAttach_  = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, pDiv.getParamID(), lfoDivBox_);

            syncActiveLfoNodesFromEngine();
            updateLfoSyncVisualState();
        }
    }

    void syncEnvViewFromParams() {
        if (activeTab_ >= 3) return;
        auto& apvts = processor_.getAPVTS();
        auto ids = getActiveEnvIds();
        envEditorView_.setParameters(
            apvts.getRawParameterValue(ids[0].getParamID())->load(),
            apvts.getRawParameterValue(ids[1].getParamID())->load(),
            apvts.getRawParameterValue(ids[2].getParamID())->load(),
            apvts.getRawParameterValue(ids[3].getParamID())->load(),
            apvts.getRawParameterValue(ids[4].getParamID())->load(),
            apvts.getRawParameterValue(ids[5].getParamID())->load()
        );
    }

    void syncActiveLfoNodesFromEngine() {
        if (activeTab_ >= 3) {
            int lfoIdx = activeTab_ - 3;
            lfoEditorView_.setNodes(processor_.getSynthEngine().getLFO(lfoIdx).getNodes());
        }
    }

    void setHighlightedModSource(ModSource src) {
        for (auto* mb : modTabs_) {
            mb->setHighlightActive(src != ModSource::None && mb->getModSource() == src);
        }
        for (auto* pb : perfSrcBtns_) {
            pb->setHighlightActive(src != ModSource::None && pb->getModSource() == src);
        }
    }

    void updateTelemetry(const VisualSnapshot& snap,
                         const juce::String& learnParamId,
                         const std::vector<MidiCCNamedBinding>& midiBindings,
                         const ModulationMatrix& matrix,
                         ModSource highlightedSrc) {
        if (activeTab_ == 0)      envEditorView_.setPlayhead(snap.env1_state, snap.env1_stageProgress, snap.env1_val);
        else if (activeTab_ == 1) envEditorView_.setPlayhead(snap.env2_state, snap.env2_stageProgress, snap.env2_val);
        else if (activeTab_ == 2) envEditorView_.setPlayhead(snap.env3_state, snap.env3_stageProgress, snap.env3_val);
        else if (activeTab_ == 3) lfoEditorView_.setPhase(snap.lfo1_phase);
        else if (activeTab_ == 4) lfoEditorView_.setPhase(snap.lfo2_phase);
        else if (activeTab_ == 5) lfoEditorView_.setPhase(snap.lfo3_phase);
        updateLfoSyncVisualState();

        LabeledKnob* allKnobs[7] = { &envAtk_, &envHold_, &envDec_, &envSus_, &envRel_, &envCurve_, &lfoRate_ };
        for (auto* k : allKnobs) {
            syncSliderMidiAndHighlight(k->slider, learnParamId, midiBindings, matrix, highlightedSrc);
        }
    }

    void updateLfoSyncVisualState() {
        bool synced = lfoSyncToggle_.getToggleState();
        lfoRate_.slider.setEnabled(!synced);
        lfoRate_.slider.setAlpha(synced ? 0.35f : 1.0f);
        lfoDivBox_.setEnabled(synced);
        lfoDivBox_.setAlpha(synced ? 1.0f : 0.40f);
    }

private:
    std::array<juce::ParameterID, 6> getActiveEnvIds() const {
        if (activeTab_ == 1) return { ID::env2_a, ID::env2_h, ID::env2_d, ID::env2_s, ID::env2_r, ID::env2_tension };
        if (activeTab_ == 2) return { ID::env3_a, ID::env3_h, ID::env3_d, ID::env3_s, ID::env3_r, ID::env3_tension };
        return { ID::env1_a, ID::env1_h, ID::env1_d, ID::env1_s, ID::env1_r, ID::env1_tension };
    }

    template <typename Fn>
    void forEachActiveEnvParam(Fn&& fn) {
        auto& apvts = processor_.getAPVTS();
        for (const auto& id : getActiveEnvIds()) {
            if (auto* p = apvts.getParameter(id.getParamID())) fn(p);
        }
    }

    VexelAudioProcessor& processor_;
    std::function<void()> onLfoEdited_;
    std::function<void(ModSource)> onModSourceClicked_;

    juce::OwnedArray<ModSourceButton> modTabs_;
    juce::OwnedArray<ModSourceButton> perfSrcBtns_;
    int activeTab_ = 0;

    EnvelopeEditorView envEditorView_;
    juce::Component envKnobsHolder_;
    LabeledKnob envAtk_, envHold_, envDec_, envSus_, envRel_, envCurve_;

    LFOEditorView lfoEditorView_;
    juce::Component lfoControlsHolder_;
    juce::Label modeLabel_, divLabel_;
    juce::ComboBox lfoModeBox_, lfoDivBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> lfoModeAttach_, lfoDivAttach_;
    juce::ToggleButton lfoSyncToggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> lfoSyncAttach_;
    LabeledKnob lfoRate_;
};

} // namespace vexel
