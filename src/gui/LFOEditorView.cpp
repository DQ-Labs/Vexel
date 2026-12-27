#include "LFOEditorView.h"
#include <algorithm>
#include <cmath>

namespace vexel {

LFOEditorView::LFOEditorView() {
    nodes_ = {
        { 0.0f, 0.0f, 0.0f },
        { 0.5f, 1.0f, 0.0f },
        { 1.0f, 0.0f, 0.0f }
    };

    auto setupBtn = [this](juce::TextButton& btn, std::function<void()> onClick) {
        btn.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
        btn.setColour(juce::TextButton::textColourOffId, Colors::textSecondary);
        btn.onClick = [this, onClick]() {
            onClick();
            if (onNodesChanged) onNodesChanged(nodes_);
            if (onEditGestureEnded) onEditGestureEnded();
            repaint();
        };
        addAndMakeVisible(btn);
    };

    setupBtn(sineBtn_, [this]() {
        nodes_.clear();
        for (int i = 0; i <= 8; ++i) {
            float x = static_cast<float>(i) / 8.0f;
            float y = 0.5f + 0.5f * std::sin(x * juce::MathConstants<float>::twoPi - juce::MathConstants<float>::halfPi);
            nodes_.push_back({ x, y, 0.0f });
        }
    });

    setupBtn(triBtn_, [this]() {
        nodes_ = { { 0.0f, 0.0f, 0.0f }, { 0.5f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } };
    });

    setupBtn(sawBtn_, [this]() {
        nodes_ = { { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } };
    });

    setupBtn(rampBtn_, [this]() {
        nodes_ = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } };
    });

    setupBtn(sqrBtn_, [this]() {
        nodes_ = { { 0.0f, 1.0f, 0.0f }, { 0.499f, 1.0f, 0.0f }, { 0.5f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } };
    });

    setupBtn(shBtn_, [this]() {
        nodes_.clear();
        const float levels[8] = { 0.85f, 0.20f, 0.65f, 0.10f, 0.95f, 0.40f, 0.75f, 0.30f };
        for (int i = 0; i < 8; ++i) {
            float x0 = static_cast<float>(i) / 8.0f;
            float x1 = std::min(1.0f, (static_cast<float>(i + 1) / 8.0f) - 0.001f);
            nodes_.push_back({ x0, levels[i], 0.0f });
            nodes_.push_back({ x1, levels[i], 0.0f });
        }
    });

    setupBtn(expBtn_, [this]() {
        nodes_ = { { 0.0f, 1.0f, -0.75f }, { 1.0f, 0.0f, 0.0f } };
    });
}

void LFOEditorView::setNodes(const std::vector<LFONode>& nodes) {
    if (nodes.size() >= 2) {
        nodes_ = nodes;
        repaint();
    }
}

void LFOEditorView::setPhase(float phase01) {
    if (std::abs(phase_ - phase01) > 0.004f) {
        phase_ = phase01;
        repaint();
    }
}

juce::Rectangle<float> LFOEditorView::getPlotArea() const noexcept {
    // Reserve dedicated 22 px top toolbar so preset buttons never overlap curve peaks or nodes
    return getLocalBounds().toFloat().withTrimmedTop(22.0f).reduced(10.0f, 8.0f).withTrimmedBottom(10.0f);
}

float LFOEditorView::evaluateCurveAt(float p) const noexcept {
    if (nodes_.empty()) return 0.0f;
    if (nodes_.size() == 1) return nodes_[0].y;
    float clamped = std::clamp(p, 0.0f, 1.0f);
    size_t idx = 0;
    while (idx + 1 < nodes_.size() && nodes_[idx + 1].x < clamped) {
        ++idx;
    }
    if (idx + 1 >= nodes_.size()) return nodes_.back().y;
    const auto& n0 = nodes_[idx];
    const auto& n1 = nodes_[idx + 1];
    float segW = n1.x - n0.x;
    if (segW <= 1e-5f) return n1.y;
    float t = std::clamp((clamped - n0.x) / segW, 0.0f, 1.0f);
    float shapedT = LFOEngine::evaluateTension(t, n0.tension);
    return n0.y + (n1.y - n0.y) * shapedT;
}

