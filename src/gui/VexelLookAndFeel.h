#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "VexelTheme.h"
#include "dsp/ModulationMatrix.h"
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
        if (e.mods.isPopupMenu() && modDest_ != ModDest::None) {
            juce::PopupMenu menu;
            menu.addItem(1, "Clear Modulation Assignments", std::abs(modDepth_) > 0.001f);
            juce::Component::SafePointer<VexelSlider> safeThis(this);
            menu.showMenuAsync(juce::PopupMenu::Options(), [safeThis](int res) {
                if (safeThis != nullptr && res == 1 && safeThis->onModulationCleared) {
                    safeThis->onModulationCleared(safeThis->modDest_);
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

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    juce::Font getLabelFont(juce::Label&) override;
};

} // namespace vexel
