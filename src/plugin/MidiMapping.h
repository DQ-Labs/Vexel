#pragma once

#include <juce_core/juce_core.h>
#include "PluginParameters.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace vexel {

inline constexpr int kMaxMidiCCBindings = 64;
inline constexpr int kMaxMappedParams   = 160;
inline constexpr float kDefaultRelativeSensitivity = 1.0f / 64.0f;

enum class MidiCCMode {
    Absolute = 0,
    RelativeTwosComp = 1,
    RelativeOffsetBinary = 2
};

enum class MidiMapProfile {
    FactoryDefault = 0,
    MpkMiniMk3Absolute,
    MpkMiniMk3Relative,
    MpkMiniMk3Prog1CC1To8,
    PreSonusAtom,
    MpkMiniAndAtom,
    Custom
};

// Fixed-size POD binding stored inside wait-free TripleBuffer for audio-thread lookup
struct MidiCCBinding {
    int ccNumber = -1;       // 0..127
    int channel = 0;         // 0 = Omni, 1..16 = specific MIDI channel
    int paramIndex = -1;     // index into VexelAudioProcessor's flat parameter table
    MidiCCMode mode = MidiCCMode::Absolute;
    float sensitivity = kDefaultRelativeSensitivity;
    bool active = false;
};

struct MidiCCMapTable {
    std::array<MidiCCBinding, kMaxMidiCCBindings> bindings{};
    int count = 0;
    bool cc1Bound = false;
};

// Message-thread / XML persistence representation using stable parameter IDs
struct MidiCCNamedBinding {
    int ccNumber = -1;
    int channel = 0;
    juce::String paramId;
    MidiCCMode mode = MidiCCMode::Absolute;
    float sensitivity = kDefaultRelativeSensitivity;
};

inline const char* midiCCModeToString(MidiCCMode mode) noexcept {
    switch (mode) {
        case MidiCCMode::Absolute:             return "absolute";
        case MidiCCMode::RelativeTwosComp:     return "relative_twos";
        case MidiCCMode::RelativeOffsetBinary: return "relative_offset";
    }
    return "absolute";
}

inline const char* midiCCModeShortLabel(MidiCCMode mode) noexcept {
    switch (mode) {
        case MidiCCMode::Absolute:             return "Abs";
        case MidiCCMode::RelativeTwosComp:     return "Rel2";
        case MidiCCMode::RelativeOffsetBinary: return "RelBin";
    }
    return "Abs";
}

inline MidiCCMode midiCCModeFromString(const juce::String& str) noexcept {
    if (str.equalsIgnoreCase("relative_twos") || str.equalsIgnoreCase("rel2")) {
        return MidiCCMode::RelativeTwosComp;
    }
    if (str.equalsIgnoreCase("relative_offset") || str.equalsIgnoreCase("relbin")) {
        return MidiCCMode::RelativeOffsetBinary;
    }
    return MidiCCMode::Absolute;
}

inline const char* midiMapProfileName(MidiMapProfile profile) noexcept {
    switch (profile) {
        case MidiMapProfile::FactoryDefault:        return "Factory Default";
        case MidiMapProfile::MpkMiniMk3Absolute:    return "Akai MPK Mini Mk3 (CC 70-77 Abs)";
        case MidiMapProfile::MpkMiniMk3Relative:    return "Akai MPK Mini Mk3 (CC 70-77 Rel)";
        case MidiMapProfile::MpkMiniMk3Prog1CC1To8: return "Akai MPK Mini Mk3 (Prog 1 CC 1-8)";
        case MidiMapProfile::PreSonusAtom:          return "PreSonus ATOM (CC 14-17 Macros 1-4)";
        case MidiMapProfile::MpkMiniAndAtom:        return "MPK Mini Mk3 + PreSonus ATOM";
        case MidiMapProfile::Custom:                return "Custom";
    }
    return "Factory Default";
}

