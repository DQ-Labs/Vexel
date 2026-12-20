#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace vexel {

struct Colors {
    static inline const juce::Colour bgChassis       { 0xff101317 }; // Dark chassis
    static inline const juce::Colour panelBg         { 0xff171a21 }; // Module panel
    static inline const juce::Colour panelHeader     { 0xff1e222b }; // Module header strip
    static inline const juce::Colour panelBorder     { 0xff272c38 }; // Subtle panel border
    static inline const juce::Colour panelBorderHi   { 0xff383f50 }; // Hover border

    static inline const juce::Colour textPrimary     { 0xffdbe2ee }; // Bright white-blue
    static inline const juce::Colour textSecondary   { 0xff7b869b }; // Muted grey
    static inline const juce::Colour textAccent      { 0xff00d2ff }; // Cyan highlight

    // Module Neon Accents
    static inline const juce::Colour neonCyan        { 0xff00d2ff }; // Osc A & Filter
    static inline const juce::Colour neonGreen       { 0xff10e57a }; // Osc B & LFO
    static inline const juce::Colour neonYellow      { 0xfffff238 }; // Active slice highlight
    static inline const juce::Colour neonMagenta     { 0xffd840ff }; // Mod & FX
    static inline const juce::Colour neonOrange      { 0xffff9500 }; // Warp / Secondary

    // Knobs & Controls
    static inline const juce::Colour knobBody        { 0xff1e2229 };
    static inline const juce::Colour knobBezel       { 0xff2b313d };
    static inline const juce::Colour knobPointer     { 0xffffffff };
    static inline const juce::Colour modRingTrack    { 0xff1e2430 };
};

} // namespace vexel
