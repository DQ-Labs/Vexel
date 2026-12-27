#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "VexelIdentity.h"
#include "plugin/PluginProcessor.h"
#include "gui/PluginEditor.h"
#include "gui/PresetBrowserView.h"
#include <cmath>
#include <iostream>
#include <memory>

#define TEST_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "\n[GUI TEST FAILED] " << (msg) << " (" #cond ") at " << __FILE__ << ":" << __LINE__ << std::endl; \
            return 1; \
        } \
    } while (false)

int main(int argc, char* argv[]) {
    juce::ignoreUnused(argc, argv);
    juce::ScopedJuceInitialiser_GUI guiInit;

    juce::File testSandbox = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("vexel_gui_test_sandbox_" + juce::String(juce::Time::currentTimeMillis()));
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
    std::cout << "       VEXEL GUI Lifecycle & Render Verification Suite    " << std::endl;
    std::cout << "==========================================================" << std::endl;

    auto processor = std::make_unique<vexel::VexelAudioProcessor>();
    processor->setUserPresetsDirectoryOverride(tempPresetsDir);
    processor->setSettingsFileOverride(tempSettingsFile);
    processor->setMidiMapFileOverride(tempMidiMapFile);
    processor->prepareToPlay(44100.0, 512);

    auto& apvts = processor->getAPVTS();

    // -------------------------------------------------------------------------
    // [1/3] M2: Non-Destructive Audition Preserves Modified Patch & Stops Notes
    // -------------------------------------------------------------------------
    std::cout << "\n[1/3] Testing non-destructive audition & stuck-note prevention..." << std::endl;
    {
        processor->loadPresetByIndex(0);
        if (auto* p = apvts.getParameter(vexel::ID::filter_cutoff.getParamID()))
            p->setValueNotifyingHost(apvts.getParameterRange(vexel::ID::filter_cutoff.getParamID()).convertTo0to1(1337.0f));
        TEST_ASSERT(processor->isPatchModified(), "Edited patch must be marked modified");

        vexel::PresetBrowserView browser(*processor);
        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer emptyMidi;

        // Audition a completely different preset (Cyber Growl Bass, index 1)
        browser.startAudition(1);
        processor->processBlock(buf, emptyMidi);
        TEST_ASSERT(processor->getSynthEngine().getActiveVoiceCount() > 0, "Audition must sound");

        // When audition timeout fires, note stops AND original edited patch (cutoff=1337 Hz) is restored!
        browser.timerCallback();
        for (int b = 0; b < 35; ++b) {
            emptyMidi.clear();
            processor->processBlock(buf, emptyMidi);
        }
        TEST_ASSERT(processor->getSynthEngine().getActiveVoiceCount() == 0, "Voice stuck after audition timeout");
        float restoredCutoff = apvts.getRawParameterValue(vexel::ID::filter_cutoff.getParamID())->load();
        TEST_ASSERT(std::abs(restoredCutoff - 1337.0f) < 5.0f, "Audition destroyed user's modified cutoff!");
        TEST_ASSERT(processor->isPatchModified(), "Audition restore must preserve modified state");
    }
    std::cout << "  -> PASS: Non-destructive audition preserves edits and prevents stuck notes." << std::endl;

    // -------------------------------------------------------------------------
    // [2/3] Editor Lifecycle, Scale Bounds (up to 250%), About Overlay & Snapshots
    // -------------------------------------------------------------------------
    std::cout << "\n[2/3] Rendering UI pages (Synth, FX, Matrix, Browser, LFO, 2D, About)..." << std::endl;
    {
        processor->loadPresetByIndex(0);
        auto editor = std::make_unique<vexel::PluginEditor>(*processor);
        editor->setVisible(true);
        editor->setSize(1120, 720);

        // Verify 250% scale resizes cleanly without clamping below 2.5
        editor->setSize(static_cast<int>(1120 * 2.5), static_cast<int>(720 * 2.5));
        TEST_ASSERT(std::abs(editor->getCurrentScale() - 2.5f) < 0.02f, "Editor failed to scale to 250%");
        editor->setSize(1120, 720);

        juce::File exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
        auto saveShot = [&](const char* fileName, const char* label) -> bool {
            auto shot = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.5f);
            if (shot.isNull()) return false;
            juce::File outFile = exeDir.getChildFile(fileName);
            outFile.deleteFile();
            juce::FileOutputStream outStream(outFile);
            if (!outStream.openedOk()) return false;
            juce::PNGImageFormat png;
            if (!png.writeImageToStream(shot, outStream)) return false;
            std::cout << "  -> Saved " << label << ": " << outFile.getFullPathName() << std::endl;
            return true;
        };

        TEST_ASSERT(saveShot("vexel_ui_screenshot.png", "Main Synth"), "Failed to save Main Synth screenshot");
        editor->selectTab(1);
        TEST_ASSERT(saveShot("vexel_fx_screenshot.png", "FX Page"), "Failed to save FX screenshot");
        editor->selectTab(2);
        TEST_ASSERT(saveShot("vexel_matrix_screenshot.png", "Matrix Page"), "Failed to save Matrix screenshot");
        editor->selectTab(3);
        TEST_ASSERT(saveShot("vexel_preset_browser_screenshot.png", "Preset Browser"), "Failed to save Browser screenshot");

        // Live Synth + LFO 1 + triggered MiniScope
        processor->loadPresetByIndex(1);
        editor->selectTab(0);
        editor->selectModTab(3);
        juce::AudioBuffer<float> liveBuf(2, 512);
        juce::MidiBuffer liveMidi;
        liveMidi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.9f), 0);
        for (int blk = 0; blk < 12; ++blk) {
            liveBuf.clear();
            processor->processBlock(liveBuf, liveMidi);
            liveMidi.clear();
        }
        editor->pumpTelemetryOnce();
        TEST_ASSERT(saveShot("vexel_lfo_screenshot.png", "Live Synth + LFO 1"), "Failed to save LFO screenshot");

        // 2D Wavetable + Warp
        editor->setOscView3D(0, false);
        editor->setOscView3D(1, false);
        editor->selectModTab(0);
        editor->pumpTelemetryOnce();
        TEST_ASSERT(saveShot("vexel_ui_2d_screenshot.png", "2D Wavetable"), "Failed to save 2D screenshot");

        // About Overlay
        editor->setOscView3D(0, true);
        editor->setOscView3D(1, true);
        editor->setAboutVisible(true);
        TEST_ASSERT(saveShot("vexel_about_screenshot.png", "About Overlay"), "Failed to save About screenshot");
        editor->setAboutVisible(false);

        liveMidi.addEvent(juce::MidiMessage::noteOff(1, 48, 0.0f), 0);
        processor->processBlock(liveBuf, liveMidi);
    }

    // -------------------------------------------------------------------------
    // [3/4] Editor Destroy + Re-open Lifecycle Safety
    // -------------------------------------------------------------------------
    std::cout << "\n[3/4] Testing editor destroy/re-open lifecycle..." << std::endl;
    {
        processor->loadPresetByIndex(2);
        auto reopened = std::make_unique<vexel::PluginEditor>(*processor);
        TEST_ASSERT(reopened != nullptr, "Failed to re-open PluginEditor");
        reopened->pumpTelemetryOnce();
    }

    // -------------------------------------------------------------------------
    // [4/4] Phase 1 UI: Dynamic Macro Labels & Modulation Source Highlighting
    // -------------------------------------------------------------------------
    std::cout << "\n[4/4] Testing Dynamic Macro Labels and Modulation Source Highlighting..." << std::endl;
    {
        processor->loadPresetByIndex(0); // Init Patch: M1->Cutoff, M2->OscA_Warp, M3->ReverbMix, M4->Resonance
        auto editor = std::make_unique<vexel::PluginEditor>(*processor);
        editor->setVisible(true);
        editor->setSize(1120, 720);
        editor->pumpTelemetryOnce();

        TEST_ASSERT(editor->getMacroDisplayLabel(0) == "CUTOFF", "Macro 1 dynamic label should be CUTOFF");
        TEST_ASSERT(editor->getMacroDisplayLabel(1) == "A WARP", "Macro 2 dynamic label should be A WARP");
        TEST_ASSERT(editor->getMacroDisplayLabel(2) == "REVERB", "Macro 3 dynamic label should be REVERB");
        TEST_ASSERT(editor->getMacroDisplayLabel(3) == "RES",    "Macro 4 dynamic label should be RES");

        // Route Macro 1 to a second destination -> must label "MULTI"
        processor->getSynthEngine().getModMatrix().setRoute(6, vexel::ModSource::Macro1, vexel::ModDest::OscA_WTPos, 0.4f);
        processor->markPatchModified();
        editor->pumpTelemetryOnce();
        TEST_ASSERT(editor->getMacroDisplayLabel(0) == "MULTI", "Multi-routed Macro 1 should label MULTI");

        // Clear all routes -> must fall back to "M1".."M4"
        processor->getSynthEngine().getModMatrix().clearRoutes();
        processor->markPatchModified();
        editor->pumpTelemetryOnce();
        TEST_ASSERT(editor->getMacroDisplayLabel(0) == "M1", "Unrouted Macro 1 should fall back to M1");

        // Highlight modulation source (including Aftertouch) & render cleanly
        processor->loadPresetByIndex(1);
        editor->setHighlightedModSource(vexel::ModSource::Macro1);
        TEST_ASSERT(editor->getHighlightedModSource() == vexel::ModSource::Macro1, "Mod source highlight state mismatch");
        editor->setHighlightedModSource(vexel::ModSource::Aftertouch);
        TEST_ASSERT(editor->getHighlightedModSource() == vexel::ModSource::Aftertouch, "Aftertouch mod source highlight mismatch");
        editor->pumpTelemetryOnce();
        auto hlShot = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
        TEST_ASSERT(!hlShot.isNull(), "Failed to render editor with modulation source highlight active");
    }
    std::cout << "  -> PASS: Dynamic Macro Labels and Modulation Source Highlighting verified." << std::endl;

    std::cout << "\n==========================================================" << std::endl;
    std::cout << "       ALL VEXEL GUI TESTS PASSED (4/4) - SUCCESS         " << std::endl;
    std::cout << "==========================================================" << std::endl;
    return 0;
}
