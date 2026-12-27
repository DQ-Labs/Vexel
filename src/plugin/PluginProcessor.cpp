#include "PluginProcessor.h"
#include <algorithm>
#include <cmath>

namespace vexel {

namespace {
struct ScopedSuppressModified {
    std::atomic<int>& depth;
    explicit ScopedSuppressModified(std::atomic<int>& d) noexcept : depth(d) {
        depth.fetch_add(1, std::memory_order_acq_rel);
    }
    ~ScopedSuppressModified() noexcept {
        depth.fetch_sub(1, std::memory_order_acq_rel);
    }
};

struct ScopedSuppressUndo {
    std::atomic<int>& depth;
    explicit ScopedSuppressUndo(std::atomic<int>& d) noexcept : depth(d) {
        depth.fetch_add(1, std::memory_order_acq_rel);
    }
    ~ScopedSuppressUndo() noexcept {
        depth.fetch_sub(1, std::memory_order_acq_rel);
    }
};

std::vector<LFONode> sanitizeLfoNodes(std::vector<LFONode> nodes) {
    if (nodes.size() > LFOEngine::kMaxNodes) {
        nodes.resize(LFOEngine::kMaxNodes);
    }
    for (auto& n : nodes) {
        n.x       = std::isfinite(n.x)       ? std::clamp(n.x, 0.0f, 1.0f)         : 0.0f;
        n.y       = std::isfinite(n.y)       ? std::clamp(n.y, 0.0f, 1.0f)         : 0.5f;
        n.tension = std::isfinite(n.tension) ? std::clamp(n.tension, -0.95f, 0.95f) : 0.0f;
    }
    std::stable_sort(nodes.begin(), nodes.end(), [](const LFONode& a, const LFONode& b) {
        return a.x < b.x;
    });
    if (nodes.size() >= 2) {
        nodes.front().x = 0.0f;
        nodes.back().x = 1.0f;
    }
    return nodes;
}
} // namespace

VexelAudioProcessor::VexelAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "Parameters", ParameterHelper::createParameterLayout()) {
    for (size_t i = 0; i < kMaxMappedParams; ++i) {
        pendingMidiParamNorm_[i].store(0.0f, std::memory_order_relaxed);
        pendingMidiParamDirty_[i].store(0, std::memory_order_relaxed);
    }
    cacheParameterPointers();
    buildMappedParamTable();
    loadGlobalScaleSetting();
    loadGlobalMidiSettings();
    loadFavoritePresets();
    loadDefaultMidiMap();
    initPresets();
    for (auto* p : getParameters()) {
        if (p != nullptr) {
            p->addListener(this);
        }
    }
    loadPresetByIndex(0, false);
    resetUndoHistory();
}

VexelAudioProcessor::~VexelAudioProcessor() {
    for (auto* p : getParameters()) {
        if (p != nullptr) {
            p->removeListener(this);
        }
    }
}

void VexelAudioProcessor::parameterValueChanged(int, float) {
    if (suppressModifiedDepth_.load(std::memory_order_acquire) == 0) {
        bool wasModified = patchModified_.exchange(true, std::memory_order_acq_rel);
        if (!wasModified) {
            notifyNonParamStateChanged();
        }
    }
}

void VexelAudioProcessor::parameterGestureChanged(int, bool gestureIsStarting) {
    if (suppressUndoDepth_.load(std::memory_order_acquire) > 0) {
        return;
    }
    if (gestureIsStarting) {
        activeGestureCount_.fetch_add(1, std::memory_order_acq_rel);
    } else {
        int prev = activeGestureCount_.fetch_sub(1, std::memory_order_acq_rel);
        if (prev <= 1) {
            activeGestureCount_.store(0, std::memory_order_release);
            commitUndoSnapshot();
        }
    }
}

void VexelAudioProcessor::markPatchModified() noexcept {
    if (suppressModifiedDepth_.load(std::memory_order_acquire) == 0) {
        patchModified_.store(true, std::memory_order_release);
    }
    notifyNonParamStateChanged();
}

juce::String VexelAudioProcessor::getMissingWavetableWarning() const {
    const juce::ScopedLock sl(presetsLock_);
    return missingWavetableWarning_;
}

void VexelAudioProcessor::clearMissingWavetableWarning() {
    setMissingWavetableWarning({});
}

void VexelAudioProcessor::setMissingWavetableWarning(const juce::String& warning) {
    bool changed = false;
    {
        const juce::ScopedLock sl(presetsLock_);
        if (missingWavetableWarning_ != warning) {
            missingWavetableWarning_ = warning;
            changed = true;
        }
    }
    if (changed) {
        notifyNonParamStateChanged();
    }
}

void VexelAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    maxBlockSize_ = std::max(64, samplesPerBlock);
    chunkMidiBuffer_.ensureSize(4096);
    synthEngine_.prepare(sampleRate, maxBlockSize_);
    syncParametersToEngine();
}

void VexelAudioProcessor::releaseResources() {
    synthEngine_.reset();
}

bool VexelAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return true;
}

void VexelAudioProcessor::cacheParameterPointers() {
    auto getPtr = [this](const juce::ParameterID& id) -> std::atomic<float>* {
        return apvts_.getRawParameterValue(id.getParamID());
    };

    cachedParams_.oscA_enable = getPtr(ID::oscA_enable);
    cachedParams_.oscA_table = getPtr(ID::oscA_table);
    cachedParams_.oscA_pos = getPtr(ID::oscA_pos);
    cachedParams_.oscA_oct = getPtr(ID::oscA_oct);
    cachedParams_.oscA_semi = getPtr(ID::oscA_semi);
    cachedParams_.oscA_fine = getPtr(ID::oscA_fine);
    cachedParams_.oscA_unison = getPtr(ID::oscA_unison);
    cachedParams_.oscA_detune = getPtr(ID::oscA_detune);
    cachedParams_.oscA_blend = getPtr(ID::oscA_blend);
    cachedParams_.oscA_pan = getPtr(ID::oscA_pan);
    cachedParams_.oscA_level = getPtr(ID::oscA_level);
    cachedParams_.oscA_warpMode = getPtr(ID::oscA_warpMode);
    cachedParams_.oscA_warpAmt = getPtr(ID::oscA_warpAmt);

    cachedParams_.oscB_enable = getPtr(ID::oscB_enable);
    cachedParams_.oscB_table = getPtr(ID::oscB_table);
    cachedParams_.oscB_pos = getPtr(ID::oscB_pos);
    cachedParams_.oscB_oct = getPtr(ID::oscB_oct);
    cachedParams_.oscB_semi = getPtr(ID::oscB_semi);
    cachedParams_.oscB_fine = getPtr(ID::oscB_fine);
    cachedParams_.oscB_unison = getPtr(ID::oscB_unison);
    cachedParams_.oscB_detune = getPtr(ID::oscB_detune);
    cachedParams_.oscB_blend = getPtr(ID::oscB_blend);
    cachedParams_.oscB_pan = getPtr(ID::oscB_pan);
    cachedParams_.oscB_level = getPtr(ID::oscB_level);
    cachedParams_.oscB_warpMode = getPtr(ID::oscB_warpMode);
    cachedParams_.oscB_warpAmt = getPtr(ID::oscB_warpAmt);

    cachedParams_.sub_enable = getPtr(ID::sub_enable);
    cachedParams_.sub_shape = getPtr(ID::sub_shape);
    cachedParams_.sub_oct = getPtr(ID::sub_oct);
    cachedParams_.sub_pan = getPtr(ID::sub_pan);
    cachedParams_.sub_level = getPtr(ID::sub_level);

    cachedParams_.noise_enable = getPtr(ID::noise_enable);
    cachedParams_.noise_type = getPtr(ID::noise_type);
    cachedParams_.noise_pan = getPtr(ID::noise_pan);
    cachedParams_.noise_level = getPtr(ID::noise_level);

    cachedParams_.filter_enable = getPtr(ID::filter_enable);
    cachedParams_.filter_type = getPtr(ID::filter_type);
    cachedParams_.filter_cutoff = getPtr(ID::filter_cutoff);
    cachedParams_.filter_res = getPtr(ID::filter_res);
    cachedParams_.filter_drive = getPtr(ID::filter_drive);
    cachedParams_.filter_keytrack = getPtr(ID::filter_keytrack);
    cachedParams_.filter_route_sub = getPtr(ID::filter_route_sub);
    cachedParams_.filter_route_oscA = getPtr(ID::filter_route_oscA);
    cachedParams_.filter_route_oscB = getPtr(ID::filter_route_oscB);
    cachedParams_.filter_route_noise = getPtr(ID::filter_route_noise);

    cachedParams_.env1_a = getPtr(ID::env1_a);
    cachedParams_.env1_h = getPtr(ID::env1_h);
    cachedParams_.env1_d = getPtr(ID::env1_d);
    cachedParams_.env1_s = getPtr(ID::env1_s);
    cachedParams_.env1_r = getPtr(ID::env1_r);
    cachedParams_.env1_tension = getPtr(ID::env1_tension);

    cachedParams_.env2_a = getPtr(ID::env2_a);
    cachedParams_.env2_h = getPtr(ID::env2_h);
    cachedParams_.env2_d = getPtr(ID::env2_d);
    cachedParams_.env2_s = getPtr(ID::env2_s);
    cachedParams_.env2_r = getPtr(ID::env2_r);
    cachedParams_.env2_tension = getPtr(ID::env2_tension);

    cachedParams_.env3_a = getPtr(ID::env3_a);
    cachedParams_.env3_h = getPtr(ID::env3_h);
    cachedParams_.env3_d = getPtr(ID::env3_d);
    cachedParams_.env3_s = getPtr(ID::env3_s);
    cachedParams_.env3_r = getPtr(ID::env3_r);
    cachedParams_.env3_tension = getPtr(ID::env3_tension);

    cachedParams_.lfo1_rate = getPtr(ID::lfo1_rate);
    cachedParams_.lfo1_mode = getPtr(ID::lfo1_mode);
    cachedParams_.lfo1_sync = getPtr(ID::lfo1_sync);
    cachedParams_.lfo1_div = getPtr(ID::lfo1_div);

    cachedParams_.lfo2_rate = getPtr(ID::lfo2_rate);
    cachedParams_.lfo2_mode = getPtr(ID::lfo2_mode);
    cachedParams_.lfo2_sync = getPtr(ID::lfo2_sync);
    cachedParams_.lfo2_div = getPtr(ID::lfo2_div);

    cachedParams_.lfo3_rate = getPtr(ID::lfo3_rate);
    cachedParams_.lfo3_mode = getPtr(ID::lfo3_mode);
    cachedParams_.lfo3_sync = getPtr(ID::lfo3_sync);
    cachedParams_.lfo3_div = getPtr(ID::lfo3_div);

    cachedParams_.macro1 = getPtr(ID::macro1);
    cachedParams_.macro2 = getPtr(ID::macro2);
    cachedParams_.macro3 = getPtr(ID::macro3);
    cachedParams_.macro4 = getPtr(ID::macro4);
    cachedParams_.master_vol = getPtr(ID::master_vol);
    cachedParams_.glide_time = getPtr(ID::glide_time);
    cachedParams_.voicing_mono = getPtr(ID::voicing_mono);
    cachedParams_.voicing_legato = getPtr(ID::voicing_legato);
    cachedParams_.voicing_poly = getPtr(ID::voicing_poly);
    cachedParams_.voicing_pb_range = getPtr(ID::voicing_pb_range);

    cachedParams_.fx_dist_enable = getPtr(ID::fx_dist_enable);
    cachedParams_.fx_dist_type = getPtr(ID::fx_dist_type);
    cachedParams_.fx_dist_drive = getPtr(ID::fx_dist_drive);
    cachedParams_.fx_dist_mix = getPtr(ID::fx_dist_mix);

    cachedParams_.fx_chorus_enable = getPtr(ID::fx_chorus_enable);
    cachedParams_.fx_chorus_rate = getPtr(ID::fx_chorus_rate);
    cachedParams_.fx_chorus_depth = getPtr(ID::fx_chorus_depth);
    cachedParams_.fx_chorus_fb = getPtr(ID::fx_chorus_fb);
    cachedParams_.fx_chorus_mix = getPtr(ID::fx_chorus_mix);

    cachedParams_.fx_delay_enable = getPtr(ID::fx_delay_enable);
    cachedParams_.fx_delay_time = getPtr(ID::fx_delay_time);
    cachedParams_.fx_delay_fb = getPtr(ID::fx_delay_fb);
    cachedParams_.fx_delay_damp = getPtr(ID::fx_delay_damp);
    cachedParams_.fx_delay_mix = getPtr(ID::fx_delay_mix);

    cachedParams_.fx_reverb_enable = getPtr(ID::fx_reverb_enable);
    cachedParams_.fx_reverb_size = getPtr(ID::fx_reverb_size);
    cachedParams_.fx_reverb_damp = getPtr(ID::fx_reverb_damp);
    cachedParams_.fx_reverb_width = getPtr(ID::fx_reverb_width);
    cachedParams_.fx_reverb_mix = getPtr(ID::fx_reverb_mix);
}

void VexelAudioProcessor::syncParametersToEngine() {
    syncParametersToTargetEngine(synthEngine_);
}

