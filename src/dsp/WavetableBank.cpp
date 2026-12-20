#include "WavetableBank.h"
#include <cmath>
#include <algorithm>

namespace vexel {

static const std::string kEmptyName = "None";

SharedFactoryWavetables::SharedFactoryWavetables() {
    juce::dsp::FFT fft(11); // 2^11 = 2048
    tables.reserve(kNumFactoryTables);

    WavetableData basicShapes;
    basicShapes.name = "Basic Shapes";
    WavetableBank::generateBasicShapes(basicShapes);
    WavetableBank::buildMipMaps(basicShapes, fft);
    tables.push_back(std::move(basicShapes));

    WavetableData analogPWM;
    analogPWM.name = "Analog PWM";
    WavetableBank::generateAnalogPWM(analogPWM);
    WavetableBank::buildMipMaps(analogPWM, fft);
    tables.push_back(std::move(analogPWM));

    WavetableData vocalFormant;
    vocalFormant.name = "Vocal Formant";
    WavetableBank::generateVocalFormants(vocalFormant);
    WavetableBank::buildMipMaps(vocalFormant, fft);
    tables.push_back(std::move(vocalFormant));

    WavetableData fmMetallic;
    fmMetallic.name = "FM Metallic";
    WavetableBank::generateFMMetallic(fmMetallic);
    WavetableBank::buildMipMaps(fmMetallic, fft);
    tables.push_back(std::move(fmMetallic));

    WavetableData harmonicSeries;
    harmonicSeries.name = "Harmonic Series";
    WavetableBank::generateHarmonicSeries(harmonicSeries);
    WavetableBank::buildMipMaps(harmonicSeries, fft);
    tables.push_back(std::move(harmonicSeries));

    WavetableData digitalSync;
    digitalSync.name = "Digital Sync";
    WavetableBank::generateDigitalSync(digitalSync);
    WavetableBank::buildMipMaps(digitalSync, fft);
    tables.push_back(std::move(digitalSync));
}

WavetableBank::WavetableBank() {
    fft_ = std::make_unique<juce::dsp::FFT>(11); // 2^11 = 2048
    initializeFactoryTables();
}

void WavetableBank::initializeFactoryTables() {
    // Custom slots stay empty (falling back to shared factory table 0) until a user imports a .wav file
    const juce::ScopedLock sl(customLock_);
    for (int s = 0; s < kNumCustomSlots; ++s) {
        size_t idx = static_cast<size_t>(s);
        shadowCustomTables_[idx].reset();
        audioCustomBuffers_[idx].reset(nullptr);
        audioCustomPtrs_[idx] = nullptr;
        customPaths_[idx].clear();
    }
}

void WavetableBank::syncForAudioBlock() noexcept {
    for (size_t s = 0; s < kNumCustomSlots; ++s) {
        audioCustomPtrs_[s] = audioCustomBuffers_[s].readRef().get();
    }
}

const WavetableData* WavetableBank::getFactoryTablePtr(int tableIdx) const noexcept {
    if (tableIdx >= 0 && tableIdx < kNumFactoryTables &&
        tableIdx < static_cast<int>(sharedFactory_->tables.size())) {
        return &sharedFactory_->tables[static_cast<size_t>(tableIdx)];
    }
    return nullptr;
}

const WavetableData* WavetableBank::getTablePtrAudio(int tableIdx) const noexcept {
    if (const auto* factory = getFactoryTablePtr(tableIdx)) {
        return factory;
    }
    int customSlot = tableIdx - kNumFactoryTables;
    if (customSlot >= 0 && customSlot < kNumCustomSlots) {
        if (const auto* customPtr = audioCustomPtrs_[static_cast<size_t>(customSlot)]) {
            return customPtr;
        }
        return getFactoryTablePtr(0);
    }
    return nullptr;
}

std::shared_ptr<const WavetableData> WavetableBank::getCustomTableSnapshot(int customSlot) const {
    if (customSlot >= 0 && customSlot < kNumCustomSlots) {
        const juce::ScopedLock sl(customLock_);
        return shadowCustomTables_[static_cast<size_t>(customSlot)];
    }
    return nullptr;
}

std::string WavetableBank::getTableName(int index) const {
    if (const auto* factory = getFactoryTablePtr(index)) {
        return factory->name;
    }
    int customSlot = index - kNumFactoryTables;
    if (customSlot >= 0 && customSlot < kNumCustomSlots) {
        return getCustomWavetableName(customSlot);
    }
    return kEmptyName;
}

const float* WavetableBank::getRawFrame(int tableIdx, int frameIdx) const noexcept {
    const auto* tbl = getTablePtrAudio(tableIdx);
    if (!tbl || frameIdx < 0 || frameIdx >= kNumFrames) return nullptr;
    if (tbl->frames.empty() || tbl->frames[0].empty()) return nullptr;
    return tbl->frames[0][static_cast<size_t>(frameIdx)].data();
}

const float* WavetableBank::getMipFrame(int tableIdx, int mipLevel, int frameIdx) const noexcept {
    const auto* tbl = getTablePtrAudio(tableIdx);
    if (!tbl) return nullptr;
    if (mipLevel < 0 || mipLevel >= static_cast<int>(tbl->frames.size())) return nullptr;
    if (frameIdx < 0 || frameIdx >= static_cast<int>(tbl->frames[static_cast<size_t>(mipLevel)].size())) return nullptr;
    return tbl->frames[static_cast<size_t>(mipLevel)][static_cast<size_t>(frameIdx)].data();
}

void WavetableBank::clearCustomWavetable(int customSlot) {
    if (customSlot < 0 || customSlot >= kNumCustomSlots) return;
    const juce::ScopedLock sl(customLock_);
    size_t idx = static_cast<size_t>(customSlot);
    shadowCustomTables_[idx].reset();
    audioCustomBuffers_[idx].write(nullptr);
    customPaths_[idx].clear();
}

bool WavetableBank::hasCustomWavetable(int customSlot) const {
    if (customSlot >= 0 && customSlot < kNumCustomSlots) {
        const juce::ScopedLock sl(customLock_);
        return shadowCustomTables_[static_cast<size_t>(customSlot)] != nullptr;
    }
    return false;
}

juce::String WavetableBank::getCustomWavetablePath(int customSlot) const {
    if (customSlot >= 0 && customSlot < kNumCustomSlots) {
        const juce::ScopedLock sl(customLock_);
        return customPaths_[static_cast<size_t>(customSlot)];
    }
    return {};
}

std::string WavetableBank::getCustomWavetableName(int customSlot) const {
    if (customSlot >= 0 && customSlot < kNumCustomSlots) {
        const juce::ScopedLock sl(customLock_);
        if (const auto& tbl = shadowCustomTables_[static_cast<size_t>(customSlot)]) {
            return tbl->name;
        }
        return (customSlot == 0) ? "User WAV A" : "User WAV B";
    }
    return kEmptyName;
}

bool WavetableBank::loadCustomWavetable(int customSlot, const juce::File& wavFile) {
    if (customSlot < 0 || customSlot >= kNumCustomSlots) return false;
    if (!wavFile.existsAsFile()) return false;

    juce::AudioFormatManager formatMgr;
    formatMgr.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(formatMgr.createReaderFor(wavFile));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels <= 0) {
        return false;
    }

