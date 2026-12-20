#include "EnvelopeEditorView.h"
#include <cmath>
#include <algorithm>

namespace vexel {

EnvelopeEditorView::EnvelopeEditorView() {
    setTooltip("Drag white nodes to shape Attack / Hold / Decay / Sustain / Release | Drag yellow rings (or Alt+drag) to bend curve");
}

void EnvelopeEditorView::setParameters(float a, float d, float s, float r) {
    setParameters(a, holdSec_, d, s, r, tension_);
}

void EnvelopeEditorView::setParameters(float a, float h, float d, float s, float r, float tension) {
    if (std::abs(attackSec_ - a) > 0.0005f || std::abs(holdSec_ - h) > 0.0005f ||
        std::abs(decaySec_ - d) > 0.0005f || std::abs(sustain01_ - s) > 0.003f ||
        std::abs(releaseSec_ - r) > 0.0005f || std::abs(tension_ - tension) > 0.003f) {
        attackSec_ = a;
        holdSec_ = h;
        decaySec_ = d;
        sustain01_ = s;
        releaseSec_ = r;
        tension_ = tension;
        repaint();
    }
}

void EnvelopeEditorView::setPlayhead(EnvelopeState state, float stageProgress, float value01) {
    if (playheadState_ != state || std::abs(playheadStageProgress_ - stageProgress) > 0.004f || std::abs(playheadVal_ - value01) > 0.004f) {
        playheadState_ = state;
        playheadStageProgress_ = stageProgress;
        playheadVal_ = value01;
        repaint();
    }
}

juce::Rectangle<float> EnvelopeEditorView::getPlotArea() const noexcept {
    return getLocalBounds().toFloat().reduced(12.0f, 10.0f).withTrimmedBottom(12.0f);
}

namespace {

struct EnvGeometry {
    float x0 = 0.0f, y0 = 0.0f;
    float atkW = 0.0f, holdW = 0.0f, decW = 0.0f, susW = 0.0f, relW = 0.0f;
    float rawAtkW = 0.0f, rawHoldW = 0.0f, rawDecW = 0.0f, rawSusW = 0.0f, rawRelW = 0.0f;
    float xAtk = 0.0f, yAtk = 0.0f;
    float xHold = 0.0f, yHold = 0.0f;
    float xDec = 0.0f, ySus = 0.0f;
    float xSusEnd = 0.0f, ySusEnd = 0.0f;
    float xRel = 0.0f, yRel = 0.0f;
    float scale = 1.0f;
    float w = 0.0f, h = 0.0f;
    bool hasHold = false;
};

// Logarithmic perceptual time mapping (0.001 s -> 0.015, 0.01 s -> 0.25, 0.3 s -> 0.62, 10 s -> 1.0)
static inline float timeToNorm(float sec) noexcept {
    float clamped = std::clamp(sec, 0.001f, 10.0f);
    float norm = (std::log10(clamped) + 3.0f) * 0.25f; // [0..1]
    return std::clamp(norm, 0.02f, 1.0f);
}

static inline float normToTime(float norm) noexcept {
    float clamped = std::clamp(norm, 0.0f, 1.0f);
    return std::clamp(std::pow(10.0f, clamped * 4.0f - 3.0f), 0.001f, 10.0f);
}

static inline float holdToNorm(float sec) noexcept {
    if (sec <= 0.0005f) return 0.0f;
    float clamped = std::clamp(sec, 0.001f, 5.0f);
    float norm = (std::log10(clamped) + 3.0f) / std::log10(5000.0f);
    return std::clamp(norm, 0.06f, 1.0f);
}

static inline float normToHold(float norm) noexcept {
    if (norm <= 0.03f) return 0.0f;
    float clamped = std::clamp(norm, 0.0f, 1.0f);
    return std::clamp(std::pow(10.0f, clamped * std::log10(5000.0f) - 3.0f), 0.0f, 5.0f);
}

static EnvGeometry computeGeometry(juce::Rectangle<float> area, float atkSec, float holdSec, float decSec, float sus01, float relSec) noexcept {
    EnvGeometry g;
    g.w = std::max(1.0f, area.getWidth());
    g.h = std::max(1.0f, area.getHeight());
    g.x0 = area.getX();
    g.y0 = area.getBottom();
    g.hasHold = (holdSec > 0.0005f);

    g.rawAtkW  = timeToNorm(atkSec) * 0.26f * g.w;
    g.rawHoldW = g.hasHold ? (holdToNorm(holdSec) * 0.16f * g.w) : 0.0f;
    g.rawDecW  = timeToNorm(decSec) * 0.28f * g.w;
    g.rawSusW  = 0.24f * g.w;
    g.rawRelW  = timeToNorm(relSec) * 0.26f * g.w;

    float totalW = g.rawAtkW + g.rawHoldW + g.rawDecW + g.rawSusW + g.rawRelW;
    g.scale = g.w / std::max(1.0f, totalW);
    g.atkW  = g.rawAtkW * g.scale;
    g.holdW = g.rawHoldW * g.scale;
    g.decW  = g.rawDecW * g.scale;
    g.susW  = g.rawSusW * g.scale;
    g.relW  = g.rawRelW * g.scale;

    g.xAtk = g.x0 + g.atkW;
    g.yAtk = area.getY();

    g.xHold = g.xAtk + g.holdW;
    g.yHold = g.yAtk;

    g.xDec = g.xHold + g.decW;
    g.ySus = area.getBottom() - std::clamp(sus01, 0.0f, 1.0f) * g.h;

    g.xSusEnd = g.xDec + g.susW;
    g.ySusEnd = g.ySus;

    g.xRel = area.getRight();
    g.yRel = area.getBottom();

    return g;
}

static juce::String formatTimeMs(float sec) {
    if (sec < 1.0f) return juce::String(static_cast<int>(std::round(sec * 1000.0f))) + " ms";
    return juce::String(sec, 2) + " s";
}

} // anonymous namespace

void EnvelopeEditorView::mouseDown(const juce::MouseEvent& e) {
    auto r = getPlotArea();
    auto geo = computeGeometry(r, attackSec_, holdSec_, decaySec_, sustain01_, releaseSec_);
    dragStartTension_ = tension_;
    tensionDragSign_ = 1.0f;

    juce::Point<float> pAtk(geo.xAtk, geo.yAtk);
    juce::Point<float> pHold(geo.xHold, geo.yHold);
    juce::Point<float> pDec(geo.xDec, geo.ySus);
    juce::Point<float> pSusEnd(geo.xSusEnd, geo.ySusEnd);
    juce::Point<float> pRel(geo.xRel, geo.yRel);

    float atkMidX = geo.x0 + 0.5f * geo.atkW;
    float atkMidY = geo.y0 - EnvelopeGenerator::applyTension(0.5f, tension_) * (geo.y0 - geo.yAtk);
    float decMidX = geo.xHold + 0.5f * geo.decW;
    float decMidY = geo.yHold + EnvelopeGenerator::applyTension(0.5f, -tension_) * (geo.ySus - geo.yHold);
    float relMidX = geo.xSusEnd + 0.5f * geo.relW;
    float relMidY = geo.ySusEnd + EnvelopeGenerator::applyTension(0.5f, -tension_) * (geo.yRel - geo.ySusEnd);

    constexpr float kNodeRad = 12.0f;
    constexpr float kRingRad = 11.0f;

    dragTarget_ = DragTarget::None;
    if (e.mods.isAltDown()) {
        dragTarget_ = DragTarget::TensionSlope;
        tensionDragSign_ = (e.position.x < geo.xAtk) ? -1.0f : 1.0f;
    } else if (e.position.getDistanceFrom({ decMidX, decMidY }) <= kRingRad) {
        dragTarget_ = DragTarget::TensionSlope;
        tensionDragSign_ = 1.0f;
    } else if (geo.atkW > 22.0f && e.position.getDistanceFrom({ atkMidX, atkMidY }) <= kRingRad) {
        dragTarget_ = DragTarget::TensionSlope;
        tensionDragSign_ = -1.0f;
    } else if (geo.relW > 22.0f && e.position.getDistanceFrom({ relMidX, relMidY }) <= kRingRad) {
        dragTarget_ = DragTarget::TensionSlope;
        tensionDragSign_ = 1.0f;
    } else if (geo.hasHold && e.position.getDistanceFrom(pHold) <= kNodeRad) {
        dragTarget_ = DragTarget::HoldNode;
    } else if (e.position.getDistanceFrom(pAtk) <= kNodeRad) {
        dragTarget_ = DragTarget::AttackNode;
    } else if (e.position.getDistanceFrom(pDec) <= kNodeRad) {
        dragTarget_ = DragTarget::DecayNode;
    } else if (e.position.getDistanceFrom(pSusEnd) <= kNodeRad) {
        dragTarget_ = DragTarget::SustainEndNode;
    } else if (e.position.getDistanceFrom(pRel) <= kNodeRad) {
        dragTarget_ = DragTarget::ReleaseNode;
    }

    if (dragTarget_ != DragTarget::None && onGestureStarted) {
        onGestureStarted();
    }
    repaint();
}

void EnvelopeEditorView::mouseDrag(const juce::MouseEvent& e) {
    if (dragTarget_ == DragTarget::None) return;

    auto r = getPlotArea();
    auto geo = computeGeometry(r, attackSec_, holdSec_, decaySec_, sustain01_, releaseSec_);

    auto solveRawWidth = [&](float desiredDisplayedW, float otherRawSum) noexcept -> float {
        float clampedW = std::clamp(desiredDisplayedW, 2.0f, geo.w - 14.0f);
        return otherRawSum * (clampedW / std::max(1.0f, geo.w - clampedW));
    };

    if (dragTarget_ == DragTarget::AttackNode) {
        float otherRaw = geo.rawHoldW + geo.rawDecW + geo.rawSusW + geo.rawRelW;
        float newRawAtk = solveRawWidth(e.position.x - r.getX(), otherRaw);
        attackSec_ = normToTime(newRawAtk / (0.26f * geo.w));
    } else if (dragTarget_ == DragTarget::HoldNode) {
        float otherRaw = geo.rawAtkW + geo.rawDecW + geo.rawSusW + geo.rawRelW;
        float desiredHoldDisp = std::max(0.0f, e.position.x - geo.xAtk);
        float newRawHold = solveRawWidth(desiredHoldDisp, otherRaw);
        holdSec_ = normToHold(newRawHold / (0.16f * geo.w));
    } else if (dragTarget_ == DragTarget::DecayNode) {
        float desiredH = r.getBottom() - e.position.y;
        sustain01_ = std::clamp(desiredH / geo.h, 0.0f, 1.0f);

        float otherRaw = geo.rawAtkW + geo.rawHoldW + geo.rawSusW + geo.rawRelW;
        float desiredDecDisp = std::max(2.0f, e.position.x - geo.xHold);
        float newRawDec = solveRawWidth(desiredDecDisp, otherRaw);
        decaySec_ = normToTime(newRawDec / (0.28f * geo.w));
    } else if (dragTarget_ == DragTarget::SustainEndNode) {
        float desiredH = r.getBottom() - e.position.y;
        sustain01_ = std::clamp(desiredH / geo.h, 0.0f, 1.0f);

        float otherRaw = geo.rawAtkW + geo.rawHoldW + geo.rawDecW + geo.rawSusW;
        float desiredRelDisp = std::max(2.0f, r.getRight() - e.position.x);
        float newRawRel = solveRawWidth(desiredRelDisp, otherRaw);
        releaseSec_ = normToTime(newRawRel / (0.26f * geo.w));
    } else if (dragTarget_ == DragTarget::ReleaseNode) {
        float otherRaw = geo.rawAtkW + geo.rawHoldW + geo.rawDecW + geo.rawSusW;
        float desiredRelDisp = std::max(2.0f, r.getRight() - e.position.x);
        float newRawRel = solveRawWidth(desiredRelDisp, otherRaw);
        releaseSec_ = normToTime(newRawRel / (0.26f * geo.w));
    } else if (dragTarget_ == DragTarget::TensionSlope) {
        float dy = static_cast<float>(e.getDistanceFromDragStartY()) / std::max(1.0f, geo.h);
        tension_ = std::clamp(dragStartTension_ + dy * tensionDragSign_ * 2.2f, -0.95f, 0.95f);
    }

    if (onParametersChanged) {
        onParametersChanged(attackSec_, holdSec_, decaySec_, sustain01_, releaseSec_, tension_);
    }
    repaint();
}

void EnvelopeEditorView::mouseUp(const juce::MouseEvent&) {
    if (dragTarget_ != DragTarget::None && onGestureEnded) {
        onGestureEnded();
    }
    dragTarget_ = DragTarget::None;
    repaint();
}

void EnvelopeEditorView::mouseMove(const juce::MouseEvent& e) {
    auto r = getPlotArea();
    auto geo = computeGeometry(r, attackSec_, holdSec_, decaySec_, sustain01_, releaseSec_);

    float atkMidX = geo.x0 + 0.5f * geo.atkW;
    float atkMidY = geo.y0 - EnvelopeGenerator::applyTension(0.5f, tension_) * (geo.y0 - geo.yAtk);
    float decMidX = geo.xHold + 0.5f * geo.decW;
    float decMidY = geo.yHold + EnvelopeGenerator::applyTension(0.5f, -tension_) * (geo.ySus - geo.yHold);
    float relMidX = geo.xSusEnd + 0.5f * geo.relW;
    float relMidY = geo.ySusEnd + EnvelopeGenerator::applyTension(0.5f, -tension_) * (geo.yRel - geo.ySusEnd);

    DragTarget next = DragTarget::None;
    if (e.position.getDistanceFrom({ decMidX, decMidY }) <= 11.0f ||
        (geo.atkW > 22.0f && e.position.getDistanceFrom({ atkMidX, atkMidY }) <= 11.0f) ||
        (geo.relW > 22.0f && e.position.getDistanceFrom({ relMidX, relMidY }) <= 11.0f)) {
        next = DragTarget::TensionSlope;
    } else if (geo.hasHold && e.position.getDistanceFrom({ geo.xHold, geo.yHold }) <= 12.0f) {
        next = DragTarget::HoldNode;
    } else if (e.position.getDistanceFrom({ geo.xAtk, geo.yAtk }) <= 12.0f) {
        next = DragTarget::AttackNode;
    } else if (e.position.getDistanceFrom({ geo.xDec, geo.ySus }) <= 12.0f) {
        next = DragTarget::DecayNode;
    } else if (e.position.getDistanceFrom({ geo.xSusEnd, geo.ySusEnd }) <= 12.0f) {
        next = DragTarget::SustainEndNode;
    } else if (e.position.getDistanceFrom({ geo.xRel, geo.yRel }) <= 12.0f) {
        next = DragTarget::ReleaseNode;
    }

    if (next == DragTarget::TensionSlope) setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    else if (next != DragTarget::None)    setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    else                                  setMouseCursor(juce::MouseCursor::NormalCursor);

    if (hoverTarget_ != next) {
        hoverTarget_ = next;
        repaint();
    }
}

void EnvelopeEditorView::mouseExit(const juce::MouseEvent&) {
    if (hoverTarget_ != DragTarget::None) {
        hoverTarget_ = DragTarget::None;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void EnvelopeEditorView::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();

    // Recessed dark chassis matching Wavetable3DView & FilterCurveView
    g.setGradientFill(juce::ColourGradient(
        Colors::bgChassis.brighter(0.03f), r.getCentreX(), r.getY(),
        Colors::bgChassis.darker(0.25f), r.getCentreX(), r.getBottom(),
        false
    ));
    g.fillRoundedRectangle(r, 4.0f);
    g.setColour(Colors::panelBorder);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);

    auto drawArea = getPlotArea();
    auto geo = computeGeometry(drawArea, attackSec_, holdSec_, decaySec_, sustain01_, releaseSec_);

    // Subtle horizontal level grid (25%, 50%, 75%, 100%)
    g.setColour(Colors::panelBorder.withAlpha(0.22f));
    for (int i = 0; i <= 4; ++i) {
        float gy = drawArea.getBottom() - (static_cast<float>(i) * 0.25f) * geo.h;
        g.drawHorizontalLine(static_cast<int>(gy), drawArea.getX(), drawArea.getRight());
    }

    // Subtle dashed vertical stage dividers
    const float dashLengths[2] = { 3.0f, 3.0f };
    auto drawStageDivider = [&](float sx) {
        juce::Path dp;
        dp.startNewSubPath(sx, drawArea.getY());
        dp.lineTo(sx, drawArea.getBottom());
        juce::Path dashed;
        juce::PathStrokeType(1.0f).createDashedStroke(dashed, dp, dashLengths, 2);
        g.setColour(Colors::panelBorder.withAlpha(0.38f));
        g.fillPath(dashed);
    };
    drawStageDivider(geo.xAtk);
    if (geo.hasHold) drawStageDivider(geo.xHold);
    drawStageDivider(geo.xDec);
    drawStageDivider(geo.xSusEnd);

    // Build AHDSR curve path & fill path
    juce::Path envPath;
    juce::Path fillPath;
    envPath.startNewSubPath(geo.x0, geo.y0);
    fillPath.startNewSubPath(geo.x0, geo.y0);

    constexpr int kCurveSteps = 28;
    // Attack
    for (int i = 1; i <= kCurveSteps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kCurveSteps);
        float shaped = EnvelopeGenerator::applyTension(t, tension_);
        float px = geo.x0 + t * geo.atkW;
        float py = geo.y0 - shaped * (geo.y0 - geo.yAtk);
        envPath.lineTo(px, py);
        fillPath.lineTo(px, py);
    }

