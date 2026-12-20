#include "Wavetable3DView.h"
#include <cmath>
#include <algorithm>

namespace vexel {

Wavetable3DView::Wavetable3DView(const WavetableBank& bank)
    : bank_(bank) {
    loadBtn_.setButtonText("LOAD");
    loadBtn_.setTooltip("Import a single-cycle or multi-frame .wav wavetable (or drag-and-drop onto display)");
    loadBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
    loadBtn_.setColour(juce::TextButton::textColourOffId, Colors::textSecondary);
    loadBtn_.onClick = [this]() {
        fileChooser_ = std::make_unique<juce::FileChooser>("Import Wavetable (.wav)", juce::File{}, "*.wav");
        auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        juce::Component::SafePointer<Wavetable3DView> safeThis(this);
        fileChooser_->launchAsync(flags, [safeThis](const juce::FileChooser& chooser) {
            if (safeThis == nullptr) return;
            auto f = chooser.getResult();
            if (f.existsAsFile() && safeThis->onWavFileDropped) {
                safeThis->onWavFileDropped(f);
                safeThis->repaint();
            }
        });
    };
    addAndMakeVisible(loadBtn_);

    viewToggleBtn_.setButtonText("3D");
    viewToggleBtn_.setTooltip("Toggle 3D wavetable stack / 2D waveform scope (Shift+drag or right-drag tilts 3D view)");
    viewToggleBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
    viewToggleBtn_.setColour(juce::TextButton::textColourOffId, Colors::textSecondary);
    viewToggleBtn_.onClick = [this]() {
        is3D_ = !is3D_;
        viewToggleBtn_.setButtonText(is3D_ ? "3D" : "2D");
        if (onView3DChanged) onView3DChanged(is3D_);
        repaint();
    };
    addAndMakeVisible(viewToggleBtn_);
}

void Wavetable3DView::setTableIndex(int tableIdx) {
    if (tableIndex_ != tableIdx) {
        tableIndex_ = tableIdx;
        repaint();
    }
}

void Wavetable3DView::setPosition(float pos01) {
    float clamped = std::clamp(pos01, 0.0f, 1.0f);
    if (std::abs(position_ - clamped) > 0.001f) {
        position_ = clamped;
        repaint();
    }
}

void Wavetable3DView::setModulatedPosition(float modPos01) {
    float clamped = std::clamp(modPos01, 0.0f, 1.0f);
    if (std::abs(modPosition_ - clamped) > 0.001f) {
        modPosition_ = clamped;
        repaint();
    }
}

void Wavetable3DView::setWarp(WarpMode mode, float amount01) {
    float clamped = std::clamp(amount01, 0.0f, 1.0f);
    if (warpMode_ != mode || std::abs(warpAmount_ - clamped) > 0.004f) {
        warpMode_ = mode;
        warpAmount_ = clamped;
        repaint();
    }
}

void Wavetable3DView::setEnabledState(bool enabled) {
    if (enabledState_ != enabled) {
        enabledState_ = enabled;
        repaint();
    }
}

void Wavetable3DView::resized() {
    auto r = getLocalBounds();
    viewToggleBtn_.setBounds(r.getRight() - 32, r.getY() + 3, 28, 15);
    loadBtn_.setBounds(r.getRight() - 70, r.getY() + 3, 35, 15);
}

bool Wavetable3DView::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (f.endsWithIgnoreCase(".wav")) return true;
    }
    return false;
}

void Wavetable3DView::fileDragEnter(const juce::StringArray&, int, int) {
    isFileDragOver_ = true;
    repaint();
}

void Wavetable3DView::fileDragExit(const juce::StringArray&) {
    isFileDragOver_ = false;
    repaint();
}

void Wavetable3DView::filesDropped(const juce::StringArray& files, int, int) {
    isFileDragOver_ = false;
    for (const auto& path : files) {
        if (path.endsWithIgnoreCase(".wav")) {
            juce::File f(path);
            if (f.existsAsFile() && onWavFileDropped) {
                onWavFileDropped(f);
            }
            break;
        }
    }
    repaint();
}

void Wavetable3DView::mouseDown(const juce::MouseEvent& e) {
    dragStartPos_ = position_;
    dragStartTilt_ = pitchTilt_;
    if (!e.mods.isRightButtonDown() && !e.mods.isShiftDown()) {
        if (onGestureStarted) onGestureStarted();
    }
    mouseDrag(e);
}