    int maxReadSamples = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, kNumFrames * kWavetableSize * 4));
    if (maxReadSamples < 16) return false;

    juce::AudioBuffer<float> readBuf(static_cast<int>(reader->numChannels), maxReadSamples);
    if (!reader->read(&readBuf, 0, maxReadSamples, 0, true, true)) {
        return false;
    }

    std::vector<float> monoSamples(static_cast<size_t>(maxReadSamples), 0.0f);
    if (reader->numChannels == 1) {
        const float* ch0 = readBuf.getReadPointer(0);
        std::copy(ch0, ch0 + maxReadSamples, monoSamples.begin());
    } else {
        const float* ch0 = readBuf.getReadPointer(0);
        const float* ch1 = readBuf.getReadPointer(1);
        for (int i = 0; i < maxReadSamples; ++i) {
            monoSamples[static_cast<size_t>(i)] = 0.5f * (ch0[i] + ch1[i]);
        }
    }

    std::string tableName = wavFile.getFileNameWithoutExtension().toStdString();
    return loadCustomWavetableFromSamples(customSlot, monoSamples.data(), maxReadSamples, tableName, wavFile.getFullPathName());
}

bool WavetableBank::loadCustomWavetableFromSamples(
    int customSlot, const float* samples, int numSamples,
    const std::string& name, const juce::String& sourcePath
) {
    if (customSlot < 0 || customSlot >= kNumCustomSlots || samples == nullptr || numSamples < 16) {
        return false;
    }

    auto newTable = std::make_shared<WavetableData>();
    newTable->name = name.empty() ? ((customSlot == 0) ? "User WAV A" : "User WAV B") : name;
    newTable->frames.resize(1);
    newTable->frames[0].resize(kNumFrames);
    for (int f = 0; f < kNumFrames; ++f) {
        newTable->frames[0][static_cast<size_t>(f)].resize(kWavetableSize, 0.0f);
    }

    // Helper to resample an arbitrary segment [offset, offset + len) into 2048 samples with Catmull-Rom interpolation
    auto extractResampledCycle = [&](int offset, int len, std::vector<float>& outCycle) {
        for (int i = 0; i < kWavetableSize; ++i) {
            float pos = (static_cast<float>(i) / static_cast<float>(kWavetableSize)) * static_cast<float>(len);
            int idx1 = static_cast<int>(pos);
            float frac = pos - static_cast<float>(idx1);

            int idx0 = (idx1 - 1 + len) % len;
            int idx2 = (idx1 + 1) % len;
            int idx3 = (idx1 + 2) % len;

            float y0 = samples[offset + idx0];
            float y1 = samples[offset + (idx1 % len)];
            float y2 = samples[offset + idx2];
            float y3 = samples[offset + idx3];

            // Catmull-Rom spline
            float c0 = y1;
            float c1 = 0.5f * (y2 - y0);
            float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            outCycle[static_cast<size_t>(i)] = ((c3 * frac + c2) * frac + c1) * frac + c0;
        }
    };

    if (numSamples <= kWavetableSize) {
        // Single-cycle .wav: resample to 2048 samples and populate all 64 frames cleanly
        std::vector<float> singleCycle(kWavetableSize, 0.0f);
        extractResampledCycle(0, numSamples, singleCycle);
        for (int f = 0; f < kNumFrames; ++f) {
            newTable->frames[0][static_cast<size_t>(f)] = singleCycle;
        }
    } else {
        // Multi-frame wavetable (e.g. standard 2048-sample frames or multi-cycle audio file)
        int numSourceFrames = std::clamp(numSamples / kWavetableSize, 2, kNumFrames);
        int stride = (numSamples >= numSourceFrames * kWavetableSize)
            ? ((numSamples - kWavetableSize) / std::max(1, numSourceFrames - 1))
            : (numSamples / numSourceFrames);
        int cycleLen = std::min(kWavetableSize, numSamples / numSourceFrames);

        std::vector<std::vector<float>> srcCycles(static_cast<size_t>(numSourceFrames), std::vector<float>(kWavetableSize, 0.0f));
        for (int sf = 0; sf < numSourceFrames; ++sf) {
            int offset = std::min(sf * stride, std::max(0, numSamples - cycleLen));
            extractResampledCycle(offset, cycleLen, srcCycles[static_cast<size_t>(sf)]);
        }

        // Interpolate across all 64 frames
        for (int f = 0; f < kNumFrames; ++f) {
            float srcPos = (static_cast<float>(f) / static_cast<float>(kNumFrames - 1)) * static_cast<float>(numSourceFrames - 1);
            int sf0 = std::clamp(static_cast<int>(srcPos), 0, numSourceFrames - 1);
            int sf1 = std::min(sf0 + 1, numSourceFrames - 1);
            float blend = srcPos - static_cast<float>(sf0);

            for (int i = 0; i < kWavetableSize; ++i) {
                newTable->frames[0][static_cast<size_t>(f)][static_cast<size_t>(i)] =
                    srcCycles[static_cast<size_t>(sf0)][static_cast<size_t>(i)] * (1.0f - blend) +
                    srcCycles[static_cast<size_t>(sf1)][static_cast<size_t>(i)] * blend;
            }
        }
    }

    // DC-block and normalize each frame in mip 0
    for (int f = 0; f < kNumFrames; ++f) {
        auto& frame = newTable->frames[0][static_cast<size_t>(f)];
        float mean = 0.0f;
        for (float v : frame) mean += v;
        mean /= static_cast<float>(kWavetableSize);
        float maxAbs = 0.0f;
        for (float& v : frame) {
            v -= mean;
            maxAbs = std::max(maxAbs, std::abs(v));
        }
        if (maxAbs > 1e-5f) {
            for (float& v : frame) v /= maxAbs;
        }
    }

    // Build mip maps using a local FFT instance so concurrent imports on different threads never race on fft_
    juce::dsp::FFT localFft(11);
    buildMipMaps(*newTable, localFft);

    // Publish immutably into triple buffer under writer lock (audio thread reads lock-free on next block)
    {
        const juce::ScopedLock sl(customLock_);
        size_t idx = static_cast<size_t>(customSlot);
        std::shared_ptr<const WavetableData> immutableTable = std::move(newTable);
        shadowCustomTables_[idx] = immutableTable;
        audioCustomBuffers_[idx].write(immutableTable);
        customPaths_[idx] = sourcePath;
    }
    return true;
}