void LFOEditorView::resized() {
    auto r = getLocalBounds();
    int btnW = 30;
    int btnH = 15;
    int spacing = 3;
    int x = r.getRight() - (btnW * 7 + spacing * 6 + 6);
    int y = r.getY() + 3;

    sineBtn_.setBounds(x, y, btnW, btnH); x += btnW + spacing;
    triBtn_.setBounds(x, y, btnW, btnH);  x += btnW + spacing;
    sawBtn_.setBounds(x, y, btnW, btnH);  x += btnW + spacing;
    rampBtn_.setBounds(x, y, btnW, btnH); x += btnW + spacing;
    sqrBtn_.setBounds(x, y, btnW, btnH);  x += btnW + spacing;
    shBtn_.setBounds(x, y, btnW, btnH);   x += btnW + spacing;
    expBtn_.setBounds(x, y, btnW, btnH);
}

void LFOEditorView::mouseDown(const juce::MouseEvent& e) {
    auto r = getPlotArea();
    if (e.position.y < r.getY() - 8.0f) return;

    float w = r.getWidth();
    float h = r.getHeight();

    draggingNodeIdx_ = -1;
    draggingTensionSegIdx_ = -1;
    constexpr float clickRadius = 11.0f;

    // 1. Control nodes first
    for (size_t i = 0; i < nodes_.size(); ++i) {
        float nx = r.getX() + nodes_[i].x * w;
        float ny = r.getBottom() - nodes_[i].y * h;
        if (e.position.getDistanceFrom({ nx, ny }) <= clickRadius) {
            if (e.mods.isRightButtonDown() && i > 0 && i < nodes_.size() - 1) {
                nodes_.erase(nodes_.begin() + static_cast<ptrdiff_t>(i));
                if (onNodesChanged) onNodesChanged(nodes_);
                if (onEditGestureEnded) onEditGestureEnded();
                repaint();
                return;
            }
            draggingNodeIdx_ = static_cast<int>(i);
            repaint();
            return;
        }
    }

    // 2. Segment tension midpoint rings or Alt+drag anywhere on a segment
    for (size_t i = 0; i + 1 < nodes_.size(); ++i) {
        const auto& n0 = nodes_[i];
        const auto& n1 = nodes_[i + 1];
        if (n1.x - n0.x < 0.025f) continue;

        float midX = r.getX() + 0.5f * (n0.x + n1.x) * w;
        float midVal = n0.y + (n1.y - n0.y) * LFOEngine::evaluateTension(0.5f, n0.tension);
        float midY = r.getBottom() - midVal * h;

        if (e.position.getDistanceFrom({ midX, midY }) <= clickRadius ||
            (e.mods.isAltDown() && e.position.x >= r.getX() + n0.x * w && e.position.x <= r.getX() + n1.x * w)) {
            if (e.mods.isRightButtonDown()) {
                nodes_[i].tension = 0.0f;
                if (onNodesChanged) onNodesChanged(nodes_);
                if (onEditGestureEnded) onEditGestureEnded();
                repaint();
                return;
            }
            draggingTensionSegIdx_ = static_cast<int>(i);
            dragStartTension_ = nodes_[i].tension;
            repaint();
            return;
        }
    }
}

void LFOEditorView::mouseDoubleClick(const juce::MouseEvent& e) {
    auto r = getPlotArea();
    if (!r.expanded(4.0f, 6.0f).contains(e.position)) return;

    float normX = std::clamp((e.position.x - r.getX()) / std::max(1.0f, r.getWidth()), 0.02f, 0.98f);
    float normY = std::clamp(1.0f - (e.position.y - r.getY()) / std::max(1.0f, r.getHeight()), 0.0f, 1.0f);

    if (nodes_.size() >= LFOEngine::kMaxNodes) return;

    LFONode newNode{ normX, normY, 0.0f };
    auto it = std::upper_bound(nodes_.begin(), nodes_.end(), newNode, [](const LFONode& a, const LFONode& b) {
        return a.x < b.x;
    });
    nodes_.insert(it, newNode);

    if (onNodesChanged) onNodesChanged(nodes_);
    if (onEditGestureEnded) onEditGestureEnded();
    repaint();
}

