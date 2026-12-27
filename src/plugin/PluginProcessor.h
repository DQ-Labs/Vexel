#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "VexelIdentity.h"
#include "PluginParameters.h"
#include "MidiMapping.h"
#include "PatchUndoHistory.h"
#include "dsp/SynthEngine.h"
#include <set>

namespace vexel {

inline constexpr int kCurrentStateVersion = 1;

struct Preset {
    juce::String name;
    juce::String category;
    juce::String subCategory;
    juce::String author = identity::kCompanyName;
    juce::String description;
    juce::String notes;
    juce::String tags;
    juce::String location = "Factory";
    int rating = 5;
    juce::String dateModified;
    bool isUserPreset = false;
    juce::File filePath;
    std::vector<std::pair<juce::String, float>> paramValues;
    std::vector<ModRoute> modRoutes;
    std::array<std::vector<LFONode>, 3> lfoNodes;
    std::array<juce::String, kNumCustomSlots> customWavetablePaths;
    std::array<juce::String, kNumCustomSlots> customWavetableNames;
    std::array<juce::String, kNumCustomSlots> customWavetableDataBase64;
};

struct CachedParams {
    std::atomic<float>* oscA_enable = nullptr;
    std::atomic<float>* oscA_table = nullptr;
    std::atomic<float>* oscA_pos = nullptr;
    std::atomic<float>* oscA_oct = nullptr;
    std::atomic<float>* oscA_semi = nullptr;
    std::atomic<float>* oscA_fine = nullptr;
    std::atomic<float>* oscA_unison = nullptr;
    std::atomic<float>* oscA_detune = nullptr;
    std::atomic<float>* oscA_blend = nullptr;
    std::atomic<float>* oscA_pan = nullptr;
    std::atomic<float>* oscA_level = nullptr;
    std::atomic<float>* oscA_warpMode = nullptr;
    std::atomic<float>* oscA_warpAmt = nullptr;

    std::atomic<float>* oscB_enable = nullptr;
    std::atomic<float>* oscB_table = nullptr;
    std::atomic<float>* oscB_pos = nullptr;
    std::atomic<float>* oscB_oct = nullptr;
    std::atomic<float>* oscB_semi = nullptr;
    std::atomic<float>* oscB_fine = nullptr;
    std::atomic<float>* oscB_unison = nullptr;
    std::atomic<float>* oscB_detune = nullptr;
    std::atomic<float>* oscB_blend = nullptr;
    std::atomic<float>* oscB_pan = nullptr;
    std::atomic<float>* oscB_level = nullptr;
    std::atomic<float>* oscB_warpMode = nullptr;
    std::atomic<float>* oscB_warpAmt = nullptr;

    std::atomic<float>* sub_enable = nullptr;
    std::atomic<float>* sub_shape = nullptr;
    std::atomic<float>* sub_oct = nullptr;
    std::atomic<float>* sub_pan = nullptr;
    std::atomic<float>* sub_level = nullptr;

    std::atomic<float>* noise_enable = nullptr;
    std::atomic<float>* noise_type = nullptr;
    std::atomic<float>* noise_pan = nullptr;
    std::atomic<float>* noise_level = nullptr;

    std::atomic<float>* filter_enable = nullptr;
    std::atomic<float>* filter_type = nullptr;
    std::atomic<float>* filter_cutoff = nullptr;
    std::atomic<float>* filter_res = nullptr;
    std::atomic<float>* filter_drive = nullptr;
    std::atomic<float>* filter_keytrack = nullptr;
    std::atomic<float>* filter_route_sub = nullptr;
    std::atomic<float>* filter_route_oscA = nullptr;
    std::atomic<float>* filter_route_oscB = nullptr;
    std::atomic<float>* filter_route_noise = nullptr;

    std::atomic<float>* env1_a = nullptr;
    std::atomic<float>* env1_h = nullptr;
    std::atomic<float>* env1_d = nullptr;
    std::atomic<float>* env1_s = nullptr;
    std::atomic<float>* env1_r = nullptr;
    std::atomic<float>* env1_tension = nullptr;

    std::atomic<float>* env2_a = nullptr;
    std::atomic<float>* env2_h = nullptr;
    std::atomic<float>* env2_d = nullptr;
    std::atomic<float>* env2_s = nullptr;
    std::atomic<float>* env2_r = nullptr;
    std::atomic<float>* env2_tension = nullptr;

