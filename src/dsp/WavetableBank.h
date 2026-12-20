#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "TripleBuffer.h"
#include <vector>
#include <array>
#include <atomic>
#include <memory>
#include <string>

namespace vexel {

constexpr int kWavetableSize = 2048;
constexpr int kNumFrames = 64;
constexpr int kNumMipLevels = 10; // 10 octave bands to eliminate aliasing
constexpr int kNumFactoryTables = 6;
constexpr int kNumCustomSlots = 2;

struct WavetableData {
    std::string name;
    // [mipLevel][frameIndex][sampleIndex]
    // Mip 0 has full 2048 samples (up to 1024 harmonics).
    // Each subsequent mip level filters out higher harmonics.
    std::vector<std::vector<std::vector<float>>> frames;
};

// Shared immutable factory wavetable resource across all plugin instances (fixes P2-3)
struct SharedFactoryWavetables {
    SharedFactoryWavetables();
    std::vector<WavetableData> tables;
};

class WavetableBank {
public:
    WavetableBank();
    ~WavetableBank() = default;

    void initializeFactoryTables();

    int getNumTables() const noexcept { return kNumFactoryTables + kNumCustomSlots; }
    std::string getTableName(int index) const;

    // Audio-thread wait-free sync: call once per audio block before reading samples
    void syncForAudioBlock() noexcept;

    // Precomputed mip-map selection parameters (computed at control rate to avoid per-sample std::log2)
    struct MipParams {
        int mip0 = 0;
        int mip1 = 0;
        float mipFrac = 0.0f;
        float cutoffGain = 1.0f;
    };

    static MipParams computeMipParams(float pitchHz, float sampleRate) noexcept;

    // Fast sample lookup using precomputed MipParams (zero transcendentals per sample)
    float getSamplePrecomputed(int tableIdx, float framePos01, float phase01, const MipParams& mip) const noexcept;

    // Direct sample reading with 2D interpolation (fractional frame + fractional phase)
    // and band-limiting based on playback frequency. Uses audio-synced table pointers.
    float getSample(int tableIdx, float framePos01, float phase01, float pitchHz, float sampleRate) const noexcept;

    // Thread-safe snapshot for GUI rendering (returns nullptr for factory tables, or shared_ptr for custom slots)
    std::shared_ptr<const WavetableData> getCustomTableSnapshot(int customSlot) const;

    // Raw frame retrieval for 3D/2D GUI visualization (reads mip level 0; for custom slots prefer getCustomTableSnapshot)
    const float* getRawFrame(int tableIdx, int frameIdx) const noexcept;
    const float* getMipFrame(int tableIdx, int mipLevel, int frameIdx) const noexcept;
    int getNumFrames() const noexcept { return kNumFrames; }
    int getTableSize() const noexcept { return kWavetableSize; }

    // Custom .wav Wavetable Import (slot 0 -> Table 6 "User WAV A", slot 1 -> Table 7 "User WAV B")
    bool loadCustomWavetable(int customSlot, const juce::File& wavFile);
    bool loadCustomWavetableFromSamples(int customSlot, const float* samples, int numSamples,
                                        const std::string& name = "Custom WAV",
                                        const juce::String& sourcePath = {});
    // Portable state/preset embedding: gzip-compressed 16-bit PCM of the 64x2048 mip-0 frames
    bool exportCustomWavetableEmbedded(int customSlot, juce::MemoryBlock& outCompressed, std::string& outName) const;
    bool importCustomWavetableEmbedded(int customSlot, const juce::MemoryBlock& compressed,
                                       const std::string& name, const juce::String& sourcePath = {});
    void clearCustomWavetable(int customSlot);
    bool hasCustomWavetable(int customSlot) const;
    juce::String getCustomWavetablePath(int customSlot) const;
    std::string getCustomWavetableName(int customSlot) const;

    static void buildMipMaps(WavetableData& table, juce::dsp::FFT& fft);
    static void generateBasicShapes(WavetableData& table);
    static void generateAnalogPWM(WavetableData& table);
    static void generateVocalFormants(WavetableData& table);
    static void generateFMMetallic(WavetableData& table);
    static void generateHarmonicSeries(WavetableData& table);
    static void generateDigitalSync(WavetableData& table);

private:
    const WavetableData* getTablePtrAudio(int tableIdx) const noexcept;
    const WavetableData* getFactoryTablePtr(int tableIdx) const noexcept;

    juce::SharedResourcePointer<SharedFactoryWavetables> sharedFactory_;
    std::unique_ptr<juce::dsp::FFT> fft_;

    // Lazy, lock-free triple-buffered custom wavetable slots:
    // - Writer thread allocates immutable WavetableData and publishes shared_ptr into TripleBuffer
    // - Only the writer thread ever drops old shared_ptr references (zero audio-thread deallocation)
    // - Audio thread calls syncForAudioBlock() once per block to read raw non-owning pointers
    mutable juce::CriticalSection customLock_;
    std::array<std::shared_ptr<const WavetableData>, kNumCustomSlots> shadowCustomTables_;
    std::array<TripleBuffer<std::shared_ptr<const WavetableData>>, kNumCustomSlots> audioCustomBuffers_;
    std::array<const WavetableData*, kNumCustomSlots> audioCustomPtrs_{ nullptr, nullptr };
    std::array<juce::String, kNumCustomSlots> customPaths_;
};

} // namespace vexel