bool WavetableBank::exportCustomWavetableEmbedded(int customSlot, juce::MemoryBlock& outCompressed, std::string& outName) const {
    if (customSlot < 0 || customSlot >= kNumCustomSlots) return false;
    std::shared_ptr<const WavetableData> tbl;
    {
        const juce::ScopedLock sl(customLock_);
        tbl = shadowCustomTables_[static_cast<size_t>(customSlot)];
    }
    if (!tbl || tbl->frames.empty() || static_cast<int>(tbl->frames[0].size()) != kNumFrames) {
        return false;
    }

    constexpr size_t kTotalSamples = static_cast<size_t>(kNumFrames) * static_cast<size_t>(kWavetableSize);
    std::vector<int16_t> pcm16(kTotalSamples, 0);
    size_t outIdx = 0;
    for (int f = 0; f < kNumFrames; ++f) {
        const auto& frame = tbl->frames[0][static_cast<size_t>(f)];
        if (static_cast<int>(frame.size()) != kWavetableSize) return false;
        for (int i = 0; i < kWavetableSize; ++i) {
            float clamped = std::clamp(frame[static_cast<size_t>(i)], -1.0f, 1.0f);
            pcm16[outIdx++] = static_cast<int16_t>(std::lround(clamped * 32767.0f));
        }
    }

    outCompressed.reset();
    {
        juce::MemoryOutputStream memOut(outCompressed, false);
        juce::GZIPCompressorOutputStream gzip(memOut, 6);
        gzip.write(pcm16.data(), pcm16.size() * sizeof(int16_t));
        gzip.flush();
    }
    if (outCompressed.getSize() == 0 || outCompressed.getSize() > 2 * 1024 * 1024) {
        outCompressed.reset();
        return false;
    }
    outName = tbl->name;
    return true;
}