    // Hold (if active)
    if (geo.hasHold) {
        envPath.lineTo(geo.xHold, geo.yHold);
        fillPath.lineTo(geo.xHold, geo.yHold);
    }

    // Decay (-tension_ matches EnvelopeGenerator)
    for (int i = 1; i <= kCurveSteps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kCurveSteps);
        float shaped = EnvelopeGenerator::applyTension(t, -tension_);
        float px = geo.xHold + t * geo.decW;
        float py = geo.yHold + shaped * (geo.ySus - geo.yHold);
        envPath.lineTo(px, py);
        fillPath.lineTo(px, py);
    }

    // Sustain plateau
    envPath.lineTo(geo.xSusEnd, geo.ySusEnd);
    fillPath.lineTo(geo.xSusEnd, geo.ySusEnd);

    // Release (-tension_ matches EnvelopeGenerator)
    for (int i = 1; i <= kCurveSteps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kCurveSteps);
        float shaped = EnvelopeGenerator::applyTension(t, -tension_);
        float px = geo.xSusEnd + t * geo.relW;
        float py = geo.ySusEnd + shaped * (geo.yRel - geo.ySusEnd);
        envPath.lineTo(px, py);
        fillPath.lineTo(px, py);
    }

    fillPath.lineTo(geo.x0, geo.y0);
    fillPath.closeSubPath();

    // Rich vertical gradient fill under envelope
    juce::ColourGradient grad(
        accentColour_.withAlpha(0.26f), drawArea.getCentreX(), drawArea.getY(),
        accentColour_.withAlpha(0.02f), drawArea.getCentreX(), drawArea.getBottom(),
        false
    );
    g.setGradientFill(grad);
    g.fillPath(fillPath);

    // Soft outer glow + crisp glowing core
    g.setColour(accentColour_.withAlpha(0.30f));
    g.strokePath(envPath, juce::PathStrokeType(4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(accentColour_.interpolatedWith(juce::Colours::white, 0.28f));
    g.strokePath(envPath, juce::PathStrokeType(1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Distinct hollow yellow curve-tension rings on Decay (and Attack/Release when wide enough)
    auto drawTensionRing = [&](float nx, float ny, bool emphasized) {
        bool hot = (dragTarget_ == DragTarget::TensionSlope || hoverTarget_ == DragTarget::TensionSlope);
        float rad = hot ? 4.2f : 3.4f;
        g.setColour(Colors::bgChassis.withAlpha(0.85f));
        g.fillEllipse(nx - rad, ny - rad, rad * 2.0f, rad * 2.0f);
        g.setColour(Colors::neonYellow.withAlpha(hot ? 1.0f : (emphasized ? 0.85f : 0.42f)));
        g.drawEllipse(nx - rad, ny - rad, rad * 2.0f, rad * 2.0f, hot ? 1.8f : 1.4f);
    };

    float decMidX = geo.xHold + 0.5f * geo.decW;
    float decMidY = geo.yHold + EnvelopeGenerator::applyTension(0.5f, -tension_) * (geo.ySus - geo.yHold);
    drawTensionRing(decMidX, decMidY, true);

    if (geo.atkW > 26.0f) {
        float atkMidX = geo.x0 + 0.5f * geo.atkW;
        float atkMidY = geo.y0 - EnvelopeGenerator::applyTension(0.5f, tension_) * (geo.y0 - geo.yAtk);
        drawTensionRing(atkMidX, atkMidY, false);
    }
    if (geo.relW > 26.0f) {
        float relMidX = geo.xSusEnd + 0.5f * geo.relW;
        float relMidY = geo.ySusEnd + EnvelopeGenerator::applyTension(0.5f, -tension_) * (geo.yRel - geo.ySusEnd);
        drawTensionRing(relMidX, relMidY, false);
    }

    // Crisp circular endpoint handles (Hold node only shown when Hold > 0 — eliminates double-dot peak collision!)
    auto drawNode = [&](float nx, float ny, DragTarget id) {
        bool hot = (dragTarget_ == id || hoverTarget_ == id);
        float haloR = hot ? 7.5f : 5.2f;
        float coreR = hot ? 3.2f : 2.6f;
        g.setColour(accentColour_.withAlpha(hot ? 0.60f : 0.36f));
        g.fillEllipse(nx - haloR, ny - haloR, haloR * 2.0f, haloR * 2.0f);
        g.setColour(juce::Colours::white);
        g.fillEllipse(nx - coreR, ny - coreR, coreR * 2.0f, coreR * 2.0f);
    };

    drawNode(geo.xAtk, geo.yAtk, DragTarget::AttackNode);
    if (geo.hasHold) {
        drawNode(geo.xHold, geo.yHold, DragTarget::HoldNode);
    }
    drawNode(geo.xDec, geo.ySus, DragTarget::DecayNode);
    drawNode(geo.xSusEnd, geo.ySusEnd, DragTarget::SustainEndNode);
    drawNode(geo.xRel, geo.yRel, DragTarget::ReleaseNode);

    // Stage footer labels (A, [H], D, S, R)
    g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
    g.setColour(Colors::textSecondary.withAlpha(0.52f));
    int labelY = static_cast<int>(drawArea.getBottom()) + 2;
    auto drawStageLbl = [&](float xLeft, float xRight, const char* txt) {
        if (xRight - xLeft >= 12.0f) {
            g.drawText(txt, static_cast<int>(xLeft), labelY, static_cast<int>(xRight - xLeft), 10, juce::Justification::centred, false);
        }
    };
    drawStageLbl(geo.x0, geo.xAtk, "A");
    if (geo.hasHold) drawStageLbl(geo.xAtk, geo.xHold, "H");
    drawStageLbl(geo.xHold, geo.xDec, "D");
    drawStageLbl(geo.xDec, geo.xSusEnd, "S");
    drawStageLbl(geo.xSusEnd, geo.xRel, "R");

    // Live drag readout pill in top-right corner
    if (dragTarget_ != DragTarget::None) {
        juce::String readout;
        switch (dragTarget_) {
            case DragTarget::AttackNode:     readout = "ATK " + formatTimeMs(attackSec_); break;
            case DragTarget::HoldNode:       readout = "HOLD " + formatTimeMs(holdSec_); break;
            case DragTarget::DecayNode:      readout = "DEC " + formatTimeMs(decaySec_) + "  SUS " + juce::String(static_cast<int>(std::round(sustain01_ * 100.0f))) + "%"; break;
            case DragTarget::SustainEndNode: readout = "SUS " + juce::String(static_cast<int>(std::round(sustain01_ * 100.0f))) + "%  REL " + formatTimeMs(releaseSec_); break;
            case DragTarget::ReleaseNode:    readout = "REL " + formatTimeMs(releaseSec_); break;
            case DragTarget::TensionSlope:   readout = "CURVE " + juce::String(tension_, 2); break;
            default: break;
        }
        auto pill = juce::Rectangle<float>(drawArea.getRight() - 134.0f, drawArea.getY() - 2.0f, 134.0f, 15.0f);
        g.setColour(Colors::bgChassis.withAlpha(0.88f));
        g.fillRoundedRectangle(pill, 3.0f);
        g.setColour(accentColour_.withAlpha(0.60f));
        g.drawRoundedRectangle(pill, 3.0f, 0.8f);
        g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
        g.setColour(Colors::textPrimary);
        g.drawText(readout, pill.toNearestInt(), juce::Justification::centred, false);
    }

    // Animated Playhead Ball + subtle vertical tracer along exact curve geometry
    if (playheadState_ != EnvelopeState::Idle && playheadVal_ > 0.001f) {
        float px = geo.x0;
        switch (playheadState_) {
            case EnvelopeState::Attack:
                px = geo.x0 + std::clamp(playheadStageProgress_, 0.0f, 1.0f) * geo.atkW;
                break;
            case EnvelopeState::Hold:
                px = geo.xAtk + std::clamp(playheadStageProgress_, 0.0f, 1.0f) * geo.holdW;
                break;
            case EnvelopeState::Decay:
                px = geo.xHold + std::clamp(playheadStageProgress_, 0.0f, 1.0f) * geo.decW;
                break;
            case EnvelopeState::Sustain:
                px = geo.xDec + 0.5f * (geo.xSusEnd - geo.xDec);
                break;
            case EnvelopeState::Release:
                px = geo.xSusEnd + std::clamp(playheadStageProgress_, 0.0f, 1.0f) * geo.relW;
                break;
            default:
                break;
        }

        float py = drawArea.getBottom() - std::clamp(playheadVal_, 0.0f, 1.0f) * geo.h;

        g.setColour(Colors::neonYellow.withAlpha(0.28f));
        g.drawLine(px, drawArea.getBottom(), px, py, 1.2f);
        g.setColour(Colors::neonYellow.withAlpha(0.42f));
        g.fillEllipse(px - 7.0f, py - 7.0f, 14.0f, 14.0f);
        g.setColour(Colors::neonYellow);
        g.fillEllipse(px - 3.3f, py - 3.3f, 6.6f, 6.6f);
    }
}

} // namespace vexel
