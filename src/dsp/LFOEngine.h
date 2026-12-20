#pragma once

#include <juce_core/juce_core.h>
#include "TripleBuffer.h"
#include <vector>
#include <array>
#include <atomic>
#include <cmath>
#include <random>
#include <algorithm>

namespace vexel {

enum class LFOShape {
    Sine = 0,
    Triangle,
    SawUp,
    SawDown,
    Square,
    SampleAndHold,
    CustomSpline
};

enum class LFOMode {
    Trigger = 0, // Retriggers on each note
    Free,        // Free running
    Envelope     // Plays once and stays at final value
};

struct LFONode {
    float x = 0.0f; // 0.0 to 1.0
    float y = 0.5f; // 0.0 to 1.0
    float tension = 0.0f; // -0.99 to +0.99
};

class LFOEngine {
public:
    static constexpr size_t kMaxNodes = 32;

    struct NodeStorage {
        std::array<LFONode, kMaxNodes> nodes{};
        size_t count = 0;
    };

    LFOEngine() {
        NodeStorage def;
        def.nodes[0] = { 0.0f, 0.0f, 0.0f };
        def.nodes[1] = { 0.5f, 1.0f, 0.0f };
        def.nodes[2] = { 1.0f, 0.0f, 0.0f };
        def.count = 3;
        shadowNodes_ = def;
        audioLocalNodes_ = def;
        audioNodeBuffer_.reset(def);
    }
    ~LFOEngine() = default;

    LFOEngine(const LFOEngine& other) {
        sampleRate_ = other.sampleRate_;
        shape_ = other.shape_;
        mode_ = other.mode_;
        rateHz_ = other.rateHz_;
        sync_ = other.sync_;
        beatFraction_ = other.beatFraction_;
        phase_ = other.phase_;
        currentVal_ = other.currentVal_;
        shVal_ = other.shVal_;
        stopped_ = other.stopped_;
        const juce::ScopedLock sl(other.writerLock_);
        shadowNodes_ = other.shadowNodes_;
        audioLocalNodes_ = other.shadowNodes_;
        audioNodeBuffer_.reset(other.shadowNodes_);
    }

    LFOEngine& operator=(const LFOEngine& other) {
        if (this != &other) {
            NodeStorage nodesCopy{};
            {
                const juce::ScopedLock sl(other.writerLock_);
                nodesCopy = other.shadowNodes_;
            }
            sampleRate_ = other.sampleRate_;
            shape_ = other.shape_;
            mode_ = other.mode_;
            rateHz_ = other.rateHz_;
            sync_ = other.sync_;
            beatFraction_ = other.beatFraction_;
            phase_ = other.phase_;
            currentVal_ = other.currentVal_;
            shVal_ = other.shVal_;
            stopped_ = other.stopped_;
            const juce::ScopedLock sl(writerLock_);
            shadowNodes_ = nodesCopy;
            audioLocalNodes_ = nodesCopy;
            audioNodeBuffer_.reset(nodesCopy);
        }
        return *this;
    }

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() {
        phase_ = 0.0f;
        currentVal_ = 0.0f;
        shVal_ = 0.0f;
        stopped_ = false;
    }

    void noteOn() {
        if (mode_ == LFOMode::Trigger || mode_ == LFOMode::Envelope) {
            phase_ = 0.0f;
            stopped_ = false;
        }
    }

    void setShape(LFOShape shape) noexcept { shape_ = shape; }
    LFOShape getShape() const noexcept { return shape_; }

    void setMode(LFOMode mode) noexcept {
        if (mode_ != mode) {
            mode_ = mode;
            if (mode_ != LFOMode::Envelope) {
                stopped_ = false;
            }
        }
    }
    LFOMode getMode() const noexcept { return mode_; }

    void setRateHz(float rateHz) noexcept { rateHz_ = std::clamp(rateHz, 0.01f, 50.0f); }
    float getRateHz() const noexcept { return rateHz_; }