void VexelAudioProcessor::syncParametersToTargetEngine(SynthEngine& target) const {
    SynthEngine::EngineParams p;

    // Osc A (direct atomic loads from cached pointers, fixes P2-2)
    p.oscA_enable = cachedParams_.oscA_enable->load() > 0.5f;
    p.oscA_table = static_cast<int>(cachedParams_.oscA_table->load());
    p.oscA_pos = cachedParams_.oscA_pos->load();
    p.oscA_oct = static_cast<int>(cachedParams_.oscA_oct->load());
    p.oscA_semi = static_cast<int>(cachedParams_.oscA_semi->load());
    p.oscA_fine = cachedParams_.oscA_fine->load();
    p.oscA_unison = static_cast<int>(cachedParams_.oscA_unison->load());
    p.oscA_detune = cachedParams_.oscA_detune->load();
    p.oscA_blend = cachedParams_.oscA_blend->load();
    p.oscA_pan = cachedParams_.oscA_pan->load();
    p.oscA_level = cachedParams_.oscA_level->load();
    p.oscA_warpMode = static_cast<WarpMode>(static_cast<int>(cachedParams_.oscA_warpMode->load()));
    p.oscA_warpAmt = cachedParams_.oscA_warpAmt->load();

    // Osc B
    p.oscB_enable = cachedParams_.oscB_enable->load() > 0.5f;
    p.oscB_table = static_cast<int>(cachedParams_.oscB_table->load());
    p.oscB_pos = cachedParams_.oscB_pos->load();
    p.oscB_oct = static_cast<int>(cachedParams_.oscB_oct->load());
    p.oscB_semi = static_cast<int>(cachedParams_.oscB_semi->load());
    p.oscB_fine = cachedParams_.oscB_fine->load();
    p.oscB_unison = static_cast<int>(cachedParams_.oscB_unison->load());
    p.oscB_detune = cachedParams_.oscB_detune->load();
    p.oscB_blend = cachedParams_.oscB_blend->load();
    p.oscB_pan = cachedParams_.oscB_pan->load();
    p.oscB_level = cachedParams_.oscB_level->load();
    p.oscB_warpMode = static_cast<WarpMode>(static_cast<int>(cachedParams_.oscB_warpMode->load()));
    p.oscB_warpAmt = cachedParams_.oscB_warpAmt->load();

    // Sub & Noise
    p.sub_enable = cachedParams_.sub_enable->load() > 0.5f;
    p.sub_shape = static_cast<SubOscillator::Shape>(static_cast<int>(cachedParams_.sub_shape->load()));
    p.sub_oct = static_cast<int>(cachedParams_.sub_oct->load());
    p.sub_pan = cachedParams_.sub_pan->load();
    p.sub_level = cachedParams_.sub_level->load();

    p.noise_enable = cachedParams_.noise_enable->load() > 0.5f;
    p.noise_type = static_cast<NoiseGenerator::Type>(static_cast<int>(cachedParams_.noise_type->load()));
    p.noise_pan = cachedParams_.noise_pan->load();
    p.noise_level = cachedParams_.noise_level->load();

    // Filter
    p.filter_enable = cachedParams_.filter_enable->load() > 0.5f;
    p.filter_type = static_cast<FilterType>(static_cast<int>(cachedParams_.filter_type->load()));
    p.filter_cutoff = cachedParams_.filter_cutoff->load();
    p.filter_res = cachedParams_.filter_res->load();
    p.filter_drive = cachedParams_.filter_drive->load();
    p.filter_keytrack = cachedParams_.filter_keytrack->load();
    p.filter_route_sub = cachedParams_.filter_route_sub->load() > 0.5f;
    p.filter_route_oscA = cachedParams_.filter_route_oscA->load() > 0.5f;
    p.filter_route_oscB = cachedParams_.filter_route_oscB->load() > 0.5f;
    p.filter_route_noise = cachedParams_.filter_route_noise->load() > 0.5f;

    // Envelopes
    p.env1_a = cachedParams_.env1_a->load();
    p.env1_h = cachedParams_.env1_h->load();
    p.env1_d = cachedParams_.env1_d->load();
    p.env1_s = cachedParams_.env1_s->load();
    p.env1_r = cachedParams_.env1_r->load();
    p.env1_tension = cachedParams_.env1_tension->load();

    p.env2_a = cachedParams_.env2_a->load();
    p.env2_h = cachedParams_.env2_h->load();
    p.env2_d = cachedParams_.env2_d->load();
    p.env2_s = cachedParams_.env2_s->load();
    p.env2_r = cachedParams_.env2_r->load();
    p.env2_tension = cachedParams_.env2_tension->load();

    p.env3_a = cachedParams_.env3_a->load();
    p.env3_h = cachedParams_.env3_h->load();
    p.env3_d = cachedParams_.env3_d->load();
    p.env3_s = cachedParams_.env3_s->load();
    p.env3_r = cachedParams_.env3_r->load();
    p.env3_tension = cachedParams_.env3_tension->load();

    // Macros, Voicing & Master
    p.macros[0] = cachedParams_.macro1->load();
    p.macros[1] = cachedParams_.macro2->load();
    p.macros[2] = cachedParams_.macro3->load();
    p.macros[3] = cachedParams_.macro4->load();
    p.masterVol = cachedParams_.master_vol->load();
    p.voicing_mono = cachedParams_.voicing_mono->load() > 0.5f;
    p.voicing_legato = cachedParams_.voicing_legato->load() > 0.5f;
    p.voicing_poly = std::clamp(static_cast<int>(cachedParams_.voicing_poly->load()), 1, kMaxPolyphony);
    p.voicing_pb_range = std::clamp(static_cast<int>(cachedParams_.voicing_pb_range->load()), 1, 24);

    target.updateParams(p);
    target.setGlideTime(cachedParams_.glide_time->load());

    // Update FX (all DSP parameters wired from APVTS)
    auto& fx = target.getEffectsChain();
    bool distOn = cachedParams_.fx_dist_enable->load() > 0.5f;
    auto distType = static_cast<DistortionType>(std::clamp(static_cast<int>(cachedParams_.fx_dist_type->load()), 0, 3));
    float distDrive = cachedParams_.fx_dist_drive->load();
    float distMix = cachedParams_.fx_dist_mix->load();
    fx.setDistortion(distOn, distType, distDrive, distMix);

    bool chorusOn = cachedParams_.fx_chorus_enable->load() > 0.5f;
    float chorusRate = cachedParams_.fx_chorus_rate->load();
    float chorusDepth = cachedParams_.fx_chorus_depth->load();
    float chorusFb = cachedParams_.fx_chorus_fb->load();
    float chorusMix = cachedParams_.fx_chorus_mix->load();
    fx.setChorus(chorusOn, chorusRate, chorusDepth, chorusFb, chorusMix);

    bool delayOn = cachedParams_.fx_delay_enable->load() > 0.5f;
    float delayTime = cachedParams_.fx_delay_time->load();
    float delayFb = cachedParams_.fx_delay_fb->load();
    float delayDamp = cachedParams_.fx_delay_damp->load();
    float delayMix = cachedParams_.fx_delay_mix->load();
    fx.setDelay(delayOn, delayTime, delayFb, delayDamp, delayMix);

    bool revOn = cachedParams_.fx_reverb_enable->load() > 0.5f;
    float revSize = cachedParams_.fx_reverb_size->load();
    float revDamp = cachedParams_.fx_reverb_damp->load();
    float revWidth = cachedParams_.fx_reverb_width->load();
    float revMix = cachedParams_.fx_reverb_mix->load();
    fx.setReverb(revOn, revSize, revDamp, revWidth, revMix);

    // LFO rates, modes, and tempo sync
    auto updateLFO = [&target](int idx, std::atomic<float>* ratePtr, std::atomic<float>* modePtr,
                               std::atomic<float>* syncPtr, std::atomic<float>* divPtr) {
        auto& lfo = target.getLFO(idx);
        int modeIdx = std::clamp(static_cast<int>(modePtr->load()), 0, 2);
        lfo.setMode(static_cast<LFOMode>(modeIdx));
        lfo.setRateHz(ratePtr->load());
        bool syncOn = syncPtr->load() > 0.5f;
        int divIdx = static_cast<int>(divPtr->load());
        lfo.setSync(syncOn, 120.0f, LFOEngine::divisionIndexToBeats(divIdx));
    };
    updateLFO(0, cachedParams_.lfo1_rate, cachedParams_.lfo1_mode, cachedParams_.lfo1_sync, cachedParams_.lfo1_div);
    updateLFO(1, cachedParams_.lfo2_rate, cachedParams_.lfo2_mode, cachedParams_.lfo2_sync, cachedParams_.lfo2_div);
    updateLFO(2, cachedParams_.lfo3_rate, cachedParams_.lfo3_mode, cachedParams_.lfo3_sync, cachedParams_.lfo3_div);
}

void VexelAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;

    int totalSamples = buffer.getNumSamples();
    if (totalSamples <= 0) {
        return;
    }

    // Wait-free Panic request from UI (silences voices + FX tails with 0 allocations)
    if (panicRequested_.exchange(false, std::memory_order_acq_rel)) {
        synthEngine_.reset();
    }

    // Process on-screen virtual keyboard messages and merge with host MIDI
    keyboardState_.processNextMidiBuffer(midiMessages, 0, totalSamples, true);

    // Wait-free MIDI CC map sync + MIDI Learn / CC / Program Change capture (0 allocations)
    midiMapAudioLocal_ = midiMapTripleBuffer_.readRef();
    synthEngine_.setIgnoreCC1ModWheel(midiMapAudioLocal_.cc1Bound);

    for (const auto meta : midiMessages) {
        const auto msg = meta.getMessage();
        if (msg.isProgramChange()) {
            if (programChangeEnabled_.load(std::memory_order_relaxed)) {
                pendingProgramChange_.store(msg.getProgramChangeNumber(), std::memory_order_release);
            }
        } else if (msg.isController()) {
            const int cc  = msg.getControllerNumber();
            const int ch  = msg.getChannel();
            const int val = msg.getControllerValue();

            // Check MIDI Learn capture first (ignore sustain & channel mode panic CCs)
            int learnIdx = midiLearnParamIndex_.load(std::memory_order_acquire);
            if (learnIdx >= 0 && cc != 64 && cc != 120 && cc != 121 && cc != 123) {
                if (midiLearnParamIndex_.compare_exchange_strong(learnIdx, -1, std::memory_order_acq_rel)) {
                    midiLearnCapturedParam_.store(learnIdx, std::memory_order_relaxed);
                    midiLearnCapturedCC_.store(cc, std::memory_order_relaxed);
                    midiLearnCapturedCh_.store(0, std::memory_order_relaxed);
                    midiLearnCompleted_.store(true, std::memory_order_release);
                    continue;
                }
            }

            // Apply mapped MIDI CCs directly to cached raw atomics + queue message-thread host sync
            for (int bIdx = 0; bIdx < midiMapAudioLocal_.count; ++bIdx) {
                const auto& b = midiMapAudioLocal_.bindings[static_cast<size_t>(bIdx)];
                if (b.active && b.ccNumber == cc && (b.channel == 0 || b.channel == ch)) {
                    if (b.paramIndex >= 0 && b.paramIndex < mappedParamCount_) {
                        const auto& entry = paramTable_[static_cast<size_t>(b.paramIndex)];
                        const size_t pSlot = static_cast<size_t>(b.paramIndex);
                        float curNorm = (pendingMidiParamDirty_[pSlot].load(std::memory_order_relaxed) != 0)
                            ? pendingMidiParamNorm_[pSlot].load(std::memory_order_relaxed)
                            : entry.param->getValue();
                        float newNorm = decodeMidiCCValue(curNorm, val, b.mode, b.sensitivity);
                        float denorm = entry.param->getNormalisableRange().snapToLegalValue(
                            entry.param->convertFrom0to1(newNorm)
                        );
                        entry.rawValue->store(denorm, std::memory_order_relaxed);
                        pendingMidiParamNorm_[pSlot].store(newNorm, std::memory_order_relaxed);
                        pendingMidiParamDirty_[pSlot].store(1, std::memory_order_release);
                        hasPendingMidiParams_.store(true, std::memory_order_release);
                    }
                }
            }
        }
    }

    syncParametersToEngine();

    double bpm = 120.0;
    if (auto* ph = getPlayHead()) {
        if (auto position = ph->getPosition()) {
            if (position->getBpm().hasValue()) {
                bpm = *position->getBpm();
            }
        }
    }

    int chunkSize = std::max(64, maxBlockSize_);

    if (totalSamples <= chunkSize) {
        synthEngine_.renderBlock(buffer, midiMessages, bpm);
    } else {
        // Chunk processing using pre-allocated chunkMidiBuffer_ (zero audio-thread allocations)
        int sampleOffset = 0;
        while (sampleOffset < totalSamples) {
            int currentChunk = std::min(totalSamples - sampleOffset, chunkSize);
            bool isFirstChunk = (sampleOffset == 0);
            bool isLastChunk = (sampleOffset + currentChunk >= totalSamples);

            juce::AudioBuffer<float> subBuffer(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), sampleOffset, currentChunk);
            chunkMidiBuffer_.clear();
            for (const auto meta : midiMessages) {
                int pos = meta.samplePosition;
                bool inChunk = (pos >= sampleOffset && pos < sampleOffset + currentChunk)
                            || (isFirstChunk && pos < 0)
                            || (isLastChunk && pos >= sampleOffset + currentChunk);
                if (inChunk) {
                    int relPos = std::clamp(pos - sampleOffset, 0, currentChunk - 1);
                    chunkMidiBuffer_.addEvent(meta.getMessage(), relPos);
                }
            }
            synthEngine_.renderBlock(subBuffer, chunkMidiBuffer_, bpm);
            sampleOffset += currentChunk;
        }
    }
}

