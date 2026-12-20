#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "dsp/ModulationMatrix.h"
#include "gui/VexelLookAndFeel.h"
#include "gui/VexelTheme.h"
#include <array>
#include <functional>
#include <memory>

namespace vexel {

struct ModCallbacks {
    std::function<void(ModSource, ModDest)> onDrop;
    std::function<void(ModDest, float)> onAdjust;
    std::function<void(ModDest)> onClear;
};

// Single source of truth for Modulation Matrix source/destination display labels
inline const std::array<const char*, static_cast<size_t>(ModSource::Count)>& getModSourceNames() noexcept {
    static constexpr std::array<const char*, static_cast<size_t>(ModSource::Count)> kNames = {
        "None", "Env 1", "Env 2", "Env 3", "LFO 1", "LFO 2", "LFO 3",
        "Velocity", "Mod Wheel", "Pitch Bend", "Macro 1", "Macro 2", "Macro 3", "Macro 4"
    };
    return kNames;
}

inline const std::array<const char*, static_cast<size_t>(ModDest::Count)>& getModDestNames() noexcept {
    static constexpr std::array<const char*, static_cast<size_t>(ModDest::Count)> kNames = {
        "None", "Osc A Pitch", "Osc A WT Pos", "Osc A Warp", "Osc A Pan", "Osc A Level",
        "Osc B Pitch", "Osc B WT Pos", "Osc B Warp", "Osc B Pan", "Osc B Level",
        "Sub Level", "Noise Level", "Filter Cutoff", "Filter Res", "Filter Drive",
        "Distortion Drive", "Chorus Depth", "Delay Mix", "Reverb Mix"
    };
    return kNames;
}

inline void populateChoiceBox(juce::ComboBox& box, juce::AudioProcessorValueTreeState& apvts, const juce::ParameterID& id) {
    box.clear(juce::dontSendNotification);
    if (auto* choiceParam = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(id.getParamID()))) {
        for (int i = 0; i < choiceParam->choices.size(); ++i) {
            box.addItem(choiceParam->choices[i], i + 1);
        }
    }
}

class PanelComponent : public juce::Component {
public:
    void setTitle(const juce::String& t) { title_ = t; repaint(); }
    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat();
        g.setColour(Colors::panelBg);
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(Colors::panelBorder);
        g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
        if (title_.isNotEmpty()) {
            g.setColour(Colors::textSecondary);
            g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            g.drawText(title_, r.removeFromTop(18.0f), juce::Justification::centred);
        }
    }

private:
    juce::String title_;
};

class MiniScope : public juce::Component {
public:
    void updateSamples(const std::array<float, 256>& s) {
        samples_ = s;
        repaint();
    }

    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat();
        g.setGradientFill(juce::ColourGradient(
            Colors::bgChassis.brighter(0.02f), r.getCentreX(), r.getY(),
            Colors::bgChassis.darker(0.30f), r.getCentreX(), r.getBottom(),
            false
        ));
        g.fillRoundedRectangle(r, 3.0f);

        auto inner = r.reduced(2.0f, 2.0f);
        float midY = inner.getCentreY();
        float amp = inner.getHeight() * 0.44f;

        {
            juce::Graphics::ScopedSaveState clip(g);
            g.reduceClipRegion(inner.toNearestInt());

            // Faint center zero-axis
            g.setColour(Colors::panelBorder.withAlpha(0.45f));
            g.drawHorizontalLine(static_cast<int>(midY), inner.getX(), inner.getRight());

            juce::Path wave;
            juce::Path fill;
            float peak = 0.0f;
            for (size_t i = 0; i < samples_.size(); ++i) {
                float s = std::clamp(samples_[i], -1.0f, 1.0f);
                peak = std::max(peak, std::abs(s));
                float x = inner.getX() + (static_cast<float>(i) / static_cast<float>(samples_.size() - 1)) * inner.getWidth();
                float y = midY - s * amp;
                if (i == 0) {
                    wave.startNewSubPath(x, y);
                    fill.startNewSubPath(x, midY);
                    fill.lineTo(x, y);
                } else {
                    wave.lineTo(x, y);
                    fill.lineTo(x, y);
                }
            }
            fill.lineTo(inner.getRight(), midY);
            fill.closeSubPath();

            juce::Colour traceCol = (peak >= 0.88f) ? Colors::neonOrange : Colors::neonCyan;
            if (peak > 0.002f) {
                g.setColour(traceCol.withAlpha(0.16f));
                g.fillPath(fill);
                g.setColour(traceCol.withAlpha(0.28f));
                g.strokePath(wave, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            g.setColour(peak > 0.002f ? traceCol.interpolatedWith(juce::Colours::white, 0.25f) : Colors::neonCyan.withAlpha(0.55f));
            g.strokePath(wave, juce::PathStrokeType(1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setColour(Colors::panelBorder);
        g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.0f);
    }

private:
    std::array<float, 256> samples_{};
};

class ModSourceButton : public juce::TextButton {
public:
    ModSourceButton(const juce::String& text, ModSource src)
        : juce::TextButton(text), source_(src) {}

    void mouseDrag(const juce::MouseEvent& e) override {
        if (e.getDistanceFromDragStart() > 4 && source_ != ModSource::None) {
            if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this)) {
                if (!container->isDragAndDropActive()) {
                    container->startDragging("ModSource:" + juce::String(static_cast<int>(source_)), this);
                }
            }
        }
        juce::TextButton::mouseDrag(e);
    }

private:
    ModSource source_ = ModSource::None;
};

// Reusable labelled rotary knob with APVTS attachment and optional drag-and-drop modulation support
struct LabeledKnob {
    VexelSlider slider;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    bool forceCompact = false;

    void init(
        juce::Component& parent,
        juce::AudioProcessorValueTreeState& apvts,
        const juce::ParameterID& paramId,
        juce::Colour accent,
        const juce::String& text,
        const ModCallbacks& modCb,
        ModDest modDest = ModDest::None,
        bool compactMode = false
    ) {
        forceCompact = compactMode;
        slider.setAccentColour(accent);
        slider.setModDest(modDest);
        if (modDest != ModDest::None) {
            slider.onModulationDropped = modCb.onDrop;
            slider.onModDepthAdjusted = modCb.onAdjust;
            slider.onModulationCleared = modCb.onClear;
        }

        label.setText(text, juce::dontSendNotification);
        label.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, Colors::textSecondary);

        parent.addAndMakeVisible(label);
        parent.addAndMakeVisible(slider);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            apvts, paramId.getParamID(), slider
        );
    }

    void layout(juce::Rectangle<int> bounds, juce::Component* popupParent = nullptr) {
        constexpr int labelH = 12;
        label.setBounds(bounds.getX() - 4, bounds.getY(), bounds.getWidth() + 8, labelH);

        auto knobArea = bounds.withTrimmedTop(labelH);
        bool compact = forceCompact || (bounds.getWidth() < 50 || bounds.getHeight() < 64);
        if (compact) {
            slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            slider.setPopupDisplayEnabled(true, false, popupParent);
        } else {
            slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, std::min(bounds.getWidth() + 4, 72), 11);
            slider.setPopupDisplayEnabled(false, false, nullptr);
        }
        slider.setBounds(knobArea);
    }
};

} // namespace vexel
