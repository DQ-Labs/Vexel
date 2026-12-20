#include "EffectsChain.h"
#include <cmath>
#include <algorithm>

namespace vexel {

EffectsChain::EffectsChain() {
    reverbParams_.roomSize = 0.65f;
    reverbParams_.damping = 0.40f;
    reverbParams_.wetLevel = 0.30f;
    reverbParams_.dryLevel = 1.0f;
    reverbParams_.width = 1.0f;
    reverb_.setParameters(reverbParams_);
}

void EffectsChain::prepare(double sampleRate, int maxBlockSize) {
    sampleRate_ = std::max(8000.0, sampleRate);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate_;
    spec.maximumBlockSize = static_cast<juce::uint32>(maxBlockSize);
    spec.numChannels = 2;
    reverb_.prepare(spec);

    // Chorus delay line (up to 50 ms)
    size_t chorusSize = static_cast<size_t>(sampleRate_ * 0.05) + 16;
    chorusBufferL_.assign(chorusSize, 0.0f);
    chorusBufferR_.assign(chorusSize, 0.0f);
    chorusWritePos_ = 0;

    // Delay line (up to 2 seconds)
    size_t delaySize = static_cast<size_t>(sampleRate_ * 2.0) + 16;
    delayBufL_.assign(delaySize, 0.0f);
    delayBufR_.assign(delaySize, 0.0f);
    delayWritePos_ = 0;

    int prealloc = std::max(8192, maxBlockSize);
    reverbWetBuf_.setSize(2, prealloc, false, false, false);
    currentDelaySamples_ = delayTimeSec_ * static_cast<float>(sampleRate_);

    distMixSmoothed_.reset(sampleRate_, 0.015);
    chorusMixSmoothed_.reset(sampleRate_, 0.015);
    delayMixSmoothed_.reset(sampleRate_, 0.015);
    reverbMixSmoothed_.reset(sampleRate_, 0.015);
    masterGainSmoothed_.reset(sampleRate_, 0.015);

    reset();
}

void EffectsChain::reset() {
    reverb_.reset();
    std::fill(chorusBufferL_.begin(), chorusBufferL_.end(), 0.0f);
    std::fill(chorusBufferR_.begin(), chorusBufferR_.end(), 0.0f);
    chorusWritePos_ = 0;
    chorusPhase_ = 0.0f;
    chorusActive_ = chorusEnable_;

    std::fill(delayBufL_.begin(), delayBufL_.end(), 0.0f);
    std::fill(delayBufR_.begin(), delayBufR_.end(), 0.0f);
    delayWritePos_ = 0;
    delayFilterStateL_ = 0.0f;
    delayFilterStateR_ = 0.0f;
    delayActive_ = delayEnable_;

    reverbActive_ = reverbEnable_;

    distMixSmoothed_.setCurrentAndTargetValue(distEnable_ ? distMix_ : 0.0f);
    chorusMixSmoothed_.setCurrentAndTargetValue(chorusEnable_ ? chorusMix_ : 0.0f);
    delayMixSmoothed_.setCurrentAndTargetValue(delayEnable_ ? delayMix_ : 0.0f);
    reverbMixSmoothed_.setCurrentAndTargetValue(reverbEnable_ ? reverbMix_ : 0.0f);
    masterGainSmoothed_.setCurrentAndTargetValue(masterGainLin_);
}

void EffectsChain::setDistortion(bool enable, DistortionType type, float driveDb, float mix01) {
    distEnable_ = enable;
    distType_ = type;
    distDriveDb_ = driveDb;
    distDriveLin_ = std::pow(10.0f, driveDb / 20.0f);
    distMix_ = std::clamp(mix01, 0.0f, 1.0f);
}

void EffectsChain::setChorus(bool enable, float rateHz, float depth01, float feedback01, float mix01) {
    chorusEnable_ = enable;
    chorusRate_ = std::clamp(rateHz, 0.05f, 10.0f);
    chorusDepth_ = std::clamp(depth01, 0.0f, 1.0f);
    chorusFeedback_ = std::clamp(feedback01, 0.0f, 0.95f);
    chorusMix_ = std::clamp(mix01, 0.0f, 1.0f);
}

void EffectsChain::setDelay(bool enable, float timeSec, float feedback01, float damp01, float mix01) {
    delayEnable_ = enable;
    delayTimeSec_ = std::clamp(timeSec, 0.01f, 1.5f);
    delayFeedback_ = std::clamp(feedback01, 0.0f, 0.95f);
    delayDamp_ = std::clamp(damp01, 0.0f, 0.99f);
    delayMix_ = std::clamp(mix01, 0.0f, 1.0f);
}

void EffectsChain::setReverb(bool enable, float roomSize, float damping, float width, float mix01) {
    reverbEnable_ = enable;
    reverbMix_ = std::clamp(mix01, 0.0f, 1.0f);

    reverbParams_.roomSize = std::clamp(roomSize, 0.0f, 1.0f);
    reverbParams_.damping = std::clamp(damping, 0.0f, 1.0f);
    reverbParams_.width = std::clamp(width, 0.0f, 1.0f);
    reverbParams_.wetLevel = 1.0f;
    reverbParams_.dryLevel = 0.0f; // we blend manually
    reverb_.setParameters(reverbParams_);
}

void EffectsChain::setMasterVolume(float volumeDb) {
    masterGainLin_ = std::pow(10.0f, volumeDb / 20.0f);
}

void EffectsChain::processDistortion(float& l, float& r, float effDriveLin, float mix) noexcept {
    // Allow smoothed mix to fade cleanly to 0 on disable (zero hard-cut click)
    if (mix <= 1e-4f) return;

    auto distortSample = [this, effDriveLin](float in) noexcept -> float {
        float x = in * effDriveLin;
        switch (distType_) {
            case DistortionType::SoftClip:
                return std::tanh(x);

            case DistortionType::HardClip:
                return std::clamp(x, -1.0f, 1.0f);

            case DistortionType::Wavefold: {
                // Wavefolding folding reflection
                float fold = std::sin(x * 1.5f);
                return fold;
            }

            case DistortionType::TapeSat: {
                // Asymmetric tape-like saturation
                if (x > 0.0f) {
                    return 1.0f - std::exp(-x);
                } else {
                    return -(1.0f - std::exp(x));
                }
            }
        }
        return in;
    };

    float dryL = l, dryR = r;
    float wetL = distortSample(l);
    float wetR = distortSample(r);

    l = dryL * (1.0f - mix) + wetL * mix;
    r = dryR * (1.0f - mix) + wetR * mix;
}

void EffectsChain::processChorus(float& l, float& r, float mix) noexcept {
    if (chorusBufferL_.empty()) return;

    if (chorusEnable_) {
        if (!chorusActive_) {
            std::fill(chorusBufferL_.begin(), chorusBufferL_.end(), 0.0f);
            std::fill(chorusBufferR_.begin(), chorusBufferR_.end(), 0.0f);
            chorusWritePos_ = 0;
            chorusPhase_ = 0.0f;
            chorusActive_ = true;
        }
    } else if (!chorusActive_) {
        return;
    } else if (mix <= 1e-4f) {
        std::fill(chorusBufferL_.begin(), chorusBufferL_.end(), 0.0f);
        std::fill(chorusBufferR_.begin(), chorusBufferR_.end(), 0.0f);
        chorusWritePos_ = 0;
        chorusActive_ = false;
        return;
    }

    size_t bufSize = chorusBufferL_.size();
    float phaseInc = chorusRate_ / static_cast<float>(sampleRate_);
    chorusPhase_ += phaseInc;
    if (chorusPhase_ >= 1.0f) chorusPhase_ -= 1.0f;

    // LFO offsets for stereo quadrature modulation
    float modL = 0.5f + 0.5f * std::sin(chorusPhase_ * juce::MathConstants<float>::twoPi);
    float modR = 0.5f + 0.5f * std::cos(chorusPhase_ * juce::MathConstants<float>::twoPi);

    // Base delay ~12 ms, modulated +/- ~8 ms
    float baseDelaySamples = static_cast<float>(sampleRate_ * 0.012);
    float effChorusDepth = std::clamp(chorusDepth_ + chorusDepthMod_, 0.0f, 1.0f);
    float modRangeSamples = static_cast<float>(sampleRate_ * 0.008) * effChorusDepth;

    float delaySamplesL = baseDelaySamples + modRangeSamples * (modL * 2.0f - 1.0f);
    float delaySamplesR = baseDelaySamples + modRangeSamples * (modR * 2.0f - 1.0f);

    auto readDelay = [](const std::vector<float>& buf, size_t writePos, float delay) noexcept -> float {
        size_t size = buf.size();
        float readPos = static_cast<float>(writePos) - delay;
        while (readPos < 0.0f) readPos += static_cast<float>(size);
        size_t idx0 = static_cast<size_t>(readPos) % size;
        size_t idx1 = (idx0 + 1) % size;
        float frac = readPos - std::floor(readPos);
        return buf[idx0] * (1.0f - frac) + buf[idx1] * frac;
    };

    float delayedL = readDelay(chorusBufferL_, chorusWritePos_, delaySamplesL);
    float delayedR = readDelay(chorusBufferR_, chorusWritePos_, delaySamplesR);

    // Write back with feedback
    chorusBufferL_[chorusWritePos_] = l + delayedL * chorusFeedback_;
    chorusBufferR_[chorusWritePos_] = r + delayedR * chorusFeedback_;

    chorusWritePos_ = (chorusWritePos_ + 1) % bufSize;

    l = l * (1.0f - mix) + delayedL * mix;
    r = r * (1.0f - mix) + delayedR * mix;
}

void EffectsChain::processDelay(float& l, float& r, float effDelayMix) noexcept {
    if (delayBufL_.empty()) return;

    if (delayEnable_) {
        if (!delayActive_) {
            std::fill(delayBufL_.begin(), delayBufL_.end(), 0.0f);
            std::fill(delayBufR_.begin(), delayBufR_.end(), 0.0f);
            delayWritePos_ = 0;
            delayFilterStateL_ = 0.0f;
            delayFilterStateR_ = 0.0f;
            currentDelaySamples_ = delayTimeSec_ * static_cast<float>(sampleRate_);
            delayActive_ = true;
        }
    } else if (!delayActive_) {
        return;
    } else if (effDelayMix <= 1e-4f) {
        std::fill(delayBufL_.begin(), delayBufL_.end(), 0.0f);
        std::fill(delayBufR_.begin(), delayBufR_.end(), 0.0f);
        delayWritePos_ = 0;
        delayFilterStateL_ = 0.0f;
        delayFilterStateR_ = 0.0f;
        delayActive_ = false;
        return;
    }

    size_t bufSize = delayBufL_.size();
    float targetDelaySamples = delayTimeSec_ * static_cast<float>(sampleRate_);
    targetDelaySamples = std::clamp(targetDelaySamples, 10.0f, static_cast<float>(bufSize - 2));

    // Smooth delay time with one-pole low-pass to eliminate pitch-clicks
    currentDelaySamples_ += 0.005f * (targetDelaySamples - currentDelaySamples_);

    auto readDelay = [](const std::vector<float>& buf, size_t writePos, float delay) noexcept -> float {
        size_t size = buf.size();
        float readPos = static_cast<float>(writePos) - delay;
        while (readPos < 0.0f) readPos += static_cast<float>(size);
        size_t idx0 = static_cast<size_t>(readPos) % size;
        size_t idx1 = (idx0 + 1) % size;
        float frac = readPos - std::floor(readPos);
        return buf[idx0] * (1.0f - frac) + buf[idx1] * frac;
    };

    // True ping-pong: read both channels at current delay time
    float delayedL = readDelay(delayBufL_, delayWritePos_, currentDelaySamples_);
    float delayedR = readDelay(delayBufR_, delayWritePos_, currentDelaySamples_);

    // One-pole lowpass damping on feedback
    float alpha = 1.0f - delayDamp_ * 0.8f;
    delayFilterStateL_ += alpha * (delayedL - delayFilterStateL_);
    delayFilterStateR_ += alpha * (delayedR - delayFilterStateR_);

    // Ping-pong cross routing:
    // Left receives mono dry sum + Right feedback
    // Right receives Left feedback
    float monoIn = 0.5f * (l + r);
    delayBufL_[delayWritePos_] = monoIn + delayFilterStateR_ * delayFeedback_;
    delayBufR_[delayWritePos_] = delayFilterStateL_ * delayFeedback_;

    delayWritePos_ = (delayWritePos_ + 1) % bufSize;

    l = l * (1.0f - effDelayMix) + delayedL * effDelayMix;
    r = r * (1.0f - effDelayMix) + delayedR * effDelayMix;
}

void EffectsChain::process(juce::AudioBuffer<float>& buffer) noexcept {
    int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() <= 0) return;

