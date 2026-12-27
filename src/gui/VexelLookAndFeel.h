#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "VexelTheme.h"
#include "dsp/ModulationMatrix.h"
#include "plugin/MidiMapping.h"
#include <functional>

namespace vexel {

class VexelSlider : public juce::Slider,
                    public juce::DragAndDropTarget {
public:
    VexelSlider(const juce::String& name = {}) : juce::Slider(name) {
        setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle(juce::Slider::TextBoxBelow, false, 55, 14);
    }

    void setAccentColour(juce::Colour c) { accentColour_ = c; repaint(); }
    juce::Colour getAccentColour() const noexcept { return accentColour_; }

    void setModDest(ModDest d) noexcept { modDest_ = d; }
    ModDest getModDest() const noexcept { return modDest_; }

    void setParamId(const juce::String& id) { paramId_ = id; }
    const juce::String& getParamId() const noexcept { return paramId_; }

    void setMidiLearning(bool learning) {
        if (isMidiLearning_ != learning) {
            isMidiLearning_ = learning;
            repaint();
        }
    }
    bool isMidiLearning() const noexcept { return isMidiLearning_; }

    void setMidiMapping(int cc, MidiCCMode mode) {
        if (mappedMidiCC_ != cc || mappedMidiMode_ != mode) {
            mappedMidiCC_ = cc;
            mappedMidiMode_ = mode;
            repaint();
        }
    }
    int getMappedMidiCC() const noexcept { return mappedMidiCC_; }
    MidiCCMode getMappedMidiMode() const noexcept { return mappedMidiMode_; }

    void setSourceHighlighted(bool highlighted) {
        if (isSourceHighlighted_ != highlighted) {
            isSourceHighlighted_ = highlighted;
            repaint();
        }
    }
    bool isSourceHighlighted() const noexcept { return isSourceHighlighted_; }

    void setModulation(float depth, float currentValue = 0.0f) {
        if (std::abs(modDepth_ - depth) > 0.002f || std::abs(modCurrent_ - currentValue) > 0.002f) {
            modDepth_ = depth;
            modCurrent_ = currentValue;
            repaint();
        }
    }
    float getModDepth() const noexcept { return modDepth_; }
    float getModCurrent() const noexcept { return modCurrent_; }
    bool isModDragOver() const noexcept { return isDragOver_; }

    std::function<void(ModSource, ModDest)> onModulationDropped;
    std::function<void(ModDest, float)> onModDepthAdjusted;
    std::function<void(ModDest)> onModulationCleared;
    std::function<void(const juce::String&)> onMidiLearnRequested;
    std::function<void()> onMidiLearnCancelled;
    std::function<void(const juce::String&)> onMidiCCCleared;
    std::function<void(const juce::String&, MidiCCMode)> onMidiCCModeChanged;

    // DragAndDropTarget
    bool isInterestedInDragSource(const SourceDetails& dragSourceDetails) override {
        return modDest_ != ModDest::None &&
               dragSourceDetails.description.toString().startsWith("ModSource:");
    }
    void itemDragEnter(const SourceDetails&) override {
        isDragOver_ = true;
        repaint();
    }
    void itemDragExit(const SourceDetails&) override {
        isDragOver_ = false;
        repaint();
    }
    void itemDropped(const SourceDetails& dragSourceDetails) override {
        isDragOver_ = false;
        juce::String desc = dragSourceDetails.description.toString();
        if (desc.startsWith("ModSource:") && modDest_ != ModDest::None) {
            int srcInt = desc.fromFirstOccurrenceOf("ModSource:", false, false).getIntValue();
            if (srcInt > 0 && srcInt < static_cast<int>(ModSource::Count) && onModulationDropped) {
                onModulationDropped(static_cast<ModSource>(srcInt), modDest_);
            }
        }
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu() && (paramId_.isNotEmpty() || modDest_ != ModDest::None)) {
            juce::PopupMenu menu;
            bool hasMidiSection = false;
            if (paramId_.isNotEmpty()) {
                hasMidiSection = true;
                if (isMidiLearning_) {
                    menu.addItem(10, "Cancel MIDI Learn");
                } else {
                    menu.addItem(11, "MIDI Learn");
                }
                if (mappedMidiCC_ >= 0) {
                    menu.addItem(19, "Mapped: CC " + juce::String(mappedMidiCC_) + " (" + midiCCModeShortLabel(mappedMidiMode_) + ")", false, false);
                    juce::PopupMenu modeMenu;
                    modeMenu.addItem(20, "Absolute (0-127)", true, mappedMidiMode_ == MidiCCMode::Absolute);
                    modeMenu.addItem(21, "Relative (2's Complement)", true, mappedMidiMode_ == MidiCCMode::RelativeTwosComp);
                    modeMenu.addItem(22, "Relative (Offset Binary)", true, mappedMidiMode_ == MidiCCMode::RelativeOffsetBinary);
                    menu.addSubMenu("Encoder Mode", modeMenu);
                    menu.addItem(12, "Clear MIDI CC Mapping");
                }
            }
            if (modDest_ != ModDest::None) {
                if (hasMidiSection) menu.addSeparator();
                menu.addItem(1, "Clear Modulation Assignments", std::abs(modDepth_) > 0.001f);
            }

            juce::Component::SafePointer<VexelSlider> safeThis(this);
            menu.showMenuAsync(juce::PopupMenu::Options(), [safeThis](int res) {
                if (safeThis == nullptr) return;
                if (res == 1 && safeThis->onModulationCleared) {
                    safeThis->onModulationCleared(safeThis->modDest_);
                } else if (res == 10 && safeThis->onMidiLearnCancelled) {
                    safeThis->onMidiLearnCancelled();
                } else if (res == 11 && safeThis->onMidiLearnRequested) {
                    safeThis->onMidiLearnRequested(safeThis->paramId_);
                } else if (res == 12 && safeThis->onMidiCCCleared) {
                    safeThis->onMidiCCCleared(safeThis->paramId_);
                } else if (res == 20 && safeThis->onMidiCCModeChanged) {
                    safeThis->onMidiCCModeChanged(safeThis->paramId_, MidiCCMode::Absolute);
                } else if (res == 21 && safeThis->onMidiCCModeChanged) {
                    safeThis->onMidiCCModeChanged(safeThis->paramId_, MidiCCMode::RelativeTwosComp);
                } else if (res == 22 && safeThis->onMidiCCModeChanged) {
                    safeThis->onMidiCCModeChanged(safeThis->paramId_, MidiCCMode::RelativeOffsetBinary);
                }
            });
            return;
        }
        if (e.mods.isAltDown() && modDest_ != ModDest::None) {
            altDragLastY_ = e.position.y;
            return;
        }
        juce::Slider::mouseDown(e);
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (e.mods.isAltDown() && modDest_ != ModDest::None) {
            float dy = (altDragLastY_ - e.position.y) / 100.0f;
            altDragLastY_ = e.position.y;
            if (onModDepthAdjusted && std::abs(dy) > 0.0001f) {
                onModDepthAdjusted(modDest_, dy);
            }
            return;
        }
        juce::Slider::mouseDrag(e);
    }

private:
    juce::Colour accentColour_ = Colors::neonCyan;
    ModDest modDest_ = ModDest::None;
    juce::String paramId_;
    int mappedMidiCC_ = -1;
    MidiCCMode mappedMidiMode_ = MidiCCMode::Absolute;
    bool isMidiLearning_ = false;
    bool isSourceHighlighted_ = false;
    float modDepth_ = 0.0f;
    float modCurrent_ = 0.0f;
    float altDragLastY_ = 0.0f;
    bool isDragOver_ = false;
};

class VexelLookAndFeel : public juce::LookAndFeel_V4 {
public:
    VexelLookAndFeel();
    ~VexelLookAndFeel() override = default;

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox& box) override;

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override;
    void drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area,
                           bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                           bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                           const juce::Drawable* icon, const juce::Colour* textColour) override;

    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics& g, juce::TextButton& button,
                        bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    juce::Font getLabelFont(juce::Label&) override;
};

} // namespace vexel