void LFOEditorView::mouseDrag(const juce::MouseEvent& e) {
    auto r = getPlotArea();

    if (draggingTensionSegIdx_ >= 0 && draggingTensionSegIdx_ + 1 < static_cast<int>(nodes_.size())) {
        const auto& n0 = nodes_[static_cast<size_t>(draggingTensionSegIdx_)];
        const auto& n1 = nodes_[static_cast<size_t>(draggingTensionSegIdx_ + 1)];
        float dir = (n1.y >= n0.y) ? -1.0f : 1.0f;
        float dy = static_cast<float>(e.getDistanceFromDragStartY()) / std::max(1.0f, r.getHeight());
        nodes_[static_cast<size_t>(draggingTensionSegIdx_)].tension =
            std::clamp(dragStartTension_ + dy * dir * 2.2f, -0.95f, 0.95f);
        if (onNodesChanged) onNodesChanged(nodes_);
        repaint();
        return;
    }

    if (draggingNodeIdx_ < 0 || draggingNodeIdx_ >= static_cast<int>(nodes_.size())) return;

    float normX = std::clamp((e.position.x - r.getX()) / std::max(1.0f, r.getWidth()), 0.0f, 1.0f);
    float normY = std::clamp(1.0f - (e.position.y - r.getY()) / std::max(1.0f, r.getHeight()), 0.0f, 1.0f);

    if (draggingNodeIdx_ == 0) normX = 0.0f;
    else if (draggingNodeIdx_ == static_cast<int>(nodes_.size() - 1)) normX = 1.0f;
    else {
        float prevX = nodes_[static_cast<size_t>(draggingNodeIdx_ - 1)].x + 0.008f;
        float nextX = nodes_[static_cast<size_t>(draggingNodeIdx_ + 1)].x - 0.008f;
        normX = std::clamp(normX, prevX, nextX);
    }

    nodes_[static_cast<size_t>(draggingNodeIdx_)].x = normX;
    nodes_[static_cast<size_t>(draggingNodeIdx_)].y = normY;

    if (onNodesChanged) onNodesChanged(nodes_);
    if (onEditGestureEnded) onEditGestureEnded();
    repaint();
}

void LFOEditorView::mouseUp(const juce::MouseEvent&) {
    if (draggingNodeIdx_ != -1 || draggingTensionSegIdx_ != -1) {
        draggingNodeIdx_ = -1;
        draggingTensionSegIdx_ = -1;
        if (onEditGestureEnded) onEditGestureEnded();
        repaint();
    }
}

void LFOEditorView::mouseMove(const juce::MouseEvent& e) {
    auto r = getPlotArea();
    float w = r.getWidth();
    float h = r.getHeight();
    int nextNode = -1;
    int nextSeg = -1;

    if (e.position.y >= r.getY() - 8.0f) {
        for (size_t i = 0; i < nodes_.size(); ++i) {
            float nx = r.getX() + nodes_[i].x * w;
            float ny = r.getBottom() - nodes_[i].y * h;
            if (e.position.getDistanceFrom({ nx, ny }) <= 11.0f) {
                nextNode = static_cast<int>(i);
                break;
            }
        }
        if (nextNode < 0) {
            for (size_t i = 0; i + 1 < nodes_.size(); ++i) {
                const auto& n0 = nodes_[i];
                const auto& n1 = nodes_[i + 1];
                if (n1.x - n0.x < 0.025f) continue;
                float midX = r.getX() + 0.5f * (n0.x + n1.x) * w;
                float midVal = n0.y + (n1.y - n0.y) * LFOEngine::evaluateTension(0.5f, n0.tension);
                float midY = r.getBottom() - midVal * h;
                if (e.position.getDistanceFrom({ midX, midY }) <= 11.0f) {
                    nextSeg = static_cast<int>(i);
                    break;
                }
            }
        }
    }

    if (nextNode >= 0)     setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    else if (nextSeg >= 0) setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    else                   setMouseCursor(juce::MouseCursor::NormalCursor);

    if (nextNode != hoverNodeIdx_ || nextSeg != hoverTensionSegIdx_) {
        hoverNodeIdx_ = nextNode;
        hoverTensionSegIdx_ = nextSeg;
        repaint();
    }
}