bool WavetableBank::importCustomWavetableEmbedded(
    int customSlot, const juce::MemoryBlock& compressed,
    const std::string& name, const juce::String& sourcePath
) {
    if (customSlot < 0 || customSlot >= kNumCustomSlots) return false;
    if (compressed.getSize() == 0 || compressed.getSize() > 2 * 1024 * 1024) return false;

    constexpr size_t kTotalSamples = static_cast<size_t>(kNumFrames) * static_cast<size_t>(kWavetableSize);
    constexpr size_t kExpectedBytes = kTotalSamples * sizeof(int16_t);

    std::vector<int16_t> pcm16(kTotalSamples, 0);
    {
        juce::MemoryInputStream memIn(compressed, false);
        juce::GZIPDecompressorInputStream gzip(&memIn, false);
        size_t totalRead = 0;
        auto* dst = reinterpret_cast<char*>(pcm16.data());
        while (totalRead < kExpectedBytes) {
            int n = gzip.read(dst + totalRead, static_cast<int>(kExpectedBytes - totalRead));
            if (n <= 0) break;
            totalRead += static_cast<size_t>(n);
        }
        if (totalRead != kExpectedBytes) {
            return false;
        }
    }

    auto newTable = std::make_shared<WavetableData>();
    newTable->name = name.empty() ? ((customSlot == 0) ? "User WAV A" : "User WAV B") : name;
    newTable->frames.resize(1);
    newTable->frames[0].resize(kNumFrames);
    size_t inIdx = 0;
    for (int f = 0; f < kNumFrames; ++f) {
        auto& frame = newTable->frames[0][static_cast<size_t>(f)];
        frame.resize(kWavetableSize, 0.0f);
        for (int i = 0; i < kWavetableSize; ++i) {
            frame[static_cast<size_t>(i)] = static_cast<float>(pcm16[inIdx++]) / 32767.0f;
        }
    }

    juce::dsp::FFT localFft(11);
    buildMipMaps(*newTable, localFft);

    {
        const juce::ScopedLock sl(customLock_);
        size_t idx = static_cast<size_t>(customSlot);
        std::shared_ptr<const WavetableData> immutableTable = std::move(newTable);
        shadowCustomTables_[idx] = immutableTable;
        audioCustomBuffers_[idx].write(immutableTable);
        customPaths_[idx] = sourcePath;
    }
    return true;
}