void Wavetable3DView::mouseDrag(const juce::MouseEvent& e) {
    auto r = getLocalBounds().toFloat();
    if (e.mods.isRightButtonDown() || e.mods.isShiftDown()) {
        float dy = static_cast<float>(e.getDistanceFromDragStartY()) / std::max(1.0f, r.getHeight());
        pitchTilt_ = std::clamp(dragStartTilt_ - dy, 0.20f, 0.85f);
        repaint();
        return;
    }

    float dx = (e.position.x - r.getX()) / std::max(1.0f, r.getWidth());
    float dy = -static_cast<float>(e.getDistanceFromDragStartY()) / std::max(1.0f, r.getHeight());
    float pos = (std::abs(e.getDistanceFromDragStartY()) > std::abs(e.getDistanceFromDragStartX()))
        ? std::clamp(dragStartPos_ + dy, 0.0f, 1.0f)
        : std::clamp(dx, 0.0f, 1.0f);
    position_ = pos;

    if (onPositionChanged) {
        onPositionChanged(position_);
    }
    repaint();
}

void Wavetable3DView::mouseUp(const juce::MouseEvent& e) {
    if (!e.mods.isRightButtonDown() && !e.mods.isShiftDown()) {
        if (onGestureEnded) onGestureEnded();
    }
}

float Wavetable3DView::sampleFrameWarped(
    const float* raw0, const float* raw1, float fFrac, int tableSize, float phase01, bool applyWarpEffect
) const noexcept {
    float p = phase01;
    float ampScale = 1.0f;

    if (applyWarpEffect && warpMode_ != WarpMode::Off) {
        switch (warpMode_) {
            case WarpMode::Bend: {
                float k = (warpAmount_ - 0.5f) * 2.0f;
                p = std::clamp(p + (0.145f * k) * std::sin(p * juce::MathConstants<float>::twoPi), 0.0f, 0.999999f);
                break;
            }
            case WarpMode::Sync: {
                // Visual preview capped to 6x cycles for readability while preserving Hann-windowed silhouette
                float mult = 1.0f + warpAmount_ * 5.0f;
                float sp = p * mult;
                float winStrength = std::clamp((mult - 1.0f) * 2.5f, 0.0f, 1.0f);
                if (winStrength > 1e-4f) {
                    float hann = 0.5f * (1.0f - std::cos(p * juce::MathConstants<float>::twoPi));
                    ampScale = (1.0f - winStrength) + winStrength * hann;
                }
                p = sp - std::floor(sp);
                break;
            }
            case WarpMode::PWM: {
                float split = 0.05f + 0.90f * warpAmount_;
                if (p < split) p = 0.5f * (p / split);
                else           p = 0.5f + 0.5f * ((p - split) / (1.0f - split));
                break;
            }
            case WarpMode::FM: {
                // Sinusoidal carrier preview showing phase modulation depth
                float fmMod = std::sin(p * juce::MathConstants<float>::twoPi);
                p = p + (warpAmount_ * 0.65f) * fmMod;
                p = p - std::floor(p);
                break;
            }
            default:
                break;
        }
    }

    float exactIdx = std::clamp(p, 0.0f, 0.999999f) * static_cast<float>(tableSize - 1);
    int i0 = static_cast<int>(exactIdx);
    int i1 = std::min(i0 + 1, tableSize - 1);
    float sFrac = exactIdx - static_cast<float>(i0);

    float s0 = raw0[i0] * (1.0f - sFrac) + raw0[i1] * sFrac;
    float s1 = (raw1 != nullptr && raw1 != raw0)
        ? (raw1[i0] * (1.0f - sFrac) + raw1[i1] * sFrac)
        : s0;
    float sample = s0 * (1.0f - fFrac) + s1 * fFrac;
    return std::clamp(sample * ampScale, -1.0f, 1.0f);
}

