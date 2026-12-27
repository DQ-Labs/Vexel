#pragma once

#include "VexelUiHelpers.h"
#include "plugin/PluginProcessor.h"
#include <array>

namespace vexel {

class MatrixPagePanel : public PanelComponent {
public:
    MatrixPagePanel(VexelAudioProcessor& proc, std::function<void()> onMatrixEdited)
        : processor_(proc), onMatrixEdited_(std::move(onMatrixEdited)) {
        setTitle("MODULATION MATRIX (16 SLOTS)");

        const auto& srcNames = getModSourceNames();
        const auto& destNames = getModDestNames();

        for (int i = 0; i < kMaxModRoutes; ++i) {
            auto& row = rows_[static_cast<size_t>(i)];

            row.label.setText("SLOT " + juce::String(i + 1), juce::dontSendNotification);
            row.label.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            row.label.setColour(juce::Label::textColourId, Colors::neonCyan);
            addAndMakeVisible(row.label);

            for (size_t s = 0; s < srcNames.size(); ++s) row.srcBox.addItem(srcNames[s], static_cast<int>(s) + 1);
            row.srcBox.setSelectedId(1, juce::dontSendNotification);
            addAndMakeVisible(row.srcBox);

            for (size_t d = 0; d < destNames.size(); ++d) row.destBox.addItem(destNames[d], static_cast<int>(d) + 1);
            row.destBox.setSelectedId(1, juce::dontSendNotification);
            addAndMakeVisible(row.destBox);

            row.depthSlider.setRange(-1.0, 1.0, 0.01);
            row.depthSlider.textFromValueFunction = [](double v) {
                return juce::String(std::abs(v) < 0.005 ? 0.0 : v, 2);
            };
            row.depthSlider.setValue(0.0, juce::dontSendNotification);
            row.depthSlider.setSliderStyle(juce::Slider::LinearHorizontal);
            row.depthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 14);
            addAndMakeVisible(row.depthSlider);

            auto updateSlot = [this, i](bool commitUndo) {
                auto& r = rows_[static_cast<size_t>(i)];
                int sIdx = r.srcBox.getSelectedId() - 1;
                int dIdx = r.destBox.getSelectedId() - 1;
                float depth = static_cast<float>(r.depthSlider.getValue());

                auto src = static_cast<ModSource>(std::clamp(sIdx, 0, static_cast<int>(ModSource::Count) - 1));
                auto dst = static_cast<ModDest>(std::clamp(dIdx, 0, static_cast<int>(ModDest::Count) - 1));
                processor_.getSynthEngine().getModMatrix().setRoute(i, src, dst, depth);
                processor_.markPatchModified();
                if (commitUndo) {
                    processor_.commitUndoSnapshot();
                }
                if (onMatrixEdited_) onMatrixEdited_();
            };

            row.srcBox.onChange = [updateSlot]() { updateSlot(true); };
            row.destBox.onChange = [updateSlot]() { updateSlot(true); };
            row.depthSlider.onValueChange = [updateSlot]() { updateSlot(false); };
            row.depthSlider.onDragEnd = [this]() { processor_.commitUndoSnapshot(); };
        }

        updateFromEngine();
    }

    void resized() override {
        auto area = getLocalBounds().reduced(16, 24);
        constexpr int colGap = 24;
        int colW = (area.getWidth() - colGap) / 2;
        int rowH = area.getHeight() / 8;

        for (int i = 0; i < kMaxModRoutes; ++i) {
            int col = i % 2;
            int rIdx = i / 2;
            auto rowArea = juce::Rectangle<int>(
                area.getX() + col * (colW + colGap),
                area.getY() + rIdx * rowH,
                colW,
                22
            );

            auto& row = rows_[static_cast<size_t>(i)];
            row.label.setBounds(rowArea.removeFromLeft(54));
            rowArea.removeFromLeft(4);
            row.srcBox.setBounds(rowArea.removeFromLeft(134));
            rowArea.removeFromLeft(6);
            row.destBox.setBounds(rowArea.removeFromLeft(148));
            rowArea.removeFromLeft(6);
            row.depthSlider.setBounds(rowArea);
        }
    }

    void updateFromEngine() {
        auto all = processor_.getSynthEngine().getModMatrix().getAllRoutes();
        for (int i = 0; i < kMaxModRoutes; ++i) {
            const auto& route = all.routes[static_cast<size_t>(i)];
            auto& row = rows_[static_cast<size_t>(i)];
            row.srcBox.setSelectedId(static_cast<int>(route.source) + 1, juce::dontSendNotification);
            row.destBox.setSelectedId(static_cast<int>(route.dest) + 1, juce::dontSendNotification);
            row.depthSlider.setValue(route.depth, juce::dontSendNotification);
        }
    }

private:
    struct MatrixRowUI {
        juce::Label label;
        juce::ComboBox srcBox;
        juce::ComboBox destBox;
        juce::Slider depthSlider;
    };

    VexelAudioProcessor& processor_;
    std::function<void()> onMatrixEdited_;
    std::array<MatrixRowUI, kMaxModRoutes> rows_;
};

} // namespace vexel
