#pragma once

#include <juce_core/juce_core.h>
#include "TripleBuffer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace vexel {

constexpr int kMaxModRoutes = 16;
constexpr int kNumMacros = 4;

enum class ModSource {
    None = 0,
    Env1,
    Env2,
    Env3,
    LFO1,
    LFO2,
    LFO3,
    Velocity,
    ModWheel,
    PitchBend,
    Macro1,
    Macro2,
    Macro3,
    Macro4,
    Aftertouch,
    Count
};

enum class ModDest {
    None = 0,
    OscA_Pitch,
    OscA_WTPos,
    OscA_Warp,
    OscA_Pan,
    OscA_Level,
    OscB_Pitch,
    OscB_WTPos,
    OscB_Warp,
    OscB_Pan,
    OscB_Level,
    Sub_Level,
    Noise_Level,
    Filter_Cutoff,
    Filter_Resonance,
    Filter_Drive,
    FX_DistortionDrive,
    FX_ChorusDepth,
    FX_DelayMix,
    FX_ReverbMix,
    Count
};

inline ModSource sanitizeModSource(int raw) noexcept {
    if (raw > 0 && raw < static_cast<int>(ModSource::Count)) {
        return static_cast<ModSource>(raw);
    }
    return ModSource::None;
}

inline ModDest sanitizeModDest(int raw) noexcept {
    if (raw > 0 && raw < static_cast<int>(ModDest::Count)) {
        return static_cast<ModDest>(raw);
    }
    return ModDest::None;
}

struct ModSourceValues {
    float env[3] = { 0.0f, 0.0f, 0.0f };
    float lfo[3] = { 0.0f, 0.0f, 0.0f };
    float velocity = 0.8f;
    float modWheel = 0.0f;
    float pitchBend = 0.0f;
    float aftertouch = 0.0f;
    float macros[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    float getSourceValue(ModSource src) const noexcept {
        switch (src) {
            case ModSource::Env1: return env[0];
            case ModSource::Env2: return env[1];
            case ModSource::Env3: return env[2];
            case ModSource::LFO1: return lfo[0] * 2.0f - 1.0f; // bipolar -1 to 1
            case ModSource::LFO2: return lfo[1] * 2.0f - 1.0f;
            case ModSource::LFO3: return lfo[2] * 2.0f - 1.0f;
            case ModSource::Velocity: return velocity;
            case ModSource::ModWheel: return modWheel;
            case ModSource::PitchBend: return pitchBend;
            case ModSource::Macro1: return macros[0];
            case ModSource::Macro2: return macros[1];
            case ModSource::Macro3: return macros[2];
            case ModSource::Macro4: return macros[3];
            case ModSource::Aftertouch: return aftertouch;
            default: return 0.0f;
        }
    }
};

struct ModRoute {
    ModSource source = ModSource::None;
    ModDest dest = ModDest::None;
    float depth = 0.0f; // -1.0f to +1.0f
    bool active = false;
};

class ModulationMatrix {
public:
    struct Storage {
        std::array<ModRoute, kMaxModRoutes> routes{};
    };

    ModulationMatrix() {
        Storage def{};
        for (auto& r : def.routes) {
            r.source = ModSource::None;
            r.dest = ModDest::None;
            r.depth = 0.0f;
            r.active = false;
        }
        shadow_ = def;
        audioLocal_ = def;
        audioBuffer_.reset(def);
    }

    ModulationMatrix(const ModulationMatrix& other) {
        const juce::ScopedLock sl(other.writerLock_);
        shadow_ = other.shadow_;
        audioLocal_ = other.shadow_;
        audioBuffer_.reset(other.shadow_);
    }

    ModulationMatrix& operator=(const ModulationMatrix& other) {
        if (this != &other) {
            Storage copy{};
            {
                const juce::ScopedLock sl(other.writerLock_);
                copy = other.shadow_;
            }
            const juce::ScopedLock sl(writerLock_);
            shadow_ = copy;
            audioLocal_ = copy;
            audioBuffer_.reset(copy);
        }
        return *this;
    }