void WavetableBank::buildMipMaps(WavetableData& table, juce::dsp::FFT& fft) {
    // Resize mip levels: 10 levels, each with kNumFrames frames of 2048 samples
    table.frames.resize(kNumMipLevels);
    for (int mip = 1; mip < kNumMipLevels; ++mip) {
        table.frames[mip].resize(kNumFrames);
        for (int f = 0; f < kNumFrames; ++f) {
            table.frames[mip][f].resize(kWavetableSize);
        }
    }

    std::vector<float> timeBuf(kWavetableSize * 2, 0.0f);
    std::vector<std::complex<float>> freqBuf(kWavetableSize);
    std::vector<float> invBuf(kWavetableSize * 2, 0.0f);

    // Mip 0 is already filled.
    // For each mip > 0, we brickwall low-pass filter at Nyquist / (2^mip)
    for (int f = 0; f < kNumFrames; ++f) {
        // Zero DC offset on mip 0
        float dc = 0.0f;
        for (int i = 0; i < kWavetableSize; ++i) {
            dc += table.frames[0][f][i];
        }
        dc /= static_cast<float>(kWavetableSize);
        for (int i = 0; i < kWavetableSize; ++i) {
            table.frames[0][f][i] -= dc;
        }

        // Pack real samples into the first N floats of timeBuf
        std::fill(timeBuf.begin(), timeBuf.end(), 0.0f);
        std::copy(table.frames[0][f].begin(), table.frames[0][f].end(), timeBuf.begin());

        // Forward FFT
        fft.performRealOnlyForwardTransform(timeBuf.data(), true);

        // Store spectral bins
        for (int i = 0; i <= kWavetableSize / 2; ++i) {
            float re = timeBuf[i * 2];
            float im = timeBuf[i * 2 + 1];
            freqBuf[i] = std::complex<float>(re, im);
        }

        // Zero DC bin
        freqBuf[0] = std::complex<float>(0.0f, 0.0f);

        for (int mip = 1; mip < kNumMipLevels; ++mip) {
            // max harmonic cutoff for this octave (highest mip strictly limited to 1 harmonic)
            int maxHarmonic = (mip == kNumMipLevels - 1) ? 1 : std::max(1, (kWavetableSize / 2) >> mip);

            std::fill(invBuf.begin(), invBuf.end(), 0.0f);
            for (int i = 1; i <= kWavetableSize / 2; ++i) {
                if (i <= maxHarmonic) {
                    // Cosine taper at the edge to prevent Gibbs ringing
                    float taper = 1.0f;
                    if (i > maxHarmonic - 4 && maxHarmonic > 4) {
                        float frac = static_cast<float>(maxHarmonic - i) / 4.0f;
                        taper = 0.5f * (1.0f - std::cos(frac * juce::MathConstants<float>::pi));
                    }
                    invBuf[i * 2] = freqBuf[i].real() * taper;
                    invBuf[i * 2 + 1] = freqBuf[i].imag() * taper;
                }
            }

            fft.performRealOnlyInverseTransform(invBuf.data());

            for (int i = 0; i < kWavetableSize; ++i) {
                table.frames[mip][f][i] = invBuf[i];
            }
        }
    }
}

