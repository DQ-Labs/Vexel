#pragma once

#include "VexelUiHelpers.h"
#include "gui/Wavetable3DView.h"
#include "plugin/PluginProcessor.h"

namespace vexel {

// Reusable Oscillator Panel (handles both OSC A and OSC B with relative layout)
class OscPanel : public PanelComponent {
public:
    OscPanel(VexelAudioProcessor& proc, int oscIndex, juce::Colour accent, const ModCallbacks& modCb)
        : processor_(proc),
          oscIndex_(oscIndex),
          wtView_(proc.getSynthEngine().getWavetableBank()) {
        const bool isA = (oscIndex_ == 0);
        auto& apvts = processor_.getAPVTS();

        idEnable_   = isA ? ID::oscA_enable   : ID::oscB_enable;
        idTable_    = isA ? ID::oscA_table    : ID::oscB_table;
        idPos_      = isA ? ID::oscA_pos      : ID::oscB_pos;
        idOct_      = isA ? ID::oscA_oct      : ID::oscB_oct;
        idSemi_     = isA ? ID::oscA_semi     : ID::oscB_semi;
        idFine_     = isA ? ID::oscA_fine     : ID::oscB_fine;
        idUnison_   = isA ? ID::oscA_unison   : ID::oscB_unison;
        idDetune_   = isA ? ID::oscA_detune   : ID::oscB_detune;
        idBlend_    = isA ? ID::oscA_blend    : ID::oscB_blend;
        idPan_      = isA ? ID::oscA_pan      : ID::oscB_pan;
        idLevel_    = isA ? ID::oscA_level    : ID::oscB_level;
        idWarpMode_ = isA ? ID::oscA_warpMode : ID::oscB_warpMode;
        idWarpAmt_  = isA ? ID::oscA_warpAmt  : ID::oscB_warpAmt;

        dstPitch_ = isA ? ModDest::OscA_Pitch : ModDest::OscB_Pitch;
        dstPos_   = isA ? ModDest::OscA_WTPos : ModDest::OscB_WTPos;
        dstWarp_  = isA ? ModDest::OscA_Warp  : ModDest::OscB_Warp;
        dstPan_   = isA ? ModDest::OscA_Pan   : ModDest::OscB_Pan;
        dstLevel_ = isA ? ModDest::OscA_Level : ModDest::OscB_Level;

        setName(isA ? "OSC A" : "OSC B");

        toggle_.setButtonText(isA ? "OSC A" : "OSC B");
        toggleAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, idEnable_.getParamID(), toggle_
        );
        toggle_.onClick = [this]() {
            wtView_.setEnabledState(toggle_.getToggleState());
        };
        addAndMakeVisible(toggle_);

        populateChoiceBox(tableBox_, apvts, idTable_);
        tableAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, idTable_.getParamID(), tableBox_
        );
        tableBox_.onChange = [this]() {
            wtView_.setTableIndex(tableBox_.getSelectedId() - 1);
        };
        addAndMakeVisible(tableBox_);

        wtView_.setAccentColour(accent);
        wtView_.onGestureStarted = [this]() {
            if (auto* p = processor_.getAPVTS().getParameter(idPos_.getParamID())) p->beginChangeGesture();
        };
        wtView_.onGestureEnded = [this]() {
            if (auto* p = processor_.getAPVTS().getParameter(idPos_.getParamID())) p->endChangeGesture();
        };
        wtView_.onPositionChanged = [this](float pos) {
            if (auto* p = processor_.getAPVTS().getParameter(idPos_.getParamID())) p->setValueNotifyingHost(pos);
        };
        wtView_.onWavFileDropped = [this](const juce::File& wavFile) {
            processor_.importWavetableForOsc(oscIndex_, wavFile);
            syncFromParameters();
        };
        addAndMakeVisible(wtView_);

