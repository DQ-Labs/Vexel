#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <cmath>

namespace vexel {

enum class FilterType {
    LowPass12 = 0,
    LowPass24,
    HighPass12,
    HighPass24,
    BandPass12,
    BandPass24,
    Notch
};

class MultiModeFilter {
public:
    MultiModeFilter();
    ~MultiModeFilter() = default;

    void prepare(double sampleRate);
    void reset();

    void setParameters(FilterType type, float cutoffHz, float resonance01, float driveDb = 0.0f);

    // Process a stereo frame (in-place)
    void process(float& left, float& right) noexcept;

    // Evaluates analytical magnitude |H(f)| in decibels for GUI curve visualization
    float getMagnitudeResponseDb(float frequencyHz) const noexcept;

private:
    struct SVFStage {
        float s1 = 0.0f;
        float s2 = 0.0f;

        void reset() { s1 = 0.0f; s2 = 0.0f; }

        float process(float in, float g, float k, FilterType type) noexcept {
            // Cytomic TPT SVF integration
            float denom = 1.0f / (1.0f + g * (g + k));
            float u = (in - s1 * (g + k) - s2) * denom;
            float hp = u;
            float bp = g * hp + s1;
            s1 = g * hp + bp;
            float lp = g * bp + s2;
            s2 = g * bp + lp;

            switch (type) {
                case FilterType::LowPass12:
                case FilterType::LowPass24:
                    return lp;
                case FilterType::HighPass12:
                case FilterType::HighPass24:
                    return hp;
                case FilterType::BandPass12:
                case FilterType::BandPass24:
                    return bp;
                case FilterType::Notch:
                    return hp + lp;
                default:
                    return lp;
            }
        }
    };

    double sampleRate_ = 44100.0;
    FilterType type_ = FilterType::LowPass12;
    float cutoffHz_ = -1.0f;
    float resonance01_ = -1.0f;
    float lastDriveDb_ = -1.0f;
    float driveGain_ = 1.0f;
    float driveMix_ = 0.0f;

    // Computed coefficients
    float g_ = 0.0f;
    float k_ = 1.0f;

    SVFStage stage1L_, stage1R_;
    SVFStage stage2L_, stage2R_; // For 24 dB / 4-pole mode
};

} // namespace vexel
