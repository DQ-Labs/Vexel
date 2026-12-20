#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "dsp/WavetableBank.h"
#include "dsp/WavetableOscillator.h"
#include "VexelTheme.h"
#include <functional>

namespace vexel {

class Wavetable3DView : public juce::Component,
                        public juce::FileDragAndDropTarget {
public:
    Wavetable3DView(const WavetableBank& bank);
    ~Wavetable3DView() override = default;

    void setTableIndex(int tableIdx);
    void setPosition(float pos01);
    void setModulatedPosition(float modPos01);
    void setWarp(WarpMode mode, float amount01);
    void setEnabledState(bool enabled);
    void setAccentColour(juce::Colour c) { accentColour_ = c; repaint(); }
    void setView3D(bool is3D) { is3D_ = is3D; viewToggleBtn_.setButtonText(is3D_ ? "3D" : "2D"); repaint(); }
    bool isView3D() const noexcept { return is3D_; }
    void setPitchTilt(float tilt) { pitchTilt_ = std::clamp(tilt, 0.20f, 0.85f); repaint(); }
    float getPitchTilt() const noexcept { return pitchTilt_; }

    std::function<void(float)> onPositionChanged;
    std::function<void(bool)> onView3DChanged;
    std::function<void(const juce::File&)> onWavFileDropped;
    std::function<void()> onGestureStarted;
    std::function<void()> onGestureEnded;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    float sampleFrameWarped(const float* raw0, const float* raw1, float fFrac, int tableSize, float phase01, bool applyWarpEffect) const noexcept;
    void render3D(juce::Graphics& g, juce::Rectangle<float> area, float alphaMul);
    void render2D(juce::Graphics& g, juce::Rectangle<float> area, float alphaMul);

    const WavetableBank& bank_;
    int tableIndex_ = 0;
    float position_ = 0.0f;
    float modPosition_ = 0.0f;
    WarpMode warpMode_ = WarpMode::Off;
    float warpAmount_ = 0.0f;
    bool enabledState_ = true;

    float pitchTilt_ = 0.62f;
    float dragStartPos_ = 0.0f;
    float dragStartTilt_ = 0.62f;
    bool is3D_ = true;
    bool isFileDragOver_ = false;

    juce::Colour accentColour_ = Colors::neonCyan;
    juce::TextButton loadBtn_{ "LOAD" };
    juce::TextButton viewToggleBtn_{ "3D" };
    std::unique_ptr<juce::FileChooser> fileChooser_;
};

} // namespace vexel