void VexelAudioProcessor::setGuiScale(float newScale, bool persistGlobally) {
    float clamped = std::clamp(newScale, 0.75f, 2.5f);
    guiScale_.store(clamped, std::memory_order_release);
    if (persistGlobally) {
        saveGlobalScaleSetting(clamped);
    }
}

std::unique_ptr<juce::PropertiesFile> VexelAudioProcessor::createSettingsFile() const {
    juce::PropertiesFile::Options opts;
    opts.applicationName = identity::kAppName;
    opts.folderName = identity::kCompanyName;
    opts.filenameSuffix = "settings";
    opts.osxLibrarySubFolder = "Application Support";
    if (settingsFileOverride_ != juce::File()) {
        return std::make_unique<juce::PropertiesFile>(settingsFileOverride_, opts);
    }
    return std::make_unique<juce::PropertiesFile>(opts);
}

void VexelAudioProcessor::loadGlobalScaleSetting() {
    auto props = createSettingsFile();
    if (props != nullptr && props->containsKey("defaultGuiScale")) {
        float loaded = std::clamp(static_cast<float>(props->getDoubleValue("defaultGuiScale", 1.0)), 0.75f, 2.5f);
        guiScale_.store(loaded, std::memory_order_release);
    }
}

void VexelAudioProcessor::saveGlobalScaleSetting(float scale) {
    auto props = createSettingsFile();
    if (props != nullptr) {
        props->setValue("defaultGuiScale", static_cast<double>(scale));
        props->saveIfNeeded();
    }
}

void VexelAudioProcessor::setUserPresetsDirectoryOverride(const juce::File& dir) {
    const juce::ScopedLock sl(presetsLock_);
    userPresetsDirOverride_ = dir;
    userPresetsScanned_ = false;
    while (presets_.size() > static_cast<size_t>(numFactoryPresets_)) {
        presets_.pop_back();
    }
}

void VexelAudioProcessor::setSettingsFileOverride(const juce::File& file) {
    settingsFileOverride_ = file;
    loadGlobalScaleSetting();
    loadGlobalMidiSettings();
    loadFavoritePresets();
}

void VexelAudioProcessor::setMidiMapFileOverride(const juce::File& file) {
    midiMapFileOverride_ = file;
    loadDefaultMidiMap();
}

bool VexelAudioProcessor::importWavetableForOsc(int oscIndex, const juce::File& wavFile) {
    int slot = std::clamp(oscIndex, 0, 1);
    if (!synthEngine_.getWavetableBank().loadCustomWavetable(slot, wavFile)) {
        return false;
    }

    int targetTableIdx = kNumFactoryTables + slot; // 6 for User WAV A, 7 for User WAV B
    const auto& paramId = (slot == 0) ? ID::oscA_table.getParamID() : ID::oscB_table.getParamID();
    if (auto* p = apvts_.getParameter(paramId)) {
        p->setValueNotifyingHost(apvts_.getParameterRange(paramId).convertTo0to1(static_cast<float>(targetTableIdx)));
    }
    clearMissingWavetableWarning();
    markPatchModified();
    return true;
}

juce::AudioProcessorEditor* VexelAudioProcessor::createEditor() {
    // Base vexel_core processor stays strictly GUI-free; VexelPluginProcessor overrides this.
    return nullptr;
}

