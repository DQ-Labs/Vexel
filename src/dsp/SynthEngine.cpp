#include "SynthEngine.h"
#include <cmath>
#include <algorithm>

namespace vexel {

SynthEngine::SynthEngine() {
    lfo1_.setShape(LFOShape::CustomSpline);
    lfo1_.setRateHz(1.5f);
    lfo2_.setShape(LFOShape::CustomSpline);
    lfo2_.setRateHz(0.5f);
    lfo3_.setShape(LFOShape::CustomSpline);
    lfo3_.setRateHz(2.0f);
}

void SynthEngine::prepare(double sampleRate, int maxBlockSize) {
    sampleRate_ = std::max(8000.0, sampleRate);

    for (auto& v : voices_) {
        v.oscA.prepare(sampleRate_);
        v.oscB.prepare(sampleRate_);
        v.sub.prepare(sampleRate_);
        v.noise.prepare(sampleRate_);
        v.filter.prepare(sampleRate_);
        v.env1.prepare(sampleRate_);
        v.env2.prepare(sampleRate_);
        v.env3.prepare(sampleRate_);
    }

    lfo1_.prepare(sampleRate_);
    lfo2_.prepare(sampleRate_);
    lfo3_.prepare(sampleRate_);
    fxChain_.prepare(sampleRate_, maxBlockSize);

    constexpr double kSmoothSec = 0.008;
    for (auto& v : voices_) {
        v.smAftertouch.reset(sampleRate_, kSmoothSec);
    }
    smOscAPos_.reset(sampleRate_, kSmoothSec);
    smOscAWarp_.reset(sampleRate_, kSmoothSec);
    smOscALevel_.reset(sampleRate_, kSmoothSec);
    smOscAPan_.reset(sampleRate_, kSmoothSec);
    smOscBPos_.reset(sampleRate_, kSmoothSec);
    smOscBWarp_.reset(sampleRate_, kSmoothSec);
    smOscBLevel_.reset(sampleRate_, kSmoothSec);
    smOscBPan_.reset(sampleRate_, kSmoothSec);
    smSubLevel_.reset(sampleRate_, kSmoothSec);
    smNoiseLevel_.reset(sampleRate_, kSmoothSec);
    smFilterCutoff_.reset(sampleRate_, kSmoothSec);
    smFilterRes_.reset(sampleRate_, kSmoothSec);
    smFilterDrive_.reset(sampleRate_, kSmoothSec);
    for (auto& sm : smMacros_) {
        sm.reset(sampleRate_, kSmoothSec);
    }
    smoothersInitialized_ = true;

    reset();
}

void SynthEngine::snapSmoothersToParams() noexcept {
    smOscAPos_.setCurrentAndTargetValue(params_.oscA_pos);
    smOscAWarp_.setCurrentAndTargetValue(params_.oscA_warpAmt);
    smOscALevel_.setCurrentAndTargetValue(params_.oscA_level);
    smOscAPan_.setCurrentAndTargetValue(params_.oscA_pan);
    smOscBPos_.setCurrentAndTargetValue(params_.oscB_pos);
    smOscBWarp_.setCurrentAndTargetValue(params_.oscB_warpAmt);
    smOscBLevel_.setCurrentAndTargetValue(params_.oscB_level);
    smOscBPan_.setCurrentAndTargetValue(params_.oscB_pan);
    smSubLevel_.setCurrentAndTargetValue(params_.sub_level);
    smNoiseLevel_.setCurrentAndTargetValue(params_.noise_level);
    smFilterCutoff_.setCurrentAndTargetValue(std::clamp(params_.filter_cutoff, 20.0f, 20000.0f));
    smFilterRes_.setCurrentAndTargetValue(params_.filter_res);
    smFilterDrive_.setCurrentAndTargetValue(params_.filter_drive);
    for (int i = 0; i < kNumMacros; ++i) {
        smMacros_[static_cast<size_t>(i)].setCurrentAndTargetValue(params_.macros[i]);
    }
}

void SynthEngine::reset() {
    for (auto& v : voices_) {
        v.active = false;
        v.midiNote = -1;
        v.stealFadeGain = 0.0f;
        v.lastOutL = 0.0f;
        v.lastOutR = 0.0f;
        v.oscA.reset();
        v.oscB.reset();
        v.sub.reset();
        v.noise.reset();
        v.filter.reset();
        v.env1.reset();
        v.env2.reset();
        v.env3.reset();
        v.lfoPhase_.fill(0.0f);
        v.lfoStopped_.fill(false);
        v.smAftertouch.setCurrentAndTargetValue(0.0f);
        v.aftertouchVal = 0.0f;
    }
    lfo1_.reset();
    lfo2_.reset();
    lfo3_.reset();
    fxChain_.reset();
    channelPressure_ = 0.0f;
    hasLastNote_ = false;
    sustainedNotes_.fill(false);
    heldNoteCount_ = 0;
    snapSmoothersToParams();
}

void SynthEngine::setPitchBend(float bendFactor) {
    pitchBendNorm_.store(std::clamp(bendFactor, -1.0f, 1.0f), std::memory_order_relaxed);
}

void SynthEngine::setModWheel(float wheel01) {
    modWheel_.store(std::clamp(wheel01, 0.0f, 1.0f), std::memory_order_relaxed);
}

void SynthEngine::setChannelPressure(float pressure01) noexcept {
    channelPressure_ = std::clamp(pressure01, 0.0f, 1.0f);
    for (auto& v : voices_) {
        if (v.active) {
            v.smAftertouch.setTargetValue(channelPressure_);
        }
    }
}

void SynthEngine::setPolyAftertouch(int midiNote, float pressure01) noexcept {
    const float clamped = std::clamp(pressure01, 0.0f, 1.0f);
    for (auto& v : voices_) {
        if (v.active && v.midiNote == midiNote) {
            v.smAftertouch.setTargetValue(clamped);
        }
    }
}

void SynthEngine::setGlideTime(float glideSec) {
    glideTimeSec_ = std::clamp(glideSec, 0.0f, 2.0f);
}

int SynthEngine::allocateVoice(int midiNote) {
    int maxPoly = params_.voicing_mono ? 1 : std::clamp(params_.voicing_poly, 1, kMaxPolyphony);

    // 0. Reuse voice if the same note is already sounding (prevents voice stacking)
    if (midiNote >= 0) {
        for (int i = 0; i < maxPoly; ++i) {
            if (voices_[static_cast<size_t>(i)].active && voices_[static_cast<size_t>(i)].midiNote == midiNote) {
                return i;
            }
        }
    }

    // 1. Look for inactive voice within polyphony limit
    for (int i = 0; i < maxPoly; ++i) {
        if (!voices_[static_cast<size_t>(i)].active) {
            return i;
        }
    }

    // 2. Look for voice in release state
    int oldestReleaseIdx = -1;
    uint32_t oldestReleaseTime = 0xFFFFFFFF;
    for (int i = 0; i < maxPoly; ++i) {
        if (voices_[static_cast<size_t>(i)].env1.getState() == EnvelopeState::Release) {
            if (voices_[static_cast<size_t>(i)].noteOnTimestamp < oldestReleaseTime) {
                oldestReleaseTime = voices_[static_cast<size_t>(i)].noteOnTimestamp;
                oldestReleaseIdx = i;
            }
        }
    }
    if (oldestReleaseIdx != -1) return oldestReleaseIdx;

    // 3. Steal oldest active voice within polyphony limit
    int oldestIdx = 0;
    uint32_t oldestTime = 0xFFFFFFFF;
    for (int i = 0; i < maxPoly; ++i) {
        if (voices_[static_cast<size_t>(i)].noteOnTimestamp < oldestTime) {
            oldestTime = voices_[static_cast<size_t>(i)].noteOnTimestamp;
            oldestIdx = i;
        }
    }
    return oldestIdx;
}

void SynthEngine::noteOn(int midiNote, float velocity) {
    // Re-striking a note while CC64 is down clears any pending sustained release for this pitch
    if (midiNote >= 0 && midiNote < 128) {
        sustainedNotes_[static_cast<size_t>(midiNote)] = false;
    }

    // Update fixed-capacity held-note stack (last-note priority for Mono / Legato)
    int existingPos = -1;
    for (int i = 0; i < heldNoteCount_; ++i) {
        if (heldNotes_[static_cast<size_t>(i)] == midiNote) {
            existingPos = i;
            break;
        }
    }
    if (existingPos >= 0) {
        for (int i = existingPos; i + 1 < heldNoteCount_; ++i) {
            heldNotes_[static_cast<size_t>(i)] = heldNotes_[static_cast<size_t>(i + 1)];
        }
        heldNotes_[static_cast<size_t>(heldNoteCount_ - 1)] = midiNote;
    } else if (heldNoteCount_ < kMaxHeldNotes) {
        heldNotes_[static_cast<size_t>(heldNoteCount_++)] = midiNote;
    } else {
        for (int i = 0; i + 1 < kMaxHeldNotes; ++i) {
            heldNotes_[static_cast<size_t>(i)] = heldNotes_[static_cast<size_t>(i + 1)];
        }
        heldNotes_[kMaxHeldNotes - 1] = midiNote;
    }

    float targetFreq = 440.0f * std::pow(2.0f, (midiNote - 69) / 12.0f);

    // Mono / Legato handling on voice 0
    if (params_.voicing_mono) {
        // Release any extra voices that were sounding before switching to mono
        for (size_t i = 1; i < voices_.size(); ++i) {
            if (voices_[i].active) {
                voices_[i].env1.noteOff();
                voices_[i].env2.noteOff();
                voices_[i].env3.noteOff();
            }
        }

        auto& v = voices_[0];
        bool isSoundingHeld = v.active && v.env1.getState() != EnvelopeState::Release && v.env1.getState() != EnvelopeState::Idle;
        if (params_.voicing_legato && isSoundingHeld) {
            // Legato pitch transition: glide smoothly without retriggering envelopes, phases, or per-voice LFOs
            v.midiNote = midiNote;
            v.velocity = velocity;
            v.noteOnTimestamp = ++voiceTimestampCounter_;
            v.targetPitchHz = targetFreq;
            if (glideTimeSec_ <= 0.001f) {
                v.currentPitchHz = targetFreq;
            }
            lastNotePitchHz_ = targetFreq;
            hasLastNote_ = true;
            return;
        }
    }

    bool anyVoiceActive = false;
    for (const auto& voice : voices_) {
        if (voice.active) {
            anyVoiceActive = true;
            break;
        }
    }

    int idx = allocateVoice(midiNote);
    auto& v = voices_[static_cast<size_t>(idx)];
    bool wasActive = v.active;
    bool wasDifferentNote = wasActive && (v.midiNote != midiNote);

    if (wasDifferentNote) {
        // Capture last output sample of the stolen voice for a 3ms anti-click decay tail
        // and clear resonant filter state so previous note energy doesn't bleed into the new note
        v.stealTailL = v.lastOutL;
        v.stealTailR = v.lastOutR;
        v.stealFadeGain = 1.0f;
        v.stealFadeStep = 1.0f / std::max(16.0f, static_cast<float>(sampleRate_ * 0.003));
        v.filter.reset();
        v.env1.reset();
        v.env2.reset();
        v.env3.reset();
    }

    v.active = true;
    v.midiNote = midiNote;
    v.velocity = velocity;
    v.noteOnTimestamp = ++voiceTimestampCounter_;
    v.targetPitchHz = targetFreq;
    v.smAftertouch.setCurrentAndTargetValue(0.0f);
    v.aftertouchVal = 0.0f;

    if (glideTimeSec_ > 0.001f && hasLastNote_) {
        v.currentPitchHz = lastNotePitchHz_;
    } else {
        v.currentPitchHz = targetFreq;
    }
    lastNotePitchHz_ = targetFreq;
    hasLastNote_ = true;

    // Keep phases when voice is already sounding (avoids retrigger/steal clicks, P1-6/N-12)
    if (!wasActive) {
        v.oscA.noteOn(0.0f, 1.0f);
        v.oscB.noteOn(0.0f, 1.0f);
        v.sub.noteOn();
    }

    v.env1.setParameters(params_.env1_a, params_.env1_h, params_.env1_d, params_.env1_s, params_.env1_r, params_.env1_tension);
    v.env2.setParameters(params_.env2_a, params_.env2_h, params_.env2_d, params_.env2_s, params_.env2_r, params_.env2_tension);
    v.env3.setParameters(params_.env3_a, params_.env3_h, params_.env3_d, params_.env3_s, params_.env3_r, params_.env3_tension);

    v.env1.noteOn();
    v.env2.noteOn();
    v.env3.noteOn();

    // Reset per-voice LFO phase for Trigger / Envelope modes
    v.lfoPhase_.fill(0.0f);
    v.lfoStopped_.fill(false);

    // Retrigger global LFOs on initial chord strike (used by idle telemetry / global FX modulation)
    if (!anyVoiceActive) {
        lfo1_.noteOn();
        lfo2_.noteOn();
        lfo3_.noteOn();
    }
}

void SynthEngine::noteOff(int midiNote) {
    // Remove note from physically held stack
    for (int i = 0; i < heldNoteCount_; ++i) {
        if (heldNotes_[static_cast<size_t>(i)] == midiNote) {
            for (int j = i; j + 1 < heldNoteCount_; ++j) {
                heldNotes_[static_cast<size_t>(j)] = heldNotes_[static_cast<size_t>(j + 1)];
            }
            --heldNoteCount_;
            break;
        }
    }

    // Mono / Legato last-note-priority return when another key is still held
    if (params_.voicing_mono && heldNoteCount_ > 0) {
        auto& v = voices_[0];
        if (v.active && v.midiNote == midiNote) {
            int fallbackNote = heldNotes_[static_cast<size_t>(heldNoteCount_ - 1)];
            float fallbackFreq = 440.0f * std::pow(2.0f, (fallbackNote - 69) / 12.0f);
            v.midiNote = fallbackNote;
            v.targetPitchHz = fallbackFreq;
            if (glideTimeSec_ <= 0.001f) {
                v.currentPitchHz = fallbackFreq;
            }
            lastNotePitchHz_ = fallbackFreq;
            if (!params_.voicing_legato) {
                v.env1.noteOn();
                v.env2.noteOn();
                v.env3.noteOn();
                v.lfoPhase_.fill(0.0f);
                v.lfoStopped_.fill(false);
            }
            return;
        }
    }

    if (sustainPedal_) {
        if (midiNote >= 0 && midiNote < 128) {
            sustainedNotes_[static_cast<size_t>(midiNote)] = true;
        }
        return;
    }

    for (auto& v : voices_) {
        if (v.active && v.midiNote == midiNote) {
            v.env1.noteOff();
            v.env2.noteOff();
            v.env3.noteOff();
        }
    }
}

void SynthEngine::setSustainPedal(bool down) {
    sustainPedal_ = down;
    if (!sustainPedal_) {
        for (int note = 0; note < 128; ++note) {
            if (sustainedNotes_[static_cast<size_t>(note)]) {
                sustainedNotes_[static_cast<size_t>(note)] = false;
                noteOff(note);
            }
        }
    }
}

void SynthEngine::allNotesOff() {
    for (auto& v : voices_) {
        if (v.active) {
            v.env1.noteOff();
            v.env2.noteOff();
            v.env3.noteOff();
        }
    }
    sustainedNotes_.fill(false);
    heldNoteCount_ = 0;
    hasLastNote_ = false;
}

void SynthEngine::allSoundOff() {
    for (auto& v : voices_) {
        v.active = false;
        v.midiNote = -1;
        v.env1.reset();
        v.env2.reset();
        v.env3.reset();
        v.smAftertouch.setCurrentAndTargetValue(0.0f);
        v.aftertouchVal = 0.0f;
    }
    channelPressure_ = 0.0f;
    sustainedNotes_.fill(false);
    heldNoteCount_ = 0;
    hasLastNote_ = false;
}

void SynthEngine::handleMidiMessage(const juce::MidiMessage& msg, float& curPitchBend, float& curModWheel, ModSourceValues& modValues) noexcept {
    if (msg.isNoteOn()) {
        noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
    } else if (msg.isNoteOff()) {
        noteOff(msg.getNoteNumber());
    } else if (msg.isPitchWheel()) {
        float pb = (msg.getPitchWheelValue() - 8192) / 8192.0f;
        setPitchBend(pb);
        curPitchBend = pb * static_cast<float>(std::clamp(params_.voicing_pb_range, 1, 24));
        modValues.pitchBend = pb;
    } else if (msg.isChannelPressure()) {
        setChannelPressure(msg.getChannelPressureValue() / 127.0f);
    } else if (msg.isAftertouch()) {
        setPolyAftertouch(msg.getNoteNumber(), msg.getAfterTouchValue() / 127.0f);
    } else if (msg.isController() && msg.getControllerNumber() == 1 && !ignoreCC1ModWheel_.load(std::memory_order_relaxed)) { // Mod Wheel
        float mw = msg.getControllerValue() / 127.0f;
        setModWheel(mw);
        curModWheel = mw;
        modValues.modWheel = mw;
    } else if (msg.isController() && msg.getControllerNumber() == 64) { // Sustain Pedal (CC64)
        setSustainPedal(msg.getControllerValue() >= 64);
    } else if (msg.isAllSoundOff()) { // CC 120
        allSoundOff();
    } else if (msg.isAllNotesOff()) { // CC 123
        allNotesOff();
    }
}

void SynthEngine::renderBlock(juce::AudioBuffer<float>& outputBuffer, juce::MidiBuffer& midiMessages, double bpm) {
    int numSamples = outputBuffer.getNumSamples();
    if (numSamples <= 0 || outputBuffer.getNumChannels() <= 0) {
        return;
    }
    outputBuffer.clear();

    if (!smoothersInitialized_) {
        snapSmoothersToParams();
        smoothersInitialized_ = true;
    }

    // Sync lock-free triple-buffered DSP state once per block on the audio thread
    wtBank_.syncForAudioBlock();
    modMatrix_.syncForAudioBlock();
    lfo1_.syncForAudioBlock();
    lfo2_.syncForAudioBlock();
    lfo3_.syncForAudioBlock();

    // Update smoothed parameter targets once per block
    smOscAPos_.setTargetValue(params_.oscA_pos);
    smOscAWarp_.setTargetValue(params_.oscA_warpAmt);
    smOscALevel_.setTargetValue(params_.oscA_level);
    smOscAPan_.setTargetValue(params_.oscA_pan);
    smOscBPos_.setTargetValue(params_.oscB_pos);
    smOscBWarp_.setTargetValue(params_.oscB_warpAmt);
    smOscBLevel_.setTargetValue(params_.oscB_level);
    smOscBPan_.setTargetValue(params_.oscB_pan);
    smSubLevel_.setTargetValue(params_.sub_level);
    smNoiseLevel_.setTargetValue(params_.noise_level);
    smFilterCutoff_.setTargetValue(std::clamp(params_.filter_cutoff, 20.0f, 20000.0f));
    smFilterRes_.setTargetValue(params_.filter_res);
    smFilterDrive_.setTargetValue(params_.filter_drive);
    for (int i = 0; i < kNumMacros; ++i) {
        smMacros_[static_cast<size_t>(i)].setTargetValue(params_.macros[i]);
    }

    // Update tempo-synced LFO rates from host BPM (fixes P1-1)
    lfo1_.updateTempo(bpm);
    lfo2_.updateTempo(bpm);
    lfo3_.updateTempo(bpm);

    // Push latest AHDSR + Tension parameters to active voices every block (fixes P1-7)
    for (auto& v : voices_) {
        if (v.active) {
            v.env1.setParameters(params_.env1_a, params_.env1_h, params_.env1_d, params_.env1_s, params_.env1_r, params_.env1_tension);
            v.env2.setParameters(params_.env2_a, params_.env2_h, params_.env2_d, params_.env2_s, params_.env2_r, params_.env2_tension);
            v.env3.setParameters(params_.env3_a, params_.env3_h, params_.env3_d, params_.env3_s, params_.env3_r, params_.env3_tension);
        }
    }

    auto midiIterator = midiMessages.findNextSamplePosition(0);

    float curPitchBendNorm = pitchBendNorm_.load(std::memory_order_relaxed);
    float curPitchBend = curPitchBendNorm * static_cast<float>(std::clamp(params_.voicing_pb_range, 1, 24));
    float curModWheel = modWheel_.load(std::memory_order_relaxed);

    ModSourceValues modValues;
    for (int i = 0; i < kNumMacros; ++i) modValues.macros[i] = smMacros_[static_cast<size_t>(i)].getCurrentValue();
    modValues.modWheel = curModWheel;
    modValues.pitchBend = curPitchBendNorm;
    modValues.aftertouch = 0.0f;

    const bool isStereo = (outputBuffer.getNumChannels() > 1);
    float* outL = outputBuffer.getWritePointer(0);
    float* outR = isStereo ? outputBuffer.getWritePointer(1) : nullptr;

    // 16-sample control-rate sub-blocks split at exact MIDI event positions:
    // eliminates ~16x transcendental math (pow/tan/log2) & mod-matrix overhead while keeping
    // sample-accurate MIDI timing, sample-accurate amp envelopes, and cache-hot voice loops.
    constexpr int kControlBlockSize = 16;
    float lastLfo1Val = lfo1_.getCurrentValue();
    float lastLfo2Val = lfo2_.getCurrentValue();
    float lastLfo3Val = lfo3_.getCurrentValue();

    int s = 0;
    while (s < numSamples) {
        // Process all MIDI events at samplePosition <= s (updates pitch bend & mod wheel intra-block)
        while (midiIterator != midiMessages.cend() && (*midiIterator).samplePosition <= s) {
            handleMidiMessage((*midiIterator).getMessage(), curPitchBend, curModWheel, modValues);
            ++midiIterator;
        }

        int subEnd = std::min(numSamples, s + kControlBlockSize);
        if (midiIterator != midiMessages.cend()) {
            int nextMidiPos = (*midiIterator).samplePosition;
            if (nextMidiPos > s && nextMidiPos < subEnd) {
                subEnd = nextMidiPos;
            }
        }
        int subLen = subEnd - s;

        // Advance smoothed parameters to the end of this control sub-block
        auto advanceSmooth = [subLen](auto& smoother) noexcept -> float {
            if (subLen > 1) smoother.skip(subLen - 1);
            return smoother.getNextValue();
        };
        float baseOscAPos   = advanceSmooth(smOscAPos_);
        float baseOscAWarp  = advanceSmooth(smOscAWarp_);
        float baseOscALevel = advanceSmooth(smOscALevel_);
        float baseOscAPan   = advanceSmooth(smOscAPan_);
        float baseOscBPos   = advanceSmooth(smOscBPos_);
        float baseOscBWarp  = advanceSmooth(smOscBWarp_);
        float baseOscBLevel = advanceSmooth(smOscBLevel_);
        float baseOscBPan   = advanceSmooth(smOscBPan_);
        float baseSubLevel  = advanceSmooth(smSubLevel_);
        float baseNoiseLvl  = advanceSmooth(smNoiseLevel_);
        float baseCutoff    = advanceSmooth(smFilterCutoff_);
        float baseRes       = advanceSmooth(smFilterRes_);
        float baseDrive     = advanceSmooth(smFilterDrive_);
        for (int i = 0; i < kNumMacros; ++i) {
            modValues.macros[i] = advanceSmooth(smMacros_[static_cast<size_t>(i)]);
        }

        // Advance global LFOs sample-accurately across this sub-block
        for (int i = 0; i < subLen; ++i) {
            lastLfo1Val = lfo1_.processSample();
            lastLfo2Val = lfo2_.processSample();
            lastLfo3Val = lfo3_.processSample();
        }
        modValues.lfo[0] = lastLfo1Val;
        modValues.lfo[1] = lastLfo2Val;
        modValues.lfo[2] = lastLfo3Val;

        const float glideAlpha = (glideTimeSec_ > 0.001f)
            ? std::min(1.0f, static_cast<float>(subLen) / static_cast<float>(sampleRate_ * glideTimeSec_))
            : 1.0f;

        // Voice-outer, sample-inner loop over the 16-sample sub-block
        for (auto& v : voices_) {
            if (!v.active) continue;

            // Glide / portamento step
            if (glideAlpha < 1.0f) {
                v.currentPitchHz += (v.targetPitchHz - v.currentPitchHz) * glideAlpha;
            } else {
                v.currentPitchHz = v.targetPitchHz;
            }

            // Control-rate modulation snapshot for this voice (per-voice LFO phase & smoothed aftertouch)
            modValues.env[0] = v.env1.getCurrentValue();
            modValues.env[1] = v.env2.getCurrentValue();
            modValues.env[2] = v.env3.getCurrentValue();
            modValues.velocity = v.velocity;
            v.aftertouchVal = advanceSmooth(v.smAftertouch);
            modValues.aftertouch = v.aftertouchVal;
            modValues.lfo[0] = (lfo1_.getMode() == LFOMode::Free)
                ? lastLfo1Val
                : lfo1_.advanceExternalPhase(v.lfoPhase_[0], v.lfoStopped_[0], subLen);
            modValues.lfo[1] = (lfo2_.getMode() == LFOMode::Free)
                ? lastLfo2Val
                : lfo2_.advanceExternalPhase(v.lfoPhase_[1], v.lfoStopped_[1], subLen);
            modValues.lfo[2] = (lfo3_.getMode() == LFOMode::Free)
                ? lastLfo3Val
                : lfo3_.advanceExternalPhase(v.lfoPhase_[2], v.lfoStopped_[2], subLen);

            // Only evaluate pitch/mod/mip for enabled modules
            float pitchHzA = 0.0f, wtPosA = 0.0f, warpA = 0.0f, levelA = 0.0f;
            if (params_.oscA_enable) {
                float oscAPitchMod = modMatrix_.getModulationOffsetAudio(ModDest::OscA_Pitch, modValues);
                float totalStA = params_.oscA_oct * 12.0f + params_.oscA_semi + params_.oscA_fine * 0.01f + curPitchBend + oscAPitchMod * 24.0f;
                pitchHzA = v.currentPitchHz * std::pow(2.0f, totalStA / 12.0f);
                wtPosA = std::clamp(baseOscAPos + modMatrix_.getModulationOffsetAudio(ModDest::OscA_WTPos, modValues), 0.0f, 1.0f);
                warpA = std::clamp(baseOscAWarp + modMatrix_.getModulationOffsetAudio(ModDest::OscA_Warp, modValues), 0.0f, 1.0f);
                levelA = std::clamp(baseOscALevel + modMatrix_.getModulationOffsetAudio(ModDest::OscA_Level, modValues), 0.0f, 1.0f);
                float panA = std::clamp(baseOscAPan + modMatrix_.getModulationOffsetAudio(ModDest::OscA_Pan, modValues), -1.0f, 1.0f);
                v.oscA.prepareSubBlock(pitchHzA, params_.oscA_unison, params_.oscA_detune, params_.oscA_blend, panA, params_.oscA_warpMode, warpA);
            }

            float pitchHzB = 0.0f, wtPosB = 0.0f, warpB = 0.0f, levelB = 0.0f;
            if (params_.oscB_enable) {
                float oscBPitchMod = modMatrix_.getModulationOffsetAudio(ModDest::OscB_Pitch, modValues);
                float totalStB = params_.oscB_oct * 12.0f + params_.oscB_semi + params_.oscB_fine * 0.01f + curPitchBend + oscBPitchMod * 24.0f;
                pitchHzB = v.currentPitchHz * std::pow(2.0f, totalStB / 12.0f);
                wtPosB = std::clamp(baseOscBPos + modMatrix_.getModulationOffsetAudio(ModDest::OscB_WTPos, modValues), 0.0f, 1.0f);
                warpB = std::clamp(baseOscBWarp + modMatrix_.getModulationOffsetAudio(ModDest::OscB_Warp, modValues), 0.0f, 1.0f);
                levelB = std::clamp(baseOscBLevel + modMatrix_.getModulationOffsetAudio(ModDest::OscB_Level, modValues), 0.0f, 1.0f);
                float panB = std::clamp(baseOscBPan + modMatrix_.getModulationOffsetAudio(ModDest::OscB_Pan, modValues), -1.0f, 1.0f);
                v.oscB.prepareSubBlock(pitchHzB, params_.oscB_unison, params_.oscB_detune, params_.oscB_blend, panB, params_.oscB_warpMode, warpB);
            }

            float levelSub = 0.0f, subPitchBase = 0.0f;
            if (params_.sub_enable) {
                levelSub = std::clamp(baseSubLevel + modMatrix_.getModulationOffsetAudio(ModDest::Sub_Level, modValues), 0.0f, 1.0f);
                subPitchBase = v.currentPitchHz * std::pow(2.0f, (curPitchBend + params_.oscA_oct * 12.0f) / 12.0f);
            }

            float levelNoise = 0.0f;
            if (params_.noise_enable) {
                levelNoise = std::clamp(baseNoiseLvl + modMatrix_.getModulationOffsetAudio(ModDest::Noise_Level, modValues), 0.0f, 1.0f);
            }

            if (params_.filter_enable) {
                float cutoffMod = modMatrix_.getModulationOffsetAudio(ModDest::Filter_Cutoff, modValues);
                float keytrackOctaves = ((static_cast<float>(v.midiNote) - 60.0f) / 12.0f) * params_.filter_keytrack;
                float modulatedCutoff = std::clamp(baseCutoff * std::pow(2.0f, (cutoffMod * 4.0f) + keytrackOctaves), 20.0f, 20000.0f);
                float resMod = std::clamp(baseRes + modMatrix_.getModulationOffsetAudio(ModDest::Filter_Resonance, modValues), 0.0f, 0.98f);
                float driveMod = std::clamp(baseDrive + modMatrix_.getModulationOffsetAudio(ModDest::Filter_Drive, modValues) * 24.0f, 0.0f, 36.0f);
                v.filter.setParameters(params_.filter_type, modulatedCutoff, resMod, driveMod);
            }

            // Inner sample loop (zero pow/tan/log2/modMatrix lookups)
            for (int i = 0; i < subLen; ++i) {
                float env1Val = v.env1.processSample();
                if (!v.env1.isActive()) {
                    v.active = false;
                    break;
                }
                v.env2.processSample();
                v.env3.processSample();

                StereoSample sampleA{ 0.0f, 0.0f };
                if (params_.oscA_enable) {
                    sampleA = v.oscA.processSamplePrepared(wtBank_, params_.oscA_table, pitchHzA, wtPosA, params_.oscA_warpMode, warpA, 0.0f);
                    sampleA.left  *= levelA;
                    sampleA.right *= levelA;
                }

                StereoSample sampleB{ 0.0f, 0.0f };
                if (params_.oscB_enable) {
                    float fmFromA = 0.5f * (sampleA.left + sampleA.right);
                    sampleB = v.oscB.processSamplePrepared(wtBank_, params_.oscB_table, pitchHzB, wtPosB, params_.oscB_warpMode, warpB, fmFromA);
                    sampleB.left  *= levelB;
                    sampleB.right *= levelB;
                }

                StereoSample sampleSub = params_.sub_enable
                    ? v.sub.processSample(subPitchBase, params_.sub_shape, params_.sub_oct, params_.sub_pan, levelSub)
                    : StereoSample{ 0.0f, 0.0f };

                StereoSample sampleNoise = params_.noise_enable
                    ? v.noise.processSample(params_.noise_type, params_.noise_pan, levelNoise)
                    : StereoSample{ 0.0f, 0.0f };

                // Route S / A / B / N sources selectively through Filter 1 or bypass around it
                float filteredL = 0.0f, filteredR = 0.0f;
                float bypassL = 0.0f, bypassR = 0.0f;

                if (params_.filter_route_oscA) { filteredL += sampleA.left; filteredR += sampleA.right; }
                else                           { bypassL   += sampleA.left; bypassR   += sampleA.right; }

                if (params_.filter_route_oscB) { filteredL += sampleB.left; filteredR += sampleB.right; }
                else                           { bypassL   += sampleB.left; bypassR   += sampleB.right; }

                if (params_.filter_route_sub)  { filteredL += sampleSub.left; filteredR += sampleSub.right; }
                else                           { bypassL   += sampleSub.left; bypassR   += sampleSub.right; }

                if (params_.filter_route_noise){ filteredL += sampleNoise.left; filteredR += sampleNoise.right; }
                else                           { bypassL   += sampleNoise.left; bypassR   += sampleNoise.right; }

                if (params_.filter_enable) {
                    v.filter.process(filteredL, filteredR);
                }

                float voiceL = filteredL + bypassL;
                float voiceR = filteredR + bypassR;

                float ampGain = env1Val * v.velocity;
                float vOutL = voiceL * ampGain;
                float vOutR = voiceR * ampGain;

                if (v.stealFadeGain > 0.0f) {
                    vOutL += v.stealTailL * v.stealFadeGain;
                    vOutR += v.stealTailR * v.stealFadeGain;
                    v.stealFadeGain = std::max(0.0f, v.stealFadeGain - v.stealFadeStep);
                }

                v.lastOutL = vOutL;
                v.lastOutR = vOutR;

                int idx = s + i;
                if (isStereo) {
                    outL[idx] += vOutL * 0.25f; // -12 dB polyphonic summing headroom
                    outR[idx] += vOutR * 0.25f;
                } else {
                    outL[idx] += 0.5f * (vOutL + vOutR) * 0.25f;
                }
            }
        }

        s = subEnd;
    }

    // Drain any remaining MIDI events positioned at or beyond block end
    while (midiIterator != midiMessages.cend()) {
        handleMidiMessage((*midiIterator).getMessage(), curPitchBend, curModWheel, modValues);
        ++midiIterator;
    }

    // Build visual telemetry & global FX modulation using the most recently triggered active voice
    VisualSnapshot snap;
    int activeCount = 0;
    int newestVoiceIdx = -1;
    uint32_t newestTimestamp = 0;
    float maxActiveAftertouch = 0.0f;
    for (size_t vi = 0; vi < voices_.size(); ++vi) {
        if (voices_[vi].active) {
            ++activeCount;
            maxActiveAftertouch = std::max(maxActiveAftertouch, voices_[vi].aftertouchVal);
            if (newestVoiceIdx < 0 || voices_[vi].noteOnTimestamp >= newestTimestamp) {
                newestTimestamp = voices_[vi].noteOnTimestamp;
                newestVoiceIdx = static_cast<int>(vi);
            }
        }
    }

    for (int i = 0; i < kNumMacros; ++i) {
        modValues.macros[i] = smMacros_[static_cast<size_t>(i)].getCurrentValue();
    }
    modValues.aftertouch = maxActiveAftertouch;
    modValues.lfo[0] = lastLfo1Val;
    modValues.lfo[1] = lastLfo2Val;
    modValues.lfo[2] = lastLfo3Val;
    if (newestVoiceIdx >= 0) {
        auto& nv = voices_[static_cast<size_t>(newestVoiceIdx)];
        modValues.env[0] = nv.env1.getCurrentValue();
        modValues.env[1] = nv.env2.getCurrentValue();
        modValues.env[2] = nv.env3.getCurrentValue();
        modValues.velocity = nv.velocity;
        if (lfo1_.getMode() != LFOMode::Free) modValues.lfo[0] = lfo1_.evaluateAtPhase(nv.lfoPhase_[0]);
        if (lfo2_.getMode() != LFOMode::Free) modValues.lfo[1] = lfo2_.evaluateAtPhase(nv.lfoPhase_[1]);
        if (lfo3_.getMode() != LFOMode::Free) modValues.lfo[2] = lfo3_.evaluateAtPhase(nv.lfoPhase_[2]);

        snap.env1_state = nv.env1.getState();
        snap.env1_stageProgress = nv.env1.getStageProgress();
        snap.env1_progress = nv.env1.getVisualProgress();
        snap.env1_val = nv.env1.getCurrentValue();

        snap.env2_state = nv.env2.getState();
        snap.env2_stageProgress = nv.env2.getStageProgress();
        snap.env2_val = nv.env2.getCurrentValue();

        snap.env3_state = nv.env3.getState();
        snap.env3_stageProgress = nv.env3.getStageProgress();
        snap.env3_val = nv.env3.getCurrentValue();

        snap.lfo1_phase = (lfo1_.getMode() == LFOMode::Free) ? lfo1_.getPhase() : nv.lfoPhase_[0];
        snap.lfo1_val = modValues.lfo[0];
        snap.lfo2_phase = (lfo2_.getMode() == LFOMode::Free) ? lfo2_.getPhase() : nv.lfoPhase_[1];
        snap.lfo3_phase = (lfo3_.getMode() == LFOMode::Free) ? lfo3_.getPhase() : nv.lfoPhase_[2];
    } else {
        modValues.env[0] = modValues.env[1] = modValues.env[2] = 0.0f;
        modValues.velocity = 0.0f;
        snap.lfo1_phase = lfo1_.getPhase();
        snap.lfo1_val = lastLfo1Val;
        snap.lfo2_phase = lfo2_.getPhase();
        snap.lfo3_phase = lfo3_.getPhase();
    }

    snap.activeVoiceCount = activeCount;
    snap.oscA_basePos = params_.oscA_pos;
    snap.oscA_modPos = std::clamp(params_.oscA_pos + modMatrix_.getModulationOffsetAudio(ModDest::OscA_WTPos, modValues), 0.0f, 1.0f);
    snap.oscB_basePos = params_.oscB_pos;
    snap.oscB_modPos = std::clamp(params_.oscB_pos + modMatrix_.getModulationOffsetAudio(ModDest::OscB_WTPos, modValues), 0.0f, 1.0f);

    snap.filter_baseCutoff = params_.filter_cutoff;
    float cutoffMod = modMatrix_.getModulationOffsetAudio(ModDest::Filter_Cutoff, modValues);
    snap.filter_modCutoff = std::clamp(params_.filter_cutoff * std::pow(2.0f, cutoffMod * 4.0f), 20.0f, 20000.0f);
    snap.filter_res = params_.filter_res;
    snap.filter_modRes = std::clamp(params_.filter_res + modMatrix_.getModulationOffsetAudio(ModDest::Filter_Resonance, modValues), 0.0f, 0.98f);
    snap.filter_type = params_.filter_type;

    for (size_t di = 1; di < static_cast<size_t>(ModDest::Count); ++di) {
        snap.liveModOffsets[di] = modMatrix_.getModulationOffsetAudio(static_cast<ModDest>(di), modValues);
    }

    // Process master effects with global modulation (N-8)
    float modDistDrive = modMatrix_.getModulationOffsetAudio(ModDest::FX_DistortionDrive, modValues) * 24.0f;
    float modChorusDepth = modMatrix_.getModulationOffsetAudio(ModDest::FX_ChorusDepth, modValues);
    float modDelayMix = modMatrix_.getModulationOffsetAudio(ModDest::FX_DelayMix, modValues);
    float modReverbMix = modMatrix_.getModulationOffsetAudio(ModDest::FX_ReverbMix, modValues);
    fxChain_.setModulation(modDistDrive, modChorusDepth, modDelayMix, modReverbMix);

    fxChain_.setMasterVolume(params_.masterVol);
    fxChain_.process(outputBuffer);

    // Copy latest oscilloscope samples to snapshot and atomically publish
    fxChain_.copyScopeSamples(snap.scopeSamples.data(), static_cast<int>(snap.scopeSamples.size()));
    visualSnapshotBuffer_.write(snap);
}

} // namespace vexel
