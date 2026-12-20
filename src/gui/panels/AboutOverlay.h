#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "VexelIdentity.h"
#include "gui/VexelTheme.h"
#include "plugin/PluginProcessor.h"

namespace vexel {

// In-app About pane answering the DQ Labs Release Standard's four questions:
// 1. What version am I on?  2. What is this built from?  3. Is it working?  4. Where do I complain?
class AboutOverlay : public juce::Component {
public:
    explicit AboutOverlay(VexelAudioProcessor& proc) : processor_(proc) {
        setInterceptsMouseClicks(true, true);

        closeBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
        closeBtn_.setColour(juce::TextButton::textColourOffId, Colors::textPrimary);
        closeBtn_.onClick = [this]() { setVisible(false); };
        addAndMakeVisible(closeBtn_);

        bugReportBtn_.setColour(juce::TextButton::buttonColourId, Colors::neonCyan);
        bugReportBtn_.setColour(juce::TextButton::textColourOffId, Colors::bgChassis);
        bugReportBtn_.setTooltip(identity::kBugReportUrl);
        bugReportBtn_.onClick = []() {
            juce::URL(identity::kBugReportUrl).launchInDefaultBrowser();
        };
        addAndMakeVisible(bugReportBtn_);

        repoBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelHeader);
        repoBtn_.setColour(juce::TextButton::textColourOffId, Colors::neonCyan);
        repoBtn_.setTooltip(identity::kRepoUrl);
        repoBtn_.onClick = []() {
            juce::URL(identity::kRepoUrl).launchInDefaultBrowser();
        };
        addAndMakeVisible(repoBtn_);

        juceLinkBtn_.setColour(juce::TextButton::buttonColourId, Colors::panelBg);
        juceLinkBtn_.setColour(juce::TextButton::textColourOffId, Colors::neonGreen);
        juceLinkBtn_.setTooltip(identity::kJuceUrl);
        juceLinkBtn_.onClick = []() {
            juce::URL(identity::kJuceUrl).launchInDefaultBrowser();
        };
        addAndMakeVisible(juceLinkBtn_);
    }