    std::atomic<float>* env3_a = nullptr;
    std::atomic<float>* env3_h = nullptr;
    std::atomic<float>* env3_d = nullptr;
    std::atomic<float>* env3_s = nullptr;
    std::atomic<float>* env3_r = nullptr;
    std::atomic<float>* env3_tension = nullptr;

    std::atomic<float>* lfo1_rate = nullptr;
    std::atomic<float>* lfo1_mode = nullptr;
    std::atomic<float>* lfo1_sync = nullptr;
    std::atomic<float>* lfo1_div = nullptr;

    std::atomic<float>* lfo2_rate = nullptr;
    std::atomic<float>* lfo2_mode = nullptr;
    std::atomic<float>* lfo2_sync = nullptr;
    std::atomic<float>* lfo2_div = nullptr;

    std::atomic<float>* lfo3_rate = nullptr;
    std::atomic<float>* lfo3_mode = nullptr;
    std::atomic<float>* lfo3_sync = nullptr;
    std::atomic<float>* lfo3_div = nullptr;

    std::atomic<float>* macro1 = nullptr;
    std::atomic<float>* macro2 = nullptr;
    std::atomic<float>* macro3 = nullptr;
    std::atomic<float>* macro4 = nullptr;
    std::atomic<float>* master_vol = nullptr;
    std::atomic<float>* glide_time = nullptr;
    std::atomic<float>* voicing_mono = nullptr;
    std::atomic<float>* voicing_legato = nullptr;
    std::atomic<float>* voicing_poly = nullptr;
    std::atomic<float>* voicing_pb_range = nullptr;

    std::atomic<float>* fx_dist_enable = nullptr;
    std::atomic<float>* fx_dist_type = nullptr;
    std::atomic<float>* fx_dist_drive = nullptr;
    std::atomic<float>* fx_dist_mix = nullptr;

    std::atomic<float>* fx_chorus_enable = nullptr;
    std::atomic<float>* fx_chorus_rate = nullptr;
    std::atomic<float>* fx_chorus_depth = nullptr;
    std::atomic<float>* fx_chorus_fb = nullptr;
    std::atomic<float>* fx_chorus_mix = nullptr;

    std::atomic<float>* fx_delay_enable = nullptr;
    std::atomic<float>* fx_delay_time = nullptr;
    std::atomic<float>* fx_delay_fb = nullptr;
    std::atomic<float>* fx_delay_damp = nullptr;
    std::atomic<float>* fx_delay_mix = nullptr;