    const bool isStereo = (buffer.getNumChannels() > 1);
    float* left = buffer.getWritePointer(0);
    float* right = isStereo ? buffer.getWritePointer(1) : nullptr;

    // Update smoothed targets once per block & hoist distortion drive std::pow out of sample loop
    float effDriveDb = std::clamp(distDriveDb_ + distDriveModDb_, 0.0f, 36.0f);
    float effDriveLin = std::pow(10.0f, effDriveDb / 20.0f);
    float targetDelayMix = delayEnable_ ? std::clamp(delayMix_ + delayMixMod_, 0.0f, 1.0f) : 0.0f;
    float targetReverbMix = reverbEnable_ ? std::clamp(reverbMix_ + reverbMixMod_, 0.0f, 1.0f) : 0.0f;

    distMixSmoothed_.setTargetValue(distEnable_ ? distMix_ : 0.0f);
    chorusMixSmoothed_.setTargetValue(chorusEnable_ ? chorusMix_ : 0.0f);
    delayMixSmoothed_.setTargetValue(targetDelayMix);
    reverbMixSmoothed_.setTargetValue(targetReverbMix);
    masterGainSmoothed_.setTargetValue(masterGainLin_);

    // 1. Distortion & Chorus & Delay per-sample
    for (int i = 0; i < numSamples; ++i) {
        float l = left[i];
        float r = isStereo ? right[i] : l;

        float dMix = distMixSmoothed_.getNextValue();
        float cMix = chorusMixSmoothed_.getNextValue();
        float dlMix = delayMixSmoothed_.getNextValue();

        processDistortion(l, r, effDriveLin, dMix);
        processChorus(l, r, cMix);
        processDelay(l, r, dlMix);

        if (isStereo) {
            left[i] = l;
            right[i] = r;
        } else {
            left[i] = 0.5f * (l + r);
        }
    }

