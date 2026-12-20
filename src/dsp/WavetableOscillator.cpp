#include "WavetableOscillator.h"
#include <cmath>
#include <algorithm>

namespace vexel {

WavetableOscillator::WavetableOscillator() {
    phases_.fill(0.0f);
}

void WavetableOscillator::prepare(double sampleRate) {
    sampleRate_ = std::max(8000.0, sampleRate);
}

void WavetableOscillator::reset() {
    phases_.fill(0.0f);
}

void WavetableOscillator::noteOn(float initialPhase, float phaseRandom) {
    for (int i = 0; i < kMaxUnison; ++i) {
        float rnd = dist01_(rng_) * phaseRandom;
        float p = initialPhase + rnd;
        phases_[static_cast<size_t>(i)] = p - std::floor(p);
    }
}

float WavetableOscillator::applyWarp(float phase, WarpMode mode, float amount, float fm, float& outAmpScale) const noexcept {
    outAmpScale = 1.0f;
    switch (mode) {
        case WarpMode::Off:
            return phase;

        case WarpMode::Bend: {
            // Symmetric Bend+/-: pinches phase toward center (<0.5) or expands toward edges (>0.5)
            // Distinct from PWM, preserving symmetry around phase 0.5 with zero slope discontinuity at wrap
            float k = (std::clamp(amount, 0.0f, 1.0f) - 0.5f) * 2.0f; // -1..+1
            float warped = phase + (0.145f * k) * std::sin(phase * juce::MathConstants<float>::twoPi);
            return std::clamp(warped, 0.0f, 0.999999f);
        }

        case WarpMode::Sync: {
            // Windowed Sync: C1-continuous Hann window enforces zero value & slope
            // at every master reset, eliminating aliasing across all fractional Sync sweeps
            float mult = 1.0f + std::clamp(amount, 0.0f, 1.0f) * 15.0f;
            float syncPhase = phase * mult;
            float winStrength = std::clamp((mult - 1.0f) * 4.0f, 0.0f, 1.0f);
            if (winStrength > 1e-4f) {
                float hann = 0.5f * (1.0f - std::cos(phase * juce::MathConstants<float>::twoPi));
                // 1.632993 = 1 / sqrt(3/8) preserves RMS loudness of the Hann-windowed wave
                outAmpScale = (1.0f - winStrength) + winStrength * hann * 1.632993f;
            }
            return syncPhase - std::floor(syncPhase);
        }

        case WarpMode::PWM: {
            // Asymmetric duty-cycle phase distortion (shifts midpoint from 5% to 95%)
            float split = 0.05f + 0.90f * std::clamp(amount, 0.0f, 1.0f);
            if (phase < split) {
                return 0.5f * (phase / split);
            } else {
                return 0.5f + 0.5f * ((phase - split) / (1.0f - split));
            }
        }

        case WarpMode::FM: {
            // Through-zero Phase / Frequency Modulation
            float warped = phase + (amount * 2.0f) * fm;
            return warped - std::floor(warped);
        }

        default:
            return phase;
    }
}

void WavetableOscillator::updateUnisonCache(int nVoices, float detune01, float blend01, float pan01) noexcept {
    cachedVoices_ = nVoices;
    cachedDetune_ = detune01;
    cachedBlend_ = blend01;
    cachedPan_ = pan01;
    maxDetuneRatio_ = 1.0f;

    float maxDetuneSemitones = detune01 * 2.0f;
    float normFactor = 1.0f / std::sqrt(static_cast<float>(nVoices));

    for (int v = 0; v < nVoices; ++v) {
        float voiceDetuneRatio = 1.0f;
        float voicePan = 0.0f;
        float voiceGain = 1.0f;

        if (nVoices > 1) {
            float relIdx = (static_cast<float>(v) / static_cast<float>(nVoices - 1)) * 2.0f - 1.0f;
            float detuneSt = relIdx * maxDetuneSemitones;
            voiceDetuneRatio = std::pow(2.0f, detuneSt / 12.0f);
            voicePan = relIdx;

            float centerDist = std::abs(relIdx);
            voiceGain = (1.0f - centerDist) + centerDist * blend01;
            voiceGain = std::clamp(voiceGain, 0.05f, 1.0f);
        }

        detuneRatios_[static_cast<size_t>(v)] = voiceDetuneRatio;
        maxDetuneRatio_ = std::max(maxDetuneRatio_, voiceDetuneRatio);

        float totalPan = std::clamp(pan01 + voicePan * 0.75f, -1.0f, 1.0f);
        float panAngle = (totalPan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        gainL_[static_cast<size_t>(v)] = std::cos(panAngle) * voiceGain * normFactor;
        gainR_[static_cast<size_t>(v)] = std::sin(panAngle) * voiceGain * normFactor;
    }
}

void WavetableOscillator::prepareSubBlock(
    float basePitchHz,
    int unisonVoices,
    float detune01,
    float blend01,
    float pan01,
    WarpMode warpMode,
    float warpAmount01
) noexcept {
    int nVoices = std::clamp(unisonVoices, 1, kMaxUnison);
    if (nVoices != cachedVoices_ ||
        std::abs(detune01 - cachedDetune_) > 1e-4f ||
        std::abs(blend01 - cachedBlend_) > 1e-4f ||
        std::abs(pan01 - cachedPan_) > 1e-4f) {
        updateUnisonCache(nVoices, detune01, blend01, pan01);
    }

    // Effective pitch multiplier for warp-induced harmonic expansion
    float warpPitchMult = 1.0f;
    switch (warpMode) {
        case WarpMode::Sync: {
            float mult = 1.0f + std::clamp(warpAmount01, 0.0f, 1.0f) * 15.0f;
            // Account for +/- f0 sideband introduced by the Hann window when mult > 1
            warpPitchMult = (mult > 1.001f) ? (mult + 1.0f) : 1.0f;
            break;
        }
        case WarpMode::Bend: {
            float k = std::abs((std::clamp(warpAmount01, 0.0f, 1.0f) - 0.5f) * 2.0f);
            warpPitchMult = 1.0f + k * (0.145f * juce::MathConstants<float>::twoPi);
            break;
        }
        case WarpMode::PWM: {
            float split = 0.05f + 0.90f * std::clamp(warpAmount01, 0.0f, 1.0f);
            warpPitchMult = std::max(1.0f, 0.5f / std::min(split, 1.0f - split));
            break;
        }
        case WarpMode::FM:
            warpPitchMult = 1.0f + std::clamp(warpAmount01, 0.0f, 1.0f) * 4.0f;
            break;
        default:
            break;
    }

    float maxEffectivePitch = basePitchHz * maxDetuneRatio_ * warpPitchMult;
    cachedMip_ = WavetableBank::computeMipParams(maxEffectivePitch, static_cast<float>(sampleRate_));
}

StereoSample WavetableOscillator::processSamplePrepared(
    const WavetableBank& bank,
    int tableIndex,
    float basePitchHz,
    float framePos01,
    WarpMode warpMode,
    float warpAmount01,
    float fmInput
) noexcept {
    StereoSample out{ 0.0f, 0.0f };
    if (basePitchHz <= 1.0f || cachedVoices_ <= 0) return out;

    float invSampleRate = static_cast<float>(1.0 / sampleRate_);

    for (int v = 0; v < cachedVoices_; ++v) {
        size_t vi = static_cast<size_t>(v);
        float voicePitch = basePitchHz * detuneRatios_[vi];
        float phaseInc = voicePitch * invSampleRate;

        float currentPhase = phases_[vi];
        float ampScale = 1.0f;
        float warpedPhase = applyWarp(currentPhase, warpMode, warpAmount01, fmInput, ampScale);

        float s = bank.getSamplePrecomputed(tableIndex, framePos01, warpedPhase, cachedMip_) * ampScale;

        currentPhase += phaseInc;
        if (currentPhase >= 1.0f) currentPhase -= std::floor(currentPhase);
        phases_[vi] = currentPhase;

        out.left  += s * gainL_[vi];
        out.right += s * gainR_[vi];
    }

    return out;
}

StereoSample WavetableOscillator::processSample(
    const WavetableBank& bank,
    int tableIndex,
    float basePitchHz,
    float framePos01,
    int unisonVoices,
    float detune01,
    float blend01,
    float pan01,
    WarpMode warpMode,
    float warpAmount01,
    float fmInput
) noexcept {
    prepareSubBlock(basePitchHz, unisonVoices, detune01, blend01, pan01, warpMode, warpAmount01);
    return processSamplePrepared(bank, tableIndex, basePitchHz, framePos01, warpMode, warpAmount01, fmInput);
}

float SubOscillator::polyBlep(float t, float dt) noexcept {
    if (dt <= 0.0f) return 0.0f;
    if (t < dt) {
        float x = t / dt;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - dt) {
        float x = (t - 1.0f) / dt;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

StereoSample SubOscillator::processSample(float pitchHz, Shape shape, int octaveOffset, float pan, float level) noexcept {
    StereoSample out{ 0.0f, 0.0f };
    if (level <= 0.0001f) return out;

    // Fast octave ratio without per-sample std::pow
    float octMult = 1.0f;
    if (octaveOffset == -2) octMult = 0.25f;
    else if (octaveOffset == -1) octMult = 0.5f;
    else if (octaveOffset == 1) octMult = 2.0f;
    else if (octaveOffset != 0) octMult = std::pow(2.0f, static_cast<float>(octaveOffset));

    float subPitch = pitchHz * octMult;
    float phaseInc = std::clamp(subPitch / static_cast<float>(sampleRate_), 0.0f, 0.49f);

    float val = 0.0f;
    switch (shape) {
        case Shape::Sine:
            val = std::sin(phase_ * juce::MathConstants<float>::twoPi);
            break;
        case Shape::Triangle:
            val = 4.0f * std::abs(phase_ - 0.5f) - 1.0f;
            break;
        case Shape::Saw:
            val = (2.0f * phase_ - 1.0f) - polyBlep(phase_, phaseInc);
            break;
        case Shape::Square: {
            val = (phase_ < 0.5f) ? 1.0f : -1.0f;
            val += polyBlep(phase_, phaseInc);
            float shifted = phase_ + 0.5f;
            if (shifted >= 1.0f) shifted -= 1.0f;
            val -= polyBlep(shifted, phaseInc);
            break;
        }
    }

    phase_ += phaseInc;
    if (phase_ >= 1.0f) phase_ -= std::floor(phase_);

    if (std::abs(pan - cachedPan_) > 1e-4f) {
        cachedPan_ = pan;
        float panAngle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        panGainL_ = std::cos(panAngle);
        panGainR_ = std::sin(panAngle);
    }

    out.left  = val * panGainL_ * level;
    out.right = val * panGainR_ * level;
    return out;
}

StereoSample NoiseGenerator::processSample(Type type, float pan, float level) noexcept {
    StereoSample out{ 0.0f, 0.0f };
    if (level <= 0.0001f) return out;

    float white = dist_(rng_);
    float val = 0.0f;

    switch (type) {
        case Type::White:
            val = white;
            break;
        case Type::Pink:
            // Paul Kellet's filtered pink noise approximation
            b0_ = 0.99886f * b0_ + white * 0.0555179f;
            b1_ = 0.99332f * b1_ + white * 0.0750759f;
            b2_ = 0.96900f * b2_ + white * 0.1538520f;
            val = (b0_ + b1_ + b2_ + white * 0.5362f) * 0.25f;
            break;
        case Type::Digital: {
            // Sample-rate independent crunchy sample-and-hold noise (~11 kHz effective clock)
            int holdPeriod = std::max(1, static_cast<int>(sampleRate_ / 11025.0));
            if (digitalHoldCount_ <= 0) {
                b0_ = white;
                digitalHoldCount_ = holdPeriod;
            }
            --digitalHoldCount_;
            val = b0_;
            break;
        }
    }

    if (std::abs(pan - cachedPan_) > 1e-4f) {
        cachedPan_ = pan;
        float panAngle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        panGainL_ = std::cos(panAngle);
        panGainR_ = std::sin(panAngle);
    }

    out.left  = val * panGainL_ * level;
    out.right = val * panGainR_ * level;
    return out;
}

} // namespace vexel