void WavetableBank::generateBasicShapes(WavetableData& table) {
    table.frames.resize(1);
    table.frames[0].resize(kNumFrames);

    for (int f = 0; f < kNumFrames; ++f) {
        table.frames[0][f].resize(kWavetableSize);
        float t = static_cast<float>(f) / static_cast<float>(kNumFrames - 1); // 0 to 1

        for (int i = 0; i < kWavetableSize; ++i) {
            float phase = static_cast<float>(i) / static_cast<float>(kWavetableSize); // 0 to 1
            float val = 0.0f;

            float sineVal = std::sin(phase * juce::MathConstants<float>::twoPi);
            float triVal = 4.0f * std::abs(phase - 0.5f) - 1.0f;
            float sawVal = 2.0f * (phase - std::floor(phase + 0.5f));
            float sqrVal = (phase < 0.5f) ? 1.0f : -1.0f;

            if (t <= 0.333f) {
                float blend = t / 0.333f;
                val = sineVal * (1.0f - blend) + triVal * blend;
            } else if (t <= 0.666f) {
                float blend = (t - 0.333f) / 0.333f;
                val = triVal * (1.0f - blend) + sawVal * blend;
            } else {
                float blend = (t - 0.666f) / 0.334f;
                val = sawVal * (1.0f - blend) + sqrVal * blend;
            }

            table.frames[0][f][i] = std::clamp(val, -1.0f, 1.0f);
        }
    }
}

void WavetableBank::generateAnalogPWM(WavetableData& table) {
    table.frames.resize(1);
    table.frames[0].resize(kNumFrames);

    for (int f = 0; f < kNumFrames; ++f) {
        table.frames[0][f].resize(kWavetableSize);
        float pulseWidth = 0.05f + 0.90f * (static_cast<float>(f) / static_cast<float>(kNumFrames - 1));

        float maxAbs = 0.0f;
        for (int i = 0; i < kWavetableSize; ++i) {
            float phase = static_cast<float>(i) / static_cast<float>(kWavetableSize);
            float val = (phase < pulseWidth) ? 1.0f : -1.0f;
            // Subtract DC offset
            val -= (2.0f * pulseWidth - 1.0f);
            table.frames[0][f][i] = val;
            maxAbs = std::max(maxAbs, std::abs(val));
        }
        // Normalize frame peak to +/- 1.0 so narrow pulse widths match other tables' loudness & 3D bounds
        if (maxAbs > 1e-5f) {
            float invMax = 1.0f / maxAbs;
            for (int i = 0; i < kWavetableSize; ++i) {
                table.frames[0][f][i] *= invMax;
            }
        }
    }
}

void WavetableBank::generateVocalFormants(WavetableData& table) {
    table.frames.resize(1);
    table.frames[0].resize(kNumFrames);

    // Formant frequencies for vowels /A/, /E/, /I/, /O/, /U/
    struct Formant { float f1, f2, f3; };
    const Formant vowels[5] = {
        { 800.0f, 1200.0f, 2500.0f }, // A
        { 400.0f, 2000.0f, 2800.0f }, // E
        { 250.0f, 2300.0f, 3000.0f }, // I
        { 450.0f,  800.0f, 2300.0f }, // O
        { 300.0f,  700.0f, 2200.0f }  // U
    };

    for (int f = 0; f < kNumFrames; ++f) {
        table.frames[0][f].resize(kWavetableSize);
        float t = (static_cast<float>(f) / static_cast<float>(kNumFrames - 1)) * 4.0f;
        int idx = std::min(3, static_cast<int>(t));
        float blend = t - static_cast<float>(idx);

        float f1 = vowels[idx].f1 * (1.0f - blend) + vowels[idx + 1].f1 * blend;
        float f2 = vowels[idx].f2 * (1.0f - blend) + vowels[idx + 1].f2 * blend;
        float f3 = vowels[idx].f3 * (1.0f - blend) + vowels[idx + 1].f3 * blend;

        // Fundamental freq for generation
        float f0 = 100.0f;

        for (int i = 0; i < kWavetableSize; ++i) {
            float phase = static_cast<float>(i) / static_cast<float>(kWavetableSize);
            float sum = 0.0f;
            for (int h = 1; h <= 48; ++h) {
                float freq = h * f0;
                // Formant envelope weighting
                float q = 100.0f;
                float d1 = (freq - f1) / q;
                float d2 = (freq - f2) / q;
                float d3 = (freq - f3) / q;
                float w = std::exp(-d1 * d1) * 1.0f + std::exp(-d2 * d2) * 0.7f + std::exp(-d3 * d3) * 0.4f;
                sum += (w / std::sqrt(static_cast<float>(h))) * std::sin(h * phase * juce::MathConstants<float>::twoPi);
            }
            table.frames[0][f][i] = sum;
        }

        // Normalize frame
        float maxVal = 0.0f;
        for (int i = 0; i < kWavetableSize; ++i) {
            maxVal = std::max(maxVal, std::abs(table.frames[0][f][i]));
        }
        if (maxVal > 0.0001f) {
            for (int i = 0; i < kWavetableSize; ++i) {
                table.frames[0][f][i] /= maxVal;
            }
        }
    }
}