        oct_.init(*this, apvts, idOct_, accent, "OCT", modCb, ModDest::None, true);
        semi_.init(*this, apvts, idSemi_, accent, "SEMI", modCb, dstPitch_, true);
        fine_.init(*this, apvts, idFine_, accent, "FINE", modCb, ModDest::None, true);
        unison_.init(*this, apvts, idUnison_, accent, "UNISON", modCb, ModDest::None, true);
        detune_.init(*this, apvts, idDetune_, accent, "DETUNE", modCb, ModDest::None, true);
        blend_.init(*this, apvts, idBlend_, accent, "BLEND", modCb, ModDest::None, true);
        pan_.init(*this, apvts, idPan_, accent, "PAN", modCb, dstPan_, true);

        pos_.init(*this, apvts, idPos_, accent, "WT POS", modCb, dstPos_, false);
        pos_.slider.onValueChange = [this]() {
            wtView_.setPosition(static_cast<float>(pos_.slider.getValue()));
        };

        populateChoiceBox(warpBox_, apvts, idWarpMode_);
        warpBoxAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, idWarpMode_.getParamID(), warpBox_
        );
        warpBox_.onChange = [this]() {
            wtView_.setWarp(
                static_cast<WarpMode>(std::max(0, warpBox_.getSelectedId() - 1)),
                static_cast<float>(warpAmt_.slider.getValue())
            );
        };
        addAndMakeVisible(warpBox_);

        // Compact popup readout gives WARP a full-size rotary dial centered cleanly under warpBox_
        warpAmt_.init(*this, apvts, idWarpAmt_, Colors::neonOrange, "WARP", modCb, dstWarp_, true);
        warpAmt_.slider.onValueChange = [this]() {
            wtView_.setWarp(
                static_cast<WarpMode>(std::max(0, warpBox_.getSelectedId() - 1)),
                static_cast<float>(warpAmt_.slider.getValue())
            );
        };
        level_.init(*this, apvts, idLevel_, accent, "LEVEL", modCb, dstLevel_, false);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(8, 6);

        // Header strip: Enable toggle + Wavetable selector
        auto header = area.removeFromTop(20);
        toggle_.setBounds(header.removeFromLeft(74));
        header.removeFromLeft(8);
        tableBox_.setBounds(header.removeFromLeft(174));

        area.removeFromTop(4);

        // 3D Wavetable Display
        wtView_.setBounds(area.removeFromTop(138));
        area.removeFromTop(8);

        // 7-knob parameter strip (evenly spaced)
        auto midRow = area.removeFromTop(58);
        LabeledKnob* strip[7] = { &oct_, &semi_, &fine_, &unison_, &detune_, &blend_, &pan_ };
        int cellW = midRow.getWidth() / 7;
        for (int i = 0; i < 7; ++i) {
            strip[i]->layout(juce::Rectangle<int>(midRow.getX() + i * cellW + 1, midRow.getY(), cellW - 2, midRow.getHeight()), this);
        }

        area.removeFromTop(8);

        // Bottom 3-column strip: WT POS | WARP (mode + centered knob) | LEVEL
        int colW = area.getWidth() / 3;
        auto leftCol = area.removeFromLeft(colW);
        auto midCol  = area.removeFromLeft(colW);
        auto rightCol = area;

        pos_.layout(leftCol.withSizeKeepingCentre(78, 76), this);

        auto warpComboArea = midCol.removeFromTop(18);
        warpBox_.setBounds(warpComboArea.withSizeKeepingCentre(94, 18));
        midCol.removeFromTop(2);
        warpAmt_.layout(midCol.withSizeKeepingCentre(58, 56), this);

        level_.layout(rightCol.withSizeKeepingCentre(78, 76), this);
    }

    void syncFromParameters() {
        auto& apvts = processor_.getAPVTS();
        if (auto* pEn = apvts.getRawParameterValue(idEnable_.getParamID())) {
            wtView_.setEnabledState(pEn->load() > 0.5f);
        }
        if (auto* pTable = apvts.getRawParameterValue(idTable_.getParamID())) {
            wtView_.setTableIndex(static_cast<int>(pTable->load()));
        }
        if (auto* pPos = apvts.getRawParameterValue(idPos_.getParamID())) {
            wtView_.setPosition(pPos->load());
        }
        if (auto* pWm = apvts.getRawParameterValue(idWarpMode_.getParamID())) {
            float wa = 0.0f;
            if (auto* pWa = apvts.getRawParameterValue(idWarpAmt_.getParamID())) wa = pWa->load();
            wtView_.setWarp(static_cast<WarpMode>(static_cast<int>(pWm->load())), wa);
        }
        wtView_.repaint();
    }

    void setView3D(bool is3D) { wtView_.setView3D(is3D); }

    void updateTelemetry(float modPos, const ModulationMatrix& matrix, const VisualSnapshot& snap,
                         const juce::String& learnParamId, const std::vector<MidiCCNamedBinding>& midiBindings,
                         ModSource highlightedSrc) {
        auto& apvts = processor_.getAPVTS();
        if (auto* pEn = apvts.getRawParameterValue(idEnable_.getParamID())) {
            wtView_.setEnabledState(pEn->load() > 0.5f);
        }
        if (auto* pWm = apvts.getRawParameterValue(idWarpMode_.getParamID())) {
            float baseWa = 0.0f;
            if (auto* pWa = apvts.getRawParameterValue(idWarpAmt_.getParamID())) baseWa = pWa->load();
            float modWa = std::clamp(baseWa + snap.liveModOffsets[static_cast<size_t>(dstWarp_)], 0.0f, 1.0f);
            wtView_.setWarp(static_cast<WarpMode>(static_cast<int>(pWm->load())), modWa);
        }
        wtView_.setModulatedPosition(modPos);
        semi_.slider.setModulation(matrix.getModulationRange(dstPitch_), snap.liveModOffsets[static_cast<size_t>(dstPitch_)]);
        pos_.slider.setModulation(matrix.getModulationRange(dstPos_), snap.liveModOffsets[static_cast<size_t>(dstPos_)]);
        warpAmt_.slider.setModulation(matrix.getModulationRange(dstWarp_), snap.liveModOffsets[static_cast<size_t>(dstWarp_)]);
        pan_.slider.setModulation(matrix.getModulationRange(dstPan_), snap.liveModOffsets[static_cast<size_t>(dstPan_)]);
        level_.slider.setModulation(matrix.getModulationRange(dstLevel_), snap.liveModOffsets[static_cast<size_t>(dstLevel_)]);

        LabeledKnob* allKnobs[10] = { &oct_, &semi_, &fine_, &unison_, &detune_, &blend_, &pan_, &pos_, &warpAmt_, &level_ };
        for (auto* k : allKnobs) {
            syncSliderMidiAndHighlight(k->slider, learnParamId, midiBindings, matrix, highlightedSrc);
        }
    }

private:
    VexelAudioProcessor& processor_;
    int oscIndex_ = 0;

    juce::ParameterID idEnable_{ "", 1 }, idTable_{ "", 1 }, idPos_{ "", 1 }, idOct_{ "", 1 }, idSemi_{ "", 1 };
    juce::ParameterID idFine_{ "", 1 }, idUnison_{ "", 1 }, idDetune_{ "", 1 }, idBlend_{ "", 1 }, idPan_{ "", 1 };
    juce::ParameterID idLevel_{ "", 1 }, idWarpMode_{ "", 1 }, idWarpAmt_{ "", 1 };
    ModDest dstPitch_ = ModDest::None, dstPos_ = ModDest::None, dstWarp_ = ModDest::None;
    ModDest dstPan_ = ModDest::None, dstLevel_ = ModDest::None;

    juce::ToggleButton toggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttach_;
    juce::ComboBox tableBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tableAttach_;
    Wavetable3DView wtView_;

    LabeledKnob oct_, semi_, fine_, unison_, detune_, blend_, pan_;
    LabeledKnob pos_, warpAmt_, level_;
    juce::ComboBox warpBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> warpBoxAttach_;
};

} // namespace vexel
