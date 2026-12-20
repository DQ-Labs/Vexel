#pragma once

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <array>
#include <atomic>

namespace vexel {

enum class DistortionType {
    SoftClip = 0,
    HardClip,
    Wavefold,
    TapeSat
};

class EffectsChain {
public:
    EffectsChain();
    ~EffectsChain() = default;

    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    // Effect parameter controls
    void setDistortion(bool enable, DistortionType type, float driveDb, float mix01);
    void setChorus(bool enable, float rateHz, float depth01, float feedback01, float mix01);
    void setDelay(bool enable, float timeSec, float feedback01, float damp01, float mix01);
    void setReverb(bool enable, float roomSize, float damping, float width, float mix01);
    void setMasterVolume(float volumeDb);
    void setModulation(float distDriveModDb, float chorusDepthMod, float delayMixMod, float reverbMixMod) noexcept {
        distDriveModDb_ = distDriveModDb;
        chorusDepthMod_ = chorusDepthMod;
        delayMixMod_ = delayMixMod;
        reverbMixMod_ = reverbMixMod;
    }

    // In-place processing
    void process(juce::AudioBuffer<float>& buffer) noexcept;

    // Visual oscilloscope telemetry
    int getScopeBufferSize() const noexcept { return kScopeSize; }
    void copyScopeSamples(float* dest, int numSamples) const noexcept;

private:
    void processDistortion(float& l, float& r, float driveLin, float mix) noexcept;
    void processChorus(float& l, float& r, float mix) noexcept;
    void processDelay(float& l, float& r, float mix) noexcept;

    double sampleRate_ = 44100.0;

    // Distortion
    bool distEnable_ = false;
    DistortionType distType_ = DistortionType::SoftClip;
    float distDriveDb_ = 0.0f;
    float distDriveLin_ = 1.0f;
    float distMix_ = 0.0f;
    float distDriveModDb_ = 0.0f;
    float chorusDepthMod_ = 0.0f;
    float delayMixMod_ = 0.0f;
    float reverbMixMod_ = 0.0f;

    // Chorus
    bool chorusEnable_ = false;
    bool chorusActive_ = false;
    float chorusRate_ = 1.0f;
    float chorusDepth_ = 0.5f;
    float chorusFeedback_ = 0.2f;
    float chorusMix_ = 0.0f;
    float chorusPhase_ = 0.0f;
    std::vector<float> chorusBufferL_;
    std::vector<float> chorusBufferR_;
    size_t chorusWritePos_ = 0;

    // Delay (Ping-Pong)
    bool delayEnable_ = false;
    bool delayActive_ = false;
    float delayTimeSec_ = 0.35f;
    float currentDelaySamples_ = 0.0f;
    float delayFeedback_ = 0.35f;
    float delayDamp_ = 0.5f;
    float delayMix_ = 0.25f;
    std::vector<float> delayBufL_;
    std::vector<float> delayBufR_;
    size_t delayWritePos_ = 0;
    float delayFilterStateL_ = 0.0f;
    float delayFilterStateR_ = 0.0f;

    // Reverb
    bool reverbEnable_ = false;
    bool reverbActive_ = false;
    float reverbMix_ = 0.20f;
    juce::dsp::Reverb reverb_;
    juce::dsp::Reverb::Parameters reverbParams_;
    juce::AudioBuffer<float> reverbWetBuf_;

    // Master & Anti-Zipper Parameter Smoothers
    float masterGainLin_ = 1.0f;
    juce::SmoothedValue<float> distMixSmoothed_{ 0.0f };
    juce::SmoothedValue<float> chorusMixSmoothed_{ 0.0f };
    juce::SmoothedValue<float> delayMixSmoothed_{ 0.0f };
    juce::SmoothedValue<float> reverbMixSmoothed_{ 0.0f };
    juce::SmoothedValue<float> masterGainSmoothed_{ 1.0f };

    // Mini Oscilloscope RingBuffer
    static constexpr int kScopeSize = 512;
    std::array<float, kScopeSize> scopeRingBuffer_{};
    std::atomic<int> scopeWriteIdx_{ 0 };
};

} // namespace vexel