void VexelAudioProcessor::initPresets() {
    presets_.clear();

    presets_.push_back({
        "Init Patch", "Basic", "Template", identity::kCompanyName,
        "Clean default starting point with single wavetable oscillator and neutral filter.",
        "M1: Cutoff Sweep, M2: Warp Amount, M3: Reverb Mix, M4: Filter Resonance",
        "Clean, Neutral, Template", "Factory / Basic", 5, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 0.0f },
            { ID::oscA_pos.getParamID(), 0.0f },
            { ID::filter_cutoff.getParamID(), 3500.0f },
            { ID::env1_a.getParamID(), 0.01f },
            { ID::env1_d.getParamID(), 0.3f },
            { ID::env1_s.getParamID(), 0.8f },
            { ID::env1_r.getParamID(), 0.2f }
        },
        {
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.60f, true },
            { ModSource::Macro2, ModDest::OscA_Warp, 0.40f, true },
            { ModSource::Macro3, ModDest::FX_ReverbMix, 0.35f, true },
            { ModSource::Macro4, ModDest::Filter_Resonance, 0.35f, true }
        }
    });

    presets_.push_back({
        "Cyber Growl Bass", "Bass", "Growl", "David Felton",
        "Aggressive monophonic FM wavetable bass with clean bypassed sub and soft-clip saturation.",
        "M1: Cutoff Sweep, M2: Distortion Drive, M3: Wavetable Pos, M4: Sub Level",
        "Aggressive, FM, Cyber, Modern, Mono", "Factory / Bass", 5, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 3.0f }, // FM Metallic
            { ID::oscA_pos.getParamID(), 0.25f },
            { ID::oscA_warpMode.getParamID(), 1.0f }, // Bend
            { ID::oscA_warpAmt.getParamID(), 0.45f },
            { ID::oscA_oct.getParamID(), -1.0f },
            { ID::sub_enable.getParamID(), 1.0f },
            { ID::sub_level.getParamID(), 0.25f },
            { ID::filter_route_sub.getParamID(), 0.0f },
            { ID::filter_cutoff.getParamID(), 800.0f },
            { ID::filter_res.getParamID(), 0.45f },
            { ID::filter_drive.getParamID(), 12.0f },
            { ID::voicing_mono.getParamID(), 1.0f },
            { ID::fx_dist_enable.getParamID(), 1.0f },
            { ID::fx_dist_type.getParamID(), 0.0f }, // Soft Clip
            { ID::fx_dist_mix.getParamID(), 0.45f }
        },
        {
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.65f, true },
            { ModSource::Macro2, ModDest::FX_DistortionDrive, 0.60f, true },
            { ModSource::Macro3, ModDest::OscA_WTPos, 0.50f, true },
            { ModSource::Macro4, ModDest::Sub_Level, 0.50f, true },
            { ModSource::LFO1,   ModDest::Filter_Cutoff, 0.35f, true }
        }
    });

    presets_.push_back({
        "Ethereal Pad", "Pad", "Ambient", identity::kCompanyName,
        "Lush 12-voice unison stereo pad with slow vocal formant morphing and shimmering reverberation.",
        "M1: Filter Cutoff, M2: Osc A Morph, M3: Reverb Mix, M4: Chorus Depth",
        "Warm, Lush, Ambient, Stereo, Slow", "Factory / Pad", 5, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 2.0f }, // Vocal Formant
            { ID::oscA_unison.getParamID(), 7.0f },
            { ID::oscA_detune.getParamID(), 0.25f },
            { ID::oscB_enable.getParamID(), 1.0f },
            { ID::oscB_table.getParamID(), 0.0f },
            { ID::oscB_unison.getParamID(), 5.0f },
            { ID::oscB_detune.getParamID(), 0.30f },
            { ID::filter_cutoff.getParamID(), 2200.0f },
            { ID::env1_a.getParamID(), 0.8f },
            { ID::env1_r.getParamID(), 1.5f },
            { ID::fx_chorus_enable.getParamID(), 1.0f },
            { ID::fx_chorus_mix.getParamID(), 0.25f },
            { ID::fx_reverb_enable.getParamID(), 1.0f },
            { ID::fx_reverb_mix.getParamID(), 0.50f }
        },
        {
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.60f, true },
            { ModSource::Macro2, ModDest::OscA_WTPos, 0.50f, true },
            { ModSource::Macro3, ModDest::FX_ReverbMix, 0.45f, true },
            { ModSource::Macro4, ModDest::FX_ChorusDepth, 0.45f, true },
            { ModSource::LFO1,   ModDest::OscA_WTPos, 0.40f, true },
            { ModSource::LFO2,   ModDest::OscB_WTPos, 0.35f, true }
        }
    });

    presets_.push_back({
        "Neon Pluck", "Pluck", "Synthwave", "David Felton",
        "Snappy harmonic series pluck drenched in rhythmic cross-delay and tight envelope decay.",
        "M1: Filter Cutoff, M2: Filter Resonance, M3: Delay Mix, M4: Wavetable Pos",
        "Punchy, Bright, Retro, Synthwave, Pluck", "Factory / Pluck", 5, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 4.0f }, // Harmonic Series
            { ID::oscA_pos.getParamID(), 0.5f },
            { ID::filter_cutoff.getParamID(), 500.0f },
            { ID::filter_res.getParamID(), 0.35f },
            { ID::env2_a.getParamID(), 0.005f },
            { ID::env2_d.getParamID(), 0.18f },
            { ID::env2_s.getParamID(), 0.0f },
            { ID::fx_delay_enable.getParamID(), 1.0f },
            { ID::fx_delay_mix.getParamID(), 0.35f }
        },
        {
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.70f, true },
            { ModSource::Macro2, ModDest::Filter_Resonance, 0.40f, true },
            { ModSource::Macro3, ModDest::FX_DelayMix, 0.45f, true },
            { ModSource::Macro4, ModDest::OscA_WTPos, 0.45f, true },
            { ModSource::Env2,   ModDest::Filter_Cutoff, 0.60f, true }
        }
    });

    presets_.push_back({
        "80s Synth Brass", "Brass", "Retro", identity::kCompanyName,
        "Thick detuned analog PWM brass lead reminiscent of classic 80s movie and television soundtracks.",
        "M1: Filter Cutoff, M2: Chorus Depth, M3: Filter Drive, M4: Osc B Level",
        "Retro, Warm, Analog, Brass, 80s", "Factory / Brass", 5, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 1.0f }, // Analog PWM
            { ID::oscA_unison.getParamID(), 4.0f },
            { ID::oscA_detune.getParamID(), 0.15f },
            { ID::oscB_enable.getParamID(), 1.0f },
            { ID::oscB_table.getParamID(), 0.0f },
            { ID::oscB_oct.getParamID(), -1.0f },
            { ID::filter_cutoff.getParamID(), 1800.0f },
            { ID::filter_res.getParamID(), 0.25f },
            { ID::env1_a.getParamID(), 0.08f },
            { ID::env1_d.getParamID(), 0.6f },
            { ID::env1_s.getParamID(), 0.65f },
            { ID::fx_chorus_enable.getParamID(), 1.0f },
            { ID::fx_chorus_mix.getParamID(), 0.40f }
        },
        {
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.65f, true },
            { ModSource::Macro2, ModDest::FX_ChorusDepth, 0.45f, true },
            { ModSource::Macro3, ModDest::Filter_Drive, 0.45f, true },
            { ModSource::Macro4, ModDest::OscB_Level, 0.40f, true },
            { ModSource::Env2,   ModDest::Filter_Cutoff, 0.50f, true }
        }
    });

    presets_.push_back({
        "Chiptune Lead", "Lead", "8-Bit", identity::kCompanyName,
        "Authentic lo-fi 8-bit game lead with windowed sync warp and snappy legato glide.",
        "M1: Sync Warp, M2: Filter Cutoff, M3: Delay Mix, M4: Wave Morph",
        "8-Bit, Digital, Crisp, Lo-Fi, Fast", "Factory / Lead", 4, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 0.0f },
            { ID::oscA_warpMode.getParamID(), 2.0f }, // Sync
            { ID::oscA_warpAmt.getParamID(), 0.40f },
            { ID::filter_cutoff.getParamID(), 8000.0f },
            { ID::env1_a.getParamID(), 0.002f },
            { ID::env1_d.getParamID(), 0.2f },
            { ID::env1_s.getParamID(), 0.9f },
            { ID::voicing_mono.getParamID(), 1.0f },
            { ID::voicing_legato.getParamID(), 1.0f },
            { ID::fx_delay_enable.getParamID(), 1.0f },
            { ID::fx_delay_mix.getParamID(), 0.20f }
        },
        {
            { ModSource::Macro1, ModDest::OscA_Warp, 0.50f, true },
            { ModSource::Macro2, ModDest::Filter_Cutoff, 0.60f, true },
            { ModSource::Macro3, ModDest::FX_DelayMix, 0.40f, true },
            { ModSource::Macro4, ModDest::OscA_WTPos, 0.50f, true }
        }
    });

    presets_.push_back({
        "Sub Lows", "Bass", "Sub", "David Felton",
        "Deep monophonic sine sub with warm tape saturation and octave-down reinforcement.",
        "M1: Filter Drive, M2: Sub Level, M3: Filter Cutoff, M4: Tape Drive",
        "Sub, Deep, Heavy, Clean, Mono", "Factory / Bass", 5, "2026-10-23", false, {},
        {
            { ID::oscA_enable.getParamID(), 0.0f },
            { ID::sub_enable.getParamID(), 1.0f },
            { ID::sub_shape.getParamID(), 0.0f }, // Sine
            { ID::sub_oct.getParamID(), -2.0f },
            { ID::sub_level.getParamID(), 1.0f },
            { ID::filter_cutoff.getParamID(), 450.0f },
            { ID::filter_drive.getParamID(), 6.0f },
            { ID::env1_a.getParamID(), 0.01f },
            { ID::env1_r.getParamID(), 0.35f },
            { ID::voicing_mono.getParamID(), 1.0f },
            { ID::voicing_legato.getParamID(), 1.0f },
            { ID::fx_dist_enable.getParamID(), 1.0f },
            { ID::fx_dist_type.getParamID(), 3.0f }, // Tape Sat
            { ID::fx_dist_drive.getParamID(), 4.0f },
            { ID::fx_dist_mix.getParamID(), 0.25f }
        },
        {
            { ModSource::Macro1, ModDest::Filter_Drive, 0.50f, true },
            { ModSource::Macro2, ModDest::Sub_Level, 0.40f, true },
            { ModSource::Macro3, ModDest::Filter_Cutoff, 0.50f, true },
            { ModSource::Macro4, ModDest::FX_DistortionDrive, 0.50f, true }
        }
    });

    presets_.push_back({
        "Wobble Monster", "Bass", "Dubstep", "David Felton",
        "Aggressive monophonic wavetable monster bass with wavefold distortion and fast LFO modulation.",
        "M1: Warp Amount, M2: Filter Resonance, M3: Distortion Drive, M4: Sub Level",
        "Dubstep, Bass, Heavy, Distortion, Aggressive", "Factory / Bass", 5, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 5.0f }, // Digital Sync
            { ID::oscA_pos.getParamID(), 0.6f },
            { ID::oscA_warpMode.getParamID(), 1.0f }, // Bend
            { ID::oscA_warpAmt.getParamID(), 0.55f },
            { ID::sub_enable.getParamID(), 1.0f },
            { ID::sub_level.getParamID(), 0.30f },
            { ID::filter_route_sub.getParamID(), 0.0f },
            { ID::filter_cutoff.getParamID(), 1200.0f },
            { ID::filter_res.getParamID(), 0.55f },
            { ID::filter_drive.getParamID(), 18.0f },
            { ID::voicing_mono.getParamID(), 1.0f },
            { ID::fx_dist_enable.getParamID(), 1.0f },
            { ID::fx_dist_type.getParamID(), 2.0f }, // Wavefold
            { ID::fx_dist_mix.getParamID(), 0.55f }
        },
        {
            { ModSource::LFO1,   ModDest::Filter_Cutoff, 0.75f, true },
            { ModSource::Macro1, ModDest::OscA_Warp, 0.50f, true },
            { ModSource::Macro2, ModDest::Filter_Resonance, 0.45f, true },
            { ModSource::Macro3, ModDest::FX_DistortionDrive, 0.60f, true },
            { ModSource::Macro4, ModDest::Sub_Level, 0.45f, true }
        }
    });

    presets_.push_back({
        "Dark Drone", "Pad", "Atmosphere", identity::kCompanyName,
        "Cinematic dark ambient drone built from detuned metallic wavetables and deep hall reverb.",
        "M1: Filter Cutoff, M2: Reverb Mix, M3: Wavetable Pos, M4: Filter Drive",
        "Dark, Drone, Atmosphere, Cinematic, Slow", "Factory / Pad", 4, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 3.0f },
            { ID::oscA_oct.getParamID(), -2.0f },
            { ID::oscA_unison.getParamID(), 6.0f },
            { ID::oscA_detune.getParamID(), 0.35f },
            { ID::filter_cutoff.getParamID(), 600.0f },
            { ID::filter_res.getParamID(), 0.40f },
            { ID::env1_a.getParamID(), 1.5f },
            { ID::env1_s.getParamID(), 1.0f },
            { ID::env1_r.getParamID(), 2.5f },
            { ID::fx_reverb_enable.getParamID(), 1.0f },
            { ID::fx_reverb_mix.getParamID(), 0.65f }
        },
        {
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.50f, true },
            { ModSource::Macro2, ModDest::FX_ReverbMix, 0.50f, true },
            { ModSource::Macro3, ModDest::OscA_WTPos, 0.50f, true },
            { ModSource::Macro4, ModDest::Filter_Drive, 0.45f, true },
            { ModSource::LFO1,   ModDest::Filter_Cutoff, 0.40f, true },
            { ModSource::LFO2,   ModDest::OscA_WTPos, 0.40f, true }
        }
    });

    presets_.push_back({
        "Analog Strings", "Strings", "Vintage", identity::kCompanyName,
        "Silky multi-voice analog ensemble strings with warm chorus and gentle high-frequency rolloff.",
        "M1: Filter Cutoff, M2: Chorus Depth, M3: PWM Position, M4: Reverb Mix",
        "Strings, Vintage, Warm, Ensemble, Analog", "Factory / Strings", 5, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 1.0f },
            { ID::oscA_unison.getParamID(), 8.0f },
            { ID::oscA_detune.getParamID(), 0.20f },
            { ID::filter_cutoff.getParamID(), 3200.0f },
            { ID::env1_a.getParamID(), 0.45f },
            { ID::env1_d.getParamID(), 0.8f },
            { ID::env1_s.getParamID(), 0.75f },
            { ID::env1_r.getParamID(), 1.2f },
            { ID::fx_chorus_enable.getParamID(), 1.0f },
            { ID::fx_chorus_mix.getParamID(), 0.50f },
            { ID::fx_reverb_enable.getParamID(), 1.0f },
            { ID::fx_reverb_mix.getParamID(), 0.20f }
        },
        {
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.60f, true },
            { ModSource::Macro2, ModDest::FX_ChorusDepth, 0.45f, true },
            { ModSource::Macro3, ModDest::OscA_WTPos, 0.50f, true },
            { ModSource::Macro4, ModDest::FX_ReverbMix, 0.40f, true },
            { ModSource::LFO1,   ModDest::Filter_Cutoff, 0.20f, true }
        }
    });

    presets_.push_back({
        "Vocal Wave Chords", "Keys", "Formant", "David Felton",
        "Layered vocal formant dual-oscillator chords with dynamic filter contour and stereo space.",
        "M1: Vowel Position, M2: Filter Cutoff, M3: Reverb Mix, M4: Osc B Morph",
        "Vocal, Chords, Keys, Formant, Modern", "Factory / Keys", 5, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 2.0f },
            { ID::oscA_pos.getParamID(), 0.40f },
            { ID::oscB_enable.getParamID(), 1.0f },
            { ID::oscB_table.getParamID(), 4.0f },
            { ID::oscB_pos.getParamID(), 0.20f },
            { ID::filter_cutoff.getParamID(), 2600.0f },
            { ID::env1_a.getParamID(), 0.05f },
            { ID::env1_d.getParamID(), 0.5f },
            { ID::env1_s.getParamID(), 0.6f },
            { ID::fx_reverb_enable.getParamID(), 1.0f },
            { ID::fx_reverb_mix.getParamID(), 0.35f }
        },
        {
            { ModSource::Macro1, ModDest::OscA_WTPos, 0.50f, true },
            { ModSource::Macro2, ModDest::Filter_Cutoff, 0.60f, true },
            { ModSource::Macro3, ModDest::FX_ReverbMix, 0.40f, true },
            { ModSource::Macro4, ModDest::OscB_WTPos, 0.50f, true }
        }
    });

    presets_.push_back({
        "Crystal Bell", "Keys", "Bell", "David Felton",
        "Pristine harmonic series bell with octave-layered harmonics and long digital ping-pong delay tail.",
        "M1: Brightness, M2: Reverb Mix, M3: Osc B Level, M4: Delay Mix",
        "Bell, Crystalline, Pristine, Ambient, Digital", "Factory / Keys", 5, "2026-10-23", false, {},
        {
            { ID::oscA_table.getParamID(), 4.0f },
            { ID::oscA_oct.getParamID(), 1.0f },
            { ID::oscB_enable.getParamID(), 1.0f },
            { ID::oscB_table.getParamID(), 0.0f },
            { ID::oscB_oct.getParamID(), 2.0f },
            { ID::filter_cutoff.getParamID(), 4500.0f },
            { ID::env1_a.getParamID(), 0.001f },
            { ID::env1_d.getParamID(), 1.2f },
            { ID::env1_s.getParamID(), 0.0f },
            { ID::env1_r.getParamID(), 1.2f },
            { ID::fx_delay_enable.getParamID(), 1.0f },
            { ID::fx_delay_mix.getParamID(), 0.40f },
            { ID::fx_reverb_enable.getParamID(), 1.0f },
            { ID::fx_reverb_mix.getParamID(), 0.30f }
        },
        {
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.60f, true },
            { ModSource::Macro2, ModDest::FX_ReverbMix, 0.40f, true },
            { ModSource::Macro3, ModDest::OscB_Level, 0.45f, true },
            { ModSource::Macro4, ModDest::FX_DelayMix, 0.40f, true }
        }
    });

    presets_.push_back({
        "Acid 303 Sequence", "FX & Arp", "Acid", "David Felton",
        "Resonant squelchy monophonic acid line with 1/16 tempo-synced LFO filter modulation and hard clipping.",
        "M1: Cutoff Sweep, M2: Resonance Peak, M3: Distortion Drive, M4: Delay Mix",
        "Acid, Aggressive, Punchy, Retro, Synthwave", "Factory / FX & Arp", 5, "2026-10-30", false, {},
        {
            { ID::oscA_table.getParamID(), 1.0f }, // Analog PWM
            { ID::oscA_pos.getParamID(), 0.15f },
            { ID::oscA_oct.getParamID(), -1.0f },
            { ID::filter_cutoff.getParamID(), 650.0f },
            { ID::filter_res.getParamID(), 0.78f },
            { ID::filter_drive.getParamID(), 14.0f },
            { ID::env2_a.getParamID(), 0.003f },
            { ID::env2_d.getParamID(), 0.22f },
            { ID::env2_s.getParamID(), 0.0f },
            { ID::lfo1_sync.getParamID(), 1.0f },
            { ID::lfo1_div.getParamID(), 10.0f }, // 1/16 (index 10)
            { ID::voicing_mono.getParamID(), 1.0f },
            { ID::voicing_legato.getParamID(), 1.0f },
            { ID::glide_time.getParamID(), 0.06f },
            { ID::fx_dist_enable.getParamID(), 1.0f },
            { ID::fx_dist_type.getParamID(), 1.0f }, // Hard Clip
            { ID::fx_dist_mix.getParamID(), 0.40f },
            { ID::fx_delay_enable.getParamID(), 1.0f },
            { ID::fx_delay_mix.getParamID(), 0.25f }
        },
        {
            { ModSource::Env2,   ModDest::Filter_Cutoff, 0.55f, true },
            { ModSource::LFO1,   ModDest::Filter_Cutoff, 0.35f, true },
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.65f, true },
            { ModSource::Macro2, ModDest::Filter_Resonance, 0.35f, true },
            { ModSource::Macro3, ModDest::FX_DistortionDrive, 0.55f, true },
            { ModSource::Macro4, ModDest::FX_DelayMix, 0.45f, true }
        }
    });

    presets_.push_back({
        "Cyber Arp Pulse", "FX & Arp", "Arp", identity::kCompanyName,
        "Tempo-locked 1/8 rhythmic wavetable pulse sequence with stereo chorus and ping-pong delay.",
        "M1: Filter Cutoff, M2: Wavetable Position, M3: Delay Mix, M4: Reverb Mix",
        "Cyber, Synthwave, Bright, Punchy, Stereo", "Factory / FX & Arp", 5, "2026-10-30", false, {},
        {
            { ID::oscA_table.getParamID(), 5.0f }, // Digital Sync
            { ID::oscA_pos.getParamID(), 0.35f },
            { ID::oscA_unison.getParamID(), 3.0f },
            { ID::oscA_detune.getParamID(), 0.12f },
            { ID::filter_cutoff.getParamID(), 1400.0f },
            { ID::filter_res.getParamID(), 0.40f },
            { ID::lfo1_sync.getParamID(), 1.0f },
            { ID::lfo1_div.getParamID(), 7.0f }, // 1/8 (index 7)
            { ID::fx_chorus_enable.getParamID(), 1.0f },
            { ID::fx_chorus_mix.getParamID(), 0.30f },
            { ID::fx_delay_enable.getParamID(), 1.0f },
            { ID::fx_delay_mix.getParamID(), 0.35f },
            { ID::fx_reverb_enable.getParamID(), 1.0f },
            { ID::fx_reverb_mix.getParamID(), 0.20f }
        },
        {
            { ModSource::LFO1,   ModDest::Filter_Cutoff, 0.60f, true },
            { ModSource::LFO1,   ModDest::OscA_WTPos, 0.40f, true },
            { ModSource::Macro1, ModDest::Filter_Cutoff, 0.60f, true },
            { ModSource::Macro2, ModDest::OscA_WTPos, 0.50f, true },
            { ModSource::Macro3, ModDest::FX_DelayMix, 0.45f, true },
            { ModSource::Macro4, ModDest::FX_ReverbMix, 0.40f, true }
        }
    });

    numFactoryPresets_ = static_cast<int>(presets_.size());
}

juce::File VexelAudioProcessor::getUserPresetsDirectory() const {
    // Pure getter with no filesystem creation side-effects (fixes N-7)
    if (userPresetsDirOverride_ != juce::File()) {
        return userPresetsDirOverride_;
    }
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile(identity::kCompanyName)
        .getChildFile(identity::kAppName)
        .getChildFile("Presets");
}

std::vector<Preset> VexelAudioProcessor::getPresets() const {
    const juce::ScopedLock sl(presetsLock_);
    return presets_;
}

int VexelAudioProcessor::getTotalPresetCount() const {
    const juce::ScopedLock sl(presetsLock_);
    return static_cast<int>(presets_.size());
}

void VexelAudioProcessor::ensureUserPresetsScanned() {
    bool needsScan = false;
    {
        const juce::ScopedLock sl(presetsLock_);
        needsScan = !userPresetsScanned_;
    }
    if (needsScan) {
        scanUserPresets();
    }
}

int VexelAudioProcessor::getNumPrograms() {
    ensureUserPresetsScanned();
    const juce::ScopedLock sl(presetsLock_);
    return std::max(1, static_cast<int>(presets_.size()));
}

