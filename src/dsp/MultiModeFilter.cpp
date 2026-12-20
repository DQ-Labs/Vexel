#include "MultiModeFilter.h"
#include <complex>

namespace vexel {

MultiModeFilter::MultiModeFilter() {
    reset();
    setParameters(FilterType::LowPass12, 1000.0f, 0.0f, 0.0f);
}

void MultiModeFilter::prepare(double sampleRate) {
    sampleRate_ = std::max(8000.0, sampleRate);
    float prevFc = (cutoffHz_ > 0.0f) ? cutoffHz_ : 1000.0f;
    float prevRes = (resonance01_ >= 0.0f) ? resonance01_ : 0.0f;
    float prevDrive = (lastDriveDb_ >= 0.0f) ? lastDriveDb_ : 0.0f;
    cutoffHz_ = -1.0f;
    reset();
    setParameters(type_, prevFc, prevRes, prevDrive);
}

void MultiModeFilter::reset() {
    stage1L_.reset();
    stage1R_.reset();
    stage2L_.reset();
    stage2R_.reset();
}

void MultiModeFilter::setParameters(FilterType type, float cutoffHz, float resonance01, float driveDb) {
    float clampedFc = std::clamp(cutoffHz, 20.0f, static_cast<float>(sampleRate_ * 0.495));
    float clampedRes = std::clamp(resonance01, 0.0f, 0.98f);

    if (type == type_ &&
        std::abs(clampedFc - cutoffHz_) < 0.05f &&
        std::abs(clampedRes - resonance01_) < 0.0005f &&
        std::abs(driveDb - lastDriveDb_) < 0.01f) {
        return;
    }

    type_ = type;
    cutoffHz_ = clampedFc;
    resonance01_ = clampedRes;
    lastDriveDb_ = driveDb;

    // Drive in decibels: 0 to 36 dB, with smooth saturation engagement over 0..2 dB
    float driveLin = std::pow(10.0f, std::max(0.0f, driveDb) / 20.0f);
    driveGain_ = std::clamp(driveLin, 1.0f, 64.0f);
    driveMix_ = std::clamp(driveDb / 2.0f, 0.0f, 1.0f);

    // Bilinear transform pre-warped integrator gain g = tan(pi * fc / fs)
    g_ = std::tan(juce::MathConstants<float>::pi * cutoffHz_ / static_cast<float>(sampleRate_));

    // Damping factor k: resonance 0 -> k=2 (Butterworth/critically damped), resonance 1 -> k=0.05
    k_ = 2.0f * (1.0f - resonance01_ * 0.95f);
}

void MultiModeFilter::process(float& left, float& right) noexcept {
    // Fast Padé tanh approximant (unit gain slope at 0, smooth asymptotic saturation)
    auto fastTanh = [](float x) noexcept -> float {
        if (x > 3.0f) return 1.0f;
        if (x < -3.0f) return -1.0f;
        float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    };

    float inL = left;
    float inR = right;
    if (driveMix_ > 1e-4f) {
        inL = left  * (1.0f - driveMix_) + fastTanh(left  * driveGain_) * driveMix_;
        inR = right * (1.0f - driveMix_) + fastTanh(right * driveGain_) * driveMix_;
    }

    // Stage 1
    float outL = stage1L_.process(inL, g_, k_, type_);
    float outR = stage1R_.process(inR, g_, k_, type_);

    // 24 dB / 4-pole mode cascades stage 2
    if (type_ == FilterType::LowPass24 || type_ == FilterType::HighPass24 || type_ == FilterType::BandPass24) {
        outL = stage2L_.process(outL, g_, k_, type_);
        outR = stage2R_.process(outR, g_, k_, type_);
    }

    left = outL;
    right = outR;
}

float MultiModeFilter::getMagnitudeResponseDb(float frequencyHz) const noexcept {
    float f = std::clamp(frequencyHz, 10.0f, static_cast<float>(sampleRate_ * 0.495));

    // Digital frequency
    float omega = juce::MathConstants<float>::twoPi * f / static_cast<float>(sampleRate_);
    std::complex<float> z = std::polar(1.0f, omega);
    std::complex<float> one(1.0f, 0.0f);

    // Integrator transfer function in TPT: H_int(z) = (g / (1 - z^-1)) * (1 + z^-1) / 2
    // Or in terms of s-plane with pre-warping: s = (2/T) * (z - 1)/(z + 1)
    // For single SVF 2-pole stage:
    // D(s) = s^2 + k * w0 * s + w0^2
    // Bilinear transform pre-warped cutoff frequency
    float w0 = 2.0f * static_cast<float>(sampleRate_) * std::tan(juce::MathConstants<float>::pi * cutoffHz_ / static_cast<float>(sampleRate_));
    float Q = 1.0f / std::max(0.01f, k_);

    // Evaluated directly in continuous s = j * w_analog where w_analog = (2*fs)*tan(omega/2)
    float w_analog = 2.0f * static_cast<float>(sampleRate_) * std::tan(omega * 0.5f);
    std::complex<float> s(0.0f, w_analog);

    std::complex<float> denom = s * s + (w0 / Q) * s + (w0 * w0);
    std::complex<float> num(1.0f, 0.0f);

    switch (type_) {
        case FilterType::LowPass12:
        case FilterType::LowPass24:
            num = w0 * w0;
            break;
        case FilterType::HighPass12:
        case FilterType::HighPass24:
            num = s * s;
            break;
        case FilterType::BandPass12:
        case FilterType::BandPass24:
            // SVFStage::process outputs raw bp = (w0 * s) / D(s), whose resonant peak is Q = 1/k
            num = w0 * s;
            break;
        case FilterType::Notch:
            num = s * s + w0 * w0;
            break;
    }

    float magLin = std::abs(num / denom);

    if (type_ == FilterType::LowPass24 || type_ == FilterType::HighPass24 || type_ == FilterType::BandPass24) {
        magLin *= magLin; // 2 cascaded stages
    }

    float magDb = 20.0f * std::log10(std::max(1e-5f, magLin));
    return std::clamp(magDb, -60.0f, 30.0f);
}

} // namespace vexel
