#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "dsp/EnvelopeGenerator.h"
#include "VexelTheme.h"
#include <functional>

namespace vexel {

class EnvelopeEditorView : public juce::Component,
                           public juce::SettableTooltipClient {
public:
    EnvelopeEditorView();
    ~EnvelopeEditorView() override = default;

    void setParameters(float a, float d, float s, float r);
    void setParameters(float a, float h, float d, float s, float r, float tension);
    void setPlayhead(EnvelopeState state, float stageProgress, float value01);

    std::function<void(float a, float h, float d, float s, float r, float tension)> onParametersChanged;
    std::function<void()> onGestureStarted;
    std::function<void()> onGestureEnded;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;

private:
    juce::Rectangle<float> getPlotArea() const noexcept;

    float attackSec_ = 0.01f;
    float holdSec_ = 0.0f;
    float decaySec_ = 0.30f;
    float sustain01_ = 0.80f;
    float releaseSec_ = 0.20f;
    float tension_ = 0.0f;
    float dragStartTension_ = 0.0f;
    float tensionDragSign_ = 1.0f;

    EnvelopeState playheadState_ = EnvelopeState::Idle;
    float playheadStageProgress_ = 0.0f;
    float playheadVal_ = 0.0f;

    enum class DragTarget { None, AttackNode, HoldNode, DecayNode, SustainEndNode, ReleaseNode, TensionSlope };
    DragTarget dragTarget_ = DragTarget::None;
    DragTarget hoverTarget_ = DragTarget::None;

    juce::Colour accentColour_ = Colors::neonCyan;
};

} // namespace vexel