int VexelAudioProcessor::getCurrentProgram() {
    ensureUserPresetsScanned();
    const juce::ScopedLock sl(presetsLock_);
    int active = currentPresetIndex_.load(std::memory_order_acquire);
    return std::clamp(active, 0, std::max(0, static_cast<int>(presets_.size()) - 1));
}

bool VexelAudioProcessor::userPresetExists(const juce::String& name) const {
    juce::String legalName = juce::File::createLegalFileName(name.trim());
    if (legalName.isEmpty()) return false;
    return getUserPresetsDirectory().getChildFile(legalName + ".vexel").existsAsFile();
}

bool VexelAudioProcessor::saveUserPreset(const juce::String& name, const juce::String& category,
                                        const juce::String& author, const juce::String& description,
                                        const juce::String& notes, const juce::String& tags) {
    juce::String legalName = juce::File::createLegalFileName(name.trim());
    if (legalName.isEmpty()) return false;

    auto dir = getUserPresetsDirectory();
    if (!dir.exists()) {
        dir.createDirectory();
    }
    auto file = dir.getChildFile(legalName + ".vexel");

    auto xml = std::make_unique<juce::XmlElement>("VexelPreset");
    xml->setAttribute("stateVersion", kCurrentStateVersion);
    xml->setAttribute("name", legalName);
    xml->setAttribute("category", category.isEmpty() ? "User" : category);
    xml->setAttribute("author", author.isEmpty() ? "User" : author);
    xml->setAttribute("description", description);
    xml->setAttribute("notes", notes);
    xml->setAttribute("tags", tags);
    xml->setAttribute("dateModified", juce::Time::getCurrentTime().formatted("%Y-%m-%d"));
    xml->setAttribute("rating", 5);

    auto* paramsXml = xml->createNewChildElement("Parameters");
    for (auto* param : getParameters()) {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(param)) {
            auto* pElem = paramsXml->createNewChildElement("Param");
            pElem->setAttribute("id", p->paramID);
            pElem->setAttribute("value", static_cast<double>(p->getValue()));
        }
    }

    // Save ModMatrix routes (N-5)
    auto* matrixXml = xml->createNewChildElement("ModMatrix");
    auto allRoutes = synthEngine_.getModMatrix().getAllRoutes();
    for (int i = 0; i < kMaxModRoutes; ++i) {
        const auto& r = allRoutes.routes[static_cast<size_t>(i)];
        if (r.active) {
            auto* rElem = matrixXml->createNewChildElement("Route");
            rElem->setAttribute("slot", i);
            rElem->setAttribute("src", static_cast<int>(r.source));
            rElem->setAttribute("dst", static_cast<int>(r.dest));
            rElem->setAttribute("depth", static_cast<double>(r.depth));
        }
    }

    // Save LFO custom nodes (N-5)
    auto* lfoXml = xml->createNewChildElement("LFONodes");
    for (int i = 0; i < 3; ++i) {
        auto nodes = synthEngine_.getLFO(i).getNodes();
        auto* lChild = lfoXml->createNewChildElement("LFO");
        lChild->setAttribute("index", i);
        for (const auto& n : nodes) {
            auto* nElem = lChild->createNewChildElement("Node");
            nElem->setAttribute("x", static_cast<double>(n.x));
            nElem->setAttribute("y", static_cast<double>(n.y));
            nElem->setAttribute("tension", static_cast<double>(n.tension));
        }
    }

    // Save Custom Wavetables (portable embedded audio + original path metadata)
    auto* wtXml = xml->createNewChildElement("CustomWavetables");
    for (int s = 0; s < kNumCustomSlots; ++s) {
        juce::MemoryBlock embedded;
        std::string wtName;
        bool hasEmbedded = synthEngine_.getWavetableBank().exportCustomWavetableEmbedded(s, embedded, wtName);
        juce::String wtPath = synthEngine_.getWavetableBank().getCustomWavetablePath(s);
        if (hasEmbedded || wtPath.isNotEmpty()) {
            auto* sElem = wtXml->createNewChildElement("Slot");
            sElem->setAttribute("index", s);
            if (wtPath.isNotEmpty()) {
                sElem->setAttribute("path", wtPath);
            }
            if (hasEmbedded) {
                sElem->setAttribute("name", juce::String(wtName));
                sElem->setAttribute("format", "pcm16_gzip");
                sElem->setAttribute("data", embedded.toBase64Encoding());
            }
        }
    }

    if (xml->writeTo(file)) {
        scanUserPresets();
        {
            const juce::ScopedLock sl(presetsLock_);
            for (int i = 0; i < static_cast<int>(presets_.size()); ++i) {
                if (presets_[static_cast<size_t>(i)].name == legalName && presets_[static_cast<size_t>(i)].isUserPreset) {
                    currentPresetIndex_.store(i, std::memory_order_release);
                    break;
                }
            }
        }
        patchModified_.store(false, std::memory_order_release);
        notifyNonParamStateChanged();
        updateHostDisplay(ChangeDetails().withProgramChanged(true));
        return true;
    }
    return false;
}

void VexelAudioProcessor::scanUserPresets() {
    auto dir = getUserPresetsDirectory();
    std::vector<Preset> userPresets;

    if (dir.exists()) {
        auto files = dir.findChildFiles(juce::File::findFiles, false, "*.vexel");
        files.sort();

        for (const auto& file : files) {
            auto xml = juce::parseXML(file);
            if (xml != nullptr && xml->hasTagName("VexelPreset")) {
                Preset p;
                p.name = xml->getStringAttribute("name", file.getFileNameWithoutExtension());
                p.category = xml->getStringAttribute("category", "User");
                p.subCategory = "Custom";
                p.author = xml->getStringAttribute("author", "User");
                p.description = xml->getStringAttribute("description", "");
                p.notes = xml->getStringAttribute("notes", "");
                p.tags = xml->getStringAttribute("tags", "User");
                p.location = "User / " + p.category;
                p.rating = xml->getIntAttribute("rating", 5);
                p.dateModified = xml->getStringAttribute("dateModified", file.getLastModificationTime().formatted("%Y-%m-%d"));
                p.isUserPreset = true;
                p.filePath = file;

                if (auto* paramsXml = xml->getChildByName("Parameters")) {
                    for (auto* pElem : paramsXml->getChildIterator()) {
                        if (pElem->hasTagName("Param")) {
                            juce::String id = pElem->getStringAttribute("id");
                            float val01 = static_cast<float>(pElem->getDoubleAttribute("value", 0.0));
                            if (apvts_.getParameter(id) != nullptr) {
                                float actualVal = apvts_.getParameterRange(id).convertFrom0to1(val01);
                                p.paramValues.push_back({ id, actualVal });
                            }
                        }
                    }
                }

                if (auto* matrixXml = xml->getChildByName("ModMatrix")) {
                    for (auto* rElem : matrixXml->getChildIterator()) {
                        if (rElem->hasTagName("Route")) {
                            ModRoute r;
                            r.source = sanitizeModSource(rElem->getIntAttribute("src", 0));
                            r.dest = sanitizeModDest(rElem->getIntAttribute("dst", 0));
                            float d = static_cast<float>(rElem->getDoubleAttribute("depth", 0.0));
                            r.depth = std::isfinite(d) ? std::clamp(d, -1.0f, 1.0f) : 0.0f;
                            r.active = (r.source != ModSource::None && r.dest != ModDest::None);
                            if (r.active) {
                                p.modRoutes.push_back(r);
                            }
                        }
                    }
                }

                if (auto* lfoXml = xml->getChildByName("LFONodes")) {
                    for (auto* lChild : lfoXml->getChildIterator()) {
                        if (lChild->hasTagName("LFO")) {
                            int lIdx = lChild->getIntAttribute("index", -1);
                            if (lIdx >= 0 && lIdx < 3) {
                                std::vector<LFONode> parsedNodes;
                                for (auto* nElem : lChild->getChildIterator()) {
                                    if (nElem->hasTagName("Node")) {
                                        LFONode node;
                                        node.x = static_cast<float>(nElem->getDoubleAttribute("x", 0.0));
                                        node.y = static_cast<float>(nElem->getDoubleAttribute("y", 0.5));
                                        node.tension = static_cast<float>(nElem->getDoubleAttribute("tension", 0.0));
                                        parsedNodes.push_back(node);
                                    }
                                }
                                p.lfoNodes[static_cast<size_t>(lIdx)] = sanitizeLfoNodes(std::move(parsedNodes));
                            }
                        }
                    }
                }

                if (auto* wtXml = xml->getChildByName("CustomWavetables")) {
                    for (auto* sElem : wtXml->getChildIterator()) {
                        if (sElem->hasTagName("Slot")) {
                            int slotIdx = sElem->getIntAttribute("index", -1);
                            if (slotIdx >= 0 && slotIdx < kNumCustomSlots) {
                                size_t sIdx = static_cast<size_t>(slotIdx);
                                p.customWavetablePaths[sIdx] = sElem->getStringAttribute("path", "");
                                p.customWavetableNames[sIdx] = sElem->getStringAttribute("name", "");
                                p.customWavetableDataBase64[sIdx] = sElem->getStringAttribute("data", "");
                            }
                        }
                    }
                }

                userPresets.push_back(std::move(p));
            }
        }
    }

    const juce::ScopedLock sl(presetsLock_);
    while (presets_.size() > static_cast<size_t>(numFactoryPresets_)) {
        presets_.pop_back();
    }
    for (auto& up : userPresets) {
        presets_.push_back(std::move(up));
    }
    userPresetsScanned_ = true;
}

bool VexelAudioProcessor::deleteUserPreset(int index) {
    juce::File targetFile;
    {
        const juce::ScopedLock sl(presetsLock_);
        if (index < 0 || index >= static_cast<int>(presets_.size())) return false;
        if (!presets_[static_cast<size_t>(index)].isUserPreset) return false;
        targetFile = presets_[static_cast<size_t>(index)].filePath;
    }
    return deleteUserPresetByFile(targetFile);
}

bool VexelAudioProcessor::deleteUserPresetByFile(const juce::File& filePath) {
    if (filePath == juce::File()) return false;
    auto userDir = getUserPresetsDirectory();
    if (!filePath.isAChildOf(userDir)) return false;

    juce::String curName;
    bool wasCurrent = false;
    bool foundUserPreset = false;

    {
        const juce::ScopedLock sl(presetsLock_);
        int curIdx = currentPresetIndex_.load(std::memory_order_acquire);
        if (curIdx >= 0 && curIdx < static_cast<int>(presets_.size())) {
            curName = presets_[static_cast<size_t>(curIdx)].name;
        }
        for (size_t i = 0; i < presets_.size(); ++i) {
            if (presets_[i].isUserPreset && presets_[i].filePath == filePath) {
                foundUserPreset = true;
                wasCurrent = (static_cast<int>(i) == curIdx);
                break;
            }
        }
    }

    if (!foundUserPreset) return false;
    if (!filePath.deleteFile()) return false;

    scanUserPresets();

    if (wasCurrent) {
        // Do NOT reset or switch patch over user edits (fixes N-4)
        currentPresetIndex_.store(-1, std::memory_order_release);
    } else {
        const juce::ScopedLock sl(presetsLock_);
        int found = -1;
        for (size_t i = 0; i < presets_.size(); ++i) {
            if (presets_[i].name == curName) {
                found = static_cast<int>(i);
                break;
            }
        }
        currentPresetIndex_.store(found, std::memory_order_release);
    }

    notifyNonParamStateChanged();
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
    return true;
}

void VexelAudioProcessor::loadPresetByIndex(int index, bool recordUndo) {
    Preset p;
    {
        const juce::ScopedLock sl(presetsLock_);
        if (index < 0 || index >= static_cast<int>(presets_.size())) {
            return;
        }
        p = presets_[static_cast<size_t>(index)];
    }

    ScopedSuppressModified suppress(suppressModifiedDepth_);
    ScopedSuppressUndo suppressUndo(suppressUndoDepth_);
    currentPresetIndex_.store(index, std::memory_order_release);

    // Reset all parameters to defaults to eliminate cross-preset leakage (P1-10)
    for (auto* param : getParameters()) {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param)) {
            ranged->setValueNotifyingHost(ranged->getDefaultValue());
        }
    }

    for (const auto& [paramId, val] : p.paramValues) {
        if (auto* param = apvts_.getParameter(paramId)) {
            param->setValueNotifyingHost(apvts_.getParameterRange(paramId).convertTo0to1(val));
        }
    }

    // Batch publish mod routes atomically in a single triple-buffer swap
    ModulationMatrix::Storage routeBatch{};
    for (size_t r = 0; r < p.modRoutes.size() && r < static_cast<size_t>(kMaxModRoutes); ++r) {
        routeBatch.routes[r] = p.modRoutes[r];
    }
    synthEngine_.getModMatrix().setRoutes(routeBatch);

    // Apply LFO custom nodes if defined (fixes N-5)
    for (int i = 0; i < 3; ++i) {
        if (p.lfoNodes[static_cast<size_t>(i)].size() >= 2) {
            synthEngine_.getLFO(i).setNodes(p.lfoNodes[static_cast<size_t>(i)]);
        } else {
            std::vector<LFONode> def = {
                { 0.0f, 0.0f, 0.0f },
                { 0.5f, 1.0f, 0.0f },
                { 1.0f, 0.0f, 0.0f }
            };
            synthEngine_.getLFO(i).setNodes(def);
        }
    }

    // Apply custom wavetables (embedded data first for portability, then path fallback, else record warning)
    juce::StringArray missingNotices;
    for (int s = 0; s < kNumCustomSlots; ++s) {
        size_t sIdx = static_cast<size_t>(s);
        const auto& wtDataB64 = p.customWavetableDataBase64[sIdx];
        const auto& wtName = p.customWavetableNames[sIdx];
        const auto& wtPath = p.customWavetablePaths[sIdx];

        bool loaded = false;
        if (wtDataB64.isNotEmpty()) {
            juce::MemoryBlock decoded;
            if (decoded.fromBase64Encoding(wtDataB64)) {
                loaded = synthEngine_.getWavetableBank().importCustomWavetableEmbedded(
                    s, decoded, wtName.toStdString(), wtPath
                );
            }
        }
        if (!loaded && wtPath.isNotEmpty()) {
            juce::File wtFile(wtPath);
            if (wtFile.existsAsFile()) {
                loaded = synthEngine_.getWavetableBank().loadCustomWavetable(s, wtFile);
            }
        }
        if (!loaded) {
            synthEngine_.getWavetableBank().clearCustomWavetable(s);
            if (wtDataB64.isNotEmpty() || wtPath.isNotEmpty()) {
                juce::String slotLabel = (s == 0) ? "OSC A" : "OSC B";
                juce::String displayRef = wtPath.isNotEmpty() ? juce::File(wtPath).getFileName() : wtName;
                missingNotices.add(slotLabel + ": " + (displayRef.isNotEmpty() ? displayRef : "Custom WAV"));
            }
        }
    }

    if (!missingNotices.isEmpty()) {
        setMissingWavetableWarning("Missing custom wavetable (" + missingNotices.joinIntoString(", ") + ") - fell back to Basic Shapes.");
    } else {
        clearMissingWavetableWarning();
    }

    patchModified_.store(false, std::memory_order_release);
    if (recordUndo) {
        const juce::ScopedLock sl(undoLock_);
        undoHistory_.commit(capturePatchSnapshot());
    }
    notifyNonParamStateChanged();
}