    void refreshHealth() {
        double sr = processor_.getSampleRate();
        if (sr <= 0.0) {
            sr = processor_.getSynthEngine().getSampleRate();
        }
        int bs = processor_.getMaxBlockSize();
        juce::String wrapperStr = (processor_.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
            ? "Standalone"
            : (processor_.wrapperType == juce::AudioProcessor::wrapperType_VST3 ? "VST3" : "Plugin");

        healthAudio_ = (sr > 0.0)
            ? ("OK - " + wrapperStr + ", " + juce::String(sr / 1000.0, 1) + " kHz / " + juce::String(bs) + " smp")
            : ("Standby - " + wrapperStr + " (awaiting audio device)");

        int numTables = processor_.getSynthEngine().getWavetableBank().getNumTables();
        healthBank_ = "OK - " + juce::String(kNumFactoryTables) + " factory tables (" + juce::String(numTables) + " slots total)";

        auto presetDir = processor_.getUserPresetsDirectory();
        bool dirWritable = presetDir.exists() ? presetDir.hasWriteAccess() : presetDir.getParentDirectory().hasWriteAccess();
        healthPresets_ = (dirWritable ? "OK - " : "Check permissions - ") + presetDir.getFullPathName();

        juce::String wtWarn = processor_.getMissingWavetableWarning();
        healthCustomWt_ = wtWarn.isEmpty() ? "OK - no missing custom wavetables" : ("Warning - " + wtWarn);
        hasWarning_ = wtWarn.isNotEmpty();

        repaint();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colours::black.withAlpha(0.70f));

        auto card = getCardBounds().toFloat();
        g.setColour(Colors::bgChassis.withAlpha(0.99f));
        g.fillRoundedRectangle(card, 8.0f);
        g.setColour(Colors::neonCyan);
        g.drawRoundedRectangle(card.reduced(0.5f), 8.0f, 1.5f);

        auto inner = card.reduced(22.0f, 18.0f);

        // Title & Version Badge
        g.setColour(Colors::textPrimary);
        g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
        g.drawText(juce::String(identity::kHeaderBrand), inner.removeFromTop(24.0f), juce::Justification::centredLeft);

        auto badgeRow = inner.removeFromTop(22.0f);
        auto versionPill = badgeRow.removeFromLeft(96.0f).reduced(0.0f, 2.0f);
        g.setColour(Colors::neonCyan.withAlpha(0.16f));
        g.fillRoundedRectangle(versionPill, 4.0f);
        g.setColour(Colors::neonCyan);
        g.drawRoundedRectangle(versionPill, 4.0f, 1.0f);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText("v" + juce::String(identity::kVersion), versionPill, juce::Justification::centred);

        badgeRow.removeFromLeft(10.0f);
        g.setColour(Colors::textSecondary);
        g.setFont(juce::FontOptions(10.5f, juce::Font::plain));
        g.drawText(
            juce::String(identity::kBundleId) + "  |  " + identity::kManufacturerCode + " / " + identity::kPluginCode,
            badgeRow, juce::Justification::centredLeft
        );

        inner.removeFromTop(8.0f);
        g.setColour(Colors::panelBorder);
        g.drawHorizontalLine(static_cast<int>(inner.getY()), inner.getX(), inner.getRight());
        inner.removeFromTop(10.0f);

        // Credits & License
        g.setColour(Colors::neonCyan);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText("BUILT WITH & LICENSE", inner.removeFromTop(16.0f), juce::Justification::centredLeft);

        g.setColour(Colors::textPrimary);
        g.setFont(juce::FontOptions(11.0f, juce::Font::plain));
        g.drawText(
            "Polyphonic wavetable synthesizer by " + juce::String(identity::kCompanyName) +
            ". Licensed under " + juce::String(identity::kLicenseName) + ".",
            inner.removeFromTop(18.0f), juce::Justification::centredLeft
        );
        g.setColour(Colors::textSecondary);
        g.setFont(juce::FontOptions(10.5f, juce::Font::plain));
        g.drawText(
            "Audio & UI Framework: JUCE " + juce::String(identity::kJuceVersion) + " (" + identity::kLicenseName + ")  |  C++20  |  Static MSVC Runtime",
            inner.removeFromTop(18.0f), juce::Justification::centredLeft
        );

        inner.removeFromTop(10.0f);
        g.setColour(Colors::panelBorder);
        g.drawHorizontalLine(static_cast<int>(inner.getY()), inner.getX(), inner.getRight());
        inner.removeFromTop(10.0f);

        // Live Health Check
        g.setColour(Colors::neonCyan);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText("SYSTEM HEALTH", inner.removeFromTop(16.0f), juce::Justification::centredLeft);

        auto drawHealthRow = [&](const char* label, const juce::String& val, bool warn = false) {
            auto row = inner.removeFromTop(18.0f);
            g.setColour(Colors::textSecondary);
            g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            g.drawText(label, row.removeFromLeft(116.0f), juce::Justification::centredLeft);
            g.setColour(warn ? Colors::neonOrange : Colors::neonGreen);
            g.setFont(juce::FontOptions(10.0f, juce::Font::plain));
            g.drawText(val, row, juce::Justification::centredLeft, true);
        };

        drawHealthRow("Audio Engine:", healthAudio_);
        drawHealthRow("Wavetable Bank:", healthBank_);
        drawHealthRow("User Presets:", healthPresets_);
        drawHealthRow("Custom Tables:", healthCustomWt_, hasWarning_);

        inner.removeFromTop(10.0f);
        g.setColour(Colors::panelBorder);
        g.drawHorizontalLine(static_cast<int>(inner.getY()), inner.getX(), inner.getRight());
        inner.removeFromTop(8.0f);

        g.setColour(Colors::textSecondary);
        g.setFont(juce::FontOptions(9.5f, juce::Font::plain));
        g.drawText("Support & Issue Tracker: " + juce::String(identity::kSupportContact),
                   inner.removeFromTop(16.0f), juce::Justification::centredLeft, true);
    }

    void resized() override {
        auto card = getCardBounds();
        auto footer = card.reduced(22, 16).removeFromBottom(28);
        bugReportBtn_.setBounds(footer.removeFromLeft(132));
        footer.removeFromLeft(8);
        repoBtn_.setBounds(footer.removeFromLeft(114));
        footer.removeFromLeft(8);
        juceLinkBtn_.setBounds(footer.removeFromLeft(94));
        closeBtn_.setBounds(footer.removeFromRight(84));
    }

private:
    juce::Rectangle<int> getCardBounds() const {
        return getLocalBounds().withSizeKeepingCentre(540, 324);
    }

    VexelAudioProcessor& processor_;
    juce::String healthAudio_, healthBank_, healthPresets_, healthCustomWt_;
    bool hasWarning_ = false;

    juce::TextButton bugReportBtn_{ "Report a Bug" };
    juce::TextButton repoBtn_{ "GitHub Repo" };
    juce::TextButton juceLinkBtn_{ "JUCE 8" };
    juce::TextButton closeBtn_{ "Close" };
};

} // namespace vexel
