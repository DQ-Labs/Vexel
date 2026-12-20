#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "dsp/MultiModeFilter.h"
#include "VexelTheme.h"
#include <array>
#include <functional>

namespace vexel {

class FilterCurveView : public juce::Component,
                        public juce::SettableTooltipClient {
public:
    FilterCurveView();
    ~FilterCurveView() override = default;

    void setFilterParameters(FilterType type, float cutoffHz, float resonance01);
    void setModulatedParameters(float modCutoffHz, float modRes01);
    void syncModulatedToBase() { setModulatedParameters(cutoffHz_, resonance01_); }
    void setModulatedCutoff(float modCutoffHz) { setModulatedParameters(modCutoffHz, resonance01_); }
    void setDriveDb(float driveDb);
    void setEnabledState(bool enabled);
    void setRoutingStates(bool subOn, bool oscAOn, bool oscBOn, bool noiseOn);
    void setSampleRate(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        filterModel_.prepare(sampleRate_);
        filterModel_.setParameters(type_, cutoffHz_, resonance01_);
        modFilterModel_.prepare(sampleRate_);
        modFilterModel_.setParameters(type_, modCutoffHz_, modRes01_);
        repaint();
    }

    double getSampleRate() const noexcept { return sampleRate_; }

    std::function<void(float cutoffHz, float resonance01)> onFilterChanged;
    std::function<void(int sourceIndex, bool enabled)> onRoutingToggled; // 0=S, 1=A, 2=B, 3=N
    std::function<void()> onGestureStarted;
    std::function<void()> onGestureEnded;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;

private:
    juce::Rectangle<float> getRoutingPillBounds(int idx) const noexcept;
    float freqToX(float freqHz, float width) const noexcept;
    float xToFreq(float x, float width) const noexcept;
    float dbToY(float db, float height) const noexcept;

    MultiModeFilter filterModel_;
    MultiModeFilter modFilterModel_;
    double sampleRate_ = 44100.0;
    FilterType type_ = FilterType::LowPass12;
    float cutoffHz_ = 2000.0f;
    float resonance01_ = 0.25f;
    float modCutoffHz_ = 2000.0f;
    float modRes01_ = 0.25f;
    float driveDb_ = 0.0f;
    bool enabledState_ = true;
    std::array<bool, 4> routingEnabled_{ true, true, true, true };

    bool draggingCurve_ = false;
    bool isHoveringNode_ = false;
    int hoverPillIdx_ = -1;
    float dragStartRes_ = 0.25f;
    float dragStartY_ = 0.0f;

    juce::Colour accentColour_ = Colors::neonCyan;
};

} // namespace vexel