void VexelAudioProcessor::setCurrentProgram(int index) {
    ensureUserPresetsScanned();
    loadPresetByIndex(index);
}

const juce::String VexelAudioProcessor::getProgramName(int index) {
    ensureUserPresetsScanned();
    const juce::ScopedLock sl(presetsLock_);
    if (index >= 0 && index < static_cast<int>(presets_.size())) {
        return presets_[static_cast<size_t>(index)].name;
    }
    return {};
}

void VexelAudioProcessor::writeNonParamStateToTree(juce::ValueTree& targetState) const {
    auto matrixTree = targetState.getOrCreateChildWithName("ModMatrix", nullptr);
    matrixTree.removeAllChildren(nullptr);
    auto allRoutes = synthEngine_.getModMatrix().getAllRoutes();
    for (int i = 0; i < kMaxModRoutes; ++i) {
        const auto& r = allRoutes.routes[static_cast<size_t>(i)];
        if (r.active) {
            juce::ValueTree routeTree("Route");
            routeTree.setProperty("slot", i, nullptr);
            routeTree.setProperty("src", static_cast<int>(r.source), nullptr);
            routeTree.setProperty("dst", static_cast<int>(r.dest), nullptr);
            routeTree.setProperty("depth", r.depth, nullptr);
            matrixTree.addChild(routeTree, -1, nullptr);
        }
    }

    auto lfoTree = targetState.getOrCreateChildWithName("LFONodes", nullptr);
    lfoTree.removeAllChildren(nullptr);
    for (int i = 0; i < 3; ++i) {
        auto nodes = synthEngine_.getLFO(i).getNodes();
        juce::ValueTree lfoChild("LFO");
        lfoChild.setProperty("index", i, nullptr);
        for (const auto& n : nodes) {
            juce::ValueTree nodeTree("Node");
            nodeTree.setProperty("x", n.x, nullptr);
            nodeTree.setProperty("y", n.y, nullptr);
            nodeTree.setProperty("tension", n.tension, nullptr);
            lfoChild.addChild(nodeTree, -1, nullptr);
        }
        lfoTree.addChild(lfoChild, -1, nullptr);
    }

    auto wtTree = targetState.getOrCreateChildWithName("CustomWavetables", nullptr);
    wtTree.removeAllChildren(nullptr);
    for (int s = 0; s < kNumCustomSlots; ++s) {
        juce::MemoryBlock embedded;
        std::string wtName;
        bool hasEmbedded = synthEngine_.getWavetableBank().exportCustomWavetableEmbedded(s, embedded, wtName);
        juce::String path = synthEngine_.getWavetableBank().getCustomWavetablePath(s);
        if (hasEmbedded || path.isNotEmpty()) {
            juce::ValueTree slotTree("Slot");
            slotTree.setProperty("index", s, nullptr);
            if (path.isNotEmpty()) {
                slotTree.setProperty("path", path, nullptr);
            }
            if (hasEmbedded) {
                slotTree.setProperty("name", juce::String(wtName), nullptr);
                slotTree.setProperty("format", "pcm16_gzip", nullptr);
                slotTree.setProperty("data", embedded.toBase64Encoding(), nullptr);
            }
            wtTree.addChild(slotTree, -1, nullptr);
        }
    }
}

void VexelAudioProcessor::applyNonParamStateFromTree(const juce::ValueTree& sourceState) {
    std::array<bool, kNumCustomSlots> loadedCustomSlots{};
    juce::StringArray missingNotices;
    auto wtTree = sourceState.getChildWithName("CustomWavetables");
    if (wtTree.isValid()) {
        for (int i = 0; i < wtTree.getNumChildren(); ++i) {
            auto slotTree = wtTree.getChild(i);
            if (slotTree.hasType("Slot")) {
                int slot = slotTree.getProperty("index", -1);
                if (slot < 0 || slot >= kNumCustomSlots) continue;

                juce::String path = slotTree.getProperty("path", "");
                juce::String name = slotTree.getProperty("name", "");
                juce::String dataB64 = slotTree.getProperty("data", "");

                bool loaded = false;
                if (dataB64.isNotEmpty()) {
                    juce::MemoryBlock decoded;
                    if (decoded.fromBase64Encoding(dataB64)) {
                        loaded = synthEngine_.getWavetableBank().importCustomWavetableEmbedded(
                            slot, decoded, name.toStdString(), path
                        );
                    }
                }
                if (!loaded && path.isNotEmpty()) {
                    juce::File f(path);
                    if (f.existsAsFile()) {
                        loaded = synthEngine_.getWavetableBank().loadCustomWavetable(slot, f);
                    }
                }

                if (loaded) {
                    loadedCustomSlots[static_cast<size_t>(slot)] = true;
                } else if (dataB64.isNotEmpty() || path.isNotEmpty()) {
                    juce::String slotLabel = (slot == 0) ? "OSC A" : "OSC B";
                    juce::String displayRef = path.isNotEmpty() ? juce::File(path).getFileName() : name;
                    missingNotices.add(slotLabel + ": " + (displayRef.isNotEmpty() ? displayRef : "Custom WAV"));
                }
            }
        }
    }
    for (int s = 0; s < kNumCustomSlots; ++s) {
        if (!loadedCustomSlots[static_cast<size_t>(s)]) {
            synthEngine_.getWavetableBank().clearCustomWavetable(s);
        }
    }
    if (!missingNotices.isEmpty()) {
        setMissingWavetableWarning("Missing custom wavetable (" + missingNotices.joinIntoString(", ") + ") - fell back to Basic Shapes.");
    } else {
        clearMissingWavetableWarning();
    }

    ModulationMatrix::Storage routeBatch{};
    auto matrixTree = sourceState.getChildWithName("ModMatrix");
    if (matrixTree.isValid()) {
        for (int i = 0; i < matrixTree.getNumChildren(); ++i) {
            auto routeTree = matrixTree.getChild(i);
            if (routeTree.hasType("Route")) {
                int slot = routeTree.getProperty("slot", -1);
                if (slot >= 0 && slot < kMaxModRoutes) {
                    auto& r = routeBatch.routes[static_cast<size_t>(slot)];
                    r.source = sanitizeModSource(static_cast<int>(routeTree.getProperty("src", 0)));
                    r.dest = sanitizeModDest(static_cast<int>(routeTree.getProperty("dst", 0)));
                    float d = static_cast<float>(routeTree.getProperty("depth", 0.0f));
                    r.depth = std::isfinite(d) ? std::clamp(d, -1.0f, 1.0f) : 0.0f;
                    r.active = (r.source != ModSource::None && r.dest != ModDest::None);
                }
            }
        }
    }
    synthEngine_.getModMatrix().setRoutes(routeBatch);

    auto lfoTree = sourceState.getChildWithName("LFONodes");
    if (lfoTree.isValid()) {
        for (int i = 0; i < lfoTree.getNumChildren(); ++i) {
            auto lfoChild = lfoTree.getChild(i);
            if (lfoChild.hasType("LFO")) {
                int lfoIdx = lfoChild.getProperty("index", -1);
                if (lfoIdx >= 0 && lfoIdx < 3) {
                    std::vector<LFONode> nodes;
                    for (int n = 0; n < lfoChild.getNumChildren(); ++n) {
                        auto nodeTree = lfoChild.getChild(n);
                        if (nodeTree.hasType("Node")) {
                            LFONode node;
                            node.x = static_cast<float>(nodeTree.getProperty("x", 0.0f));
                            node.y = static_cast<float>(nodeTree.getProperty("y", 0.5f));
                            node.tension = static_cast<float>(nodeTree.getProperty("tension", 0.0f));
                            nodes.push_back(node);
                        }
                    }
                    nodes = sanitizeLfoNodes(std::move(nodes));
                    if (nodes.size() >= 2) {
                        synthEngine_.getLFO(lfoIdx).setNodes(nodes);
                    }
                }
            }
        }
    }

    notifyNonParamStateChanged();
}

void VexelAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    // Copy state first — never mutate apvts_.state on a potentially non-message host thread
    auto state = apvts_.copyState();
    state.setProperty("stateVersion", kCurrentStateVersion, nullptr);
    writeNonParamStateToTree(state);

    int activeIdx = currentPresetIndex_.load(std::memory_order_acquire);
    state.setProperty("currentPreset", activeIdx, nullptr);
    state.setProperty("patchModified", patchModified_.load(std::memory_order_acquire), nullptr);
    {
        const juce::ScopedLock sl(presetsLock_);
        if (activeIdx >= 0 && activeIdx < static_cast<int>(presets_.size())) {
            state.setProperty("presetName", presets_[static_cast<size_t>(activeIdx)].name, nullptr);
        } else {
            state.removeProperty("presetName", nullptr);
        }
    }
    state.setProperty("guiScale", guiScale_.load(std::memory_order_acquire), nullptr);

    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void VexelAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts_.state.getType())) {
        ScopedSuppressModified suppress(suppressModifiedDepth_);
        ScopedSuppressUndo suppressUndo(suppressUndoDepth_);
        auto state = juce::ValueTree::fromXml(*xmlState);

        int loadedVersion = static_cast<int>(state.getProperty("stateVersion", 0));
        lastLoadedStateVersion_.store(loadedVersion, std::memory_order_release);

        apvts_.replaceState(state);

        // Snap discrete/bool parameters whose raw normalized value drifted within a step
        // (JUCE APVTS skips setValue when the snapped denormalized value is unchanged)
        for (auto* p : getParameters()) {
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p)) {
                if (ranged->isDiscrete()) {
                    float raw01 = ranged->getValue();
                    float snapped01 = ranged->convertTo0to1(
                        ranged->getNormalisableRange().snapToLegalValue(ranged->convertFrom0to1(raw01))
                    );
                    if (std::abs(raw01 - snapped01) > 1e-4f) {
                        ranged->setValueNotifyingHost(snapped01);
                    }
                }
            }
        }

        applyNonParamStateFromTree(state);

        if (state.hasProperty("presetName")) {
            juce::String pName = state.getProperty("presetName");
            auto findByName = [this, &pName]() -> int {
                const juce::ScopedLock sl(presetsLock_);
                for (size_t i = 0; i < presets_.size(); ++i) {
                    if (presets_[i].name == pName) {
                        return static_cast<int>(i);
                    }
                }
                return -1;
            };

            int found = findByName();
            if (found < 0) {
                ensureUserPresetsScanned();
                found = findByName();
            }
            // If a named preset no longer exists, mark as modified (-1) rather than showing the wrong preset name
            currentPresetIndex_.store(found, std::memory_order_release);
        } else if (state.hasProperty("currentPreset")) {
            int pIdx = state.getProperty("currentPreset");
            const juce::ScopedLock sl(presetsLock_);
            if (pIdx >= 0 && pIdx < static_cast<int>(presets_.size())) {
                currentPresetIndex_.store(pIdx, std::memory_order_release);
            } else {
                currentPresetIndex_.store(-1, std::memory_order_release);
            }
        }

        bool restoredMod = state.hasProperty("patchModified")
            ? static_cast<bool>(state.getProperty("patchModified"))
            : (currentPresetIndex_.load(std::memory_order_acquire) < 0);
        patchModified_.store(restoredMod, std::memory_order_release);

        if (state.hasProperty("guiScale")) {
            float restoredScale = std::clamp(static_cast<float>(state.getProperty("guiScale")), 0.75f, 2.5f);
            guiScale_.store(restoredScale, std::memory_order_release);
        }
    }
}

// ==============================================================================
// Phase 1 Core: Panic, MIDI Learn / CC Map / Program Change, Undo/Redo,
//               Favorites, and Offline 24-bit Stereo One-Shot WAV Export
// ==============================================================================

void VexelAudioProcessor::triggerPanic() noexcept {
    keyboardState_.allNotesOff(0);
    panicRequested_.store(true, std::memory_order_release);
}

