#pragma once

#include "TripleBuffer.h"
#include "WavetableBank.h"
#include "WavetableOscillator.h"
#include "MultiModeFilter.h"
#include "EnvelopeGenerator.h"
#include "LFOEngine.h"
#include "ModulationMatrix.h"
#include "EffectsChain.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <memory>

namespace vexel {

constexpr int kMaxPolyphony = 16;

struct SynthVoice {
    bool active = false;
    int midiNote = -1;
    float velocity = 0.0f;
    uint32_t noteOnTimestamp = 0;

    // Pitch & Portamento
    float targetPitchHz = 440.0f;
    float currentPitchHz = 440.0f;

    // Anti-click voice steal tail crossfade (fixes N-12 / P1-6)
    float stealFadeGain = 0.0f;
    float stealFadeStep = 0.0f;
    float stealTailL = 0.0f;
    float stealTailR = 0.0f;
    float lastOutL = 0.0f;
    float lastOutR = 0.0f;

    WavetableOscillator oscA;
    WavetableOscillator oscB;
    SubOscillator sub;
    NoiseGenerator noise;
    MultiModeFilter filter;

    EnvelopeGenerator env1; // Amp
    EnvelopeGenerator env2; // Filter
    EnvelopeGenerator env3; // Aux

    // Per-voice LFO phase state for Trigger and Envelope modes (polyphonic LFOs)
    std::array<float, 3> lfoPhase_{ 0.0f, 0.0f, 0.0f };
    std::array<bool, 3> lfoStopped_{ false, false, false };

    // Per-voice smoothed Aftertouch (supports both Channel Pressure and Polyphonic Key Pressure)
    juce::SmoothedValue<float> smAftertouch{ 0.0f };
    float aftertouchVal = 0.0f;
};

struct VisualSnapshot {
    int activeVoiceCount = 0;
    float oscA_basePos = 0.0f;
    float oscA_modPos = 0.0f;
    float oscB_basePos = 0.0f;
    float oscB_modPos = 0.0f;
    float filter_baseCutoff = 1000.0f;
    float filter_modCutoff = 1000.0f;
    float filter_res = 0.0f;
    float filter_modRes = 0.0f;
    FilterType filter_type = FilterType::LowPass12;

    EnvelopeState env1_state = EnvelopeState::Idle;
    float env1_stageProgress = 0.0f;
    float env1_progress = 0.0f;
    float env1_val = 0.0f;

    EnvelopeState env2_state = EnvelopeState::Idle;
    float env2_stageProgress = 0.0f;
    float env2_val = 0.0f;

    EnvelopeState env3_state = EnvelopeState::Idle;
    float env3_stageProgress = 0.0f;
    float env3_val = 0.0f;

    float lfo1_phase = 0.0f;
    float lfo1_val = 0.0f;
    float lfo2_phase = 0.0f;
    float lfo3_phase = 0.0f;

    std::array<float, static_cast<size_t>(ModDest::Count)> liveModOffsets{};
    std::array<float, 256> scopeSamples{};
};

class SynthEngine {
public:
    SynthEngine();
    ~SynthEngine() = default;

    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    void noteOn(int midiNote, float velocity);
    void noteOff(int midiNote);
    void allNotesOff();
    void allSoundOff();
    void setSustainPedal(bool down);
    void setPitchBend(float bendFactor); // -1 to +1
    void setModWheel(float wheel01);     // 0 to 1
    void setChannelPressure(float pressure01) noexcept;            // 0 to 1 (mono aftertouch)
    void setPolyAftertouch(int midiNote, float pressure01) noexcept; // 0 to 1 (poly key pressure)
    void setGlideTime(float glideSec);
    void setIgnoreCC1ModWheel(bool ignore) noexcept { ignoreCC1ModWheel_.store(ignore, std::memory_order_relaxed); }

    // Audio block processing
    void renderBlock(juce::AudioBuffer<float>& outputBuffer, juce::MidiBuffer& midiMessages, double bpm = 120.0);

    double getSampleRate() const noexcept { return sampleRate_; }

    // Subsystems
    WavetableBank& getWavetableBank() noexcept { return wtBank_; }
    const WavetableBank& getWavetableBank() const noexcept { return wtBank_; }

    ModulationMatrix& getModMatrix() noexcept { return modMatrix_; }
    const ModulationMatrix& getModMatrix() const noexcept { return modMatrix_; }

    EffectsChain& getEffectsChain() noexcept { return fxChain_; }
    const EffectsChain& getEffectsChain() const noexcept { return fxChain_; }

    LFOEngine& getLFO(int index) noexcept {
        return index == 0 ? lfo1_ : (index == 1 ? lfo2_ : lfo3_);
    }
    const LFOEngine& getLFO(int index) const noexcept {
        return index == 0 ? lfo1_ : (index == 1 ? lfo2_ : lfo3_);
    }

    // Parameters setters from processor
    struct EngineParams {
        // Osc A
        bool oscA_enable = true;
        int oscA_table = 0;
        float oscA_pos = 0.0f;
        int oscA_oct = 0;
        int oscA_semi = 0;
        float oscA_fine = 0.0f;
        int oscA_unison = 1;
        float oscA_detune = 0.1f;
        float oscA_blend = 1.0f;
        float oscA_pan = 0.0f;
        float oscA_level = 0.8f;
        WarpMode oscA_warpMode = WarpMode::Off;
        float oscA_warpAmt = 0.0f;

