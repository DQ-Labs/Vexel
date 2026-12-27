#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "plugin/PluginProcessor.h"
#include "VexelLookAndFeel.h"
#include "Wavetable3DView.h"
#include "FilterCurveView.h"
#include "EnvelopeEditorView.h"
#include "LFOEditorView.h"

namespace vexel {

class PluginEditor : public juce::AudioProcessorEditor,
                     private juce::Timer {
public:
    explicit PluginEditor(VexelAudioProcessor&);
    ~PluginEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    float getCurrentScale() const noexcept { return currentScale_; }
    void selectTab(int tabIndex);
    void selectModTab(int modTabIndex);
    void setOscView3D(int oscIndex, bool is3D);
    void setAboutVisible(bool visible);
    void pumpTelemetryOnce();
    void setHighlightedModSource(ModSource src);
    ModSource getHighlightedModSource() const noexcept;
    juce::String getMacroDisplayLabel(int macroIndex) const;

private:
    void timerCallback() override;
    void applyGuiScale(float newScale);

    VexelAudioProcessor& processor_;
    VexelLookAndFeel lookAndFeel_;

    // Root Scalable Content Component
    class ContentComponent;
    std::unique_ptr<ContentComponent> content_;

    // Resizing & Scale
    juce::ComponentBoundsConstrainer constrainer_;
    juce::ResizableCornerComponent resizer_{ this, &constrainer_ };
    float currentScale_ = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};

} // namespace vexel