void VexelAudioProcessor::buildMappedParamTable() {
    paramTable_.clear();
    for (auto* p : getParameters()) {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p)) {
            if (static_cast<int>(paramTable_.size()) >= kMaxMappedParams) {
                break;
            }
            if (auto* raw = apvts_.getRawParameterValue(ranged->paramID)) {
                paramTable_.push_back({ ranged, raw, ranged->paramID });
            }
        }
    }
    mappedParamCount_ = static_cast<int>(paramTable_.size());
}

int VexelAudioProcessor::findMappedParamIndex(const juce::String& paramId) const {
    for (int i = 0; i < mappedParamCount_; ++i) {
        if (paramTable_[static_cast<size_t>(i)].paramId == paramId) {
            return i;
        }
    }
    return -1;
}

void VexelAudioProcessor::publishMidiMapToAudioThread() {
    MidiCCMapTable table{};
    {
        const juce::ScopedLock sl(midiMapLock_);
        int outCount = 0;
        for (const auto& nb : midiCCBindings_) {
            if (outCount >= kMaxMidiCCBindings) break;
            int pIdx = findMappedParamIndex(nb.paramId);
            if (pIdx < 0 || nb.ccNumber < 0 || nb.ccNumber > 127) continue;

            auto& dst = table.bindings[static_cast<size_t>(outCount++)];
            dst.ccNumber = nb.ccNumber;
            dst.channel = std::clamp(nb.channel, 0, 16);
            dst.paramIndex = pIdx;
            dst.mode = nb.mode;
            dst.sensitivity = std::isfinite(nb.sensitivity)
                ? std::clamp(nb.sensitivity, 0.001f, 0.25f)
                : kDefaultRelativeSensitivity;
            dst.active = true;
            if (dst.ccNumber == 1) {
                table.cc1Bound = true;
            }
        }
        table.count = outCount;
    }
    midiMapTripleBuffer_.write(table);
}

void VexelAudioProcessor::startMidiLearn(const juce::String& paramId) {
    int idx = findMappedParamIndex(paramId);
    if (idx < 0) return;
    midiLearnCompleted_.store(false, std::memory_order_release);
    midiLearnParamIndex_.store(idx, std::memory_order_release);
    notifyNonParamStateChanged();
}

void VexelAudioProcessor::cancelMidiLearn() noexcept {
    midiLearnParamIndex_.store(-1, std::memory_order_release);
    midiLearnCompleted_.store(false, std::memory_order_release);
    notifyNonParamStateChanged();
}

juce::String VexelAudioProcessor::getMidiLearnParamId() const {
    int idx = midiLearnParamIndex_.load(std::memory_order_acquire);
    if (idx >= 0 && idx < mappedParamCount_) {
        return paramTable_[static_cast<size_t>(idx)].paramId;
    }
    return {};
}

bool VexelAudioProcessor::isMidiLearning(const juce::String& paramId) const {
    int idx = midiLearnParamIndex_.load(std::memory_order_acquire);
    return (idx >= 0 && idx < mappedParamCount_ && paramTable_[static_cast<size_t>(idx)].paramId == paramId);
}

void VexelAudioProcessor::setMidiCCBinding(int ccNumber, int channel, const juce::String& paramId,
                                           MidiCCMode mode, float sensitivity, bool persistDefault) {
    if (ccNumber < 0 || ccNumber > 127 || findMappedParamIndex(paramId) < 0) return;
    {
        const juce::ScopedLock sl(midiMapLock_);
        // Replace any existing binding for the same parameter or same (cc, channel)
        midiCCBindings_.erase(
            std::remove_if(midiCCBindings_.begin(), midiCCBindings_.end(), [&](const MidiCCNamedBinding& b) {
                return b.paramId == paramId || (b.ccNumber == ccNumber && b.channel == channel);
            }),
            midiCCBindings_.end()
        );
        if (static_cast<int>(midiCCBindings_.size()) < kMaxMidiCCBindings) {
            midiCCBindings_.push_back({
                ccNumber,
                std::clamp(channel, 0, 16),
                paramId,
                mode,
                std::isfinite(sensitivity) ? std::clamp(sensitivity, 0.001f, 0.25f) : kDefaultRelativeSensitivity
            });
        }
        activeMidiProfile_ = MidiMapProfile::Custom;
        activeMidiProfileName_ = "Custom";
    }
    publishMidiMapToAudioThread();
    if (persistDefault) {
        saveDefaultMidiMap();
    }
    notifyNonParamStateChanged();
}

void VexelAudioProcessor::clearMidiCCBindingForParam(const juce::String& paramId, bool persistDefault) {
    {
        const juce::ScopedLock sl(midiMapLock_);
        auto oldSize = midiCCBindings_.size();
        midiCCBindings_.erase(
            std::remove_if(midiCCBindings_.begin(), midiCCBindings_.end(), [&](const MidiCCNamedBinding& b) {
                return b.paramId == paramId;
            }),
            midiCCBindings_.end()
        );
        if (midiCCBindings_.size() == oldSize) return;
        activeMidiProfile_ = MidiMapProfile::Custom;
        activeMidiProfileName_ = "Custom";
    }
    publishMidiMapToAudioThread();
    if (persistDefault) {
        saveDefaultMidiMap();
    }
    notifyNonParamStateChanged();
}

void VexelAudioProcessor::setMidiCCModeForParam(const juce::String& paramId, MidiCCMode mode, bool persistDefault) {
    bool changed = false;
    {
        const juce::ScopedLock sl(midiMapLock_);
        for (auto& b : midiCCBindings_) {
            if (b.paramId == paramId) {
                b.mode = mode;
                changed = true;
            }
        }
        if (changed) {
            activeMidiProfile_ = MidiMapProfile::Custom;
            activeMidiProfileName_ = "Custom";
        }
    }
    if (changed) {
        publishMidiMapToAudioThread();
        if (persistDefault) {
            saveDefaultMidiMap();
        }
        notifyNonParamStateChanged();
    }
}

void VexelAudioProcessor::clearAllMidiCCBindings(bool persistDefault) {
    {
        const juce::ScopedLock sl(midiMapLock_);
        midiCCBindings_.clear();
        activeMidiProfile_ = MidiMapProfile::Custom;
        activeMidiProfileName_ = "Empty";
    }
    publishMidiMapToAudioThread();
    if (persistDefault) {
        saveDefaultMidiMap();
    }
    notifyNonParamStateChanged();
}

void VexelAudioProcessor::loadMidiMapProfile(MidiMapProfile profile, bool persistDefault) {
    {
        const juce::ScopedLock sl(midiMapLock_);
        midiCCBindings_ = buildMidiMapProfile(profile);
        activeMidiProfile_ = profile;
        activeMidiProfileName_ = midiMapProfileName(profile);
    }
    publishMidiMapToAudioThread();
    if (persistDefault) {
        saveDefaultMidiMap();
    }
    notifyNonParamStateChanged();
}

MidiMapProfile VexelAudioProcessor::getActiveMidiMapProfile() const {
    const juce::ScopedLock sl(midiMapLock_);
    return activeMidiProfile_;
}

juce::String VexelAudioProcessor::getActiveMidiMapProfileName() const {
    const juce::ScopedLock sl(midiMapLock_);
    return activeMidiProfileName_;
}

std::vector<MidiCCNamedBinding> VexelAudioProcessor::getMidiCCBindings() const {
    const juce::ScopedLock sl(midiMapLock_);
    return midiCCBindings_;
}

bool VexelAudioProcessor::findMidiCCBindingForParam(const juce::String& paramId, MidiCCNamedBinding& outBinding) const {
    const juce::ScopedLock sl(midiMapLock_);
    for (const auto& b : midiCCBindings_) {
        if (b.paramId == paramId) {
            outBinding = b;
            return true;
        }
    }
    return false;
}

juce::File VexelAudioProcessor::getDefaultMidiMapFile() const {
    if (midiMapFileOverride_ != juce::File()) {
        return midiMapFileOverride_;
    }
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile(identity::kCompanyName)
        .getChildFile(identity::kAppName)
        .getChildFile("MidiMaps")
        .getChildFile("default.vexelmidimap");
}

bool VexelAudioProcessor::saveMidiMapToFile(const juce::File& file) const {
    if (file == juce::File()) return false;
    auto parentDir = file.getParentDirectory();
    if (!parentDir.exists()) {
        parentDir.createDirectory();
    }
    std::vector<MidiCCNamedBinding> copy;
    juce::String name;
    {
        const juce::ScopedLock sl(midiMapLock_);
        copy = midiCCBindings_;
        name = activeMidiProfileName_;
    }
    auto xml = serializeMidiMapToXml(copy, name);
    return xml != nullptr && xml->writeTo(file);
}

bool VexelAudioProcessor::loadMidiMapFromFile(const juce::File& file, bool persistAsDefault) {
    if (!file.existsAsFile()) return false;
    auto xml = juce::parseXML(file);
    if (xml == nullptr) return false;

    std::vector<MidiCCNamedBinding> loaded;
    juce::String loadedName;
    if (!deserializeMidiMapFromXml(*xml, loaded, loadedName)) {
        return false;
    }

    // Filter out unknown parameter IDs safely
    std::vector<MidiCCNamedBinding> valid;
    for (auto& b : loaded) {
        if (findMappedParamIndex(b.paramId) >= 0) {
            valid.push_back(std::move(b));
        }
    }

    {
        const juce::ScopedLock sl(midiMapLock_);
        midiCCBindings_ = std::move(valid);
        activeMidiProfileName_ = loadedName.isNotEmpty() ? loadedName : file.getFileNameWithoutExtension();
        if (activeMidiProfileName_ == midiMapProfileName(MidiMapProfile::FactoryDefault)) {
            activeMidiProfile_ = MidiMapProfile::FactoryDefault;
        } else if (activeMidiProfileName_ == midiMapProfileName(MidiMapProfile::MpkMiniMk3Absolute)) {
            activeMidiProfile_ = MidiMapProfile::MpkMiniMk3Absolute;
        } else if (activeMidiProfileName_ == midiMapProfileName(MidiMapProfile::MpkMiniMk3Relative)) {
            activeMidiProfile_ = MidiMapProfile::MpkMiniMk3Relative;
        } else if (activeMidiProfileName_ == midiMapProfileName(MidiMapProfile::MpkMiniMk3Prog1CC1To8)) {
            activeMidiProfile_ = MidiMapProfile::MpkMiniMk3Prog1CC1To8;
        } else if (activeMidiProfileName_ == midiMapProfileName(MidiMapProfile::PreSonusAtom)) {
            activeMidiProfile_ = MidiMapProfile::PreSonusAtom;
        } else if (activeMidiProfileName_ == midiMapProfileName(MidiMapProfile::MpkMiniAndAtom)) {
            activeMidiProfile_ = MidiMapProfile::MpkMiniAndAtom;
        } else {
            activeMidiProfile_ = MidiMapProfile::Custom;
        }
    }

    publishMidiMapToAudioThread();
    if (persistAsDefault && file != getDefaultMidiMapFile()) {
        saveDefaultMidiMap();
    }
    notifyNonParamStateChanged();
    return true;
}

void VexelAudioProcessor::loadDefaultMidiMap() {
    auto defFile = getDefaultMidiMapFile();
    if (defFile.existsAsFile() && loadMidiMapFromFile(defFile, false)) {
        return;
    }
    loadMidiMapProfile(MidiMapProfile::FactoryDefault, false);
}

void VexelAudioProcessor::saveDefaultMidiMap() const {
    saveMidiMapToFile(getDefaultMidiMapFile());
}

void VexelAudioProcessor::setProgramChangeEnabled(bool enabled, bool persistGlobally) {
    programChangeEnabled_.store(enabled, std::memory_order_release);
    if (persistGlobally) {
        saveGlobalMidiSettings();
    }
    notifyNonParamStateChanged();
}

void VexelAudioProcessor::loadGlobalMidiSettings() {
    auto props = createSettingsFile();
    if (props != nullptr && props->containsKey("midiProgramChangeEnabled")) {
        programChangeEnabled_.store(props->getBoolValue("midiProgramChangeEnabled", true), std::memory_order_release);
    } else {
        programChangeEnabled_.store(true, std::memory_order_release);
    }
}

void VexelAudioProcessor::saveGlobalMidiSettings() {
    auto props = createSettingsFile();
    if (props != nullptr) {
        props->setValue("midiProgramChangeEnabled", programChangeEnabled_.load(std::memory_order_acquire));
        props->saveIfNeeded();
    }
}

void VexelAudioProcessor::flushPendingMidiUpdates() {
    // 1. Complete any captured MIDI Learn binding
    if (midiLearnCompleted_.exchange(false, std::memory_order_acq_rel)) {
        int pIdx = midiLearnCapturedParam_.load(std::memory_order_relaxed);
        int cc   = midiLearnCapturedCC_.load(std::memory_order_relaxed);
        int ch   = midiLearnCapturedCh_.load(std::memory_order_relaxed);
        if (pIdx >= 0 && pIdx < mappedParamCount_ && cc >= 0 && cc <= 127) {
            const juce::String paramId = paramTable_[static_cast<size_t>(pIdx)].paramId;
            MidiCCMode existingMode = MidiCCMode::Absolute;
            MidiCCNamedBinding prev{};
            if (findMidiCCBindingForParam(paramId, prev)) {
                existingMode = prev.mode;
            }
            setMidiCCBinding(cc, ch, paramId, existingMode, kDefaultRelativeSensitivity, true);
        }
    }

    // 2. Sync audio-thread MIDI CC updates back into APVTS/GUI/host safely on message thread
    if (hasPendingMidiParams_.exchange(false, std::memory_order_acq_rel)) {
        for (int i = 0; i < mappedParamCount_; ++i) {
            const size_t slot = static_cast<size_t>(i);
            if (pendingMidiParamDirty_[slot].exchange(0, std::memory_order_acq_rel) != 0) {
                float norm = std::clamp(pendingMidiParamNorm_[slot].load(std::memory_order_relaxed), 0.0f, 1.0f);
                paramTable_[slot].param->setValueNotifyingHost(norm);
            }
        }
    }

    // 3. Apply any MIDI Program Change preset switch on the message thread
    int pc = pendingProgramChange_.exchange(-1, std::memory_order_acq_rel);
    if (pc >= 0 && programChangeEnabled_.load(std::memory_order_acquire)) {
        ensureUserPresetsScanned();
        if (pc < getTotalPresetCount()) {
            loadPresetByIndex(pc, true);
        }
    }
}

