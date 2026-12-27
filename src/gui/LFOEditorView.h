#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "dsp/LFOEngine.h"
#include "VexelTheme.h"
#include <functional>

namespace vexel {

class LFOEditorView : public juce::Component {
public:
    LFOEditorView();
    ~LFOEditorView() override = default;

    void setNodes(const std::vector<LFONode>& nodes);
    void setPhase(float phase01);
    void setAccentColour(juce::Colour c) { accentColour_ = c; repaint(); }

    std::function<void(const std::vector<LFONode>&)> onNodesChanged;
    std::function<void()> onEditGestureEnded;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

private:
    juce::Rectangle<float> getPlotArea() const noexcept;
    float evaluateCurveAt(float p) const noexcept;

    std::vector<LFONode> nodes_;
    float phase_ = 0.0f;
    int draggingNodeIdx_ = -1;
    int draggingTensionSegIdx_ = -1;
    int hoverNodeIdx_ = -1;
    int hoverTensionSegIdx_ = -1;
    float dragStartTension_ = 0.0f;

    juce::Colour accentColour_ = Colors::neonGreen;

    juce::TextButton sineBtn_{ "SIN" };
    juce::TextButton triBtn_{ "TRI" };
    juce::TextButton sawBtn_{ "SAW" };
    juce::TextButton rampBtn_{ "RAMP" };
    juce::TextButton sqrBtn_{ "SQR" };
    juce::TextButton shBtn_{ "S&H" };
    juce::TextButton expBtn_{ "EXP" };
};

} // namespace vexel
