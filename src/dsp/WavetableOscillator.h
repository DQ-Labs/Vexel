#pragma once

#include "WavetableBank.h"
#include <array>
#include <random>

namespace vexel {

constexpr int kMaxUnison = 8;

enum class WarpMode {
    Off = 0,
    Bend,
    Sync,
    PWM,
    FM
};

struct StereoSample {
    float left = 0.0f;
    float right = 0.0f;
};

class WavetableOscillator {
public:
    WavetableOscillator();
    ~WavetableOscillator() = default;

    void prepare(double sampleRate);
    void reset();
    void noteOn(float initialPhase = 0.0f, float phaseRandom = 1.0f);

    // Prepare per-control-block oscillator state (unison cache + precomputed mip level)
    void prepareSubBlock(
        float basePitchHz,
        int unisonVoices,
        float detune01,
        float blend01,
        float pan01,
        WarpMode warpMode,
        float warpAmount01
    ) noexcept;

    // Render 1 stereo sample using the last prepareSubBlock() state (zero log2/pow/sin/cos)
    StereoSample processSamplePrepared(
        const WavetableBank& bank,
        int tableIndex,
        float basePitchHz,
        float framePos01,
        WarpMode warpMode,
        float warpAmount01,
        float fmInput = 0.0f
    ) noexcept;

    // Convenience single-call sample render
    StereoSample processSample(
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
        float fmInput = 0.0f
    ) noexcept;

private:
    float applyWarp(float phase, WarpMode mode, float amount, float fm, float& outAmpScale) const noexcept;
    void updateUnisonCache(int nVoices, float detune01, float blend01, float pan01) noexcept;

    double sampleRate_ = 44100.0;
    std::array<float, kMaxUnison> phases_{};
    std::array<float, kMaxUnison> detuneRatios_{};
    std::array<float, kMaxUnison> gainL_{};
    std::array<float, kMaxUnison> gainR_{};
    int cachedVoices_ = -1;
    float cachedDetune_ = -1.0f;
    float cachedBlend_ = -1.0f;
    float cachedPan_ = -99.0f;
    float maxDetuneRatio_ = 1.0f;
    WavetableBank::MipParams cachedMip_{};

    std::mt19937 rng_{ 1337 };
    std::uniform_real_distribution<float> dist01_{ 0.0f, 1.0f };
};

class SubOscillator {
public:
    enum class Shape {
        Sine = 0,
        Triangle,
        Saw,
        Square
    };

    void prepare(double sampleRate) { sampleRate_ = std::max(8000.0, sampleRate); }
    void reset() { phase_ = 0.0f; }
    void noteOn() { phase_ = 0.0f; }

    StereoSample processSample(float pitchHz, Shape shape, int octaveOffset, float pan, float level) noexcept;

private:
    static float polyBlep(float t, float dt) noexcept;

    double sampleRate_ = 44100.0;
    float phase_ = 0.0f;
    float cachedPan_ = -99.0f;
    float panGainL_ = 0.70710678f;
    float panGainR_ = 0.70710678f;
};

class NoiseGenerator {
public:
    enum class Type {
        White = 0,
        Pink,
        Digital
    };

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }
    void reset() { b0_ = b1_ = b2_ = 0.0f; digitalHoldCount_ = 0; }

    StereoSample processSample(Type type, float pan, float level) noexcept;

private:
    double sampleRate_ = 44100.0;
    std::mt19937 rng_{ 4242 };
    std::uniform_real_distribution<float> dist_{-1.0f, 1.0f};
    float b0_ = 0.0f, b1_ = 0.0f, b2_ = 0.0f;
    int digitalHoldCount_ = 0;
    float cachedPan_ = -99.0f;
    float panGainL_ = 0.70710678f;
    float panGainR_ = 0.70710678f;
};

} // namespace vexel