void WavetableBank::generateFMMetallic(WavetableData& table) {
    table.frames.resize(1);
    table.frames[0].resize(kNumFrames);

    for (int f = 0; f < kNumFrames; ++f) {
        table.frames[0][f].resize(kWavetableSize);
        float modIndex = 0.2f + 7.0f * (static_cast<float>(f) / static_cast<float>(kNumFrames - 1));
        float modRatio = 1.0f + 2.5f * (static_cast<float>(f) / static_cast<float>(kNumFrames - 1));

        for (int i = 0; i < kWavetableSize; ++i) {
            float phase = static_cast<float>(i) / static_cast<float>(kWavetableSize);
            float modulator = std::sin(phase * modRatio * juce::MathConstants<float>::twoPi);
            float carrierPhase = phase + (modIndex / juce::MathConstants<float>::twoPi) * modulator;
            float val = std::sin(carrierPhase * juce::MathConstants<float>::twoPi);
            table.frames[0][f][i] = val;
        }
    }
}

void WavetableBank::generateHarmonicSeries(WavetableData& table) {
    table.frames.resize(1);
    table.frames[0].resize(kNumFrames);

    for (int f = 0; f < kNumFrames; ++f) {
        table.frames[0][f].resize(kWavetableSize);
        float tilt = static_cast<float>(f) / static_cast<float>(kNumFrames - 1); // 0: even, 1: odd

        for (int i = 0; i < kWavetableSize; ++i) {
            float phase = static_cast<float>(i) / static_cast<float>(kWavetableSize);
            float sum = 0.0f;
            for (int h = 1; h <= 32; ++h) {
                float weight = 1.0f / static_cast<float>(h);
                if (h % 2 == 0) {
                    weight *= (1.0f - tilt);
                } else {
                    weight *= (tilt * 0.8f + 0.2f);
                }
                sum += weight * std::sin(h * phase * juce::MathConstants<float>::twoPi);
            }
            table.frames[0][f][i] = sum;
        }

        float maxVal = 0.0f;
        for (int i = 0; i < kWavetableSize; ++i) {
            maxVal = std::max(maxVal, std::abs(table.frames[0][f][i]));
        }
        if (maxVal > 0.0001f) {
            for (int i = 0; i < kWavetableSize; ++i) {
                table.frames[0][f][i] /= maxVal;
            }
        }
    }
}

void WavetableBank::generateDigitalSync(WavetableData& table) {
    table.frames.resize(1);
    table.frames[0].resize(kNumFrames);

    for (int f = 0; f < kNumFrames; ++f) {
        table.frames[0][f].resize(kWavetableSize);
        float syncRatio = 1.0f + 5.0f * (static_cast<float>(f) / static_cast<float>(kNumFrames - 1));

        for (int i = 0; i < kWavetableSize; ++i) {
            float masterPhase = static_cast<float>(i) / static_cast<float>(kWavetableSize);
            float slavePhase = std::fmod(masterPhase * syncRatio, 1.0f);
            float val = 2.0f * (slavePhase - 0.5f);
            // Window slightly to smooth master reset discontinuity
            float window = std::sin(masterPhase * juce::MathConstants<float>::pi);
            table.frames[0][f][i] = val * (0.8f + 0.2f * window);
        }
    }
}