void Wavetable3DView::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();

    // Recessed dark scope chassis with subtle vertical sheen
    juce::Colour bgTop = Colors::bgChassis.brighter(0.03f);
    juce::Colour bgBot = Colors::bgChassis.darker(0.25f);
    g.setGradientFill(juce::ColourGradient(bgTop, r.getCentreX(), r.getY(), bgBot, r.getCentreX(), r.getBottom(), false));
    g.fillRoundedRectangle(r, 4.0f);

    g.setColour(isFileDragOver_ ? accentColour_ : Colors::panelBorder);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, isFileDragOver_ ? 2.0f : 1.0f);

    const float alphaMul = enabledState_ ? 1.0f : 0.30f;

    // Reserve clean 20px top HUD bar so waveform peaks never collide with LOAD / 3D buttons
    auto plotArea = r.reduced(5.0f, 4.0f).withTrimmedTop(17.0f);

    {
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(plotArea.toNearestInt());
        if (is3D_) {
            render3D(g, plotArea, alphaMul);
        } else {
            render2D(g, plotArea, alphaMul);
        }
    }

    // Top-left compact telemetry HUD: frame number (+ custom name or OFF badge)
    int totalFrames = std::max(1, bank_.getNumFrames());
    int displayFrame = std::clamp(static_cast<int>(std::round(position_ * static_cast<float>(totalFrames - 1))) + 1, 1, totalFrames);
    juce::String hudText;
    if (!enabledState_) {
        hudText = "OFF";
    } else if (tableIndex_ >= kNumFactoryTables) {
        hudText = juce::String(bank_.getCustomWavetableName(tableIndex_ - kNumFactoryTables)) + "  F" + juce::String(displayFrame).paddedLeft('0', 2);
    } else {
        hudText = "POS " + juce::String(displayFrame).paddedLeft('0', 2) + "/" + juce::String(totalFrames);
        if (warpMode_ != WarpMode::Off && warpAmount_ > 0.005f) {
            static const char* kWarpTags[] = { "", "BEND", "SYNC", "FM", "PWM" };
            int wIdx = std::clamp(static_cast<int>(warpMode_), 0, 4);
            hudText += "  " + juce::String(kWarpTags[wIdx]);
        }
    }
    g.setColour(enabledState_ ? Colors::textSecondary.withAlpha(0.75f) : Colors::textSecondary.withAlpha(0.45f));
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(hudText, static_cast<int>(r.getX()) + 7, static_cast<int>(r.getY()) + 3, static_cast<int>(r.getWidth()) - 82, 15, juce::Justification::centredLeft, true);

    if (isFileDragOver_) {
        g.setColour(accentColour_.withAlpha(0.18f));
        g.fillRoundedRectangle(r.reduced(2.0f), 4.0f);
        g.setColour(Colors::textPrimary);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText("DROP .WAV TO IMPORT WAVETABLE", r.toNearestInt(), juce::Justification::centred);
    }
}

