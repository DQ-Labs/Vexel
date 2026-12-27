#pragma once

#include "VexelUiHelpers.h"
#include "plugin/PluginProcessor.h"

namespace vexel {

class FxPagePanel : public PanelComponent {
public:
    FxPagePanel(VexelAudioProcessor& proc, const ModCallbacks& modCb)
        : processor_(proc) {
        auto& apvts = processor_.getAPVTS();

        // 1. Distortion
        addAndMakeVisible(distPanel_);
        distPanel_.setTitle("DISTORTION");
        distToggle_.setButtonText("ENABLE");
        distToggleAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::fx_dist_enable.getParamID(), distToggle_
        );
        distPanel_.addAndMakeVisible(distToggle_);

        populateChoiceBox(distTypeBox_, apvts, ID::fx_dist_type);
        distTypeAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, ID::fx_dist_type.getParamID(), distTypeBox_
        );
        distPanel_.addAndMakeVisible(distTypeBox_);

        distDrive_.init(distPanel_, apvts, ID::fx_dist_drive, Colors::neonOrange, "DRIVE", modCb, ModDest::FX_DistortionDrive);
        distMix_.init(distPanel_, apvts, ID::fx_dist_mix, Colors::neonOrange, "MIX", modCb);

        // 2. Chorus
        addAndMakeVisible(chorusPanel_);
        chorusPanel_.setTitle("CHORUS");
        chorusToggle_.setButtonText("ENABLE");
        chorusToggleAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::fx_chorus_enable.getParamID(), chorusToggle_
        );
        chorusPanel_.addAndMakeVisible(chorusToggle_);

        chorusRate_.init(chorusPanel_, apvts, ID::fx_chorus_rate, Colors::neonCyan, "RATE", modCb);
        chorusDepth_.init(chorusPanel_, apvts, ID::fx_chorus_depth, Colors::neonCyan, "DEPTH", modCb, ModDest::FX_ChorusDepth);
        chorusFb_.init(chorusPanel_, apvts, ID::fx_chorus_fb, Colors::neonCyan, "FEEDBACK", modCb);
        chorusMix_.init(chorusPanel_, apvts, ID::fx_chorus_mix, Colors::neonCyan, "MIX", modCb);

        // 3. Ping-Pong Delay
        addAndMakeVisible(delayPanel_);
        delayPanel_.setTitle("PING-PONG DELAY");
        delayToggle_.setButtonText("ENABLE");
        delayToggleAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::fx_delay_enable.getParamID(), delayToggle_
        );
        delayPanel_.addAndMakeVisible(delayToggle_);

        delayTime_.init(delayPanel_, apvts, ID::fx_delay_time, Colors::neonCyan, "TIME", modCb);
        delayFb_.init(delayPanel_, apvts, ID::fx_delay_fb, Colors::neonCyan, "FEEDBACK", modCb);
        delayDamp_.init(delayPanel_, apvts, ID::fx_delay_damp, Colors::neonCyan, "DAMP", modCb);
        delayMix_.init(delayPanel_, apvts, ID::fx_delay_mix, Colors::neonCyan, "MIX", modCb, ModDest::FX_DelayMix);

        // 4. Reverb
        addAndMakeVisible(reverbPanel_);
        reverbPanel_.setTitle("REVERB");
        reverbToggle_.setButtonText("ENABLE");
        reverbToggleAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, ID::fx_reverb_enable.getParamID(), reverbToggle_
        );
        reverbPanel_.addAndMakeVisible(reverbToggle_);

        reverbSize_.init(reverbPanel_, apvts, ID::fx_reverb_size, Colors::neonGreen, "SIZE", modCb);
        reverbDamp_.init(reverbPanel_, apvts, ID::fx_reverb_damp, Colors::neonGreen, "DAMP", modCb);
        reverbWidth_.init(reverbPanel_, apvts, ID::fx_reverb_width, Colors::neonGreen, "WIDTH", modCb);
        reverbMix_.init(reverbPanel_, apvts, ID::fx_reverb_mix, Colors::neonGreen, "MIX", modCb, ModDest::FX_ReverbMix);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(6);
        constexpr int gap = 8;
        int cardW = (area.getWidth() - gap * 3) / 4;

        distPanel_.setBounds(area.removeFromLeft(cardW));
        area.removeFromLeft(gap);
        chorusPanel_.setBounds(area.removeFromLeft(cardW));
        area.removeFromLeft(gap);
        delayPanel_.setBounds(area.removeFromLeft(cardW));
        area.removeFromLeft(gap);
        reverbPanel_.setBounds(area);

        // Distortion internal layout
        {
            auto inner = distPanel_.getLocalBounds().reduced(12, 26);
            auto top = inner.removeFromTop(22);
            distToggle_.setBounds(top.removeFromLeft(84));
            top.removeFromLeft(12);
            distTypeBox_.setBounds(top);

            inner.removeFromTop(38);
            auto row = inner.removeFromTop(92);
            int halfW = row.getWidth() / 2;
            distDrive_.layout(row.removeFromLeft(halfW).withSizeKeepingCentre(84, 88), &distPanel_);
            distMix_.layout(row.withSizeKeepingCentre(84, 88), &distPanel_);
        }

        // Helper for 2x2 knob card layout (Chorus, Delay, Reverb)
        auto layoutQuadCard = [](PanelComponent& card, juce::ToggleButton& toggle,
                                 LabeledKnob& k00, LabeledKnob& k01, LabeledKnob& k10, LabeledKnob& k11) {
            auto inner = card.getLocalBounds().reduced(12, 26);
            toggle.setBounds(inner.removeFromTop(22).removeFromLeft(84));
            inner.removeFromTop(12);

            int rowH = inner.getHeight() / 2;
            auto row1 = inner.removeFromTop(rowH);
            auto row2 = inner;
            int halfW = row1.getWidth() / 2;

            k00.layout(row1.removeFromLeft(halfW).withSizeKeepingCentre(84, 88), &card);
            k01.layout(row1.withSizeKeepingCentre(84, 88), &card);
            k10.layout(row2.removeFromLeft(halfW).withSizeKeepingCentre(84, 88), &card);
            k11.layout(row2.withSizeKeepingCentre(84, 88), &card);
        };

        layoutQuadCard(chorusPanel_, chorusToggle_, chorusRate_, chorusDepth_, chorusFb_, chorusMix_);
        layoutQuadCard(delayPanel_,  delayToggle_,  delayTime_,  delayFb_,     delayDamp_, delayMix_);
        layoutQuadCard(reverbPanel_, reverbToggle_, reverbSize_, reverbDamp_,  reverbWidth_, reverbMix_);
    }

    void updateModRings(const ModulationMatrix& matrix, const VisualSnapshot& snap,
                        const juce::String& learnParamId, const std::vector<MidiCCNamedBinding>& midiBindings,
                        ModSource highlightedSrc) {
        distDrive_.slider.setModulation(matrix.getModulationRange(ModDest::FX_DistortionDrive),
                                        snap.liveModOffsets[static_cast<size_t>(ModDest::FX_DistortionDrive)]);
        chorusDepth_.slider.setModulation(matrix.getModulationRange(ModDest::FX_ChorusDepth),
                                          snap.liveModOffsets[static_cast<size_t>(ModDest::FX_ChorusDepth)]);
        delayMix_.slider.setModulation(matrix.getModulationRange(ModDest::FX_DelayMix),
                                       snap.liveModOffsets[static_cast<size_t>(ModDest::FX_DelayMix)]);
        reverbMix_.slider.setModulation(matrix.getModulationRange(ModDest::FX_ReverbMix),
                                        snap.liveModOffsets[static_cast<size_t>(ModDest::FX_ReverbMix)]);

        LabeledKnob* allKnobs[14] = {
            &distDrive_, &distMix_,
            &chorusRate_, &chorusDepth_, &chorusFb_, &chorusMix_,
            &delayTime_, &delayFb_, &delayDamp_, &delayMix_,
            &reverbSize_, &reverbDamp_, &reverbWidth_, &reverbMix_
        };
        for (auto* k : allKnobs) {
            syncSliderMidiAndHighlight(k->slider, learnParamId, midiBindings, matrix, highlightedSrc);
        }
    }

private:
    VexelAudioProcessor& processor_;

    PanelComponent distPanel_, chorusPanel_, delayPanel_, reverbPanel_;

    juce::ToggleButton distToggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> distToggleAttach_;
    juce::ComboBox distTypeBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> distTypeAttach_;
    LabeledKnob distDrive_, distMix_;

    juce::ToggleButton chorusToggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> chorusToggleAttach_;
    LabeledKnob chorusRate_, chorusDepth_, chorusFb_, chorusMix_;

    juce::ToggleButton delayToggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> delayToggleAttach_;
    LabeledKnob delayTime_, delayFb_, delayDamp_, delayMix_;

    juce::ToggleButton reverbToggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> reverbToggleAttach_;
    LabeledKnob reverbSize_, reverbDamp_, reverbWidth_, reverbMix_;
};

} // namespace vexel