WavetableBank::MipParams WavetableBank::computeMipParams(float pitchHz, float sampleRate) noexcept {
    MipParams mp{};
    float nyquist = sampleRate * 0.5f;
    float safePitch = std::max(10.0f, pitchHz);
    if (safePitch >= nyquist) {
        mp.cutoffGain = 0.0f;
        mp.mip0 = kNumMipLevels - 1;
        mp.mip1 = kNumMipLevels - 1;
        return mp;
    }

    mp.cutoffGain = (safePitch > nyquist * 0.90f)
        ? std::clamp((nyquist - safePitch) / (nyquist * 0.10f), 0.0f, 1.0f)
        : 1.0f;

    float maxHarmonics = nyquist / safePitch;
    // mip0 guarantees every harmonic in mip0 is strictly <= Nyquist; crossfade only in top 15% of octave
    float targetMip = std::log2(std::max(1.0f, 2048.0f / maxHarmonics));
    targetMip = std::clamp(targetMip, 0.0f, static_cast<float>(kNumMipLevels - 1));

    mp.mip0 = static_cast<int>(targetMip);
    mp.mip1 = std::min(mp.mip0 + 1, kNumMipLevels - 1);
    float rawFrac = targetMip - static_cast<float>(mp.mip0);
    mp.mipFrac = (rawFrac > 0.85f) ? ((rawFrac - 0.85f) / 0.15f) : 0.0f;
    return mp;
}

float WavetableBank::getSamplePrecomputed(int tableIdx, float framePos01, float phase01, const MipParams& mip) const noexcept {
    if (mip.cutoffGain <= 0.0f) return 0.0f;
    const auto* tbl = getTablePtrAudio(tableIdx);
    if (!tbl || tbl->frames.empty() || tbl->frames[0].empty()) {
        return 0.0f;
    }

    // Frame position interpolation
    float frameClamped = std::clamp(framePos01, 0.0f, 1.0f) * static_cast<float>(kNumFrames - 1);
    int f0 = static_cast<int>(frameClamped);
    int f1 = std::min(f0 + 1, kNumFrames - 1);
    float fFrac = frameClamped - static_cast<float>(f0);

    // Sample phase interpolation (guard against IEEE-754 negative tiny phase rounding to 1.0f)
    float phaseWrap = phase01 - std::floor(phase01);
    if (!(phaseWrap >= 0.0f && phaseWrap < 1.0f)) phaseWrap = 0.0f;
    float sampleIdx = phaseWrap * static_cast<float>(kWavetableSize);
    int s0 = static_cast<int>(sampleIdx) & (kWavetableSize - 1);
    int s1 = (s0 + 1) & (kWavetableSize - 1);
    float sFrac = sampleIdx - std::floor(sampleIdx);

    auto readMip = [&](int m) noexcept -> float {
        const auto& fData0 = tbl->frames[static_cast<size_t>(m)][static_cast<size_t>(f0)];
        const auto& fData1 = tbl->frames[static_cast<size_t>(m)][static_cast<size_t>(f1)];

        float v00 = fData0[static_cast<size_t>(s0)];
        float v01 = fData0[static_cast<size_t>(s1)];
        float v10 = fData1[static_cast<size_t>(s0)];
        float v11 = fData1[static_cast<size_t>(s1)];

        float val0 = v00 * (1.0f - sFrac) + v01 * sFrac;
        float val1 = v10 * (1.0f - sFrac) + v11 * sFrac;
        return val0 * (1.0f - fFrac) + val1 * fFrac;
    };

    float sampleMip0 = readMip(mip.mip0);
    if (mip.mip0 == mip.mip1 || mip.mipFrac < 0.001f) {
        return sampleMip0 * mip.cutoffGain;
    }

    float sampleMip1 = readMip(mip.mip1);
    return (sampleMip0 * (1.0f - mip.mipFrac) + sampleMip1 * mip.mipFrac) * mip.cutoffGain;
}

float WavetableBank::getSample(int tableIdx, float framePos01, float phase01, float pitchHz, float sampleRate) const noexcept {
    MipParams mp = computeMipParams(pitchHz, sampleRate);
    return getSamplePrecomputed(tableIdx, framePos01, phase01, mp);
}

} // namespace vexel
