#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <cmath>

namespace vexel {

enum class EnvelopeState {
    Idle = 0,
    Attack,
    Hold,
    Decay,
    Sustain,
    Release
};

class EnvelopeGenerator {
public:
    EnvelopeGenerator() = default;
    ~EnvelopeGenerator() = default;

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() {
        state_ = EnvelopeState::Idle;
        currentVal_ = 0.0f;
        stageProgress_ = 0.0f;
    }

    void setParameters(float attackSec, float holdSec, float decaySec, float sustain01, float releaseSec, float curveTension = 0.0f) {
        attackSec_ = std::max(0.001f, attackSec);
        holdSec_ = std::clamp(holdSec, 0.0f, 10.0f);
        decaySec_ = std::max(0.001f, decaySec);
        sustainLevel_ = std::clamp(sustain01, 0.0f, 1.0f);
        releaseSec_ = std::max(0.001f, releaseSec);
        float newTension = std::clamp(curveTension, -0.95f, 0.95f);
        if (std::abs(newTension - tension_) > 1e-4f) {
            tension_ = newTension;
            if (std::abs(tension_) >= 0.001f) {
                tensionK_ = tension_ * 4.0f;
                invExpPosKMinus1_ = 1.0f / (std::exp(tensionK_) - 1.0f);
                invExpNegKMinus1_ = 1.0f / (std::exp(-tensionK_) - 1.0f);
            } else {
                tensionK_ = 0.0f;
                invExpPosKMinus1_ = 0.0f;
                invExpNegKMinus1_ = 0.0f;
            }
        }
    }

    void setParameters(float attackSec, float decaySec, float sustain01, float releaseSec, float curveTension = 0.0f) {
        setParameters(attackSec, 0.0f, decaySec, sustain01, releaseSec, curveTension);
    }

    void noteOn() {
        state_ = EnvelopeState::Attack;
        stageProgress_ = 0.0f;
        startVal_ = currentVal_;
    }

    void noteOff() {
        if (state_ != EnvelopeState::Idle) {
            state_ = EnvelopeState::Release;
            stageProgress_ = 0.0f;
            startVal_ = currentVal_;
        }
    }

    bool isActive() const noexcept {
        return state_ != EnvelopeState::Idle;
    }

    float processSample() noexcept {
        if (state_ == EnvelopeState::Idle) {
            currentVal_ = 0.0f;
            return 0.0f;
        }

        float dt = static_cast<float>(1.0 / sampleRate_);

        switch (state_) {
            case EnvelopeState::Attack: {
                stageProgress_ += dt / attackSec_;
                if (stageProgress_ >= 1.0f) {
                    stageProgress_ = 0.0f;
                    currentVal_ = 1.0f;
                    startVal_ = 1.0f;
                    state_ = (holdSec_ > 0.001f) ? EnvelopeState::Hold : EnvelopeState::Decay;
                } else {
                    float t = applyTensionCached(stageProgress_, true);
                    currentVal_ = startVal_ + (1.0f - startVal_) * t;
                }
                break;
            }

            case EnvelopeState::Hold: {
                if (holdSec_ <= 0.001f) {
                    stageProgress_ = 0.0f;
                    currentVal_ = 1.0f;
                    state_ = EnvelopeState::Decay;
                } else {
                    stageProgress_ += dt / holdSec_;
                    currentVal_ = 1.0f;
                    if (stageProgress_ >= 1.0f) {
                        stageProgress_ = 0.0f;
                        state_ = EnvelopeState::Decay;
                    }
                }
                break;
            }

            case EnvelopeState::Decay: {
                stageProgress_ += dt / decaySec_;
                if (stageProgress_ >= 1.0f) {
                    stageProgress_ = 1.0f;
                    currentVal_ = sustainLevel_;
                    state_ = EnvelopeState::Sustain;
                } else {
                    float t = applyTensionCached(stageProgress_, false);
                    currentVal_ = 1.0f - (1.0f - sustainLevel_) * t;
                }
                break;
            }

            case EnvelopeState::Sustain: {
                currentVal_ = sustainLevel_;
                break;
            }

            case EnvelopeState::Release: {
                stageProgress_ += dt / releaseSec_;
                if (stageProgress_ >= 1.0f) {
                    currentVal_ = 0.0f;
                    state_ = EnvelopeState::Idle;
                } else {
                    float t = applyTensionCached(stageProgress_, false);
                    currentVal_ = startVal_ * (1.0f - t);
                }
                break;
            }

            default:
                break;
        }

        return currentVal_;
    }

    float getCurrentValue() const noexcept { return currentVal_; }
    EnvelopeState getState() const noexcept { return state_; }
    float getStageProgress() const noexcept { return stageProgress_; }
    float getHoldSec() const noexcept { return holdSec_; }
    float getTension() const noexcept { return tension_; }

    // Normalized progress across overall envelope [0.0 to 1.0] for GUI ball display
    float getVisualProgress() const noexcept {
        switch (state_) {
            case EnvelopeState::Idle:    return 0.0f;
            case EnvelopeState::Attack:  return 0.20f * stageProgress_;
            case EnvelopeState::Hold:    return 0.20f + 0.15f * stageProgress_;
            case EnvelopeState::Decay:   return 0.35f + 0.20f * stageProgress_;
            case EnvelopeState::Sustain: return 0.65f;
            case EnvelopeState::Release: return 0.75f + 0.25f * stageProgress_;
        }
        return 0.0f;
    }

    static float applyTension(float x, float tension) noexcept {
        x = std::clamp(x, 0.0f, 1.0f);
        if (std::abs(tension) < 0.001f) return x;
        // Exponential bend curve
        float k = tension * 4.0f;
        return (std::exp(k * x) - 1.0f) / (std::exp(k) - 1.0f);
    }

private:
    float applyTensionCached(float x, bool positive) const noexcept {
        x = std::clamp(x, 0.0f, 1.0f);
        if (std::abs(tension_) < 0.001f) return x;
        float k = positive ? tensionK_ : -tensionK_;
        float invDenom = positive ? invExpPosKMinus1_ : invExpNegKMinus1_;
        return (std::exp(k * x) - 1.0f) * invDenom;
    }

    double sampleRate_ = 44100.0;
    EnvelopeState state_ = EnvelopeState::Idle;

    float attackSec_ = 0.01f;
    float holdSec_ = 0.0f;
    float decaySec_ = 0.2f;
    float sustainLevel_ = 0.7f;
    float releaseSec_ = 0.3f;
    float tension_ = 0.0f;
    float tensionK_ = 0.0f;
    float invExpPosKMinus1_ = 0.0f;
    float invExpNegKMinus1_ = 0.0f;

    float currentVal_ = 0.0f;
    float startVal_ = 0.0f;
    float stageProgress_ = 0.0f;
};

} // namespace vexel