        // Osc B
        bool oscB_enable = false;
        int oscB_table = 1;
        float oscB_pos = 0.0f;
        int oscB_oct = 0;
        int oscB_semi = 0;
        float oscB_fine = 0.0f;
        int oscB_unison = 1;
        float oscB_detune = 0.1f;
        float oscB_blend = 1.0f;
        float oscB_pan = 0.0f;
        float oscB_level = 0.8f;
        WarpMode oscB_warpMode = WarpMode::Off;
        float oscB_warpAmt = 0.0f;

        // Sub & Noise
        bool sub_enable = false;
        SubOscillator::Shape sub_shape = SubOscillator::Shape::Sine;
        int sub_oct = -1;
        float sub_pan = 0.0f;
        float sub_level = 0.0f;

        bool noise_enable = false;
        NoiseGenerator::Type noise_type = NoiseGenerator::Type::White;
        float noise_pan = 0.0f;
        float noise_level = 0.0f;

        // Filter
        bool filter_enable = true;
        FilterType filter_type = FilterType::LowPass12;
        float filter_cutoff = 2000.0f;
        float filter_res = 0.2f;
        float filter_drive = 0.0f;
        float filter_keytrack = 0.0f;
        bool filter_route_sub = true;
        bool filter_route_oscA = true;
        bool filter_route_oscB = true;
        bool filter_route_noise = true;

        // Envelopes (A, H, D, S, R, Tension)
        float env1_a = 0.01f, env1_h = 0.0f, env1_d = 0.3f, env1_s = 0.8f, env1_r = 0.2f, env1_tension = 0.0f;
        float env2_a = 0.01f, env2_h = 0.0f, env2_d = 0.4f, env2_s = 0.3f, env2_r = 0.3f, env2_tension = 0.0f;
        float env3_a = 0.01f, env3_h = 0.0f, env3_d = 0.5f, env3_s = 0.5f, env3_r = 0.5f, env3_tension = 0.0f;

        // Macros, Voicing & Master
        float macros[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float masterVol = 0.0f;
        bool voicing_mono = false;
        bool voicing_legato = false;
        int voicing_poly = 16;
        int voicing_pb_range = 2;
    };

    void updateParams(const EngineParams& params) {
        params_ = params;
    }

    VisualSnapshot getVisualSnapshot() noexcept {
        return visualSnapshotBuffer_.read();
    }

    int getActiveVoiceCount() const noexcept {
        int count = 0;
        for (const auto& v : voices_) {
            if (v.active) ++count;
        }
        return count;
    }

private:
    int allocateVoice(int midiNote = -1);
    void snapSmoothersToParams() noexcept;
    void handleMidiMessage(const juce::MidiMessage& msg, float& curPitchBend, float& curModWheel, ModSourceValues& modValues) noexcept;

    double sampleRate_ = 44100.0;
    uint32_t voiceTimestampCounter_ = 0;
    std::atomic<float> pitchBendNorm_{ 0.0f }; // normalized -1..+1, scaled by voicing_pb_range
    std::atomic<float> modWheel_{ 0.0f };
    std::atomic<bool> ignoreCC1ModWheel_{ false };
    float channelPressure_ = 0.0f;
    float glideTimeSec_ = 0.0f;
    float lastNotePitchHz_ = -1.0f;
    bool hasLastNote_ = false;
    bool sustainPedal_ = false;
    std::array<bool, 128> sustainedNotes_{};

    // Fixed-capacity held note stack for last-note-priority Mono / Legato (zero audio-thread allocations)
    static constexpr int kMaxHeldNotes = 32;
    std::array<int, kMaxHeldNotes> heldNotes_{};
    int heldNoteCount_ = 0;

    std::array<SynthVoice, kMaxPolyphony> voices_;

    WavetableBank wtBank_;
    ModulationMatrix modMatrix_;
    EffectsChain fxChain_;

    LFOEngine lfo1_;
    LFOEngine lfo2_;
    LFOEngine lfo3_;

    EngineParams params_;
    bool smoothersInitialized_ = false;
    juce::SmoothedValue<float> smOscAPos_{ 0.0f };
    juce::SmoothedValue<float> smOscAWarp_{ 0.0f };
    juce::SmoothedValue<float> smOscALevel_{ 0.8f };
    juce::SmoothedValue<float> smOscAPan_{ 0.0f };
    juce::SmoothedValue<float> smOscBPos_{ 0.0f };
    juce::SmoothedValue<float> smOscBWarp_{ 0.0f };
    juce::SmoothedValue<float> smOscBLevel_{ 0.8f };
    juce::SmoothedValue<float> smOscBPan_{ 0.0f };
    juce::SmoothedValue<float> smSubLevel_{ 0.0f };
    juce::SmoothedValue<float> smNoiseLevel_{ 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> smFilterCutoff_{ 2000.0f };
    juce::SmoothedValue<float> smFilterRes_{ 0.2f };
    juce::SmoothedValue<float> smFilterDrive_{ 0.0f };
    std::array<juce::SmoothedValue<float>, kNumMacros> smMacros_{};

    TripleBuffer<VisualSnapshot> visualSnapshotBuffer_;
};

} // namespace vexel