    // 2. Reverb block processing (Zero-allocation chunking + clickless fade-out & stale tail clearing)
    if (reverbEnable_ && !reverbActive_) {
        reverb_.reset();
        reverbActive_ = true;
    }

    if (reverbActive_ && reverbWetBuf_.getNumSamples() > 0) {
        int maxChunk = reverbWetBuf_.getNumSamples();
        int offset = 0;
        while (offset < numSamples) {
            int chunkLen = std::min(numSamples - offset, maxChunk);
            reverbWetBuf_.copyFrom(0, 0, left + offset, chunkLen);
            reverbWetBuf_.copyFrom(1, 0, (isStereo ? right : left) + offset, chunkLen);

            juce::dsp::AudioBlock<float> fullBlock(reverbWetBuf_);
            auto subBlock = fullBlock.getSubBlock(0, static_cast<size_t>(chunkLen));
            juce::dsp::ProcessContextReplacing<float> context(subBlock);
            reverb_.process(context);

            const float* wetL = reverbWetBuf_.getReadPointer(0);
            const float* wetR = reverbWetBuf_.getNumChannels() > 1 ? reverbWetBuf_.getReadPointer(1) : wetL;

            for (int i = 0; i < chunkLen; ++i) {
                float rMix = reverbMixSmoothed_.getNextValue();
                if (isStereo) {
                    left[offset + i]  = left[offset + i]  * (1.0f - rMix) + wetL[i] * rMix;
                    right[offset + i] = right[offset + i] * (1.0f - rMix) + wetR[i] * rMix;
                } else {
                    float wetMono = 0.5f * (wetL[i] + wetR[i]);
                    left[offset + i] = left[offset + i] * (1.0f - rMix) + wetMono * rMix;
                }
            }
            offset += chunkLen;
        }

        if (!reverbEnable_ && !reverbMixSmoothed_.isSmoothing() && reverbMixSmoothed_.getCurrentValue() <= 1e-4f) {
            reverb_.reset();
            reverbActive_ = false;
        }
    } else {
        reverbMixSmoothed_.skip(numSamples);
    }