// ==============================================================================
// Undo / Redo History
// ==============================================================================

PatchSnapshot VexelAudioProcessor::capturePatchSnapshot() const {
    PatchSnapshot snap;
    snap.paramNormValues.reserve(static_cast<size_t>(mappedParamCount_));
    for (int i = 0; i < mappedParamCount_; ++i) {
        snap.paramNormValues.push_back(paramTable_[static_cast<size_t>(i)].param->getValue());
    }
    snap.modRoutes = synthEngine_.getModMatrix().getAllRoutes();
    for (int i = 0; i < 3; ++i) {
        snap.lfoNodes[static_cast<size_t>(i)] = synthEngine_.getLFO(i).getNodes();
    }
    snap.presetIndex = currentPresetIndex_.load(std::memory_order_acquire);
    snap.patchModified = patchModified_.load(std::memory_order_acquire);
    return snap;
}

void VexelAudioProcessor::applyPatchSnapshot(const PatchSnapshot& snap) {
    ScopedSuppressModified suppressMod(suppressModifiedDepth_);
    ScopedSuppressUndo suppressUndo(suppressUndoDepth_);

    const size_t count = std::min(snap.paramNormValues.size(), static_cast<size_t>(mappedParamCount_));
    for (size_t i = 0; i < count; ++i) {
        float targetNorm = std::clamp(snap.paramNormValues[i], 0.0f, 1.0f);
        if (std::abs(paramTable_[i].param->getValue() - targetNorm) > 1e-5f) {
            paramTable_[i].param->setValueNotifyingHost(targetNorm);
        }
    }

    synthEngine_.getModMatrix().setRoutes(snap.modRoutes);
    for (int i = 0; i < 3; ++i) {
        if (snap.lfoNodes[static_cast<size_t>(i)].size() >= 2) {
            synthEngine_.getLFO(i).setNodes(snap.lfoNodes[static_cast<size_t>(i)]);
        }
    }

    currentPresetIndex_.store(snap.presetIndex, std::memory_order_release);
    patchModified_.store(snap.patchModified, std::memory_order_release);
    notifyNonParamStateChanged();
}

void VexelAudioProcessor::commitUndoSnapshot() {
    if (suppressUndoDepth_.load(std::memory_order_acquire) > 0) {
        return;
    }
    PatchSnapshot snap = capturePatchSnapshot();
    const juce::ScopedLock sl(undoLock_);
    undoHistory_.commit(std::move(snap));
}

void VexelAudioProcessor::resetUndoHistory() {
    PatchSnapshot snap = capturePatchSnapshot();
    const juce::ScopedLock sl(undoLock_);
    undoHistory_.reset(std::move(snap));
}

bool VexelAudioProcessor::canUndo() const {
    const juce::ScopedLock sl(undoLock_);
    return undoHistory_.canUndo();
}

bool VexelAudioProcessor::canRedo() const {
    const juce::ScopedLock sl(undoLock_);
    return undoHistory_.canRedo();
}

size_t VexelAudioProcessor::getUndoDepth() const {
    const juce::ScopedLock sl(undoLock_);
    return undoHistory_.getUndoDepth();
}

size_t VexelAudioProcessor::getRedoDepth() const {
    const juce::ScopedLock sl(undoLock_);
    return undoHistory_.getRedoDepth();
}

bool VexelAudioProcessor::undo() {
    PatchSnapshot target;
    {
        const juce::ScopedLock sl(undoLock_);
        const auto* ptr = undoHistory_.undo();
        if (ptr == nullptr) return false;
        target = *ptr;
    }
    applyPatchSnapshot(target);
    return true;
}

bool VexelAudioProcessor::redo() {
    PatchSnapshot target;
    {
        const juce::ScopedLock sl(undoLock_);
        const auto* ptr = undoHistory_.redo();
        if (ptr == nullptr) return false;
        target = *ptr;
    }
    applyPatchSnapshot(target);
    return true;
}

// ==============================================================================
// Preset Favorites (Global Persistence)
// ==============================================================================

void VexelAudioProcessor::loadFavoritePresets() {
    std::set<juce::String> loaded;
    auto props = createSettingsFile();
    if (props != nullptr && props->containsKey("favoritePresets")) {
        auto raw = props->getValue("favoritePresets");
        auto lines = juce::StringArray::fromLines(raw);
        for (const auto& line : lines) {
            auto trimmed = line.trim();
            if (trimmed.isNotEmpty()) {
                loaded.insert(trimmed);
            }
        }
    }
    const juce::ScopedLock sl(favoritesLock_);
    favoritePresets_ = std::move(loaded);
}

void VexelAudioProcessor::saveFavoritePresets() const {
    juce::StringArray lines;
    {
        const juce::ScopedLock sl(favoritesLock_);
        for (const auto& name : favoritePresets_) {
            lines.add(name);
        }
    }
    auto props = createSettingsFile();
    if (props != nullptr) {
        props->setValue("favoritePresets", lines.joinIntoString("\n"));
        props->saveIfNeeded();
    }
}

bool VexelAudioProcessor::isPresetFavorite(const juce::String& presetName) const {
    const juce::ScopedLock sl(favoritesLock_);
    return favoritePresets_.count(presetName.trim()) > 0;
}

void VexelAudioProcessor::setPresetFavorite(const juce::String& presetName, bool isFavorite) {
    auto key = presetName.trim();
    if (key.isEmpty()) return;
    bool changed = false;
    {
        const juce::ScopedLock sl(favoritesLock_);
        if (isFavorite) {
            changed = favoritePresets_.insert(key).second;
        } else {
            changed = (favoritePresets_.erase(key) > 0);
        }
    }
    if (changed) {
        saveFavoritePresets();
        notifyNonParamStateChanged();
    }
}

bool VexelAudioProcessor::togglePresetFavorite(const juce::String& presetName) {
    auto key = presetName.trim();
    if (key.isEmpty()) return false;
    bool nowFav = false;
    {
        const juce::ScopedLock sl(favoritesLock_);
        if (favoritePresets_.count(key) > 0) {
            favoritePresets_.erase(key);
            nowFav = false;
        } else {
            favoritePresets_.insert(key);
            nowFav = true;
        }
    }
    saveFavoritePresets();
    notifyNonParamStateChanged();
    return nowFav;
}

// ==============================================================================
// Offline 24-Bit Stereo One-Shot WAV Render (with Full Release & FX Tail)
// ==============================================================================

bool VexelAudioProcessor::renderOneShotToBuffer(juce::AudioBuffer<float>& outBuffer,
                                                int midiNote, float velocity,
                                                double holdSeconds, double maxTailSeconds,
                                                double sampleRateOverride) const {
    double sr = sampleRateOverride;
    if (sr < 8000.0) {
        sr = getSampleRate();
    }
    if (sr < 8000.0) {
        sr = synthEngine_.getSampleRate();
    }
    if (sr < 8000.0) {
        sr = 44100.0;
    }

    int clampedNote = std::clamp(midiNote, 0, 127);
    float clampedVel = std::clamp(velocity, 0.05f, 1.0f);
    double clampedHold = std::clamp(holdSeconds, 0.05, 10.0);
    double clampedMaxTail = std::clamp(maxTailSeconds, 0.25, 20.0);

    constexpr int renderBlockSize = 512;
    SynthEngine offlineEngine;
    offlineEngine.prepare(sr, renderBlockSize);

    // Clone custom wavetables, modulation routes, and LFO curves into isolated offline engine
    for (int s = 0; s < kNumCustomSlots; ++s) {
        juce::MemoryBlock embedded;
        std::string wtName;
        if (synthEngine_.getWavetableBank().exportCustomWavetableEmbedded(s, embedded, wtName)) {
            offlineEngine.getWavetableBank().importCustomWavetableEmbedded(
                s, embedded, wtName, synthEngine_.getWavetableBank().getCustomWavetablePath(s)
            );
        }
    }
    offlineEngine.getModMatrix().setRoutes(synthEngine_.getModMatrix().getAllRoutes());
    for (int i = 0; i < 3; ++i) {
        offlineEngine.getLFO(i).setNodes(synthEngine_.getLFO(i).getNodes());
    }
    syncParametersToTargetEngine(offlineEngine);
    offlineEngine.reset();

    const int holdSamples = std::max(renderBlockSize, static_cast<int>(std::round(clampedHold * sr)));
    const int maxTotalSamples = holdSamples + static_cast<int>(std::round(clampedMaxTail * sr));
    const int silenceThresholdSamples = std::max(2048, static_cast<int>(std::round(0.06 * sr)));

    std::vector<float> leftSamples;
    std::vector<float> rightSamples;
    leftSamples.reserve(static_cast<size_t>(std::min(maxTotalSamples, holdSamples + static_cast<int>(sr * 2.0))));
    rightSamples.reserve(leftSamples.capacity());

    juce::AudioBuffer<float> blockBuf(2, renderBlockSize);
    juce::MidiBuffer midiBuf;

    int renderedSamples = 0;
    bool noteOffSent = false;
    int consecutiveSilentSamples = 0;
    int lastAudibleSample = 0;

    while (renderedSamples < maxTotalSamples) {
        int chunk = std::min(renderBlockSize, maxTotalSamples - renderedSamples);
        blockBuf.setSize(2, chunk, false, false, true);
        blockBuf.clear();
        midiBuf.clear();

        if (renderedSamples == 0) {
            midiBuf.addEvent(juce::MidiMessage::noteOn(1, clampedNote, clampedVel), 0);
        }
        if (!noteOffSent && holdSamples >= renderedSamples && holdSamples < renderedSamples + chunk) {
            midiBuf.addEvent(juce::MidiMessage::noteOff(1, clampedNote, 0.0f), holdSamples - renderedSamples);
            noteOffSent = true;
        }

        offlineEngine.renderBlock(blockBuf, midiBuf, 120.0);

        const float* chL = blockBuf.getReadPointer(0);
        const float* chR = blockBuf.getReadPointer(1);
        for (int i = 0; i < chunk; ++i) {
            float l = std::isfinite(chL[i]) ? chL[i] : 0.0f;
            float r = std::isfinite(chR[i]) ? chR[i] : 0.0f;
            leftSamples.push_back(l);
            rightSamples.push_back(r);

            float peak = std::max(std::abs(l), std::abs(r));
            if (peak > 1e-4f) {
                lastAudibleSample = renderedSamples + i + 1;
                consecutiveSilentSamples = 0;
            } else if (noteOffSent && offlineEngine.getActiveVoiceCount() == 0) {
                ++consecutiveSilentSamples;
            }
        }

        renderedSamples += chunk;

        if (noteOffSent && offlineEngine.getActiveVoiceCount() == 0 && consecutiveSilentSamples >= silenceThresholdSamples) {
            break;
        }
    }

    int padSamples = static_cast<int>(std::round(0.02 * sr));
    int finalLength = std::clamp(std::max(holdSamples, lastAudibleSample + padSamples),
                                 renderBlockSize,
                                 static_cast<int>(leftSamples.size()));

    outBuffer.setSize(2, finalLength, false, true, false);
    std::copy(leftSamples.begin(), leftSamples.begin() + finalLength, outBuffer.getWritePointer(0));
    std::copy(rightSamples.begin(), rightSamples.begin() + finalLength, outBuffer.getWritePointer(1));
    return finalLength > 0;
}

bool VexelAudioProcessor::exportOneShotToWav(const juce::File& targetFile,
                                             int midiNote, float velocity,
                                             double holdSeconds, double maxTailSeconds,
                                             double sampleRateOverride) const {
    if (targetFile == juce::File()) return false;

    double sr = sampleRateOverride;
    if (sr < 8000.0) sr = getSampleRate();
    if (sr < 8000.0) sr = synthEngine_.getSampleRate();
    if (sr < 8000.0) sr = 44100.0;

    juce::AudioBuffer<float> rendered;
    if (!renderOneShotToBuffer(rendered, midiNote, velocity, holdSeconds, maxTailSeconds, sr)) {
        return false;
    }

    auto parentDir = targetFile.getParentDirectory();
    if (!parentDir.exists()) {
        parentDir.createDirectory();
    }
    targetFile.deleteFile();

    std::unique_ptr<juce::FileOutputStream> outStream(targetFile.createOutputStream());
    if (outStream == nullptr || !outStream->openedOk()) {
        return false;
    }

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wavFormat.createWriterFor(outStream.get(), sr, 2, 24, {}, 0)
    );
    if (writer == nullptr) {
        return false;
    }
    outStream.release(); // writer now owns the stream
    return writer->writeFromAudioSampleBuffer(rendered, 0, rendered.getNumSamples());
}

} // namespace vexel