    // Batch publish all routes atomically in one wait-free swap (eliminates preset-load races)
    void setRoutes(const Storage& newRoutes) {
        const juce::ScopedLock sl(writerLock_);
        shadow_ = newRoutes;
        for (auto& r : shadow_.routes) {
            r.source = sanitizeModSource(static_cast<int>(r.source));
            r.dest   = sanitizeModDest(static_cast<int>(r.dest));
            r.depth  = std::isfinite(r.depth) ? std::clamp(r.depth, -1.0f, 1.0f) : 0.0f;
            r.active = (r.source != ModSource::None && r.dest != ModDest::None);
        }
        audioBuffer_.write(shadow_);
    }

    void setRoute(int slot, ModSource src, ModDest dst, float depth) {
        if (slot >= 0 && slot < kMaxModRoutes) {
            const juce::ScopedLock sl(writerLock_);
            auto& r = shadow_.routes[static_cast<size_t>(slot)];
            r.source = sanitizeModSource(static_cast<int>(src));
            r.dest   = sanitizeModDest(static_cast<int>(dst));
            r.depth  = std::isfinite(depth) ? std::clamp(depth, -1.0f, 1.0f) : 0.0f;
            r.active = (r.source != ModSource::None && r.dest != ModDest::None);
            audioBuffer_.write(shadow_);
        }
    }

    void setRoute(int slot, const ModRoute& r) {
        setRoute(slot, r.source, r.dest, r.depth);
    }

    void clearRoutes() {
        const juce::ScopedLock sl(writerLock_);
        for (auto& r : shadow_.routes) {
            r.source = ModSource::None;
            r.dest = ModDest::None;
            r.depth = 0.0f;
            r.active = false;
        }
        audioBuffer_.write(shadow_);
    }

    // Thread-safe non-audio readers (GUI / state serialization)
    ModRoute getRoute(int slot) const {
        const juce::ScopedLock sl(writerLock_);
        return shadow_.routes[static_cast<size_t>(std::clamp(slot, 0, kMaxModRoutes - 1))];
    }

    Storage getAllRoutes() const {
        const juce::ScopedLock sl(writerLock_);
        return shadow_;
    }

    // Audio-thread wait-free sync: call once at the start of each audio block
    void syncForAudioBlock() noexcept {
        audioLocal_ = audioBuffer_.readRef();
    }

    // Audio-thread wait-free evaluation (uses synced local copy; zero locks, zero atomics)
    float getModulationOffsetAudio(ModDest dest, const ModSourceValues& srcValues) const noexcept {
        float total = 0.0f;
        for (const auto& r : audioLocal_.routes) {
            if (r.active && r.dest == dest) {
                total += r.depth * srcValues.getSourceValue(r.source);
            }
        }
        return total;
    }

    // Convenience wrapper that syncs and evaluates (for standalone tests/callers)
    float getModulationOffset(ModDest dest, const ModSourceValues& srcValues) noexcept {
        syncForAudioBlock();
        return getModulationOffsetAudio(dest, srcValues);
    }

    // Get total modulation for a target knob to draw the glowing modulation arc ring in GUI
    float getModulationRange(ModDest dest) const {
        const juce::ScopedLock sl(writerLock_);
        float maxDepth = 0.0f;
        for (const auto& r : shadow_.routes) {
            if (r.active && r.dest == dest) {
                if (std::abs(r.depth) > std::abs(maxDepth)) {
                    maxDepth = r.depth;
                }
            }
        }
        return maxDepth;
    }

    bool hasRoute(ModSource src, ModDest dst) const {
        if (src == ModSource::None || dst == ModDest::None) return false;
        const juce::ScopedLock sl(writerLock_);
        for (const auto& r : shadow_.routes) {
            if (r.active && r.source == src && r.dest == dst) {
                return true;
            }
        }
        return false;
    }

private:
    mutable juce::CriticalSection writerLock_;
    Storage shadow_{};
    TripleBuffer<Storage> audioBuffer_;
    Storage audioLocal_{};
};

} // namespace vexel