    std::atomic<float>* fx_reverb_enable = nullptr;
    std::atomic<float>* fx_reverb_size = nullptr;
    std::atomic<float>* fx_reverb_damp = nullptr;
    std::atomic<float>* fx_reverb_width = nullptr;
    std::atomic<float>* fx_reverb_mix = nullptr;
};

class VexelAudioProcessor : public juce::AudioProcessor,
                            private juce::AudioProcessorParameter::Listener {
public:
    VexelAudioProcessor();
    ~VexelAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return identity::kAppName; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.5; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}
    int getFactoryPresetCount() const noexcept { return numFactoryPresets_; }

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }
    SynthEngine& getSynthEngine() noexcept { return synthEngine_; }
    const SynthEngine& getSynthEngine() const noexcept { return synthEngine_; }

    float getGuiScale() const noexcept { return guiScale_.load(std::memory_order_acquire); }
    void setGuiScale(float newScale, bool persistGlobally = true);

    // Thread-safe preset accessors & browser helpers
    std::vector<Preset> getPresets() const;
    int getTotalPresetCount() const;
    int getActivePresetIndex() const noexcept { return currentPresetIndex_.load(std::memory_order_acquire); }
    bool isPatchModified() const noexcept { return patchModified_.load(std::memory_order_acquire); }
    void markPatchModified() noexcept;
    void loadPresetByIndex(int index, bool recordUndo = true);
    void ensureUserPresetsScanned();
    juce::MidiKeyboardState& getKeyboardState() noexcept { return keyboardState_; }

    // Panic (kills voices + clears FX tails safely on the audio thread)
    void triggerPanic() noexcept;

    // MIDI Learn, CC Mapping & Program Change
    void startMidiLearn(const juce::String& paramId);
    void cancelMidiLearn() noexcept;
    juce::String getMidiLearnParamId() const;
    bool isMidiLearning(const juce::String& paramId) const;

    void setMidiCCBinding(int ccNumber, int channel, const juce::String& paramId,
                          MidiCCMode mode = MidiCCMode::Absolute,
                          float sensitivity = kDefaultRelativeSensitivity,
                          bool persistDefault = true);
    void clearMidiCCBindingForParam(const juce::String& paramId, bool persistDefault = true);
    void setMidiCCModeForParam(const juce::String& paramId, MidiCCMode mode, bool persistDefault = true);
    void clearAllMidiCCBindings(bool persistDefault = true);
    void loadMidiMapProfile(MidiMapProfile profile, bool persistDefault = true);
    MidiMapProfile getActiveMidiMapProfile() const;
    juce::String getActiveMidiMapProfileName() const;
    std::vector<MidiCCNamedBinding> getMidiCCBindings() const;
    bool findMidiCCBindingForParam(const juce::String& paramId, MidiCCNamedBinding& outBinding) const;

    bool saveMidiMapToFile(const juce::File& file) const;
    bool loadMidiMapFromFile(const juce::File& file, bool persistAsDefault = true);
    juce::File getDefaultMidiMapFile() const;

    bool isProgramChangeEnabled() const noexcept { return programChangeEnabled_.load(std::memory_order_acquire); }
    void setProgramChangeEnabled(bool enabled, bool persistGlobally = true);

    // Must be called on the message thread (e.g. PluginEditor 60Hz timer or headless test harness)
    void flushPendingMidiUpdates();

    // Undo / Redo History (~100 steps covering params, ModMatrix, LFO splines, preset loads)
    void commitUndoSnapshot();
    void resetUndoHistory();
    bool canUndo() const;
    bool canRedo() const;
    size_t getUndoDepth() const;
    size_t getRedoDepth() const;
    bool undo();
    bool redo();

    // Preset Favorites (persisted globally for both Factory and User presets)
    bool isPresetFavorite(const juce::String& presetName) const;
    void setPresetFavorite(const juce::String& presetName, bool isFavorite);
    bool togglePresetFavorite(const juce::String& presetName);

    // Offline 24-bit Stereo One-Shot WAV Render (with full release/FX tail)
    bool renderOneShotToBuffer(juce::AudioBuffer<float>& outBuffer,
                               int midiNote = 60, float velocity = 0.85f,
                               double holdSeconds = 1.0, double maxTailSeconds = 6.0,
                               double sampleRateOverride = 0.0) const;
    bool exportOneShotToWav(const juce::File& targetFile,
                            int midiNote = 60, float velocity = 0.85f,
                            double holdSeconds = 1.0, double maxTailSeconds = 6.0,
                            double sampleRateOverride = 0.0) const;

    // User Preset & Custom Wavetable Management
    bool importWavetableForOsc(int oscIndex, const juce::File& wavFile);
    bool userPresetExists(const juce::String& name) const;
    bool saveUserPreset(const juce::String& name, const juce::String& category,
                        const juce::String& author, const juce::String& description,
                        const juce::String& notes, const juce::String& tags);
    void scanUserPresets();
    bool deleteUserPreset(int index);
    bool deleteUserPresetByFile(const juce::File& filePath);
    juce::File getUserPresetsDirectory() const;

    // Missing custom wavetable diagnostic notice (surfaced in GUI / About health check)
    juce::String getMissingWavetableWarning() const;
    void clearMissingWavetableWarning();

    int getLastLoadedStateVersion() const noexcept { return lastLoadedStateVersion_.load(std::memory_order_acquire); }
    int getMaxBlockSize() const noexcept { return maxBlockSize_; }

    // Test path overrides so automated tests never touch real user documents/settings
    void setUserPresetsDirectoryOverride(const juce::File& dir);
    void setSettingsFileOverride(const juce::File& file);
    void setMidiMapFileOverride(const juce::File& file);

    // Lock-free version counter polled by the GUI on the message thread (eliminates dangling callbacks)
    uint64_t getNonParamStateVersion() const noexcept {
        return nonParamStateVersion_.load(std::memory_order_acquire);
    }
    void notifyNonParamStateChanged() noexcept {
        nonParamStateVersion_.fetch_add(1, std::memory_order_release);
    }