void Wavetable3DView::render3D(juce::Graphics& g, juce::Rectangle<float> area, float alphaMul) {
    int totalFrames = bank_.getNumFrames();
    int tableSize = bank_.getTableSize();
    if (totalFrames <= 0 || tableSize <= 0) return;

    std::shared_ptr<const WavetableData> customSnap;
    if (tableIndex_ >= kNumFactoryTables) {
        customSnap = bank_.getCustomTableSnapshot(tableIndex_ - kNumFactoryTables);
    }
    auto getSafeFrame = [&](int frameIdx) noexcept -> const float* {
        if (customSnap != nullptr) {
            if (frameIdx >= 0 && !customSnap->frames.empty() && frameIdx < static_cast<int>(customSnap->frames[0].size())) {
                return customSnap->frames[0][static_cast<size_t>(frameIdx)].data();
            }
            return nullptr;
        }
        int safeTable = (tableIndex_ >= kNumFactoryTables) ? 0 : tableIndex_;
        return bank_.getRawFrame(safeTable, frameIdx);
    };

    // Centered true-perspective stage: narrower in back (z=0), wider in front (z=1)
    const float w = area.getWidth();
    const float h = area.getHeight();
    const float cx = area.getCentreX();
    const float ampScale = h * 0.21f;

    const float minBaseY = area.getY() + ampScale + 3.0f;
    const float maxBaseY = area.getBottom() - ampScale - 4.0f;
    const float midY = 0.5f * (minBaseY + maxBaseY);
    const float tiltNorm = std::clamp((pitchTilt_ - 0.20f) / 0.65f, 0.0f, 1.0f);
    const float depthSpanY = std::max(8.0f, (maxBaseY - minBaseY) * (0.28f + 0.72f * tiltNorm));

    struct SliceGeom {
        float x0, width, originY;
    };
    auto geomAtZ = [&](float z) noexcept -> SliceGeom {
        float frameW = w * (0.72f + 0.24f * z); // True perspective: grows closer to viewer
        float originY = midY + (z - 0.5f) * depthSpanY;
        return { cx - 0.5f * frameW, frameW, originY };
    };

    // Subtle 3D perspective stage rails (grounds the wavetable stack in space)
    {
        auto backG = geomAtZ(0.0f);
        auto frontG = geomAtZ(1.0f);
        g.setColour(Colors::panelBorder.withAlpha(0.45f * alphaMul));
        g.drawLine(backG.x0, backG.originY, frontG.x0, frontG.originY, 1.0f);
        g.drawLine(backG.x0 + backG.width, backG.originY, frontG.x0 + frontG.width, frontG.originY, 1.0f);
        g.setColour(Colors::panelBorder.withAlpha(0.22f * alphaMul));
        g.drawLine(cx, backG.originY, cx, frontG.originY, 1.0f);
        g.drawLine(backG.x0, backG.originY, backG.x0 + backG.width, backG.originY, 1.0f);
        g.drawLine(frontG.x0, frontG.originY, frontG.x0 + frontG.width, frontG.originY, 1.0f);
    }

    const float activeZ = std::clamp(position_, 0.0f, 1.0f);
    const float modZ = std::clamp(modPosition_, 0.0f, 1.0f);
    const float activeFrameExact = activeZ * static_cast<float>(totalFrames - 1);
    const float modFrameExact = modZ * static_cast<float>(totalFrames - 1);
    const bool showModGhost = std::abs(activeFrameExact - modFrameExact) > 0.35f;

    auto drawHighlightSlice = [&](float frameF, juce::Colour coreCol, juce::Colour glowCol, float strokeWidth, bool drawFill) {
        float z = std::clamp(frameF / static_cast<float>(std::max(1, totalFrames - 1)), 0.0f, 1.0f);
        auto sg = geomAtZ(z);

        int f0 = std::clamp(static_cast<int>(frameF), 0, totalFrames - 1);
        int f1 = std::min(f0 + 1, totalFrames - 1);
        float fFrac = frameF - static_cast<float>(f0);
        const float* raw0 = getSafeFrame(f0);
        const float* raw1 = getSafeFrame(f1);
        if (!raw0 || !raw1) return;

        juce::Path wavePath;
        juce::Path fillPath;
        constexpr int kPlotPoints = 128;
        for (int pt = 0; pt < kPlotPoints; ++pt) {
            float frac = static_cast<float>(pt) / static_cast<float>(kPlotPoints - 1);
            float s = sampleFrameWarped(raw0, raw1, fFrac, tableSize, frac, true);
            float px = sg.x0 + frac * sg.width;
            float py = sg.originY - s * ampScale;
            if (pt == 0) {
                wavePath.startNewSubPath(px, py);
                fillPath.startNewSubPath(sg.x0, sg.originY);
                fillPath.lineTo(px, py);
            } else {
                wavePath.lineTo(px, py);
                fillPath.lineTo(px, py);
            }
        }
        fillPath.lineTo(sg.x0 + sg.width, sg.originY);
        fillPath.closeSubPath();

        if (drawFill) {
            // Subtle accent veil between active waveform and its zero plane
            g.setColour(glowCol.withAlpha(0.16f * alphaMul));
            g.fillPath(fillPath);

            // Side-rail indicator ticks marking exact Z position
            g.setColour(coreCol.withAlpha(0.85f * alphaMul));
            g.fillEllipse(sg.x0 - 2.5f, sg.originY - 2.5f, 5.0f, 5.0f);
            g.fillEllipse(sg.x0 + sg.width - 2.5f, sg.originY - 2.5f, 5.0f, 5.0f);
        }

        // Subtle dark cutout halo behind the highlight trace so complex FM front slices never clutter it
        g.setColour(Colors::bgChassis.withAlpha(0.75f * alphaMul));
        g.strokePath(wavePath, juce::PathStrokeType(strokeWidth + 4.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(glowCol.withAlpha(0.36f * alphaMul));
        g.strokePath(wavePath, juce::PathStrokeType(strokeWidth + 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(coreCol.withAlpha(alphaMul));
        g.strokePath(wavePath, juce::PathStrokeType(strokeWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };

    // Painter's algorithm: draw 22 evenly spaced slices strictly back-to-front,
    // inserting the active slice & modulated ghost slice at their exact Z depths.
    constexpr int kRenderedSlices = 22;
    const float sliceStep = static_cast<float>(totalFrames - 1) / static_cast<float>(kRenderedSlices - 1);
    bool activeDrawn = false;
    bool modDrawn = !showModGhost;

    const juce::Colour activeCore = accentColour_.interpolatedWith(juce::Colours::white, 0.58f);
    const juce::Colour skirtBg = Colors::bgChassis.darker(0.15f);

    for (int step = 0; step < kRenderedSlices; ++step) {
        float z = static_cast<float>(step) / static_cast<float>(kRenderedSlices - 1);

        if (!modDrawn && modZ <= z) {
            drawHighlightSlice(modFrameExact, Colors::neonYellow, Colors::neonYellow, 1.7f, false);
            modDrawn = true;
        }
        if (!activeDrawn && activeZ <= z) {
            drawHighlightSlice(activeFrameExact, activeCore, accentColour_, 2.0f, true);
            activeDrawn = true;
        }

        // Skip drawing a background slice right on top of the active slice
        if (std::abs(z - activeZ) < 0.022f) continue;

        auto sg = geomAtZ(z);
        int f0 = std::clamp(static_cast<int>(std::round(static_cast<float>(step) * sliceStep)), 0, totalFrames - 1);
        const float* raw = getSafeFrame(f0);
        if (!raw) continue;

        juce::Path wavePath;
        juce::Path skirtPath;
        float skirtBottom = sg.originY + ampScale + 2.0f;

        constexpr int kPlotPoints = 96;
        for (int p = 0; p < kPlotPoints; ++p) {
            float frac = static_cast<float>(p) / static_cast<float>(kPlotPoints - 1);
            float s = sampleFrameWarped(raw, raw, 0.0f, tableSize, frac, false);
            float px = sg.x0 + frac * sg.width;
            float py = sg.originY - s * ampScale;

            if (p == 0) {
                wavePath.startNewSubPath(px, py);
                skirtPath.startNewSubPath(sg.x0, skirtBottom);
                skirtPath.lineTo(px, py);
            } else {
                wavePath.lineTo(px, py);
                skirtPath.lineTo(px, py);
            }
        }
        skirtPath.lineTo(sg.x0 + sg.width, skirtBottom);
        skirtPath.closeSubPath();

        // Slices behind activeZ occlude slices behind them cleanly; slices in front stay semi-transparent
        // so the active slice remains crisp while preserving real 3D depth perception
        bool inFrontOfActive = (z > activeZ);
        float fillAlpha = inFrontOfActive ? 0.14f : 0.78f;
        g.setColour(skirtBg.withAlpha(fillAlpha));
        g.fillPath(skirtPath);

        float distToActive = std::abs(z - activeZ);
        float proximityBoost = std::max(0.0f, 1.0f - distToActive * 3.5f) * 0.18f;
        float strokeAlpha = ((inFrontOfActive ? (0.14f + 0.14f * z) : (0.16f + 0.34f * z)) + proximityBoost) * alphaMul;
        g.setColour(accentColour_.withMultipliedBrightness(0.55f + 0.45f * z).withAlpha(std::min(0.80f, strokeAlpha)));
        g.strokePath(wavePath, juce::PathStrokeType(inFrontOfActive ? 0.85f : 0.95f));
    }

    if (!modDrawn) {
        drawHighlightSlice(modFrameExact, Colors::neonYellow, Colors::neonYellow, 1.7f, false);
    }
    if (!activeDrawn) {
        drawHighlightSlice(activeFrameExact, activeCore, accentColour_, 2.0f, true);
    }
}

void Wavetable3DView::render2D(juce::Graphics& g, juce::Rectangle<float> area, float alphaMul) {
    int totalFrames = bank_.getNumFrames();
    int tableSize = bank_.getTableSize();
    if (totalFrames <= 0 || tableSize <= 0) return;

    std::shared_ptr<const WavetableData> customSnap;
    if (tableIndex_ >= kNumFactoryTables) {
        customSnap = bank_.getCustomTableSnapshot(tableIndex_ - kNumFactoryTables);
    }
    auto getSafeFrame = [&](int frameIdx) noexcept -> const float* {
        if (customSnap != nullptr) {
            if (frameIdx >= 0 && !customSnap->frames.empty() && frameIdx < static_cast<int>(customSnap->frames[0].size())) {
                return customSnap->frames[0][static_cast<size_t>(frameIdx)].data();
            }
            return nullptr;
        }
        int safeTable = (tableIndex_ >= kNumFactoryTables) ? 0 : tableIndex_;
        return bank_.getRawFrame(safeTable, frameIdx);
    };

    float centerY = area.getCentreY();
    float ampScale = area.getHeight() * 0.42f;

    // Subtle oscilloscope reticle grid
    g.setColour(Colors::panelBorder.withAlpha(0.28f * alphaMul));
    for (int q = 1; q <= 3; ++q) {
        float gx = area.getX() + (static_cast<float>(q) * 0.25f) * area.getWidth();
        g.drawVerticalLine(static_cast<int>(gx), area.getY(), area.getBottom());
    }
    g.drawHorizontalLine(static_cast<int>(centerY - ampScale * 0.5f), area.getX(), area.getRight());
    g.drawHorizontalLine(static_cast<int>(centerY + ampScale * 0.5f), area.getX(), area.getRight());
    g.setColour(Colors::panelBorder.withAlpha(0.55f * alphaMul));
    g.drawHorizontalLine(static_cast<int>(centerY), area.getX(), area.getRight());

    auto buildWavePaths = [&](float frameF, juce::Path& wavePath, juce::Path& fillPath, bool withFill) {
        int f0 = std::clamp(static_cast<int>(frameF), 0, totalFrames - 1);
        int f1 = std::min(f0 + 1, totalFrames - 1);
        float fFrac = frameF - static_cast<float>(f0);
        const float* raw0 = getSafeFrame(f0);
        const float* raw1 = getSafeFrame(f1);
        if (!raw0 || !raw1) return false;

        constexpr int kPlotPoints = 256;
        for (int p = 0; p < kPlotPoints; ++p) {
            float frac = static_cast<float>(p) / static_cast<float>(kPlotPoints - 1);
            float s = sampleFrameWarped(raw0, raw1, fFrac, tableSize, frac, true);
            float px = area.getX() + frac * area.getWidth();
            float py = centerY - s * ampScale;

            if (p == 0) {
                wavePath.startNewSubPath(px, py);
                if (withFill) {
                    fillPath.startNewSubPath(area.getX(), centerY);
                    fillPath.lineTo(px, py);
                }
            } else {
                wavePath.lineTo(px, py);
                if (withFill) fillPath.lineTo(px, py);
            }
        }
        if (withFill) {
            fillPath.lineTo(area.getRight(), centerY);
            fillPath.closeSubPath();
        }
        return true;
    };

    // Modulated ghost curve when WT Pos is modulated
    float activeFrameF = position_ * static_cast<float>(totalFrames - 1);
    float modFrameF = modPosition_ * static_cast<float>(totalFrames - 1);
    if (std::abs(activeFrameF - modFrameF) > 0.35f) {
        juce::Path ghostWave, unusedFill;
        if (buildWavePaths(modFrameF, ghostWave, unusedFill, false)) {
            g.setColour(Colors::neonYellow.withAlpha(0.55f * alphaMul));
            g.strokePath(ghostWave, juce::PathStrokeType(1.4f));
        }
    }

    juce::Path wavePath, fillPath;
    if (!buildWavePaths(activeFrameF, wavePath, fillPath, true)) return;

    // Symmetrical bipolar vertical gradient (fills both positive and negative lobes cleanly!)
    juce::ColourGradient grad(
        accentColour_.withAlpha(0.32f * alphaMul), area.getCentreX(), area.getY(),
        accentColour_.withAlpha(0.32f * alphaMul), area.getCentreX(), area.getBottom(),
        false
    );
    grad.addColour(0.5, accentColour_.withAlpha(0.03f * alphaMul));
    g.setGradientFill(grad);
    g.fillPath(fillPath);

    // Soft outer glow + crisp glowing core
    g.setColour(accentColour_.withAlpha(0.28f * alphaMul));
    g.strokePath(wavePath, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(accentColour_.interpolatedWith(juce::Colours::white, 0.35f).withAlpha(alphaMul));
    g.strokePath(wavePath, juce::PathStrokeType(1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

} // namespace vexel