    // 3. Master Output Gain (smoothed) & Transparent Soft-Knee Limiter + Scope RingBuffer
    int wIdx = scopeWriteIdx_.load(std::memory_order_relaxed);

    auto softLimit = [](float x) noexcept -> float {
        constexpr float threshold = 0.90f;
        if (x > threshold) {
            return threshold + (1.0f - threshold) * std::tanh((x - threshold) / (1.0f - threshold));
        } else if (x < -threshold) {
            return -threshold + (1.0f - threshold) * std::tanh((x + threshold) / (1.0f - threshold));
        }
        return x;
    };

    for (int i = 0; i < numSamples; ++i) {
        float gain = masterGainSmoothed_.getNextValue();
        float l = softLimit(left[i] * gain);
        float r = isStereo ? softLimit(right[i] * gain) : l;

        left[i] = l;
        if (isStereo) {
            right[i] = r;
        }

        // Downsample/store to scope buffer
        if (i % 2 == 0) {
            scopeRingBuffer_[static_cast<size_t>(wIdx)] = 0.5f * (l + r);
            wIdx = (wIdx + 1) % kScopeSize;
        }
    }

    scopeWriteIdx_.store(wIdx, std::memory_order_release);
}

void EffectsChain::copyScopeSamples(float* dest, int numSamples) const noexcept {
    if (!dest || numSamples <= 0) return;
    int wIdx = scopeWriteIdx_.load(std::memory_order_acquire);
    int count = std::min(numSamples, kScopeSize);

    // Search the chronological search window [0 .. kScopeSize - count] for a clean
    // rising zero-crossing so live oscilloscope playback locks stably without jitter.
    int searchSpan = kScopeSize - count;
    int startIdx = (wIdx - count + kScopeSize) % kScopeSize;
    if (searchSpan >= 4) {
        int oldest = wIdx % kScopeSize; // ring buffer wraps at kScopeSize
        int bestOffset = -1;
        float bestSlope = 1e-4f;
        bool seenNegative = false;
        for (int i = 1; i < searchSpan; ++i) {
            float prev = scopeRingBuffer_[static_cast<size_t>((oldest + i - 1) % kScopeSize)];
            float cur  = scopeRingBuffer_[static_cast<size_t>((oldest + i) % kScopeSize)];
            if (prev < -1e-4f) seenNegative = true;
            if (seenNegative && prev <= 0.0f && cur > 0.0f) {
                float slope = cur - prev;
                if (slope > bestSlope) {
                    bestSlope = slope;
                    bestOffset = i;
                }
            }
        }
        if (bestOffset >= 0) {
            startIdx = (oldest + bestOffset) % kScopeSize;
        }
    }

    for (int i = 0; i < count; ++i) {
        dest[i] = scopeRingBuffer_[static_cast<size_t>((startIdx + i) % kScopeSize)];
    }
}

} // namespace vexel
