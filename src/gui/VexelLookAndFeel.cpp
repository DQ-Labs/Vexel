#include "VexelLookAndFeel.h"

namespace vexel {

VexelLookAndFeel::VexelLookAndFeel() {
    setColour(juce::Slider::textBoxTextColourId, Colors::textPrimary);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::textColourId, Colors::textSecondary);
    setColour(juce::ComboBox::backgroundColourId, Colors::panelHeader);
    setColour(juce::ComboBox::textColourId, Colors::textPrimary);
    setColour(juce::ComboBox::outlineColourId, Colors::panelBorder);
    setColour(juce::PopupMenu::backgroundColourId, Colors::panelBg);
    setColour(juce::PopupMenu::textColourId, Colors::textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, Colors::panelHeader);
}

void VexelLookAndFeel::drawRotarySlider(
    juce::Graphics& g, int x, int y, int width, int height,
    float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
    juce::Slider& slider
) {
    auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat();
    float sliderSize = juce::jmin(bounds.getWidth(), bounds.getHeight());
    auto sliderRect = bounds.withSizeKeepingCentre(sliderSize, sliderSize).reduced(2.0f);

    float cx = sliderRect.getCentreX();
    float cy = sliderRect.getCentreY();
    float radius = sliderRect.getWidth() * 0.5f;

    juce::Colour accent = Colors::neonCyan;
    float modDepth = 0.0f;
    float modCurrent = 0.0f;
    bool isDragOver = false;
    bool isMidiLearning = false;
    bool isSourceHighlighted = false;
    int mappedCC = -1;
    if (auto* vs = dynamic_cast<VexelSlider*>(&slider)) {
        accent = vs->getAccentColour();
        modDepth = vs->getModDepth();
        modCurrent = vs->getModCurrent();
        isDragOver = vs->isModDragOver();
        isMidiLearning = vs->isMidiLearning();
        isSourceHighlighted = vs->isSourceHighlighted();
        mappedCC = vs->getMappedMidiCC();
    }

    // 1. Outer Modulation Ring Track
    float outerR = radius;
    float innerR = radius - 3.5f;
    float trackAngleSpread = rotaryEndAngle - rotaryStartAngle;

    if (isSourceHighlighted) {
        g.setColour(Colors::neonYellow.withAlpha(0.22f));
        g.fillEllipse(cx - outerR - 1.5f, cy - outerR - 1.5f, (outerR + 1.5f) * 2.0f, (outerR + 1.5f) * 2.0f);
        g.setColour(Colors::neonYellow);
        g.drawEllipse(cx - outerR - 0.5f, cy - outerR - 0.5f, (outerR + 0.5f) * 2.0f, (outerR + 0.5f) * 2.0f, 1.8f);
    }

    if (isMidiLearning) {
        g.setColour(Colors::neonOrange.withAlpha(0.28f));
        g.fillEllipse(cx - outerR - 1.5f, cy - outerR - 1.5f, (outerR + 1.5f) * 2.0f, (outerR + 1.5f) * 2.0f);
        g.setColour(Colors::neonOrange);
        g.drawEllipse(cx - outerR - 0.5f, cy - outerR - 0.5f, (outerR + 0.5f) * 2.0f, (outerR + 0.5f) * 2.0f, 2.0f);
    }

    if (isDragOver) {
        g.setColour(Colors::neonYellow.withAlpha(0.25f));
        g.fillEllipse(cx - outerR - 2.0f, cy - outerR - 2.0f, (outerR + 2.0f) * 2.0f, (outerR + 2.0f) * 2.0f);
    }

    juce::Path trackPath;
    trackPath.addCentredArc(cx, cy, innerR + 1.5f, innerR + 1.5f, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(Colors::modRingTrack);
    g.strokePath(trackPath, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Value Arc
    float currentAngle = rotaryStartAngle + sliderPos * trackAngleSpread;
    juce::Path valuePath;
    valuePath.addCentredArc(cx, cy, innerR + 1.5f, innerR + 1.5f, 0.0f, rotaryStartAngle, currentAngle, true);
    g.setColour(accent);
    g.strokePath(valuePath, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Outer Modulation Arc (if modulated) + Live Modulated Value Indicator
    if (std::abs(modDepth) > 0.005f) {
        float modEndAngle = std::clamp(currentAngle + modDepth * trackAngleSpread * 0.5f, rotaryStartAngle, rotaryEndAngle);
        float a0 = std::min(currentAngle, modEndAngle);
        float a1 = std::max(currentAngle, modEndAngle);

        juce::Path modPath;
        modPath.addCentredArc(cx, cy, outerR, outerR, 0.0f, a0, a1, true);
        g.setColour(accent.withAlpha(0.65f));
        g.strokePath(modPath, juce::PathStrokeType(1.8f));

        float liveAngle = std::clamp(currentAngle + modCurrent * trackAngleSpread * 0.5f, rotaryStartAngle, rotaryEndAngle);
        float lx = cx + outerR * std::sin(liveAngle);
        float ly = cy - outerR * std::cos(liveAngle);
        g.setColour(Colors::neonYellow);
        g.fillEllipse(lx - 2.2f, ly - 2.2f, 4.4f, 4.4f);
    }

    // 2. Knob Disc Body
    float bodyR = innerR - 2.5f;
    auto bodyRect = juce::Rectangle<float>(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);

    juce::ColourGradient grad(
        Colors::knobBezel, cx, cy - bodyR,
        Colors::knobBody, cx, cy + bodyR,
        false
    );
    g.setGradientFill(grad);
    g.fillEllipse(bodyRect);

    // Bezel border
    g.setColour(Colors::panelBorder);
    g.drawEllipse(bodyRect, 1.2f);

    // 3. Pointer Line
    juce::Path p;
    float pointerLength = bodyR * 0.75f;
    float px = cx + pointerLength * std::sin(currentAngle);
    float py = cy - pointerLength * std::cos(currentAngle);

    p.startNewSubPath(cx + (bodyR * 0.25f) * std::sin(currentAngle), cy - (bodyR * 0.25f) * std::cos(currentAngle));
    p.lineTo(px, py);

    g.setColour(Colors::knobPointer);
    g.strokePath(p, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 4. MIDI Learn badge or subtle MIDI-mapped dot
    if (isMidiLearning) {
        auto pill = juce::Rectangle<float>(cx - 13.0f, cy - 6.0f, 26.0f, 12.0f);
        g.setColour(Colors::bgChassis.withAlpha(0.92f));
        g.fillRoundedRectangle(pill, 3.0f);
        g.setColour(Colors::neonOrange);
        g.drawRoundedRectangle(pill, 3.0f, 1.0f);
        g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
        g.drawText("LRN", pill, juce::Justification::centred, false);
    } else if (mappedCC >= 0) {
        float dotX = cx + outerR * 0.72f;
        float dotY = cy + outerR * 0.72f;
        g.setColour(Colors::neonGreen.withAlpha(0.85f));
        g.fillEllipse(dotX - 2.0f, dotY - 2.0f, 4.0f, 4.0f);
    }
}

void VexelLookAndFeel::drawComboBox(
    juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
    int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
    juce::ComboBox& box
) {
    auto r = juce::Rectangle<float>(0, 0, static_cast<float>(width), static_cast<float>(height));
    g.setColour(Colors::panelHeader);
    g.fillRoundedRectangle(r, 4.0f);

    g.setColour(box.hasKeyboardFocus(true) ? Colors::neonCyan.withAlpha(0.7f) : Colors::panelBorder);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);

    // Arrow icon
    float arrowX = static_cast<float>(width - 14);
    float arrowY = static_cast<float>(height * 0.5f);
    juce::Path arrow;
    arrow.startNewSubPath(arrowX - 4.0f, arrowY - 2.0f);
    arrow.lineTo(arrowX, arrowY + 2.0f);
    arrow.lineTo(arrowX + 4.0f, arrowY - 2.0f);

    g.setColour(Colors::textSecondary);
    g.strokePath(arrow, juce::PathStrokeType(1.5f));
}

void VexelLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height) {
    g.setColour(Colors::panelBg);
    g.fillRect(0, 0, width, height);
    g.setColour(Colors::panelBorder);
    g.drawRect(0, 0, width, height, 1);
}

void VexelLookAndFeel::drawPopupMenuItem(
    juce::Graphics& g, const juce::Rectangle<int>& area,
    bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
    bool /*hasSubMenu*/, const juce::String& text, const juce::String& /*shortcutKeyText*/,
    const juce::Drawable* /*icon*/, const juce::Colour* textColour
) {
    if (isSeparator) {
        g.setColour(Colors::panelBorder);
        g.fillRect(area.getX(), area.getCentreY(), area.getWidth(), 1);
        return;
    }

    if (isHighlighted && isActive) {
        g.setColour(Colors::panelHeader);
        g.fillRect(area);
        g.setColour(Colors::neonCyan.withAlpha(0.25f));
        g.drawRect(area, 1);
    }

    juce::Colour c = (textColour != nullptr) ? *textColour : (isActive ? Colors::textPrimary : Colors::textSecondary);
    g.setColour(c);
    g.setFont(juce::FontOptions(13.0f));

    auto textArea = area.reduced(10, 0);
    g.drawFittedText(text, textArea, juce::Justification::centredLeft, 1);

    if (isTicked) {
        g.setColour(Colors::neonCyan);
        g.fillEllipse(static_cast<float>(area.getX() + 4), static_cast<float>(area.getCentreY() - 3), 6.0f, 6.0f);
    }
}

void VexelLookAndFeel::drawButtonBackground(
    juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
    bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown
) {
    auto r = button.getLocalBounds().toFloat();
    juce::Colour bg = backgroundColour;
    if (shouldDrawButtonAsDown) bg = bg.brighter(0.15f);
    else if (shouldDrawButtonAsHighlighted) bg = bg.brighter(0.08f);

    g.setColour(bg);
    g.fillRoundedRectangle(r, 4.0f);

    g.setColour(button.getToggleState() ? Colors::neonCyan : Colors::panelBorder);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
}

void VexelLookAndFeel::drawButtonText(
    juce::Graphics& g, juce::TextButton& button,
    bool /*shouldDrawButtonAsHighlighted*/, bool /*shouldDrawButtonAsDown*/
) {
    auto font = juce::Font(juce::FontOptions(std::clamp(static_cast<float>(button.getHeight()) * 0.48f, 9.5f, 12.5f), juce::Font::bold));
    g.setFont(font);
    g.setColour(button.findColour(button.getToggleState() ? juce::TextButton::textColourOnId
                                                          : juce::TextButton::textColourOffId)
                    .withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.5f));

    auto textArea = button.getLocalBounds().reduced(3, 1);
    g.drawFittedText(button.getButtonText(), textArea, juce::Justification::centred, 1, 0.85f);
}

void VexelLookAndFeel::drawToggleButton(
    juce::Graphics& g, juce::ToggleButton& button,
    bool /*shouldDrawButtonAsHighlighted*/, bool /*shouldDrawButtonAsDown*/
) {
    auto r = button.getLocalBounds().toFloat();
    float tickSize = 12.0f;
    auto tickRect = juce::Rectangle<float>(r.getX() + 2.0f, r.getCentreY() - tickSize * 0.5f, tickSize, tickSize);

    bool isOn = button.getToggleState();
    g.setColour(isOn ? Colors::neonCyan : Colors::knobBody);
    g.fillRoundedRectangle(tickRect, 3.0f);
    g.setColour(isOn ? Colors::neonCyan.brighter(0.3f) : Colors::panelBorder);
    g.drawRoundedRectangle(tickRect, 3.0f, 1.0f);

    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.setColour(isOn ? Colors::textPrimary : Colors::textSecondary);
    g.drawText(button.getButtonText(), r.withTrimmedLeft(tickSize + 6.0f), juce::Justification::centredLeft, false);
}

juce::Font VexelLookAndFeel::getLabelFont(juce::Label&) {
    return juce::FontOptions(11.0f, juce::Font::plain);
}

} // namespace vexel
