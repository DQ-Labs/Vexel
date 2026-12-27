#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "VexelIdentity.h"
#include "plugin/PluginProcessor.h"
#include <iostream>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <new>
#include <thread>
#include <vector>

// Thread-local allocation detector to enforce zero audio-thread heap allocations
namespace {
thread_local bool gTrackAudioAllocs = false;
thread_local size_t gAudioAllocCount = 0;

struct ScopedAudioAllocCheck {
    ScopedAudioAllocCheck() {
        gAudioAllocCount = 0;
        gTrackAudioAllocs = true;
    }
    ~ScopedAudioAllocCheck() {
        gTrackAudioAllocs = false;
    }
    size_t count() const noexcept { return gAudioAllocCount; }
};
} // namespace

void* operator new(std::size_t size) {
    if (gTrackAudioAllocs) {
        ++gAudioAllocCount;
    }
    if (size == 0) size = 1;
    void* ptr = std::malloc(size);
    if (!ptr) throw std::bad_alloc();
    return ptr;
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

// Explicit assertion macro that cannot be stripped in Release (/DNDEBUG)
#define TEST_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "\n[TEST FAILED] " << (msg) << " (" #cond ") at " << __FILE__ << ":" << __LINE__ << std::endl; \
            return 1; \
        } \
    } while (false)