// Wait-free, zero-allocation MIDI CC decoder supporting Absolute and endless Relative encoders
inline float decodeMidiCCValue(float currentNorm, int ccVal, MidiCCMode mode, float sensitivity) noexcept {
    int clampedVal = std::clamp(ccVal, 0, 127);
    float sens = std::isfinite(sensitivity) ? std::clamp(sensitivity, 0.001f, 0.25f) : kDefaultRelativeSensitivity;
    switch (mode) {
        case MidiCCMode::Absolute:
            return static_cast<float>(clampedVal) / 127.0f;

        case MidiCCMode::RelativeTwosComp: {
            // 1..63 = +1..+63 CW, 127..65 = -1..-63 CCW, 0 / 64 = no-op
            if (clampedVal == 0 || clampedVal == 64) {
                return std::clamp(currentNorm, 0.0f, 1.0f);
            }
            int delta = (clampedVal < 64) ? clampedVal : (clampedVal - 128);
            return std::clamp(currentNorm + static_cast<float>(delta) * sens, 0.0f, 1.0f);
        }

        case MidiCCMode::RelativeOffsetBinary: {
            // 64 = 0, 65..127 = +1..+63 CW, 63..1 = -1..-63 CCW
            int delta = clampedVal - 64;
            return std::clamp(currentNorm + static_cast<float>(delta) * sens, 0.0f, 1.0f);
        }
    }
    return std::clamp(currentNorm, 0.0f, 1.0f);
}

inline std::vector<MidiCCNamedBinding> buildMidiMapProfile(MidiMapProfile profile) {
    std::vector<MidiCCNamedBinding> list;
    auto add = [&](int cc, const juce::ParameterID& id, MidiCCMode mode = MidiCCMode::Absolute) {
        list.push_back({ cc, 0, id.getParamID(), mode, kDefaultRelativeSensitivity });
    };

    switch (profile) {
        case MidiMapProfile::FactoryDefault:
            // Macros 1-4 on General Purpose CCs 16-19
            add(16, ID::macro1);
            add(17, ID::macro2);
            add(18, ID::macro3);
            add(19, ID::macro4);
            // Synth Sound Controllers (GM/Synth standard CCs 71-77)
            add(74, ID::filter_cutoff);
            add(71, ID::filter_res);
            add(73, ID::env1_a);
            add(75, ID::env1_d);
            add(72, ID::env1_r);
            add(76, ID::oscA_pos);
            add(77, ID::oscB_pos);
            // Warp & FX Mix
            add(20, ID::oscA_warpAmt);
            add(21, ID::oscB_warpAmt);
            add(91, ID::fx_reverb_mix);
            add(93, ID::fx_chorus_mix);
            add(94, ID::fx_delay_mix);
            add(95, ID::fx_dist_mix);
            break;

        case MidiMapProfile::MpkMiniMk3Absolute:
            // K1-K4 -> Macros 1-4, K5-K8 -> Cutoff, Res, Osc A WT Pos, Osc B WT Pos
            add(70, ID::macro1, MidiCCMode::Absolute);
            add(71, ID::macro2, MidiCCMode::Absolute);
            add(72, ID::macro3, MidiCCMode::Absolute);
            add(73, ID::macro4, MidiCCMode::Absolute);
            add(74, ID::filter_cutoff, MidiCCMode::Absolute);
            add(75, ID::filter_res, MidiCCMode::Absolute);
            add(76, ID::oscA_pos, MidiCCMode::Absolute);
            add(77, ID::oscB_pos, MidiCCMode::Absolute);
            break;

        case MidiMapProfile::MpkMiniMk3Relative:
            // Endless encoder 2's complement mode (no parameter jumps on preset switch)
            add(70, ID::macro1, MidiCCMode::RelativeTwosComp);
            add(71, ID::macro2, MidiCCMode::RelativeTwosComp);
            add(72, ID::macro3, MidiCCMode::RelativeTwosComp);
            add(73, ID::macro4, MidiCCMode::RelativeTwosComp);
            add(74, ID::filter_cutoff, MidiCCMode::RelativeTwosComp);
            add(75, ID::filter_res, MidiCCMode::RelativeTwosComp);
            add(76, ID::oscA_pos, MidiCCMode::RelativeTwosComp);
            add(77, ID::oscB_pos, MidiCCMode::RelativeTwosComp);
            break;

        case MidiMapProfile::MpkMiniMk3Prog1CC1To8:
            // Akai MPK Mini Mk3 Program 1 where K1-K8 transmit CC 1-8 (overrides CC1 Mod Wheel collision)
            add(1, ID::macro1, MidiCCMode::Absolute);
            add(2, ID::macro2, MidiCCMode::Absolute);
            add(3, ID::macro3, MidiCCMode::Absolute);
            add(4, ID::macro4, MidiCCMode::Absolute);
            add(5, ID::filter_cutoff, MidiCCMode::Absolute);
            add(6, ID::filter_res, MidiCCMode::Absolute);
            add(7, ID::oscA_pos, MidiCCMode::Absolute);
            add(8, ID::oscB_pos, MidiCCMode::Absolute);
            break;

        case MidiMapProfile::PreSonusAtom:
            // PreSonus ATOM Encoders 1-4 (CC 14-17) -> Macros 1-4
            add(14, ID::macro1, MidiCCMode::Absolute);
            add(15, ID::macro2, MidiCCMode::Absolute);
            add(16, ID::macro3, MidiCCMode::Absolute);
            add(17, ID::macro4, MidiCCMode::Absolute);
            break;

        case MidiMapProfile::MpkMiniAndAtom:
            // Combined dual-controller setup: ATOM Encoders 1-4 (CC 14-17) -> Macros 1-4,
            // MPK Mini Mk3 K1-K8 (CC 70-77) -> Filter, Wavetables, Warp, and FX Mix
            add(14, ID::macro1, MidiCCMode::Absolute);
            add(15, ID::macro2, MidiCCMode::Absolute);
            add(16, ID::macro3, MidiCCMode::Absolute);
            add(17, ID::macro4, MidiCCMode::Absolute);
            add(70, ID::filter_cutoff, MidiCCMode::Absolute);
            add(71, ID::filter_res, MidiCCMode::Absolute);
            add(72, ID::oscA_pos, MidiCCMode::Absolute);
            add(73, ID::oscB_pos, MidiCCMode::Absolute);
            add(74, ID::oscA_warpAmt, MidiCCMode::Absolute);
            add(75, ID::oscB_warpAmt, MidiCCMode::Absolute);
            add(76, ID::fx_delay_mix, MidiCCMode::Absolute);
            add(77, ID::fx_reverb_mix, MidiCCMode::Absolute);
            break;

        case MidiMapProfile::Custom:
            break;
    }

    return list;
}