void LFOEditorView::mouseExit(const juce::MouseEvent&) {
    if (hoverNodeIdx_ != -1 || hoverTensionSegIdx_ != -1) {
        hoverNodeIdx_ = -1;
        hoverTensionSegIdx_ = -1;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void LFOEditorView::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();

    // Recessed dark chassis matching Wavetable3DView / FilterCurveView / EnvelopeEditorView
    g.setGradientFill(juce::ColourGradient(
        Colors::bgChassis.brighter(0.03f), r.getCentreX(), r.getY(),
        Colors::bgChassis.darker(0.25f), r.getCentreX(), r.getBottom(),
        false
    ));
    g.fillRoundedRectangle(r, 4.0f);

    // Dedicated top toolbar bar
    auto toolbar = r.withHeight(21.0f);
    g.setColour(Colors::panelBg.withAlpha(0.75f));
    g.fillRoundedRectangle(toolbar.reduced(0.5f), 3.5f);
    g.setColour(Colors::panelBorder.withAlpha(0.75f));
    g.drawHorizontalLine(static_cast<int>(toolbar.getBottom()), r.getX() + 1.0f, r.getRight() - 1.0f);

    g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
    g.setColour(Colors::textSecondary.withAlpha(0.58f));
    g.drawText("DBL-CLICK ADD  |  R-CLICK DEL  |  DRAG RING CURVE",
               static_cast<int>(r.getX()) + 8, static_cast<int>(r.getY()) + 3, 280, 15, juce::Justification::centredLeft, false);

    g.setColour(Colors::panelBorder);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);

    auto drawArea = getPlotArea();
    float w = drawArea.getWidth();
    float h = drawArea.getHeight();

    // Beat grid (16th subdivisions subtle, quarter beats stronger)
    for (int div = 1; div < 16; ++div) {
        float x = drawArea.getX() + (static_cast<float>(div) / 16.0f) * w;
        bool isQuarter = (div % 4 == 0);
        bool isEighth = (div % 2 == 0);
        g.setColour(Colors::panelBorder.withAlpha(isQuarter ? 0.42f : (isEighth ? 0.24f : 0.13f)));
        g.drawVerticalLine(static_cast<int>(x), drawArea.getY(), drawArea.getBottom());
    }
    // Horizontal level grid (0%, 25%, 50%, 75%, 100%)
    for (int i = 0; i <= 4; ++i) {
        float gy = drawArea.getBottom() - (static_cast<float>(i) * 0.25f) * h;
        g.setColour(Colors::panelBorder.withAlpha(i == 2 ? 0.44f : 0.20f));
        g.drawHorizontalLine(static_cast<int>(gy), drawArea.getX(), drawArea.getRight());
    }

    // Beat footer labels
    g.setFont(juce::FontOptions(8.5f, juce::Font::plain));
    g.setColour(Colors::textSecondary.withAlpha(0.48f));
    int lblY = static_cast<int>(drawArea.getBottom()) + 1;
    const char* beatLbls[3] = { "1/4", "1/2", "3/4" };
    for (int q = 1; q <= 3; ++q) {
        float gx = drawArea.getX() + (static_cast<float>(q) * 0.25f) * w;
        g.drawText(beatLbls[q - 1], static_cast<int>(gx) - 14, lblY, 28, 10, juce::Justification::centred, false);
    }

    if (nodes_.size() < 2) return;

    // Exact segment-by-segment path construction (razor-sharp SQR / S&H / TRI / SAW vertices + smooth curved segments)
    juce::Path wavePath;
    juce::Path fillPath;

    float startX = drawArea.getX() + nodes_[0].x * w;
    float startY = drawArea.getBottom() - nodes_[0].y * h;
    wavePath.startNewSubPath(startX, startY);
    fillPath.startNewSubPath(startX, drawArea.getBottom());
    fillPath.lineTo(startX, startY);

    for (size_t i = 0; i + 1 < nodes_.size(); ++i) {
        const auto& n0 = nodes_[i];
        const auto& n1 = nodes_[i + 1];
        float segW = n1.x - n0.x;

        if (segW < 0.002f || std::abs(n0.tension) < 0.002f) {
            float ex = drawArea.getX() + n1.x * w;
            float ey = drawArea.getBottom() - n1.y * h;
            wavePath.lineTo(ex, ey);
            fillPath.lineTo(ex, ey);
        } else {
            constexpr int kSegSteps = 24;
            for (int s = 1; s <= kSegSteps; ++s) {
                float t = static_cast<float>(s) / static_cast<float>(kSegSteps);
                float shapedT = LFOEngine::evaluateTension(t, n0.tension);
                float px = drawArea.getX() + (n0.x + t * segW) * w;
                float py = drawArea.getBottom() - (n0.y + (n1.y - n0.y) * shapedT) * h;
                wavePath.lineTo(px, py);
                fillPath.lineTo(px, py);
            }
        }
    }
    fillPath.lineTo(drawArea.getX() + nodes_.back().x * w, drawArea.getBottom());
    fillPath.closeSubPath();

    // Rich vertical gradient fill under LFO curve
    juce::ColourGradient grad(
        accentColour_.withAlpha(0.26f), drawArea.getCentreX(), drawArea.getY(),
        accentColour_.withAlpha(0.02f), drawArea.getCentreX(), drawArea.getBottom(),
        false
    );
    g.setGradientFill(grad);
    g.fillPath(fillPath);

    // Glowing main curve
    g.setColour(accentColour_.withAlpha(0.30f));
    g.strokePath(wavePath, juce::PathStrokeType(4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(accentColour_.interpolatedWith(juce::Colours::white, 0.25f));
    g.strokePath(wavePath, juce::PathStrokeType(1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Segment tension midpoint hollow rings
    for (size_t i = 0; i + 1 < nodes_.size(); ++i) {
        const auto& n0 = nodes_[i];
        const auto& n1 = nodes_[i + 1];
        if (n1.x - n0.x < 0.035f) continue;

        float mx = drawArea.getX() + 0.5f * (n0.x + n1.x) * w;
        float myVal = n0.y + (n1.y - n0.y) * LFOEngine::evaluateTension(0.5f, n0.tension);
        float my = drawArea.getBottom() - myVal * h;

        bool hot = (draggingTensionSegIdx_ == static_cast<int>(i) || hoverTensionSegIdx_ == static_cast<int>(i));
        float rad = hot ? 4.2f : 3.2f;
        g.setColour(Colors::bgChassis.withAlpha(0.85f));
        g.fillEllipse(mx - rad, my - rad, rad * 2.0f, rad * 2.0f);
        g.setColour(Colors::neonYellow.withAlpha(hot ? 1.0f : 0.65f));
        g.drawEllipse(mx - rad, my - rad, rad * 2.0f, rad * 2.0f, hot ? 1.8f : 1.3f);
    }

    // Control nodes
    for (size_t i = 0; i < nodes_.size(); ++i) {
        float nx = drawArea.getX() + nodes_[i].x * w;
        float ny = drawArea.getBottom() - nodes_[i].y * h;
        bool hot = (draggingNodeIdx_ == static_cast<int>(i) || hoverNodeIdx_ == static_cast<int>(i));
        float haloR = hot ? 7.2f : 5.0f;
        float coreR = hot ? 3.2f : 2.5f;

        g.setColour(accentColour_.withAlpha(hot ? 0.60f : 0.36f));
        g.fillEllipse(nx - haloR, ny - haloR, haloR * 2.0f, haloR * 2.0f);
        g.setColour(juce::Colours::white);
        g.fillEllipse(nx - coreR, ny - coreR, coreR * 2.0f, coreR * 2.0f);
    }

    // Live animated playhead scanner + glowing dot riding directly ON the waveform
    float cursorX = drawArea.getX() + std::clamp(phase_, 0.0f, 1.0f) * w;
    float curveY = drawArea.getBottom() - evaluateCurveAt(phase_) * h;

    g.setColour(Colors::neonYellow.withAlpha(0.28f));
    g.drawLine(cursorX, drawArea.getY(), cursorX, drawArea.getBottom(), 1.2f);
    g.setColour(Colors::neonYellow.withAlpha(0.42f));
    g.fillEllipse(cursorX - 6.5f, curveY - 6.5f, 13.0f, 13.0f);
    g.setColour(Colors::neonYellow);
    g.fillEllipse(cursorX - 3.0f, curveY - 3.0f, 6.0f, 6.0f);
}

} // namespace vexel