int main(int argc, char* argv[]) {
    juce::ignoreUnused(argc, argv);
    juce::ScopedJuceInitialiser_GUI juceInit;

    // Isolated temporary sandbox so tests never touch user Documents or global settings
    juce::File testSandbox = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("vexel_core_test_sandbox_" + juce::String(juce::Time::currentTimeMillis()));
    testSandbox.deleteRecursively();
    testSandbox.createDirectory();
    juce::File tempPresetsDir = testSandbox.getChildFile("Presets");
    juce::File tempSettingsFile = testSandbox.getChildFile("Vexel.settings");
    juce::File tempMidiMapFile = testSandbox.getChildFile("default.vexelmidimap");

    auto cleanupSandbox = [&]() { testSandbox.deleteRecursively(); };
    struct SandboxGuard {
        std::function<void()> fn;
        ~SandboxGuard() { if (fn) fn(); }
    } sandboxGuard{ cleanupSandbox };

    std::cout << "==========================================================" << std::endl;
    std::cout << "     VEXEL Headless Core Verification Suite (GUI-Free)    " << std::endl;
    std::cout << "==========================================================" << std::endl;

    // -------------------------------------------------------------------------
    // [1/13] Identity, Processor Instantiation & APVTS Registration
    // -------------------------------------------------------------------------
    std::cout << "\n[1/13] Verifying single-source identity and APVTS registration..." << std::endl;
    TEST_ASSERT(juce::String(vexel::identity::kAppName) == "Vexel", "App name mismatch");
    TEST_ASSERT(juce::String(vexel::identity::kCompanyName) == "DQ Labs", "Company name mismatch");
    TEST_ASSERT(juce::String(vexel::identity::kBundleId) == "com.dqlabs.vexel", "Bundle ID mismatch");
    TEST_ASSERT(juce::String(vexel::identity::kManufacturerCode) == "DQLb", "Manufacturer code mismatch");
    TEST_ASSERT(juce::String(vexel::identity::kPluginCode) == "Vxl1", "Plugin code mismatch");
    TEST_ASSERT(juce::String(vexel::identity::kVersion).isNotEmpty(), "Version must not be empty");

    auto processor = std::make_unique<vexel::VexelAudioProcessor>();
    TEST_ASSERT(processor != nullptr, "Processor instantiation failed");
    TEST_ASSERT(processor->getName() == vexel::identity::kAppName, "Processor name mismatch");
    processor->setUserPresetsDirectoryOverride(tempPresetsDir);
    processor->setSettingsFileOverride(tempSettingsFile);
    processor->setMidiMapFileOverride(tempMidiMapFile);

    auto& apvts = processor->getAPVTS();
    TEST_ASSERT(apvts.getParameter(vexel::ID::oscA_enable.getParamID()) != nullptr, "Missing oscA_enable");
    TEST_ASSERT(apvts.getParameter(vexel::ID::oscA_table.getParamID()) != nullptr, "Missing oscA_table");
    TEST_ASSERT(apvts.getParameter(vexel::ID::oscA_pos.getParamID()) != nullptr, "Missing oscA_pos");
    TEST_ASSERT(apvts.getParameter(vexel::ID::filter_cutoff.getParamID()) != nullptr, "Missing filter_cutoff");
    TEST_ASSERT(apvts.getParameter(vexel::ID::master_vol.getParamID()) != nullptr, "Missing master_vol");
    TEST_ASSERT(apvts.getParameter(vexel::ID::fx_dist_enable.getParamID()) != nullptr, "Missing fx_dist_enable");
    TEST_ASSERT(apvts.getParameter(vexel::ID::fx_delay_enable.getParamID()) != nullptr, "Missing fx_delay_enable");
    TEST_ASSERT(apvts.getParameter(vexel::ID::fx_reverb_enable.getParamID()) != nullptr, "Missing fx_reverb_enable");
    TEST_ASSERT(apvts.getParameter(vexel::ID::env1_h.getParamID()) != nullptr, "Missing env1_h");
    TEST_ASSERT(apvts.getParameter(vexel::ID::env1_tension.getParamID()) != nullptr, "Missing env1_tension");
    TEST_ASSERT(apvts.getParameter(vexel::ID::lfo1_mode.getParamID()) != nullptr, "Missing lfo1_mode");
    TEST_ASSERT(apvts.getParameter(vexel::ID::lfo1_sync.getParamID()) != nullptr, "Missing lfo1_sync");
    TEST_ASSERT(apvts.getParameter(vexel::ID::lfo1_div.getParamID()) != nullptr, "Missing lfo1_div");
    TEST_ASSERT(apvts.getParameter(vexel::ID::fx_dist_type.getParamID()) != nullptr, "Missing fx_dist_type");
    TEST_ASSERT(apvts.getParameter(vexel::ID::fx_chorus_rate.getParamID()) != nullptr, "Missing fx_chorus_rate");
    TEST_ASSERT(apvts.getParameter(vexel::ID::fx_delay_fb.getParamID()) != nullptr, "Missing fx_delay_fb");
    TEST_ASSERT(apvts.getParameter(vexel::ID::fx_reverb_damp.getParamID()) != nullptr, "Missing fx_reverb_damp");
    TEST_ASSERT(apvts.getParameter(vexel::ID::filter_route_sub.getParamID()) != nullptr, "Missing filter_route_sub");
    TEST_ASSERT(apvts.getParameter(vexel::ID::voicing_mono.getParamID()) != nullptr, "Missing voicing_mono");
    TEST_ASSERT(apvts.getParameter(vexel::ID::voicing_legato.getParamID()) != nullptr, "Missing voicing_legato");
    TEST_ASSERT(apvts.getParameter(vexel::ID::voicing_poly.getParamID()) != nullptr, "Missing voicing_poly");
    TEST_ASSERT(apvts.getParameter(vexel::ID::voicing_pb_range.getParamID()) != nullptr, "Missing voicing_pb_range");
    std::cout << "  -> PASS: Identity and APVTS verified." << std::endl;

    // -------------------------------------------------------------------------
    // [2/13] Mip-Map Table Generation, Shared Factory Bank, DC Offset & Phase Wrap
    // -------------------------------------------------------------------------
    std::cout << "\n[2/13] Verifying Mip-Map FFT generation, shared factory bank, and phase wrap..." << std::endl;
    const auto& wtBank = processor->getSynthEngine().getWavetableBank();
    TEST_ASSERT(wtBank.getNumTables() == 8, "Expected 8 wavetable slots (6 factory + 2 user)");

    {
        auto secondProcessor = std::make_unique<vexel::VexelAudioProcessor>();
        secondProcessor->setUserPresetsDirectoryOverride(tempPresetsDir);
        secondProcessor->setSettingsFileOverride(tempSettingsFile);
        secondProcessor->setMidiMapFileOverride(tempMidiMapFile);
        const float* ptr1 = wtBank.getMipFrame(0, 0, 0);
        const float* ptr2 = secondProcessor->getSynthEngine().getWavetableBank().getMipFrame(0, 0, 0);
        TEST_ASSERT(ptr1 == ptr2, "Factory wavetables must share a single immutable SharedResourcePointer memory bank");
    }

    for (int f = 0; f < vexel::kNumFrames; ++f) {
        const float* pwmFrame = wtBank.getMipFrame(1, 0, f);
        TEST_ASSERT(pwmFrame != nullptr, "Failed to read Analog PWM frame");
        float peak = 0.0f;
        for (int i = 0; i < vexel::kWavetableSize; ++i) peak = std::max(peak, std::abs(pwmFrame[i]));
        TEST_ASSERT(peak > 0.9f && peak <= 1.01f, "Analog PWM frame peak out of normalized [0.9, 1.01] range");
    }

    for (float edgePhase : { -1e-8f, -1e-7f, -1e-6f, -0.0f, 0.0f, 1.0f, -1.0f, 100.5f, -100.5f }) {
        float s = wtBank.getSample(0, 0.5f, edgePhase, 440.0f, 44100.0f);
        TEST_ASSERT(std::isfinite(s), "Edge phase wrap returned non-finite sample");
    }

    for (int mip = 0; mip < vexel::kNumMipLevels; ++mip) {
        const float* frameData = wtBank.getMipFrame(0, mip, 0);
        TEST_ASSERT(frameData != nullptr, "Failed to retrieve mip frame data");
        double sum = 0.0, dotProduct = 0.0, normSignal = 0.0, normRef = 0.0;
        for (int i = 0; i < vexel::kWavetableSize; ++i) {
            float val = frameData[i];
            sum += val;
            float refSine = std::sin(2.0f * juce::MathConstants<float>::pi * static_cast<float>(i) / static_cast<float>(vexel::kWavetableSize));
            dotProduct += val * refSine;
            normSignal += val * val;
            normRef += refSine * refSine;
        }
        double dcOffset = std::abs(sum / static_cast<double>(vexel::kWavetableSize));
        double correlation = dotProduct / (std::sqrt(normSignal) * std::sqrt(normRef));
        TEST_ASSERT(dcOffset < 0.001, "DC offset exceeded threshold in mip level");
        TEST_ASSERT(correlation > 0.99, "Sine waveform corrupted in mip level");
    }
    std::cout << "  -> PASS: All 10 mip levels have zero DC and > 0.99 correlation." << std::endl;

    // -------------------------------------------------------------------------
    // [3/13] Anti-Aliasing Pitch Sweep & Harmonic FFT Test
    // -------------------------------------------------------------------------
    std::cout << "\n[3/13] Testing anti-aliasing pitch sweep & harmonic FFT..." << std::endl;
    constexpr double sampleRate = 44100.0;
    constexpr int blockSize = 512;
    processor->prepareToPlay(sampleRate, blockSize);

    juce::AudioBuffer<float> sweepBuffer(2, blockSize);
    juce::MidiBuffer sweepMidi;
    for (int note = 24; note <= 127; note += 12) {
        sweepBuffer.clear();
        sweepMidi.clear();
        sweepMidi.addEvent(juce::MidiMessage::noteOn(1, note, 0.85f), 0);
        processor->processBlock(sweepBuffer, sweepMidi);
        for (int ch = 0; ch < 2; ++ch) {
            const float* data = sweepBuffer.getReadPointer(ch);
            for (int i = 0; i < blockSize; ++i) {
                TEST_ASSERT(std::isfinite(data[i]) && std::abs(data[i]) < 4.0f, "Instability during pitch sweep");
            }
        }
        sweepMidi.clear();
        sweepMidi.addEvent(juce::MidiMessage::noteOff(1, note, 0.0f), 0);
        processor->processBlock(sweepBuffer, sweepMidi);
    }

    auto checkHarmonicAntiAliasing = [&](const char* testLabel, int midiNote, int warpMode, float warpAmt) -> bool {
        processor->getSynthEngine().reset();
        processor->setCurrentProgram(0);
        processor->getSynthEngine().getModMatrix().clearRoutes();
        if (auto* p = apvts.getParameter(vexel::ID::glide_time.getParamID())) p->setValueNotifyingHost(0.0f);
        if (auto* p = apvts.getParameter(vexel::ID::oscA_pos.getParamID())) p->setValueNotifyingHost(0.666f);
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(vexel::ID::oscA_warpMode.getParamID()))) *choice = warpMode;
        if (auto* p = apvts.getParameter(vexel::ID::oscA_warpAmt.getParamID())) p->setValueNotifyingHost(warpAmt);
        if (auto* p = apvts.getParameter(vexel::ID::filter_enable.getParamID())) p->setValueNotifyingHost(0.0f);
        if (auto* p = apvts.getParameter(vexel::ID::env1_s.getParamID())) p->setValueNotifyingHost(1.0f);
        if (auto* p = apvts.getParameter(vexel::ID::env1_a.getParamID())) p->setValueNotifyingHost(0.001f);
        if (auto* p = apvts.getParameter(vexel::ID::env1_r.getParamID())) p->setValueNotifyingHost(0.01f);

        constexpr int fftOrder = 13;
        constexpr int fftSize = 1 << fftOrder;
        juce::dsp::FFT fft(fftOrder);
        std::vector<float> timeBuf(fftSize, 0.0f);

        juce::AudioBuffer<float> blockBuf(2, blockSize);
        juce::MidiBuffer midiBuf;
        midiBuf.addEvent(juce::MidiMessage::noteOn(1, midiNote, 0.9f), 0);
        processor->processBlock(blockBuf, midiBuf);
        midiBuf.clear();

        int collected = 0;
        while (collected < fftSize) {
            blockBuf.clear();
            processor->processBlock(blockBuf, midiBuf);
            int toCopy = std::min(blockSize, fftSize - collected);
            for (int i = 0; i < toCopy; ++i) timeBuf[collected + i] = blockBuf.getSample(0, i);
            collected += toCopy;
        }

        midiBuf.addEvent(juce::MidiMessage::noteOff(1, midiNote, 0.0f), 0);
        processor->processBlock(blockBuf, midiBuf);
        midiBuf.clear();
        for (int i = 0; i < 5; ++i) processor->processBlock(blockBuf, midiBuf);

        juce::dsp::WindowingFunction<float> window(fftSize, juce::dsp::WindowingFunction<float>::blackmanHarris);
        window.multiplyWithWindowingTable(timeBuf.data(), fftSize);

        std::vector<float> fftData(fftSize * 2, 0.0f);
        std::copy(timeBuf.begin(), timeBuf.end(), fftData.begin());
        fft.performFrequencyOnlyForwardTransform(fftData.data());

        float noteFreq = 440.0f * std::pow(2.0f, (static_cast<float>(midiNote) - 69.0f) / 12.0f);
        const float binF0 = noteFreq * static_cast<float>(fftSize) / static_cast<float>(sampleRate);

        float fundMag = 0.0f;
        for (int k = 50; k < 4000; ++k) fundMag = std::max(fundMag, fftData[k]);
        if (fundMag <= 0.01f) return false;

        float maxAliasedMag = 0.0f;
        for (int k = 50; k < 4000; ++k) {
            float nearestH = std::round(static_cast<float>(k) / binF0);
            if (nearestH >= 1.0f && std::abs(static_cast<float>(k) - nearestH * binF0) <= 6.0f) continue;
            maxAliasedMag = std::max(maxAliasedMag, fftData[k]);
        }
        float maxAliasedDb = 20.0f * std::log10((maxAliasedMag / fundMag) + 1e-12f);
        std::cout << "  -> " << testLabel << ": Peak inter-harmonic = " << maxAliasedDb << " dB" << std::endl;
        return maxAliasedDb <= -60.0f;
    };

    TEST_ASSERT(checkHarmonicAntiAliasing("Warp Off", 96, 0, 0.0f), "Warp Off anti-aliasing failed");
    TEST_ASSERT(checkHarmonicAntiAliasing("Sync 1.0", 84, 2, 1.0f), "Sync 1.0 anti-aliasing failed");
    TEST_ASSERT(checkHarmonicAntiAliasing("Sync 0.43 (Fractional)", 84, 2, 0.43f), "Fractional Sync 0.43 failed");
    std::cout << "  -> PASS: Anti-aliasing verified." << std::endl;

    // -------------------------------------------------------------------------
    // [4/13] KeyboardState MIDI Routing, LFO Rate & MIDI CC64 Sustain
    // -------------------------------------------------------------------------
    std::cout << "\n[4/13] Verifying KeyboardState, LFO rate, and CC64 sustain..." << std::endl;
    processor->setCurrentProgram(0);
    juce::AudioBuffer<float> kbBuffer(2, blockSize);
    juce::MidiBuffer emptyMidi;

    processor->getKeyboardState().noteOn(1, 60, 0.9f);
    processor->processBlock(kbBuffer, emptyMidi);
    TEST_ASSERT(kbBuffer.getMagnitude(0, blockSize) > 0.05f, "KeyboardState noteOn produced no audio");

    processor->getKeyboardState().noteOff(1, 60, 0.0f);
    for (int b = 0; b < 40; ++b) {
        emptyMidi.clear();
        processor->processBlock(kbBuffer, emptyMidi);
    }
    TEST_ASSERT(processor->getSynthEngine().getActiveVoiceCount() == 0, "Voice stuck after noteOff");

    vexel::LFOEngine testLFO;
    testLFO.prepare(sampleRate);
    testLFO.setRateHz(2.0f);
    int wraps2Hz = 0;
    float prevP = 0.0f;
    for (int i = 0; i < 50000; ++i) {
        testLFO.processSample();
        float p = testLFO.getPhase();
        if (p < prevP) ++wraps2Hz;
        prevP = p;
    }
    TEST_ASSERT(wraps2Hz == 2, "Expected 2 LFO wraps at 2 Hz in 50k samples");

    // CC64 sustain hold & re-strike
    {
        processor->setCurrentProgram(0);
        juce::MidiBuffer m;
        m.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
        m.addEvent(juce::MidiMessage::noteOn(1, 62, 0.85f), 0);
        processor->processBlock(kbBuffer, m);
        m.clear();
        m.addEvent(juce::MidiMessage::noteOff(1, 62, 0.0f), 0);
        processor->processBlock(kbBuffer, m);
        TEST_ASSERT(processor->getSynthEngine().getActiveVoiceCount() > 0, "Voice not sustained while CC64 down");
        m.clear();
        m.addEvent(juce::MidiMessage::noteOn(1, 62, 0.85f), 0);
        processor->processBlock(kbBuffer, m);
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
        for (int b = 0; b < 30; ++b) {
            processor->processBlock(kbBuffer, m);
            m.clear();
        }
        TEST_ASSERT(processor->getSynthEngine().getActiveVoiceCount() > 0, "Re-struck note prematurely killed on CC64 lift");
        m.addEvent(juce::MidiMessage::noteOff(1, 62, 0.0f), 0);
        for (int b = 0; b < 35; ++b) {
            processor->processBlock(kbBuffer, m);
            m.clear();
        }
        TEST_ASSERT(processor->getSynthEngine().getActiveVoiceCount() == 0, "Voice failed to release");
    }
    std::cout << "  -> PASS: KeyboardState, LFO rate, and CC64 verified." << std::endl;

    // -------------------------------------------------------------------------
    // [5/13] Variable, Oversized, Zero-Length Blocks & Zero Audio-Thread Allocs
    // -------------------------------------------------------------------------
    std::cout << "\n[5/13] Testing 0..8192 block sizes with 0 audio-thread heap allocations..." << std::endl;
    if (auto* p = apvts.getParameter(vexel::ID::fx_dist_enable.getParamID())) p->setValueNotifyingHost(1.0f);
    if (auto* p = apvts.getParameter(vexel::ID::fx_chorus_enable.getParamID())) p->setValueNotifyingHost(1.0f);
    if (auto* p = apvts.getParameter(vexel::ID::fx_delay_enable.getParamID())) p->setValueNotifyingHost(1.0f);
    if (auto* p = apvts.getParameter(vexel::ID::fx_reverb_enable.getParamID())) p->setValueNotifyingHost(1.0f);

    for (int bs : { 0, 1, 7, 13, 64, 256, 512, 1024, 2048, 4096, 8192 }) {
        juce::AudioBuffer<float> varBuf(2, bs);
        juce::MidiBuffer varMidi;
        varMidi.ensureSize(256);
        if (bs > 0) {
            varMidi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0);
            if (bs > 100) varMidi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.7f), bs - 1);
        }
        size_t allocsOn = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(varBuf, varMidi);
            allocsOn = allocCheck.count();
        }
        TEST_ASSERT(allocsOn == 0, "Audio-thread heap allocation detected during processBlock (noteOn)");
        for (int ch = 0; ch < 2; ++ch) {
            const float* d = varBuf.getReadPointer(ch);
            for (int i = 0; i < bs; ++i) TEST_ASSERT(std::isfinite(d[i]), "Non-finite output in variable block test");
        }
        varMidi.clear();
        if (bs > 0) {
            varMidi.addEvent(juce::MidiMessage::noteOff(1, 60, 0.0f), 0);
            varMidi.addEvent(juce::MidiMessage::noteOff(1, 64, 0.0f), 0);
        }
        size_t allocsOff = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(varBuf, varMidi);
            allocsOff = allocCheck.count();
        }
        TEST_ASSERT(allocsOff == 0, "Audio-thread heap allocation detected during processBlock (noteOff)");
    }
    std::cout << "  -> PASS: All block sizes 0..8192 processed with 0 audio-thread allocations." << std::endl;

    // -------------------------------------------------------------------------
    // [6/13] H2: FX Toggle Clickless Fade-Out & Zero Stale Tail on Re-Enable
    // -------------------------------------------------------------------------
    std::cout << "\n[6/13] Testing H2: FX disable fade-out and zero stale tail on re-enable..." << std::endl;
    {
        vexel::EffectsChain fx;
        fx.prepare(sampleRate, blockSize);
        fx.setMasterVolume(0.0f);
        fx.setDelay(true, 0.05f, 0.85f, 0.2f, 0.7f);
        fx.setChorus(true, 1.5f, 0.8f, 0.7f, 0.6f);
        fx.setReverb(true, 0.9f, 0.2f, 1.0f, 0.6f);

        // Excite all FX lines with loud signal
        juce::AudioBuffer<float> buf(2, blockSize);
        for (int b = 0; b < 6; ++b) {
            for (int i = 0; i < blockSize; ++i) {
                float s = 0.5f * std::sin(2.0f * juce::MathConstants<float>::pi * 440.0f * static_cast<float>(b * blockSize + i) / static_cast<float>(sampleRate));
                buf.setSample(0, i, s);
                buf.setSample(1, i, s);
            }
            fx.process(buf);
        }

        // Disable all FX while tails are hot -> must fade smoothly and clear buffers without allocations
        fx.setDelay(false, 0.05f, 0.85f, 0.2f, 0.7f);
        fx.setChorus(false, 1.5f, 0.8f, 0.7f, 0.6f);
        fx.setReverb(false, 0.9f, 0.2f, 1.0f, 0.6f);

        size_t disableAllocs = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            for (int b = 0; b < 6; ++b) {
                buf.clear();
                fx.process(buf);
            }
            disableAllocs = allocCheck.count();
        }
        TEST_ASSERT(disableAllocs == 0, "FX disable/buffer clear allocated on audio thread");

        // Re-enable all FX with silent input -> MUST produce silence (zero stale tail!)
        fx.setDelay(true, 0.05f, 0.85f, 0.2f, 0.7f);
        fx.setChorus(true, 1.5f, 0.8f, 0.7f, 0.6f);
        fx.setReverb(true, 0.9f, 0.2f, 1.0f, 0.6f);

        float stalePeak = 0.0f;
        for (int b = 0; b < 12; ++b) {
            buf.clear();
            fx.process(buf);
            stalePeak = std::max(stalePeak, buf.getMagnitude(0, blockSize));
        }
        std::cout << "  -> Peak output after FX disable + re-enable on silence: " << stalePeak << std::endl;
        TEST_ASSERT(stalePeak < 1e-4f, "Re-enabling Delay/Chorus/Reverb replayed stale audio tail!");

        // Also test mix dipping to 0 while enabled: echoes must decay naturally rather than freezing
        fx.setChorus(false, 1.5f, 0.8f, 0.7f, 0.0f);
        fx.setReverb(false, 0.9f, 0.2f, 1.0f, 0.0f);
        fx.setDelay(true, 0.02f, 0.5f, 0.2f, 0.7f);
        for (int i = 0; i < blockSize; ++i) {
            float s = 0.6f * std::sin(2.0f * juce::MathConstants<float>::pi * 330.0f * static_cast<float>(i) / static_cast<float>(sampleRate));
            buf.setSample(0, i, s);
            buf.setSample(1, i, s);
        }
        fx.process(buf);

        // Dip mix to 0 for 1 second of silence -> delay buffer must keep advancing and decay to near 0
        fx.setDelay(true, 0.02f, 0.5f, 0.2f, 0.0f);
        for (int b = 0; b < 90; ++b) {
            buf.clear();
            fx.process(buf);
        }
        fx.setDelay(true, 0.02f, 0.5f, 0.2f, 0.7f);
        float frozenEchoPeak = 0.0f;
        for (int b = 0; b < 6; ++b) {
            buf.clear();
            fx.process(buf);
            frozenEchoPeak = std::max(frozenEchoPeak, buf.getMagnitude(0, blockSize));
        }
        TEST_ASSERT(frozenEchoPeak < 1e-3f, "Delay buffer froze stale audio while mix was at 0!");
    }
    std::cout << "  -> PASS: H2 FX clickless fade-out, stale-tail clearing, and mix=0 decay verified." << std::endl;

    // -------------------------------------------------------------------------
    // [7/13] H4 & M2: State Versioning, Modified Tracking & Background Restore
    // -------------------------------------------------------------------------
    std::cout << "\n[7/13] Testing H4 stateVersion, M2 modified tracking, and off-thread restore..." << std::endl;
    {
        processor->loadPresetByIndex(0);
        TEST_ASSERT(!processor->isPatchModified(), "Freshly loaded preset must not be marked modified");

        if (auto* p = apvts.getParameter(vexel::ID::filter_cutoff.getParamID()))
            p->setValueNotifyingHost(apvts.getParameterRange(vexel::ID::filter_cutoff.getParamID()).convertTo0to1(2468.0f));
        TEST_ASSERT(processor->isPatchModified(), "Parameter edit must mark patch as modified");

        vexel::ModRoute customRoute{ vexel::ModSource::Macro1, vexel::ModDest::Filter_Cutoff, 0.77f, true };
        processor->getSynthEngine().getModMatrix().setRoute(0, customRoute);

        juce::MemoryBlock stateData;
        processor->getStateInformation(stateData);
        TEST_ASSERT(stateData.getSize() > 0, "Empty state data generated");

        // Verify stateVersion="1" attribute exists in serialized XML
        auto stateXml = juce::AudioProcessor::getXmlFromBinary(stateData.getData(), static_cast<int>(stateData.getSize()));
        TEST_ASSERT(stateXml != nullptr, "Failed to parse state XML");
        TEST_ASSERT(stateXml->getIntAttribute("stateVersion", -1) == vexel::kCurrentStateVersion,
                    "Serialized host state missing stateVersion='1'");

        // Background thread state restore round-trip
        processor->loadPresetByIndex(2);
        TEST_ASSERT(!processor->isPatchModified(), "Loading preset 2 must clear modified flag");
        std::thread hostThread([&]() {
            processor->setStateInformation(stateData.getData(), static_cast<int>(stateData.getSize()));
        });
        hostThread.join();

        TEST_ASSERT(processor->getLastLoadedStateVersion() == vexel::kCurrentStateVersion, "Loaded stateVersion mismatch");
        TEST_ASSERT(processor->isPatchModified(), "Restored modified state must preserve patchModified=true");
        float restoredCutoff = apvts.getRawParameterValue(vexel::ID::filter_cutoff.getParamID())->load();
        TEST_ASSERT(std::abs(restoredCutoff - 2468.0f) < 5.0f, "Cutoff parameter failed to restore");
        auto restoredRoute = processor->getSynthEngine().getModMatrix().getRoute(0);
        TEST_ASSERT(restoredRoute.active && restoredRoute.source == vexel::ModSource::Macro1 && restoredRoute.dest == vexel::ModDest::Filter_Cutoff,
                    "Restored mod route mismatch");
    }
    std::cout << "  -> PASS: H4 stateVersion and M2 modified tracking verified." << std::endl;

    // -------------------------------------------------------------------------
    // [8/13] M1: Untrusted Enum & Unsorted/NaN LFO Node Validation
    // -------------------------------------------------------------------------
    std::cout << "\n[8/13] Testing M1: untrusted enum values and malformed LFO nodes..." << std::endl;
    {
        processor->loadPresetByIndex(0);
        juce::MemoryBlock stateData;
        processor->getStateInformation(stateData);
        auto xml = juce::AudioProcessor::getXmlFromBinary(stateData.getData(), static_cast<int>(stateData.getSize()));
        TEST_ASSERT(xml != nullptr, "Failed to decode state XML for M1 test");

        // Inject out-of-range ModSource / ModDest and non-finite depth
        if (auto* mat = xml->getChildByName("ModMatrix")) {
            mat->deleteAllChildElements();
            auto* bad = mat->createNewChildElement("Route");
            bad->setAttribute("slot", 0);
            bad->setAttribute("src", 9999);
            bad->setAttribute("dst", -42);
            bad->setAttribute("depth", 50.0);

            auto* valid = mat->createNewChildElement("Route");
            valid->setAttribute("slot", 1);
            valid->setAttribute("src", static_cast<int>(vexel::ModSource::Macro1));
            valid->setAttribute("dst", static_cast<int>(vexel::ModDest::Filter_Cutoff));
            valid->setAttribute("depth", 5.0); // should clamp to 1.0
        }

        // Inject unsorted, out-of-bounds LFO nodes
        if (auto* lfoXml = xml->getChildByName("LFONodes")) {
            lfoXml->deleteAllChildElements();
            auto* l0 = lfoXml->createNewChildElement("LFO");
            l0->setAttribute("index", 0);
            auto addN = [&](double x, double y, double t) {
                auto* n = l0->createNewChildElement("Node");
                n->setAttribute("x", x);
                n->setAttribute("y", y);
                n->setAttribute("tension", t);
            };
            addN(0.8, 2.5, 9.0);
            addN(0.2, -3.0, -9.0);
            addN(0.5, 0.5, 0.0);
        }

        juce::MemoryBlock poisoned;
        juce::AudioProcessor::copyXmlToBinary(*xml, poisoned);
        processor->setStateInformation(poisoned.getData(), static_cast<int>(poisoned.getSize()));

        auto r0 = processor->getSynthEngine().getModMatrix().getRoute(0);
        TEST_ASSERT(!r0.active && r0.source == vexel::ModSource::None && r0.dest == vexel::ModDest::None,
                    "Out-of-range enum route must be sanitized to None/inactive");
        auto r1 = processor->getSynthEngine().getModMatrix().getRoute(1);
        TEST_ASSERT(r1.active && std::abs(r1.depth - 1.0f) < 1e-4f, "Valid route depth must clamp to [-1, 1]");

        auto nodes = processor->getSynthEngine().getLFO(0).getNodes();
        TEST_ASSERT(nodes.size() == 3, "Expected 3 sanitized LFO nodes");
        TEST_ASSERT(nodes[0].x == 0.0f && nodes[2].x == 1.0f, "LFO endpoint x values must be pinned to 0 and 1");
        TEST_ASSERT(nodes[0].x <= nodes[1].x && nodes[1].x <= nodes[2].x, "LFO nodes must be sorted by x ascending");
        for (const auto& n : nodes) {
            TEST_ASSERT(n.y >= 0.0f && n.y <= 1.0f, "LFO node y not clamped to [0, 1]");
            TEST_ASSERT(n.tension >= -0.95f && n.tension <= 0.95f, "LFO node tension not clamped to [-0.95, 0.95]");
        }
    }
    std::cout << "  -> PASS: M1 enum and LFO node sanitization verified." << std::endl;

    // -------------------------------------------------------------------------
    // [9/13] H3: Portable Embedded Custom Wavetable & Missing-File Warning
    // -------------------------------------------------------------------------
    std::cout << "\n[9/13] Testing H3: embedded custom wavetable round-trip & missing-file notice..." << std::endl;
    {
        juce::File tempWav = testSandbox.getChildFile("portable_wt_source.wav");
        {
            juce::WavAudioFormat wavFormat;
            std::unique_ptr<juce::FileOutputStream> outStream(tempWav.createOutputStream());
            TEST_ASSERT(outStream != nullptr, "Failed to create wav stream");
            std::unique_ptr<juce::AudioFormatWriter> writer(wavFormat.createWriterFor(outStream.get(), 44100.0, 1, 24, {}, 0));
            TEST_ASSERT(writer != nullptr, "Failed to create wav writer");
            outStream.release();
            juce::AudioBuffer<float> synthWav(1, 4 * vexel::kWavetableSize);
            for (int f = 0; f < 4; ++f) {
                for (int s = 0; s < vexel::kWavetableSize; ++s) {
                    float phase = static_cast<float>(s) / static_cast<float>(vexel::kWavetableSize);
                    float val = 0.6f * std::sin(juce::MathConstants<float>::twoPi * phase)
                              + 0.4f * std::sin(juce::MathConstants<float>::twoPi * 3.0f * phase);
                    synthWav.setSample(0, f * vexel::kWavetableSize + s, val);
                }
            }
            writer->writeFromAudioSampleBuffer(synthWav, 0, synthWav.getNumSamples());
        }

        processor->loadPresetByIndex(0);
        TEST_ASSERT(processor->importWavetableForOsc(0, tempWav), "Failed to import custom wavetable");
        TEST_ASSERT(processor->isPatchModified(), "Importing custom wavetable must mark patch modified");
        TEST_ASSERT(processor->saveUserPreset("PortableWT", "Lead", "DQ Labs", "Desc", "M1:A", "Custom"),
                    "Failed to save portable custom WT preset");

        // Verify .vexel XML includes stateVersion="1" and embedded data
        auto savedPresetFile = processor->getUserPresetsDirectory().getChildFile("PortableWT.vexel");
        auto presetXml = juce::parseXML(savedPresetFile);
        TEST_ASSERT(presetXml != nullptr && presetXml->getIntAttribute("stateVersion", -1) == vexel::kCurrentStateVersion,
                    ".vexel preset missing stateVersion='1'");

        // Capture host state too
        juce::MemoryBlock portableState;
        processor->getStateInformation(portableState);

        // DELETE the original .wav file from disk!
        TEST_ASSERT(tempWav.deleteFile() && !tempWav.existsAsFile(), "Failed to delete original .wav");

        // Restore host state -> custom wavetable MUST still load cleanly from embedded data!
        processor->loadPresetByIndex(0);
        TEST_ASSERT(!wtBank.hasCustomWavetable(0), "Init Patch should clear custom slot");
        processor->setStateInformation(portableState.getData(), static_cast<int>(portableState.getSize()));
        TEST_ASSERT(wtBank.hasCustomWavetable(0), "Embedded custom wavetable failed to restore after .wav deletion!");
        TEST_ASSERT(processor->getMissingWavetableWarning().isEmpty(), "Embedded restore must not raise missing-file warning");

        // Restore .vexel user preset after .wav deletion -> MUST also load cleanly from embedded data!
        processor->loadPresetByIndex(0);
        processor->scanUserPresets();
        int portableIdx = -1;
        auto curPresets = processor->getPresets();
        for (int i = 0; i < static_cast<int>(curPresets.size()); ++i) {
            if (curPresets[static_cast<size_t>(i)].name == "PortableWT") { portableIdx = i; break; }
        }
        TEST_ASSERT(portableIdx >= 0, "PortableWT preset not found");
        processor->loadPresetByIndex(portableIdx);
        TEST_ASSERT(wtBank.hasCustomWavetable(0), "Portable .vexel failed to load embedded custom wavetable!");

        // Legacy path-only state pointing to a missing file -> MUST surface missing-wavetable warning!
        auto stateXml = juce::AudioProcessor::getXmlFromBinary(portableState.getData(), static_cast<int>(portableState.getSize()));
        if (auto* wtXml = stateXml->getChildByName("CustomWavetables")) {
            for (auto* slotElem : wtXml->getChildIterator()) {
                slotElem->removeAttribute("data");
                slotElem->setAttribute("path", "C:\\nonexistent\\missing_table.wav");
            }
        }
        juce::MemoryBlock legacyMissingState;
        juce::AudioProcessor::copyXmlToBinary(*stateXml, legacyMissingState);
        processor->setStateInformation(legacyMissingState.getData(), static_cast<int>(legacyMissingState.getSize()));
        TEST_ASSERT(!wtBank.hasCustomWavetable(0), "Missing legacy wavetable should clear slot");
        TEST_ASSERT(processor->getMissingWavetableWarning().contains("missing_table.wav"),
                    "Missing legacy custom wavetable must record a visible warning message");
        processor->clearMissingWavetableWarning();
        TEST_ASSERT(processor->getMissingWavetableWarning().isEmpty(), "clearMissingWavetableWarning failed");
    }
    std::cout << "  -> PASS: H3 portable embedded wavetable and missing-file notice verified." << std::endl;

    // -------------------------------------------------------------------------
    // [10/13] M3: Path Sanitization, Restart Persistence & Delete-by-Path Safety
    // -------------------------------------------------------------------------
    std::cout << "\n[10/13] Testing M3: sanitization, restart persistence, and deleteUserPresetByFile..." << std::endl;
    {
        const juce::String illegalName = "../../Bad:Name*?\"<>|Test";
        TEST_ASSERT(processor->saveUserPreset(illegalName, "Bass", "TestAuthor", "Desc", "Notes", "Test"),
                    "Failed to save sanitized user preset");
        TEST_ASSERT(processor->saveUserPreset("SecondUserPreset", "Lead", "TestAuthor", "Desc", "Notes", "Test"),
                    "Failed to save second user preset");

        auto presetsDir = processor->getUserPresetsDirectory();
        juce::String legalBaseName = juce::File::createLegalFileName(illegalName.trim());
        auto firstFile = presetsDir.getChildFile(legalBaseName + ".vexel");
        auto secondFile = presetsDir.getChildFile("SecondUserPreset.vexel");
        TEST_ASSERT(firstFile.existsAsFile() && firstFile.isAChildOf(presetsDir), "Path traversal check failed");
        TEST_ASSERT(secondFile.existsAsFile(), "SecondUserPreset missing");

        // Save another preset that sorts alphabetically BEFORE SecondUserPreset (shifting indices!)
        TEST_ASSERT(processor->saveUserPreset("AAA_Shifter", "Pad", "TestAuthor", "Desc", "Notes", "Test"),
                    "Failed to save AAA_Shifter");

        // Delete specifically by file path -> must delete exact target despite shifted indices
        TEST_ASSERT(processor->deleteUserPresetByFile(secondFile), "deleteUserPresetByFile failed");
        TEST_ASSERT(!secondFile.existsAsFile(), "Target file was not deleted");
        TEST_ASSERT(firstFile.existsAsFile(), "Wrong preset file was deleted!");

        // Attempt to delete a file outside presets directory -> must refuse
        juce::File outsideFile = testSandbox.getChildFile("do_not_delete.txt");
        outsideFile.replaceWithText("safe");
        TEST_ASSERT(!processor->deleteUserPresetByFile(outsideFile), "deleteUserPresetByFile must refuse outside files");
        TEST_ASSERT(outsideFile.existsAsFile(), "Outside file was deleted!");

        // Verify host getCurrentProgram contract and active-sound preservation on delete
        if (auto* p = apvts.getParameter(vexel::ID::oscA_pos.getParamID())) p->setValueNotifyingHost(0.42f);
        TEST_ASSERT(processor->deleteUserPresetByFile(firstFile), "Failed to delete firstFile");
        TEST_ASSERT(processor->getCurrentProgram() >= 0 && processor->getCurrentProgram() < processor->getNumPrograms(),
                    "getCurrentProgram out of host range");
        float curPos = apvts.getRawParameterValue(vexel::ID::oscA_pos.getParamID())->load();
        TEST_ASSERT(std::abs(curPos - 0.42f) < 0.01f, "Delete overwrote active editing parameter");
    }
    std::cout << "  -> PASS: M3 path-safe deletion and restart persistence verified." << std::endl;

    // -------------------------------------------------------------------------
    // [11/13] AHDSR Hold/Tension, LFO Tempo Sync & Global GUI Scale Persistence
    // -------------------------------------------------------------------------
    std::cout << "\n[11/13] Testing AHDSR Hold/Tension, LFO Sync/Envelope, and Global Scale..." << std::endl;
    {
        vexel::EnvelopeGenerator env;
        env.prepare(1000.0);
        env.setParameters(0.005f, 0.020f, 0.050f, 0.5f, 0.050f, -0.6f);
        env.noteOn();
        int holdSamples = 0;
        for (int i = 0; i < 60; ++i) {
            float v = env.processSample();
            if (env.getState() == vexel::EnvelopeState::Hold) {
                ++holdSamples;
                TEST_ASSERT(std::abs(v - 1.0f) < 1e-4f, "Envelope dropped during Hold");
            }
        }
        TEST_ASSERT(holdSamples >= 18, "Envelope Hold duration too short");

        vexel::LFOEngine syncLfo;
        syncLfo.prepare(sampleRate);
        syncLfo.setMode(vexel::LFOMode::Envelope);
        syncLfo.setSync(true, 120.0f, vexel::LFOEngine::divisionIndexToBeats(4));
        syncLfo.noteOn();
        for (int i = 0; i < 25000; ++i) syncLfo.processSample();
        TEST_ASSERT(std::abs(syncLfo.getPhase() - 1.0f) < 1e-4f, "LFO Envelope failed to stop at 1.0");

        processor->setGuiScale(1.25f, true);
        auto thirdProcessor = std::make_unique<vexel::VexelAudioProcessor>();
        thirdProcessor->setUserPresetsDirectoryOverride(tempPresetsDir);
        thirdProcessor->setSettingsFileOverride(tempSettingsFile);
        thirdProcessor->setMidiMapFileOverride(tempMidiMapFile);
        TEST_ASSERT(std::abs(thirdProcessor->getGuiScale() - 1.25f) < 0.01f, "Global GUI scale failed to persist");
        processor->setGuiScale(1.0f, true);
    }
    std::cout << "  -> PASS: AHDSR, LFO sync, and global scale persistence verified." << std::endl;

    // -------------------------------------------------------------------------
    // [12/13] DSP Quality (Bend vs PWM, Filter BP/Drive, Delay Mod) & 16-Voice Benchmark
    // -------------------------------------------------------------------------
    std::cout << "\n[12/13] Testing DSP quality checks & 16-voice CPU benchmark..." << std::endl;
    {
        vexel::WavetableOscillator oscBend, oscPwm;
        oscBend.prepare(sampleRate);
        oscPwm.prepare(sampleRate);
        oscBend.noteOn(0.0f, 0.0f);
        oscPwm.noteOn(0.0f, 0.0f);
        float maxWarpDiff = 0.0f;
        for (int i = 0; i < 256; ++i) {
            auto sB = oscBend.processSample(wtBank, 0, 220.0f, 0.0f, 1, 0.0f, 1.0f, 0.0f, vexel::WarpMode::Bend, 0.2f);
            auto sP = oscPwm.processSample(wtBank, 0, 220.0f, 0.0f, 1, 0.0f, 1.0f, 0.0f, vexel::WarpMode::PWM, 0.2f);
            maxWarpDiff = std::max(maxWarpDiff, std::abs(sB.left - sP.left));
        }
        TEST_ASSERT(maxWarpDiff > 0.05f, "Bend and PWM warp modes should be distinct");

        vexel::MultiModeFilter flt;
        flt.prepare(sampleRate);
        flt.setParameters(vexel::FilterType::BandPass12, 1000.0f, 0.85f, 0.0f);
        TEST_ASSERT(flt.getMagnitudeResponseDb(1000.0f) > 8.0f, "BandPass magnitude curve mismatch");

        // 16-voice x (8+8 unison) + Filter + All FX real-time CPU benchmark
        processor->setCurrentProgram(2);
        if (auto* p = apvts.getParameter(vexel::ID::oscA_unison.getParamID())) p->setValueNotifyingHost(1.0f);
        if (auto* p = apvts.getParameter(vexel::ID::oscB_unison.getParamID())) p->setValueNotifyingHost(1.0f);
        if (auto* p = apvts.getParameter(vexel::ID::fx_dist_enable.getParamID())) p->setValueNotifyingHost(1.0f);
        if (auto* p = apvts.getParameter(vexel::ID::fx_chorus_enable.getParamID())) p->setValueNotifyingHost(1.0f);
        if (auto* p = apvts.getParameter(vexel::ID::fx_delay_enable.getParamID())) p->setValueNotifyingHost(1.0f);
        if (auto* p = apvts.getParameter(vexel::ID::fx_reverb_enable.getParamID())) p->setValueNotifyingHost(1.0f);

        juce::AudioBuffer<float> buf(2, blockSize);
        juce::MidiBuffer m;
        for (int n = 0; n < 16; ++n) m.addEvent(juce::MidiMessage::noteOn(1, 48 + n, 0.8f), 0);
        processor->processBlock(buf, m);
        m.clear();

        auto t0 = juce::Time::getHighResolutionTicks();
        for (int b = 0; b < 86; ++b) processor->processBlock(buf, m);
        double elapsedSec = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - t0);
        std::cout << "  -> 16-voice x (8+8 unison) + Filter + All 4 FX (1.0s): "
                  << (elapsedSec * 1000.0) << " ms (" << (1.0 / std::max(1e-6, elapsedSec)) << "x real-time)" << std::endl;
        TEST_ASSERT(elapsedSec < 0.8, "Worst-case 16-voice unison exceeded 80% real-time CPU budget");
    }
    std::cout << "  -> PASS: DSP quality and CPU benchmark verified." << std::endl;

    // -------------------------------------------------------------------------
    // [13/13] Filter Routing, Mono/Legato/Poly, Per-Voice LFO & 14-Preset Audit
    // -------------------------------------------------------------------------
    std::cout << "\n[13/13] Testing filter routing, voicing, per-voice LFO, and 14-preset audit..." << std::endl;
    {
        juce::AudioBuffer<float> buf(2, blockSize);
        juce::MidiBuffer m;

        auto renderSubEnergy = [&](bool routeSubThroughFilter) -> float {
            processor->getSynthEngine().reset();
            processor->setCurrentProgram(0);
            if (auto* p = apvts.getParameter(vexel::ID::oscA_enable.getParamID())) p->setValueNotifyingHost(0.0f);
            if (auto* p = apvts.getParameter(vexel::ID::sub_enable.getParamID())) p->setValueNotifyingHost(1.0f);
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(vexel::ID::sub_shape.getParamID()))) *c = 3;
            if (auto* p = apvts.getParameter(vexel::ID::sub_level.getParamID())) p->setValueNotifyingHost(1.0f);
            if (auto* p = apvts.getParameter(vexel::ID::filter_enable.getParamID())) p->setValueNotifyingHost(1.0f);
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(vexel::ID::filter_type.getParamID()))) *c = 1;
            if (auto* p = apvts.getParameter(vexel::ID::filter_cutoff.getParamID()))
                p->setValueNotifyingHost(apvts.getParameterRange(vexel::ID::filter_cutoff.getParamID()).convertTo0to1(80.0f));
            if (auto* p = apvts.getParameter(vexel::ID::filter_route_sub.getParamID()))
                p->setValueNotifyingHost(routeSubThroughFilter ? 1.0f : 0.0f);
            m.clear();
            m.addEvent(juce::MidiMessage::noteOn(1, 84, 0.9f), 0);
            processor->processBlock(buf, m);
            m.clear();
            processor->processBlock(buf, m);
            return buf.getMagnitude(0, blockSize);
        };
        TEST_ASSERT(renderSubEnergy(false) > renderSubEnergy(true) * 3.0f, "Sub filter routing bypass failed");

        for (int pi = 0; pi < processor->getFactoryPresetCount(); ++pi) {
            processor->loadPresetByIndex(pi);
            auto allRoutes = processor->getSynthEngine().getModMatrix().getAllRoutes();
            bool hasM[4] = { false, false, false, false };
            for (const auto& r : allRoutes.routes) {
                if (!r.active) continue;
                if (r.source == vexel::ModSource::Macro1) hasM[0] = true;
                if (r.source == vexel::ModSource::Macro2) hasM[1] = true;
                if (r.source == vexel::ModSource::Macro3) hasM[2] = true;
                if (r.source == vexel::ModSource::Macro4) hasM[3] = true;
            }
            TEST_ASSERT(hasM[0] && hasM[1] && hasM[2] && hasM[3], "Every factory preset must wire M1..M4");
        }
    }
    std::cout << "  -> PASS: Filter routing and 14-preset audit verified." << std::endl;

    // -------------------------------------------------------------------------
    // [14/18] Phase 1: MIDI CC Mapping (Absolute, Relative 2's Comp & Offset Binary),
    //                  MPK Mini Mk3 Profiles, .vexelmidimap Round-Trip & 0 Allocs
    // -------------------------------------------------------------------------
    std::cout << "\n[14/18] Testing MIDI CC absolute/relative modes, MPK Mini Mk3 profiles & 0 allocs..." << std::endl;
    {
        juce::AudioBuffer<float> buf(2, blockSize);
        juce::MidiBuffer m;

        // Factory Default profile maps CC 74 -> filter_cutoff (Absolute)
        processor->loadMidiMapProfile(vexel::MidiMapProfile::FactoryDefault, true);
        processor->loadPresetByIndex(0);
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 74, 127), 0);
        size_t ccAllocs = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(buf, m);
            ccAllocs = allocCheck.count();
        }
        TEST_ASSERT(ccAllocs == 0, "Absolute MIDI CC processing allocated on audio thread");
        float cutoffImm = apvts.getRawParameterValue(vexel::ID::filter_cutoff.getParamID())->load();
        TEST_ASSERT(cutoffImm > 19000.0f, "Absolute CC 74 = 127 must immediately drive filter cutoff near 20 kHz");
        processor->flushPendingMidiUpdates();
        TEST_ASSERT(apvts.getParameter(vexel::ID::filter_cutoff.getParamID())->getValue() > 0.99f,
                    "flushPendingMidiUpdates must sync CC update to APVTS parameter");

        // Akai MPK Mini Mk3 Relative (2's Complement): CC 70-73 -> Macros 1-4, CC 74-77 -> Cutoff/Res/PosA/PosB
        processor->loadMidiMapProfile(vexel::MidiMapProfile::MpkMiniMk3Relative, true);
        processor->loadPresetByIndex(0); // filter_cutoff = 3500 Hz (mid-range)
        float baseCutoffNorm = apvts.getParameter(vexel::ID::filter_cutoff.getParamID())->getValue();
        m.clear();
        // Send 3 CW ticks (+1 each) and 1 CCW tick (127 = -1) in the same block -> net +2 steps
        m.addEvent(juce::MidiMessage::controllerEvent(1, 74, 1), 0);
        m.addEvent(juce::MidiMessage::controllerEvent(1, 74, 1), 16);
        m.addEvent(juce::MidiMessage::controllerEvent(1, 74, 1), 32);
        m.addEvent(juce::MidiMessage::controllerEvent(1, 74, 127), 48);
        size_t relAllocs = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(buf, m);
            relAllocs = allocCheck.count();
        }
        TEST_ASSERT(relAllocs == 0, "Relative 2's complement MIDI CC allocated on audio thread");
        processor->flushPendingMidiUpdates();
        float afterRelNorm = apvts.getParameter(vexel::ID::filter_cutoff.getParamID())->getValue();
        float expectedRelNorm = std::clamp(baseCutoffNorm + 2.0f * vexel::kDefaultRelativeSensitivity, 0.0f, 1.0f);
        TEST_ASSERT(std::abs(afterRelNorm - expectedRelNorm) < 0.01f,
                    "Relative 2's complement encoder did not step smoothly without parameter jump");

        // Relative Offset Binary mode (64 = 0, 67 = +3, 63 = -1 -> net +2)
        processor->setMidiCCBinding(70, 0, vexel::ID::macro1.getParamID(), vexel::MidiCCMode::RelativeOffsetBinary,
                                    vexel::kDefaultRelativeSensitivity, false);
        if (auto* p = apvts.getParameter(vexel::ID::macro1.getParamID())) p->setValueNotifyingHost(0.50f);
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 70, 67), 0);
        m.addEvent(juce::MidiMessage::controllerEvent(1, 70, 63), 16);
        processor->processBlock(buf, m);
        processor->flushPendingMidiUpdates();
        float afterBin = apvts.getParameter(vexel::ID::macro1.getParamID())->getValue();
        TEST_ASSERT(std::abs(afterBin - (0.50f + 2.0f * vexel::kDefaultRelativeSensitivity)) < 0.01f,
                    "Relative Offset Binary encoder mismatch");

        // Akai MPK Mini Mk3 Program 1 (CC 1-8): CC 1 drives Macro 1 cleanly
        processor->loadMidiMapProfile(vexel::MidiMapProfile::MpkMiniMk3Prog1CC1To8, true);
        if (auto* p = apvts.getParameter(vexel::ID::macro1.getParamID())) p->setValueNotifyingHost(0.0f);
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 1, 127), 0);
        processor->processBlock(buf, m);
        processor->flushPendingMidiUpdates();
        TEST_ASSERT(apvts.getParameter(vexel::ID::macro1.getParamID())->getValue() > 0.99f,
                    "MPK Mini Mk3 Prog 1 CC 1 must drive Macro 1");

        // Save/Load .vexelmidimap round-trip + persistence across restart
        juce::File customMapFile = testSandbox.getChildFile("studio_mpk.vexelmidimap");
        processor->loadMidiMapProfile(vexel::MidiMapProfile::MpkMiniMk3Relative, true);
        TEST_ASSERT(processor->saveMidiMapToFile(customMapFile), "Failed to save .vexelmidimap");
        TEST_ASSERT(customMapFile.existsAsFile(), ".vexelmidimap file missing");

        processor->clearAllMidiCCBindings(false);
        TEST_ASSERT(processor->getMidiCCBindings().empty(), "clearAllMidiCCBindings failed");
        TEST_ASSERT(processor->loadMidiMapFromFile(customMapFile, true), "Failed to load .vexelmidimap");
        TEST_ASSERT(processor->getMidiCCBindings().size() == 8, "Expected 8 MPK Mini Mk3 bindings after reload");

        auto restartedProc = std::make_unique<vexel::VexelAudioProcessor>();
        restartedProc->setUserPresetsDirectoryOverride(tempPresetsDir);
        restartedProc->setSettingsFileOverride(tempSettingsFile);
        restartedProc->setMidiMapFileOverride(tempMidiMapFile);
        TEST_ASSERT(restartedProc->getActiveMidiMapProfile() == vexel::MidiMapProfile::MpkMiniMk3Relative,
                    "Default MIDI map profile failed to persist across processor restart");
    }
    std::cout << "  -> PASS: MIDI CC Absolute/Relative modes, MPK Mini Mk3 profiles & .vexelmidimap verified." << std::endl;

    // -------------------------------------------------------------------------
    // [15/18] Phase 1: MIDI Learn Capture & MIDI Program Change Switching
    // -------------------------------------------------------------------------
    std::cout << "\n[15/18] Testing MIDI Learn capture and MIDI Program Change preset switching..." << std::endl;
    {
        juce::AudioBuffer<float> buf(2, blockSize);
        juce::MidiBuffer m;

        processor->loadMidiMapProfile(vexel::MidiMapProfile::FactoryDefault, false);
        processor->startMidiLearn(vexel::ID::filter_res.getParamID());
        TEST_ASSERT(processor->isMidiLearning(vexel::ID::filter_res.getParamID()), "MIDI Learn did not arm");

        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 42, 64), 0);
        size_t learnAllocs = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(buf, m);
            learnAllocs = allocCheck.count();
        }
        TEST_ASSERT(learnAllocs == 0, "MIDI Learn capture allocated on audio thread");
        processor->flushPendingMidiUpdates();
        TEST_ASSERT(processor->getMidiLearnParamId().isEmpty(), "MIDI Learn did not disarm after capture");

        vexel::MidiCCNamedBinding learned{};
        TEST_ASSERT(processor->findMidiCCBindingForParam(vexel::ID::filter_res.getParamID(), learned),
                    "MIDI Learn did not create binding");
        TEST_ASSERT(learned.ccNumber == 42, "MIDI Learn bound wrong CC number");

        // Verify newly learned CC 42 drives filter_res
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 42, 127), 0);
        processor->processBlock(buf, m);
        processor->flushPendingMidiUpdates();
        TEST_ASSERT(apvts.getParameter(vexel::ID::filter_res.getParamID())->getValue() > 0.98f,
                    "Learned CC 42 did not drive filter_res");

        // MIDI Program Change switching (enabled vs disabled)
        processor->loadPresetByIndex(0);
        processor->setProgramChangeEnabled(true, true);
        m.clear();
        m.addEvent(juce::MidiMessage::programChange(1, 2), 0);
        size_t pcAllocs = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(buf, m);
            pcAllocs = allocCheck.count();
        }
        TEST_ASSERT(pcAllocs == 0, "MIDI Program Change allocated on audio thread");
        processor->flushPendingMidiUpdates();
        TEST_ASSERT(processor->getActivePresetIndex() == 2, "MIDI Program Change did not switch to preset 2");

        processor->setProgramChangeEnabled(false, true);
        m.clear();
        m.addEvent(juce::MidiMessage::programChange(1, 0), 0);
        processor->processBlock(buf, m);
        processor->flushPendingMidiUpdates();
        TEST_ASSERT(processor->getActivePresetIndex() == 2, "Disabled MIDI Program Change should not switch preset");
        processor->setProgramChangeEnabled(true, true);
    }
    std::cout << "  -> PASS: MIDI Learn and Program Change verified." << std::endl;

    // -------------------------------------------------------------------------
    // [16/18] Phase 1: ~100-Step Undo / Redo (Params, ModMatrix, LFO, Presets)
    // -------------------------------------------------------------------------
    std::cout << "\n[16/18] Testing 100-step Undo / Redo across params, ModMatrix, and LFO splines..." << std::endl;
    {
        processor->loadPresetByIndex(0, false);
        processor->resetUndoHistory();
        TEST_ASSERT(!processor->canUndo() && !processor->canRedo(), "Fresh undo history must be empty");

        // Step 1: APVTS parameter gesture
        auto* cutoffParam = apvts.getParameter(vexel::ID::filter_cutoff.getParamID());
        float initialCutoffNorm = cutoffParam->getValue();
        cutoffParam->beginChangeGesture();
        cutoffParam->setValueNotifyingHost(0.25f);
        cutoffParam->setValueNotifyingHost(0.75f);
        cutoffParam->endChangeGesture();
        TEST_ASSERT(processor->getUndoDepth() == 1, "Single parameter gesture must coalesce into 1 undo step");

        // Step 2: ModMatrix edit
        processor->getSynthEngine().getModMatrix().setRoute(8, vexel::ModSource::LFO2, vexel::ModDest::OscA_Pan, 0.55f);
        processor->commitUndoSnapshot();
        TEST_ASSERT(processor->getUndoDepth() == 2, "ModMatrix edit must add 1 undo step");

        // Step 3: LFO spline edit
        std::vector<vexel::LFONode> customLfo = { { 0.0f, 1.0f, -0.5f }, { 0.5f, 0.2f, 0.3f }, { 1.0f, 0.8f, 0.0f } };
        processor->getSynthEngine().getLFO(0).setNodes(customLfo);
        processor->commitUndoSnapshot();
        TEST_ASSERT(processor->getUndoDepth() == 3, "LFO edit must add 1 undo step");

        // Undo Step 3 (LFO)
        TEST_ASSERT(processor->undo(), "Undo LFO failed");
        TEST_ASSERT(std::abs(processor->getSynthEngine().getLFO(0).getNodes()[0].y - 0.0f) < 0.05f,
                    "Undo did not restore original LFO spline");

        // Undo Step 2 (ModMatrix)
        TEST_ASSERT(processor->undo(), "Undo ModMatrix failed");
        TEST_ASSERT(!processor->getSynthEngine().getModMatrix().getRoute(8).active,
                    "Undo did not revert ModMatrix slot 8");

        // Undo Step 1 (Param)
        TEST_ASSERT(processor->undo(), "Undo param failed");
        TEST_ASSERT(std::abs(cutoffParam->getValue() - initialCutoffNorm) < 0.01f,
                    "Undo did not restore original filter cutoff");
        TEST_ASSERT(!processor->canUndo() && processor->getRedoDepth() == 3, "Expected 3 redo steps");

        // Redo all 3 steps
        TEST_ASSERT(processor->redo() && std::abs(cutoffParam->getValue() - 0.75f) < 0.01f, "Redo param failed");
        TEST_ASSERT(processor->redo() && processor->getSynthEngine().getModMatrix().getRoute(8).active, "Redo ModMatrix failed");
        TEST_ASSERT(processor->redo() && std::abs(processor->getSynthEngine().getLFO(0).getNodes()[0].y - 1.0f) < 0.01f,
                    "Redo LFO failed");

        // Verify 100-step capacity cap
        processor->resetUndoHistory();
        for (int step = 1; step <= 115; ++step) {
            float norm = static_cast<float>(step) / 120.0f;
            cutoffParam->beginChangeGesture();
            cutoffParam->setValueNotifyingHost(norm);
            cutoffParam->endChangeGesture();
        }
        TEST_ASSERT(processor->getUndoDepth() == vexel::PatchUndoHistory::kMaxSteps,
                    "Undo depth must cap cleanly at 100 steps");
        for (size_t u = 0; u < vexel::PatchUndoHistory::kMaxSteps; ++u) {
            TEST_ASSERT(processor->undo(), "Undo failed within 100-step window");
        }
        TEST_ASSERT(!processor->canUndo(), "Undo should stop cleanly after 100 steps");
    }
    std::cout << "  -> PASS: 100-step Undo / Redo verified." << std::endl;

    // -------------------------------------------------------------------------
    // [17/18] Phase 1: Panic Zero-Alloc Clear & Favorites Persistence
    // -------------------------------------------------------------------------
    std::cout << "\n[17/18] Testing Panic zero-alloc clear and Favorites persistence..." << std::endl;
    {
        processor->loadPresetByIndex(2); // Ethereal Pad (reverb + chorus)
        juce::AudioBuffer<float> buf(2, blockSize);
        juce::MidiBuffer m;
        m.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
        for (int b = 0; b < 6; ++b) {
            processor->processBlock(buf, m);
            m.clear();
        }
        TEST_ASSERT(processor->getSynthEngine().getActiveVoiceCount() > 0, "Pad note must be active before Panic");

        processor->triggerPanic();
        size_t panicAllocs = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(buf, m);
            panicAllocs = allocCheck.count();
        }
        TEST_ASSERT(panicAllocs == 0, "Panic allocated on audio thread");
        TEST_ASSERT(processor->getSynthEngine().getActiveVoiceCount() == 0, "Panic did not kill active voices");
        TEST_ASSERT(buf.getMagnitude(0, blockSize) < 1e-4f, "Panic did not silence FX tails");

        // Favorites persistence
        TEST_ASSERT(!processor->isPresetFavorite("Cyber Growl Bass"), "Fresh preset should not be favorite");
        TEST_ASSERT(processor->togglePresetFavorite("Cyber Growl Bass"), "Toggle favorite should return true");
        TEST_ASSERT(processor->isPresetFavorite("Cyber Growl Bass"), "Favorite flag not set");

        auto favCheckProc = std::make_unique<vexel::VexelAudioProcessor>();
        favCheckProc->setUserPresetsDirectoryOverride(tempPresetsDir);
        favCheckProc->setSettingsFileOverride(tempSettingsFile);
        favCheckProc->setMidiMapFileOverride(tempMidiMapFile);
        TEST_ASSERT(favCheckProc->isPresetFavorite("Cyber Growl Bass"), "Favorite did not persist across restart");
        TEST_ASSERT(!processor->togglePresetFavorite("Cyber Growl Bass"), "Second toggle should unfavorite");
    }
    std::cout << "  -> PASS: Panic zero-alloc clear and Favorites persistence verified." << std::endl;

    // -------------------------------------------------------------------------
    // [18/18] Phase 1: Offline 24-Bit Stereo One-Shot WAV Render (Full Tail)
    // -------------------------------------------------------------------------
    std::cout << "\n[18/18] Testing offline 24-bit stereo one-shot WAV export with FX tail..." << std::endl;
    {
        processor->loadPresetByIndex(3); // Neon Pluck (has delay + release tail)
        juce::File outWav = testSandbox.getChildFile("neon_pluck_C4.wav");
        TEST_ASSERT(processor->exportOneShotToWav(outWav, 60, 0.85f, 0.4, 3.0, 44100.0),
                    "exportOneShotToWav failed");
        TEST_ASSERT(outWav.existsAsFile() && outWav.getSize() > 4096, "Exported WAV file missing or too small");

        juce::WavAudioFormat wavFormat;
        std::unique_ptr<juce::AudioFormatReader> reader(wavFormat.createReaderFor(outWav.createInputStream().release(), true));
        TEST_ASSERT(reader != nullptr, "Could not open exported WAV file");
        TEST_ASSERT(reader->numChannels == 2, "Exported WAV must be stereo (2 channels)");
        TEST_ASSERT(reader->bitsPerSample == 24, "Exported WAV must be 24-bit");
        TEST_ASSERT(std::abs(reader->sampleRate - 44100.0) < 1.0, "Exported WAV sample rate mismatch");
        TEST_ASSERT(reader->lengthInSamples > static_cast<juce::int64>(44100 * 0.5),
                    "Exported WAV must include release/FX tail beyond 0.4s hold");

        juce::AudioBuffer<float> readBack(2, static_cast<int>(reader->lengthInSamples));
        reader->read(&readBack, 0, readBack.getNumSamples(), 0, true, true);
        float peak = readBack.getMagnitude(0, readBack.getNumSamples());
        TEST_ASSERT(peak > 0.02f && peak <= 1.01f, "Exported WAV audio peak out of expected range");
        for (int ch = 0; ch < 2; ++ch) {
            const float* d = readBack.getReadPointer(ch);
            for (int i = 0; i < readBack.getNumSamples(); ++i) {
                TEST_ASSERT(std::isfinite(d[i]), "Exported WAV contained non-finite sample");
            }
        }
        std::cout << "  -> Exported 24-bit stereo WAV: " << readBack.getNumSamples()
                  << " samples (" << (static_cast<double>(readBack.getNumSamples()) / 44100.0)
                  << "s), peak=" << peak << std::endl;
    }
    std::cout << "  -> PASS: Offline 24-bit stereo one-shot WAV export verified." << std::endl;

    // -------------------------------------------------------------------------
    // [19/19] PreSonus ATOM Upgrades: Mono/Poly Aftertouch, Macro Smoothing,
    //         ATOM/Combo Profiles & User Presets in Host Program List
    // -------------------------------------------------------------------------
    std::cout << "\n[19/19] Testing Aftertouch (Poly & Channel), Macro smoothing, ATOM profiles & Host User Programs..." << std::endl;
    {
        juce::AudioBuffer<float> buf(2, blockSize);
        juce::MidiBuffer m;

        // 1. Polyphonic Key Pressure & Channel Pressure (zero audio-thread allocations)
        processor->loadPresetByIndex(0);
        processor->getSynthEngine().reset();
        processor->getSynthEngine().getModMatrix().clearRoutes();
        processor->getSynthEngine().getModMatrix().setRoute(0, vexel::ModSource::Aftertouch, vexel::ModDest::Filter_Cutoff, 1.0f);
        if (auto* p = apvts.getParameter(vexel::ID::filter_cutoff.getParamID()))
            p->setValueNotifyingHost(apvts.getParameterRange(vexel::ID::filter_cutoff.getParamID()).convertTo0to1(300.0f));
        if (auto* p = apvts.getParameter(vexel::ID::env1_r.getParamID()))
            p->setValueNotifyingHost(apvts.getParameterRange(vexel::ID::env1_r.getParamID()).convertTo0to1(0.01f));

        m.clear();
        m.addEvent(juce::MidiMessage::noteOn(1, 60, 0.85f), 0);
        m.addEvent(juce::MidiMessage::noteOn(1, 64, 0.85f), 0);
        processor->processBlock(buf, m);
        auto snap0 = processor->getSynthEngine().getVisualSnapshot();
        TEST_ASSERT(snap0.liveModOffsets[static_cast<size_t>(vexel::ModDest::Filter_Cutoff)] < 0.01f,
                    "Aftertouch offset should start at 0 before pressure");

        // Poly Aftertouch on note 64 only
        m.clear();
        m.addEvent(juce::MidiMessage::aftertouchChange(1, 64, 127), 0);
        size_t polyAtAllocs = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(buf, m);
            m.clear();
            processor->processBlock(buf, m);
            polyAtAllocs = allocCheck.count();
        }
        TEST_ASSERT(polyAtAllocs == 0, "Polyphonic aftertouch allocated on audio thread");
        auto snapPoly = processor->getSynthEngine().getVisualSnapshot();
        TEST_ASSERT(snapPoly.liveModOffsets[static_cast<size_t>(vexel::ModDest::Filter_Cutoff)] > 0.90f,
                    "Polyphonic aftertouch did not modulate Filter Cutoff");

        // Release note 64 -> note 60 (untouched) must remain at 0 aftertouch
        m.clear();
        m.addEvent(juce::MidiMessage::noteOff(1, 64, 0.0f), 0);
        for (int b = 0; b < 6; ++b) {
            processor->processBlock(buf, m);
            m.clear();
        }
        auto snapAfterRelease64 = processor->getSynthEngine().getVisualSnapshot();
        TEST_ASSERT(snapAfterRelease64.activeVoiceCount == 1, "Note 60 should remain active");
        TEST_ASSERT(snapAfterRelease64.liveModOffsets[static_cast<size_t>(vexel::ModDest::Filter_Cutoff)] < 0.05f,
                    "Poly aftertouch leaked from released note 64 onto note 60");

        // Channel Pressure (mono aftertouch) updates active note 60 smoothly with 0 allocs
        m.clear();
        m.addEvent(juce::MidiMessage::channelPressureChange(1, 127), 0);
        size_t cpAllocs = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(buf, m);
            m.clear();
            processor->processBlock(buf, m);
            cpAllocs = allocCheck.count();
        }
        TEST_ASSERT(cpAllocs == 0, "Channel pressure allocated on audio thread");
        auto snapCP = processor->getSynthEngine().getVisualSnapshot();
        TEST_ASSERT(snapCP.liveModOffsets[static_cast<size_t>(vexel::ModDest::Filter_Cutoff)] > 0.90f,
                    "Channel pressure did not modulate active voice");

        // Release pressure back to 0
        m.clear();
        m.addEvent(juce::MidiMessage::channelPressureChange(1, 0), 0);
        processor->processBlock(buf, m);
        m.clear();
        processor->processBlock(buf, m);
        auto snapCPZero = processor->getSynthEngine().getVisualSnapshot();
        TEST_ASSERT(snapCPZero.liveModOffsets[static_cast<size_t>(vexel::ModDest::Filter_Cutoff)] < 0.05f,
                    "Channel pressure release did not return to 0");

        // Clean up note 60
        m.clear();
        m.addEvent(juce::MidiMessage::noteOff(1, 60, 0.0f), 0);
        for (int b = 0; b < 6; ++b) { processor->processBlock(buf, m); m.clear(); }

        // 2. Macro 8 ms Anti-Zipper Smoothing (smMacros_[0..3])
        processor->loadPresetByIndex(0);
        processor->getSynthEngine().getModMatrix().clearRoutes();
        processor->getSynthEngine().getModMatrix().setRoute(0, vexel::ModSource::Macro1, vexel::ModDest::OscA_WTPos, 1.0f);
        if (auto* p = apvts.getParameter(vexel::ID::oscA_pos.getParamID())) p->setValueNotifyingHost(0.0f);
        if (auto* p = apvts.getParameter(vexel::ID::macro1.getParamID()))   p->setValueNotifyingHost(0.0f);
        processor->getSynthEngine().reset();

        juce::AudioBuffer<float> shortBuf(2, 64);
        m.clear();
        processor->processBlock(shortBuf, m); // snap at 0.0
        if (auto* p = apvts.getParameter(vexel::ID::macro1.getParamID()))   p->setValueNotifyingHost(1.0f);
        processor->processBlock(shortBuf, m); // ~1.45 ms into 8 ms ramp
        float midPos = processor->getSynthEngine().getVisualSnapshot().oscA_modPos;
        TEST_ASSERT(midPos > 0.05f && midPos < 0.50f,
                    "Macro smoother should ramp gradually over 8 ms instead of stepping instantly");
        for (int b = 0; b < 12; ++b) {
            processor->processBlock(shortBuf, m);
        }
        float finalPos = processor->getSynthEngine().getVisualSnapshot().oscA_modPos;
        TEST_ASSERT(finalPos > 0.98f, "Macro smoother did not converge to target 1.0");

        // 3. PreSonus ATOM & Combined MPK+ATOM Profiles
        processor->loadMidiMapProfile(vexel::MidiMapProfile::PreSonusAtom, true);
        TEST_ASSERT(processor->getMidiCCBindings().size() == 4, "PreSonus ATOM profile should have 4 macro bindings");
        if (auto* p = apvts.getParameter(vexel::ID::macro1.getParamID())) p->setValueNotifyingHost(0.0f);
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 14, 127), 0);
        size_t atomAllocs = 0;
        {
            ScopedAudioAllocCheck allocCheck;
            processor->processBlock(buf, m);
            atomAllocs = allocCheck.count();
        }
        TEST_ASSERT(atomAllocs == 0, "ATOM CC 14 processing allocated on audio thread");
        processor->flushPendingMidiUpdates();
        TEST_ASSERT(apvts.getParameter(vexel::ID::macro1.getParamID())->getValue() > 0.99f,
                    "ATOM Encoder 1 (CC 14) did not drive Macro 1");

        processor->loadMidiMapProfile(vexel::MidiMapProfile::MpkMiniAndAtom, true);
        TEST_ASSERT(processor->getMidiCCBindings().size() == 12, "MPK+ATOM combo profile should have 12 bindings");
        auto comboRestart = std::make_unique<vexel::VexelAudioProcessor>();
        comboRestart->setUserPresetsDirectoryOverride(tempPresetsDir);
        comboRestart->setSettingsFileOverride(tempSettingsFile);
        comboRestart->setMidiMapFileOverride(tempMidiMapFile);
        TEST_ASSERT(comboRestart->getActiveMidiMapProfile() == vexel::MidiMapProfile::MpkMiniAndAtom,
                    "MPK+ATOM profile failed to persist across restart");

        // 4. User Presets Exposed in Host Program List & Program Change
        processor->loadPresetByIndex(0);
        if (auto* p = apvts.getParameter(vexel::ID::oscA_pos.getParamID())) p->setValueNotifyingHost(0.77f);
        TEST_ASSERT(processor->saveUserPreset("AtomUserPatch", "Pad", "David", "ATOM test", "", "ATOM"),
                    "Failed to save AtomUserPatch");
        int numProgs = processor->getNumPrograms();
        TEST_ASSERT(numProgs > processor->getFactoryPresetCount(),
                    "getNumPrograms() must include scanned user presets");
        int atomUserIdx = -1;
        for (int i = 0; i < numProgs; ++i) {
            if (processor->getProgramName(i) == "AtomUserPatch") {
                atomUserIdx = i;
                break;
            }
        }
        TEST_ASSERT(atomUserIdx >= processor->getFactoryPresetCount(),
                    "Saved user preset missing from host getProgramName() list");

        processor->setCurrentProgram(0);
        TEST_ASSERT(processor->getCurrentProgram() == 0, "setCurrentProgram(0) failed");
        processor->setCurrentProgram(atomUserIdx);
        TEST_ASSERT(processor->getCurrentProgram() == atomUserIdx, "getCurrentProgram() did not report user preset index");
        TEST_ASSERT(std::abs(apvts.getRawParameterValue(vexel::ID::oscA_pos.getParamID())->load() - 0.77f) < 0.02f,
                    "setCurrentProgram(userIdx) did not load user preset parameters");

        // Switch to user preset via MIDI Program Change too
        processor->setCurrentProgram(0);
        processor->setProgramChangeEnabled(true, false);
        m.clear();
        m.addEvent(juce::MidiMessage::programChange(1, atomUserIdx), 0);
        processor->processBlock(buf, m);
        processor->flushPendingMidiUpdates();
        TEST_ASSERT(processor->getCurrentProgram() == atomUserIdx,
                    "MIDI Program Change did not switch to user preset");
    }
    std::cout << "  -> PASS: Aftertouch, Macro smoothing, ATOM profiles & Host User Programs verified." << std::endl;

    std::cout << "\n==========================================================" << std::endl;
    std::cout << "     ALL VEXEL CORE TESTS PASSED (19/19) - SUCCESS        " << std::endl;
    std::cout << "==========================================================" << std::endl;
    return 0;
}