    void setSync(bool sync, float bpm, float beatFraction) noexcept {
        sync_ = sync;
        beatFraction_ = std::max(0.0625f, beatFraction);
        if (sync_ && bpm > 10.0f) {
            float beatsPerSec = bpm / 60.0f;
            rateHz_ = std::clamp(beatsPerSec / beatFraction_, 0.01f, 50.0f);
        }
    }

    void updateTempo(double bpm) noexcept {
        if (sync_ && bpm > 10.0) {
            float beatsPerSec = static_cast<float>(bpm) / 60.0f;
            rateHz_ = std::clamp(beatsPerSec / beatFraction_, 0.01f, 50.0f);
        }
    }

    bool isSynced() const noexcept { return sync_; }
    float getBeatFraction() const noexcept { return beatFraction_; }

    static float divisionIndexToBeats(int divIdx) noexcept {
        // Matches: "4/1", "2/1", "1/1", "1/2", "1/4", "1/4D", "1/4T", "1/8", "1/8D", "1/8T", "1/16", "1/16T", "1/32"
        static constexpr float kBeats[] = {
            16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 1.5f, 0.6666667f,
            0.5f, 0.75f, 0.3333333f, 0.25f, 0.1666667f, 0.125f
        };
        constexpr int kNumDivs = static_cast<int>(sizeof(kBeats) / sizeof(kBeats[0]));
        int idx = std::clamp(divIdx, 0, kNumDivs - 1);
        return kBeats[idx];
    }

    void setNodes(const std::vector<LFONode>& nodes) {
        if (nodes.size() < 2) return;
        const juce::ScopedLock sl(writerLock_);
        shadowNodes_.count = std::min(nodes.size(), kMaxNodes);
        for (size_t i = 0; i < shadowNodes_.count; ++i) {
            LFONode n = nodes[i];
            n.x       = std::isfinite(n.x)       ? std::clamp(n.x, 0.0f, 1.0f)         : 0.0f;
            n.y       = std::isfinite(n.y)       ? std::clamp(n.y, 0.0f, 1.0f)         : 0.5f;
            n.tension = std::isfinite(n.tension) ? std::clamp(n.tension, -0.95f, 0.95f) : 0.0f;
            shadowNodes_.nodes[i] = n;
        }
        // Sort by x ascending so spline lookup and editor dragging always see monotonic x
        std::stable_sort(
            shadowNodes_.nodes.begin(),
            shadowNodes_.nodes.begin() + static_cast<ptrdiff_t>(shadowNodes_.count),
            [](const LFONode& a, const LFONode& b) { return a.x < b.x; }
        );
        // Ensure first is x=0, last is x=1
        shadowNodes_.nodes[0].x = 0.0f;
        shadowNodes_.nodes[shadowNodes_.count - 1].x = 1.0f;
        audioNodeBuffer_.write(shadowNodes_);
    }

    std::vector<LFONode> getNodes() const {
        const juce::ScopedLock sl(writerLock_);
        return std::vector<LFONode>(shadowNodes_.nodes.begin(), shadowNodes_.nodes.begin() + shadowNodes_.count);
    }

    // Audio-thread wait-free sync: call once per audio block
    void syncForAudioBlock() noexcept {
        audioLocalNodes_ = audioNodeBuffer_.readRef();
    }

    static float evaluateTension(float t, float tension) noexcept {
        t = std::clamp(t, 0.0f, 1.0f);
        if (std::abs(tension) > 0.01f) {
            float k = std::clamp(tension, -0.95f, 0.95f) * 4.0f;
            return (std::exp(k * t) - 1.0f) / (std::exp(k) - 1.0f);
        }
        return t;
    }