private:
    void parameterValueChanged(int parameterIndex, float newValue) override;
    void parameterGestureChanged(int parameterIndex, bool gestureIsStarting) override;

    struct MappedParamEntry {
        juce::RangedAudioParameter* param = nullptr;
        std::atomic<float>* rawValue = nullptr;
        juce::String paramId;
    };

    void initPresets();
    void syncParametersToEngine();
    void syncParametersToTargetEngine(SynthEngine& target) const;
    void cacheParameterPointers();
    void buildMappedParamTable();
    int findMappedParamIndex(const juce::String& paramId) const;
    void publishMidiMapToAudioThread();
    void loadDefaultMidiMap();
    void saveDefaultMidiMap() const;
    void loadGlobalScaleSetting();
    void saveGlobalScaleSetting(float scale);
    void loadGlobalMidiSettings();
    void saveGlobalMidiSettings();
    void loadFavoritePresets();
    void saveFavoritePresets() const;
    PatchSnapshot capturePatchSnapshot() const;
    void applyPatchSnapshot(const PatchSnapshot& snap);
    std::unique_ptr<juce::PropertiesFile> createSettingsFile() const;
    void writeNonParamStateToTree(juce::ValueTree& targetState) const;
    void applyNonParamStateFromTree(const juce::ValueTree& sourceState);
    void setMissingWavetableWarning(const juce::String& warning);

    juce::AudioProcessorValueTreeState apvts_;
    SynthEngine synthEngine_;
    juce::MidiKeyboardState keyboardState_;
    juce::MidiBuffer chunkMidiBuffer_;

    // Flat pre-built parameter lookup table (populated once in ctor; read-only on audio thread)
    std::vector<MappedParamEntry> paramTable_;
    int mappedParamCount_ = 0;

    // Wait-free MIDI CC mapping & Learn state (zero audio-thread allocations)
    mutable juce::CriticalSection midiMapLock_;
    std::vector<MidiCCNamedBinding> midiCCBindings_;
    MidiMapProfile activeMidiProfile_ = MidiMapProfile::FactoryDefault;
    juce::String activeMidiProfileName_{ midiMapProfileName(MidiMapProfile::FactoryDefault) };
    TripleBuffer<MidiCCMapTable> midiMapTripleBuffer_;
    MidiCCMapTable midiMapAudioLocal_{};
    juce::File midiMapFileOverride_;

    std::array<std::atomic<float>, kMaxMappedParams> pendingMidiParamNorm_{};
    std::array<std::atomic<uint8_t>, kMaxMappedParams> pendingMidiParamDirty_{};
    std::atomic<bool> hasPendingMidiParams_{ false };

    std::atomic<int> midiLearnParamIndex_{ -1 };
    std::atomic<int> midiLearnCapturedParam_{ -1 };
    std::atomic<int> midiLearnCapturedCC_{ -1 };
    std::atomic<int> midiLearnCapturedCh_{ 0 };
    std::atomic<bool> midiLearnCompleted_{ false };

    std::atomic<bool> programChangeEnabled_{ true };
    std::atomic<int> pendingProgramChange_{ -1 };
    std::atomic<bool> panicRequested_{ false };

    // Undo / Redo History
    mutable juce::CriticalSection undoLock_;
    PatchUndoHistory undoHistory_;
    std::atomic<int> suppressUndoDepth_{ 0 };
    std::atomic<int> activeGestureCount_{ 0 };

    // Favorites
    mutable juce::CriticalSection favoritesLock_;
    std::set<juce::String> favoritePresets_;

    mutable juce::CriticalSection presetsLock_;
    std::vector<Preset> presets_;
    bool userPresetsScanned_ = false;
    int numFactoryPresets_ = 14;
    std::atomic<int> currentPresetIndex_{ 0 };
    std::atomic<bool> patchModified_{ false };
    std::atomic<int> suppressModifiedDepth_{ 0 };
    std::atomic<int> lastLoadedStateVersion_{ kCurrentStateVersion };
    int maxBlockSize_ = 512;
    std::atomic<float> guiScale_{ 1.0f };
    std::atomic<uint64_t> nonParamStateVersion_{ 0 };
    juce::File userPresetsDirOverride_;
    juce::File settingsFileOverride_;
    juce::String missingWavetableWarning_;
    CachedParams cachedParams_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VexelAudioProcessor)
};

} // namespace vexel
