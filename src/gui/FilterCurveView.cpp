#include "FilterCurveView.h"
#include <cmath>
#include <algorithm>

namespace vexel {

FilterCurveView::FilterCurveView() {
    filterModel_.prepare(44100.0);
    filterModel_.setParameters(type_, cutoffHz_, resonance01_);
    modFilterModel_.prepare(44100.0);
    modFilterModel_.setParameters(type_, modCutoffHz_, modRes01_);
    setTooltip("Drag horizontally for Cutoff, vertically for Resonance | Click S/A/B/N to route sources through Filter 1");
}

void FilterCurveView::setFilterParameters(FilterType type, float cutoffHz, float resonance01) {
    if (type_ != type || std::abs(cutoffHz_ - cutoffHz) > 0.5f || std::abs(resonance01_ - resonance01) > 0.004f) {
        type_ = type;
        cutoffHz_ = cutoffHz;
        resonance01_ = resonance01;
        filterModel_.setParameters(type_, cutoffHz_, resonance01_);
        modFilterModel_.setParameters(type_, modCutoffHz_, modRes01_);
        repaint();
    }
}

void FilterCurveView::setModulatedParameters(float modCutoffHz, float modRes01) {
    float clampedRes = std::clamp(modRes01, 0.0f, 0.98f);
    if (std::abs(modCutoffHz_ - modCutoffHz) > 1.0f || std::abs(modRes01_ - clampedRes) > 0.004f) {
        modCutoffHz_ = modCutoffHz;
        modRes01_ = clampedRes;
        modFilterModel_.setParameters(type_, modCutoffHz_, modRes01_);
        repaint();
    }
}

void FilterCurveView::setDriveDb(float driveDb) {
    float clamped = std::clamp(driveDb, 0.0f, 36.0f);
    if (std::abs(driveDb_ - clamped) > 0.2f) {
        driveDb_ = clamped;
        repaint();
    }
}

void FilterCurveView::setEnabledState(bool enabled) {
    if (enabledState_ != enabled) {
        enabledState_ = enabled;
        repaint();
    }
}

void FilterCurveView::setRoutingStates(bool subOn, bool oscAOn, bool oscBOn, bool noiseOn) {
    std::array<bool, 4> next{ subOn, oscAOn, oscBOn, noiseOn };
    if (routingEnabled_ != next) {
        routingEnabled_ = next;
        repaint();
    }
}

juce::Rectangle<float> FilterCurveView::getRoutingPillBounds(int idx) const noexcept {
    auto drawArea = getLocalBounds().toFloat().reduced(4.0f, 4.0f);
    float px = drawArea.getX() + 5.0f + static_cast<float>(idx) * 19.0f;
    float py = drawArea.getBottom() - 16.0f;
    return { px, py, 16.0f, 13.0f };
}

float FilterCurveView::freqToX(float freqHz, float width) const noexcept {
    const float minLog = std::log10(20.0f);
    const float maxLog = std::log10(20000.0f);
    float fLog = std::log10(std::clamp(freqHz, 20.0f, 20000.0f));
    return ((fLog - minLog) / (maxLog - minLog)) * width;
}

float FilterCurveView::xToFreq(float x, float width) const noexcept {
    float norm = std::clamp(x / std::max(1.0f, width), 0.0f, 1.0f);
    const float minLog = std::log10(20.0f);
    const float maxLog = std::log10(20000.0f);
    return std::pow(10.0f, minLog + norm * (maxLog - minLog));
}

float FilterCurveView::dbToY(float db, float height) const noexcept {
    // -36 dB at bottom, +18 dB at top, 0 dB at 33.3% from top.
    // Intentionally unclamped to [0,1] so steep rolloffs exit cleanly through the clip region
    // instead of skating horizontally along the bottom edge.
    constexpr float minDb = -36.0f;
    constexpr float maxDb = 18.0f;
    float safeDb = std::clamp(db, -120.0f, 42.0f);
    float norm = (safeDb - minDb) / (maxDb - minDb);
    return height * (1.0f - norm);
}

void FilterCurveView::mouseDown(const juce::MouseEvent& e) {
    for (int i = 0; i < 4; ++i) {
        if (getRoutingPillBounds(i).expanded(2.0f).contains(e.position)) {
            draggingCurve_ = false;
            routingEnabled_[static_cast<size_t>(i)] = !routingEnabled_[static_cast<size_t>(i)];
            if (onRoutingToggled) {
                onRoutingToggled(i, routingEnabled_[static_cast<size_t>(i)]);
            }
            repaint();
            return;
        }
    }

    draggingCurve_ = true;
    dragStartRes_ = resonance01_;
    dragStartY_ = e.position.y;
    if (onGestureStarted) onGestureStarted();

    // Update cutoff immediately on click, but keep resonance anchored to dragStartRes_ (no jump on click!)
    auto drawArea = getLocalBounds().toFloat().reduced(4.0f, 4.0f);
    float newCutoff = xToFreq(e.position.x - drawArea.getX(), drawArea.getWidth());
    setFilterParameters(type_, newCutoff, resonance01_);
    if (onFilterChanged) {
        onFilterChanged(newCutoff, resonance01_);
    }
}

void FilterCurveView::mouseDrag(const juce::MouseEvent& e) {
    if (!draggingCurve_) return;
    auto drawArea = getLocalBounds().toFloat().reduced(4.0f, 4.0f);
    float newCutoff = xToFreq(e.position.x - drawArea.getX(), drawArea.getWidth());
    float dy = (e.position.y - dragStartY_) / std::max(1.0f, drawArea.getHeight() * 0.72f);
    float newRes = std::clamp(dragStartRes_ - dy, 0.0f, 0.98f);

    setFilterParameters(type_, newCutoff, newRes);
    if (onFilterChanged) {
        onFilterChanged(newCutoff, newRes);
    }
}

void FilterCurveView::mouseUp(const juce::MouseEvent&) {
    if (draggingCurve_) {
        draggingCurve_ = false;
        if (onGestureEnded) onGestureEnded();
        repaint();
    }
}

void FilterCurveView::mouseMove(const juce::MouseEvent& e) {
    int prevPill = hoverPillIdx_;
    bool prevHover = isHoveringNode_;
    hoverPillIdx_ = -1;
    for (int i = 0; i < 4; ++i) {
        if (getRoutingPillBounds(i).expanded(2.0f).contains(e.position)) {
            hoverPillIdx_ = i;
            break;
        }
    }

    auto drawArea = getLocalBounds().toFloat().reduced(4.0f, 4.0f);
    float nodeX = drawArea.getX() + freqToX(cutoffHz_, drawArea.getWidth());
    float nodeY = std::clamp(drawArea.getY() + dbToY(filterModel_.getMagnitudeResponseDb(cutoffHz_), drawArea.getHeight()),
                             drawArea.getY() + 4.0f, drawArea.getBottom() - 4.0f);
    isHoveringNode_ = (hoverPillIdx_ < 0 && e.position.getDistanceFrom({ nodeX, nodeY }) <= 14.0f);

    if (hoverPillIdx_ >= 0) setMouseCursor(juce::MouseCursor::PointingHandCursor);
    else if (isHoveringNode_) setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    else setMouseCursor(juce::MouseCursor::CrosshairCursor);

    if (prevPill != hoverPillIdx_ || prevHover != isHoveringNode_) repaint();
}

void FilterCurveView::mouseExit(const juce::MouseEvent&) {
    if (hoverPillIdx_ != -1 || isHoveringNode_) {
        hoverPillIdx_ = -1;
        isHoveringNode_ = false;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void FilterCurveView::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();

    // Recessed dark chassis matching Wavetable3DView
    g.setGradientFill(juce::ColourGradient(
        Colors::bgChassis.brighter(0.03f), r.getCentreX(), r.getY(),
        Colors::bgChassis.darker(0.25f), r.getCentreX(), r.getBottom(),
        false
    ));
    g.fillRoundedRectangle(r, 4.0f);
    g.setColour(Colors::panelBorder);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);

    auto drawArea = r.reduced(4.0f, 4.0f);
    float w = drawArea.getWidth();
    float h = drawArea.getHeight();
    const float alphaMul = enabledState_ ? 1.0f : 0.30f;

    // Subtle drive warmth blend (0..36 dB shifts glow gently toward neonOrange)
    float driveBlend = std::clamp(driveDb_ / 36.0f, 0.0f, 1.0f) * 0.38f;
    juce::Colour curveCol = accentColour_.interpolatedWith(Colors::neonOrange, driveBlend);

    {
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(drawArea.toNearestInt());

        // Minor log-frequency grid lines
        g.setColour(Colors::panelBorder.withAlpha(0.20f));
        for (float f : { 50.0f, 200.0f, 500.0f, 2000.0f, 5000.0f }) {
            float x = drawArea.getX() + freqToX(f, w);
            g.drawVerticalLine(static_cast<int>(x), drawArea.getY(), drawArea.getBottom());
        }
        // Major decade grid lines (100 Hz, 1 kHz, 10 kHz)
        g.setColour(Colors::panelBorder.withAlpha(0.42f));
        for (float f : { 100.0f, 1000.0f, 10000.0f }) {
            float x = drawArea.getX() + freqToX(f, w);
            g.drawVerticalLine(static_cast<int>(x), drawArea.getY(), drawArea.getBottom());
        }

        // Horizontal dB reference lines (+12, 0, -12, -24 dB)
        g.setColour(Colors::panelBorder.withAlpha(0.20f));
        for (float db : { 12.0f, -12.0f, -24.0f }) {
            float y = drawArea.getY() + dbToY(db, h);
            g.drawHorizontalLine(static_cast<int>(y), drawArea.getX(), drawArea.getRight());
        }
        float zeroY = drawArea.getY() + dbToY(0.0f, h);
        g.setColour(Colors::panelBorder.withAlpha(0.50f));
        g.drawHorizontalLine(static_cast<int>(zeroY), drawArea.getX(), drawArea.getRight());

        // Axis annotations (muted, non-intrusive)
        g.setFont(juce::FontOptions(8.5f, juce::Font::plain));
        g.setColour(Colors::textSecondary.withAlpha(0.48f));
        struct FreqTick { float hz; const char* lbl; };
        for (auto tk : { FreqTick{ 100.0f, "100" }, FreqTick{ 1000.0f, "1k" }, FreqTick{ 10000.0f, "10k" } }) {
            float tx = drawArea.getX() + freqToX(tk.hz, w);
            g.drawText(tk.lbl, static_cast<int>(tx) + 2, static_cast<int>(drawArea.getY()) + 1, 24, 10, juce::Justification::centredLeft, false);
        }
        g.drawText("0dB", static_cast<int>(drawArea.getRight()) - 24, static_cast<int>(zeroY) - 10, 22, 10, juce::Justification::centredRight, false);

        // Generate analytical magnitude curve (high resolution, clipped cleanly at bottom edge)
        juce::Path curvePath;
        juce::Path fillPath;
        constexpr int kSteps = 128;
        for (int i = 0; i < kSteps; ++i) {
            float frac = static_cast<float>(i) / static_cast<float>(kSteps - 1);
            float x = drawArea.getX() + frac * w;
            float freq = xToFreq(frac * w, w);
            float magDb = filterModel_.getMagnitudeResponseDb(freq);
            float y = drawArea.getY() + dbToY(magDb, h);

            if (i == 0) {
                curvePath.startNewSubPath(x, y);
                fillPath.startNewSubPath(drawArea.getX(), drawArea.getBottom() + 2.0f);
                fillPath.lineTo(x, y);
            } else {
                curvePath.lineTo(x, y);
                fillPath.lineTo(x, y);
            }
        }
        fillPath.lineTo(drawArea.getRight(), drawArea.getBottom() + 2.0f);
        fillPath.closeSubPath();

        // Gradient fill under curve
        juce::ColourGradient grad(
            curveCol.withAlpha(0.30f * alphaMul), drawArea.getCentreX(), drawArea.getY(),
            curveCol.withAlpha(0.02f * alphaMul), drawArea.getCentreX(), drawArea.getBottom(),
            false
        );
        g.setGradientFill(grad);
        g.fillPath(fillPath);

        // Live modulated ghost curve (cutoff + resonance)
        bool showMod = enabledState_ && (std::abs(modCutoffHz_ - cutoffHz_) > 15.0f || std::abs(modRes01_ - resonance01_) > 0.015f);
        if (showMod) {
            juce::Path ghostPath;
            for (int i = 0; i < kSteps; ++i) {
                float frac = static_cast<float>(i) / static_cast<float>(kSteps - 1);
                float x = drawArea.getX() + frac * w;
                float freq = xToFreq(frac * w, w);
                float y = drawArea.getY() + dbToY(modFilterModel_.getMagnitudeResponseDb(freq), h);
                if (i == 0) ghostPath.startNewSubPath(x, y);
                else ghostPath.lineTo(x, y);
            }
            g.setColour(Colors::neonYellow.withAlpha(0.50f));
            g.strokePath(ghostPath, juce::PathStrokeType(1.3f));

            float mNodeX = drawArea.getX() + freqToX(modCutoffHz_, w);
            float mNodeY = std::clamp(drawArea.getY() + dbToY(modFilterModel_.getMagnitudeResponseDb(modCutoffHz_), h),
                                      drawArea.getY() + 3.0f, drawArea.getBottom() - 3.0f);
            g.setColour(Colors::neonYellow.withAlpha(0.35f));
            g.fillEllipse(mNodeX - 5.0f, mNodeY - 5.0f, 10.0f, 10.0f);
            g.setColour(Colors::neonYellow);
            g.fillEllipse(mNodeX - 2.2f, mNodeY - 2.2f, 4.4f, 4.4f);
        }

        // Glowing main curve
        g.setColour(curveCol.withAlpha(0.28f * alphaMul));
        g.strokePath(curvePath, juce::PathStrokeType(4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(curveCol.interpolatedWith(juce::Colours::white, 0.25f).withAlpha(alphaMul));
        g.strokePath(curvePath, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Interactive Drag Node Handle (clamped inside plot so glow never clips)
        float nodeX = drawArea.getX() + freqToX(cutoffHz_, w);
        float nodeY = std::clamp(drawArea.getY() + dbToY(filterModel_.getMagnitudeResponseDb(cutoffHz_), h),
                                 drawArea.getY() + 5.0f, drawArea.getBottom() - 5.0f);

        float glowR = (draggingCurve_ || isHoveringNode_) ? 9.0f : 6.5f;
        g.setColour(curveCol.withAlpha((draggingCurve_ || isHoveringNode_ ? 0.55f : 0.35f) * alphaMul));
        g.fillEllipse(nodeX - glowR, nodeY - glowR, glowR * 2.0f, glowR * 2.0f);
        g.setColour(juce::Colours::white.withAlpha(alphaMul));
        g.fillEllipse(nodeX - 3.2f, nodeY - 3.2f, 6.4f, 6.4f);
    }

    // Status or live drag readout badge (top-left)
    if (!enabledState_) {
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.setColour(Colors::textSecondary.withAlpha(0.55f));
        g.drawText("BYPASSED", static_cast<int>(drawArea.getX()) + 4, static_cast<int>(drawArea.getY()) + 1, 70, 12, juce::Justification::centredLeft, false);
    } else if (draggingCurve_) {
        juce::String freqTxt = (cutoffHz_ >= 1000.0f)
            ? (juce::String(cutoffHz_ / 1000.0f, 2) + " kHz")
            : (juce::String(static_cast<int>(std::round(cutoffHz_))) + " Hz");
        juce::String badge = freqTxt + "  Q " + juce::String(resonance01_, 2);
        auto badgeRect = juce::Rectangle<float>(drawArea.getX() + 4.0f, drawArea.getY() + 2.0f, 108.0f, 14.0f);
        g.setColour(Colors::bgChassis.withAlpha(0.86f));
        g.fillRoundedRectangle(badgeRect, 3.0f);
        g.setColour(curveCol.withAlpha(0.6f));
        g.drawRoundedRectangle(badgeRect, 3.0f, 0.8f);
        g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
        g.setColour(Colors::textPrimary);
        g.drawText(badge, badgeRect.toNearestInt(), juce::Justification::centred, false);
    }

    // Subtle dark pill-tray behind S / A / B / N routing toggles so curve fill never clashes
    auto trayRect = getRoutingPillBounds(0).getUnion(getRoutingPillBounds(3)).expanded(2.5f, 2.0f);
    g.setColour(Colors::bgChassis.withAlpha(0.84f));
    g.fillRoundedRectangle(trayRect, 3.5f);
    g.setColour(Colors::panelBorder.withAlpha(0.7f));
    g.drawRoundedRectangle(trayRect, 3.5f, 0.75f);

    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    const char* pills[] = { "S", "A", "B", "N" };
    for (int i = 0; i < 4; ++i) {
        auto pillRect = getRoutingPillBounds(i);
        bool active = routingEnabled_[static_cast<size_t>(i)];
        bool hovered = (hoverPillIdx_ == i);
        g.setColour(active ? Colors::neonCyan.withAlpha(hovered ? 0.42f : 0.26f) : Colors::panelBg.darker(0.15f));
        g.fillRoundedRectangle(pillRect, 2.5f);
        g.setColour(active ? Colors::neonCyan : (hovered ? Colors::panelBorderHi : Colors::panelBorder));
        g.drawRoundedRectangle(pillRect.reduced(0.5f), 2.5f, 1.0f);
        g.setColour(active ? Colors::neonCyan : Colors::textSecondary.withAlpha(hovered ? 0.85f : 0.55f));
        g.drawText(pills[i], pillRect, juce::Justification::centred, false);
    }
}

} // namespace vexel