    float processSample() noexcept {
        if (stopped_) {
            return currentVal_;
        }

        float phaseInc = rateHz_ / static_cast<float>(sampleRate_);
        float nextPhase = phase_ + phaseInc;

        if (mode_ == LFOMode::Envelope && nextPhase >= 1.0f) {
            phase_ = 1.0f;
            stopped_ = true;
            currentVal_ = evaluateAtPhase(1.0f);
            return currentVal_;
        }

        if (nextPhase >= 1.0f) {
            nextPhase -= std::floor(nextPhase);
            // New random step for Sample & Hold
            shVal_ = dist_(rng_);
        }

        phase_ = nextPhase;
        currentVal_ = evaluateAtPhase(phase_);
        return currentVal_;
    }

    float getCurrentValue() const noexcept { return currentVal_; }
    float getPhase() const noexcept { return phase_; }

    // Per-voice phase advancement for Trigger and Envelope modes (uses audio-synced spline)
    float advanceExternalPhase(float& extPhase, bool& extStopped, int numSamples) const noexcept {
        if (extStopped) {
            return evaluateAtPhase(1.0f);
        }
        if (numSamples > 0) {
            float phaseInc = (rateHz_ / static_cast<float>(sampleRate_)) * static_cast<float>(numSamples);
            float nextPhase = extPhase + phaseInc;
            if (mode_ == LFOMode::Envelope && nextPhase >= 1.0f) {
                extPhase = 1.0f;
                extStopped = true;
                return evaluateAtPhase(1.0f);
            }
            if (nextPhase >= 1.0f) {
                nextPhase -= std::floor(nextPhase);
            }
            extPhase = nextPhase;
        }
        return evaluateAtPhase(extPhase);
    }

    float evaluateAtPhase(float p) const noexcept {
        p = std::clamp(p, 0.0f, 1.0f);

        switch (shape_) {
            case LFOShape::Sine:
                return 0.5f + 0.5f * std::sin(p * juce::MathConstants<float>::twoPi);

            case LFOShape::Triangle:
                return (p < 0.5f) ? (2.0f * p) : (2.0f * (1.0f - p));

            case LFOShape::SawUp:
                return p;

            case LFOShape::SawDown:
                return 1.0f - p;

            case LFOShape::Square:
                return (p < 0.5f) ? 1.0f : 0.0f;

            case LFOShape::SampleAndHold:
                return shVal_;

            case LFOShape::CustomSpline:
                return evaluateSpline(p);
        }
        return 0.5f;
    }

private:
    float evaluateSpline(float p) const noexcept {
        const auto& storage = audioLocalNodes_;
        if (storage.count < 2) return 0.5f;

        // Find surrounding node segments
        size_t idx = 0;
        while (idx + 1 < storage.count && storage.nodes[idx + 1].x < p) {
            ++idx;
        }
        if (idx + 1 >= storage.count) return storage.nodes[storage.count - 1].y;

        const auto& n0 = storage.nodes[idx];
        const auto& n1 = storage.nodes[idx + 1];

        float segWidth = std::max(1e-5f, n1.x - n0.x);
        float t = evaluateTension((p - n0.x) / segWidth, n0.tension);

        return n0.y + (n1.y - n0.y) * t;
    }

    double sampleRate_ = 44100.0;
    LFOShape shape_ = LFOShape::CustomSpline;
    LFOMode mode_ = LFOMode::Trigger;

    float rateHz_ = 1.0f;
    bool sync_ = false;
    float beatFraction_ = 1.0f;
    float phase_ = 0.0f;
    float currentVal_ = 0.0f;
    float shVal_ = 0.0f;
    bool stopped_ = false;

    mutable juce::CriticalSection writerLock_;
    NodeStorage shadowNodes_{};
    TripleBuffer<NodeStorage> audioNodeBuffer_;
    NodeStorage audioLocalNodes_{};

    std::mt19937 rng_{ 9876 };
    std::uniform_real_distribution<float> dist_{ 0.0f, 1.0f };
};

} // namespace vexel