inline std::unique_ptr<juce::XmlElement> serializeMidiMapToXml(
    const std::vector<MidiCCNamedBinding>& bindings,
    const juce::String& profileName
) {
    auto xml = std::make_unique<juce::XmlElement>("VexelMidiMap");
    xml->setAttribute("version", 1);
    xml->setAttribute("profileName", profileName.isEmpty() ? "Custom" : profileName);
    for (const auto& b : bindings) {
        if (b.ccNumber < 0 || b.ccNumber > 127 || b.paramId.isEmpty()) continue;
        auto* elem = xml->createNewChildElement("Binding");
        elem->setAttribute("cc", b.ccNumber);
        elem->setAttribute("channel", std::clamp(b.channel, 0, 16));
        elem->setAttribute("param", b.paramId);
        elem->setAttribute("mode", midiCCModeToString(b.mode));
        elem->setAttribute("sensitivity", static_cast<double>(b.sensitivity));
    }
    return xml;
}

inline bool deserializeMidiMapFromXml(
    const juce::XmlElement& xml,
    std::vector<MidiCCNamedBinding>& outBindings,
    juce::String& outProfileName
) {
    if (!xml.hasTagName("VexelMidiMap")) return false;
    outBindings.clear();
    outProfileName = xml.getStringAttribute("profileName", "Custom");
    for (auto* elem : xml.getChildIterator()) {
        if (elem->hasTagName("Binding")) {
            int cc = elem->getIntAttribute("cc", -1);
            int ch = std::clamp(elem->getIntAttribute("channel", 0), 0, 16);
            juce::String pid = elem->getStringAttribute("param").trim();
            if (cc >= 0 && cc <= 127 && pid.isNotEmpty()) {
                MidiCCNamedBinding b;
                b.ccNumber = cc;
                b.channel = ch;
                b.paramId = pid;
                b.mode = midiCCModeFromString(elem->getStringAttribute("mode", "absolute"));
                float sens = static_cast<float>(elem->getDoubleAttribute("sensitivity", kDefaultRelativeSensitivity));
                b.sensitivity = std::isfinite(sens) ? std::clamp(sens, 0.001f, 0.25f) : kDefaultRelativeSensitivity;
                outBindings.push_back(std::move(b));
                if (static_cast<int>(outBindings.size()) >= kMaxMidiCCBindings) break;
            }
        }
    }
    return true;
}

} // namespace vexel
