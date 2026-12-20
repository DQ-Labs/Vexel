#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace vexel {

namespace ID {
    #define DECL_ID(name) inline const juce::ParameterID name { #name, 1 }
    // Osc A
    DECL_ID(oscA_enable);
    DECL_ID(oscA_table);
    DECL_ID(oscA_pos);
    DECL_ID(oscA_oct);
    DECL_ID(oscA_semi);
    DECL_ID(oscA_fine);
    DECL_ID(oscA_unison);
    DECL_ID(oscA_detune);
    DECL_ID(oscA_blend);
    DECL_ID(oscA_pan);
    DECL_ID(oscA_level);
    DECL_ID(oscA_warpMode);
    DECL_ID(oscA_warpAmt);

    // Osc B
    DECL_ID(oscB_enable);
    DECL_ID(oscB_table);
    DECL_ID(oscB_pos);
    DECL_ID(oscB_oct);
    DECL_ID(oscB_semi);
    DECL_ID(oscB_fine);
    DECL_ID(oscB_unison);
    DECL_ID(oscB_detune);
    DECL_ID(oscB_blend);
    DECL_ID(oscB_pan);
    DECL_ID(oscB_level);
    DECL_ID(oscB_warpMode);
    DECL_ID(oscB_warpAmt);

    // Sub & Noise
    DECL_ID(sub_enable);
    DECL_ID(sub_shape);
    DECL_ID(sub_oct);
    DECL_ID(sub_pan);
    DECL_ID(sub_level);
    DECL_ID(noise_enable);
    DECL_ID(noise_type);
    DECL_ID(noise_pan);
    DECL_ID(noise_level);

    // Filter
    DECL_ID(filter_enable);
    DECL_ID(filter_type);
    DECL_ID(filter_cutoff);
    DECL_ID(filter_res);
    DECL_ID(filter_drive);
    DECL_ID(filter_keytrack);
    DECL_ID(filter_route_sub);
    DECL_ID(filter_route_oscA);
    DECL_ID(filter_route_oscB);
    DECL_ID(filter_route_noise);

    // Envelopes
    DECL_ID(env1_a); DECL_ID(env1_h); DECL_ID(env1_d); DECL_ID(env1_s); DECL_ID(env1_r); DECL_ID(env1_tension);
    DECL_ID(env2_a); DECL_ID(env2_h); DECL_ID(env2_d); DECL_ID(env2_s); DECL_ID(env2_r); DECL_ID(env2_tension);
    DECL_ID(env3_a); DECL_ID(env3_h); DECL_ID(env3_d); DECL_ID(env3_s); DECL_ID(env3_r); DECL_ID(env3_tension);

    // LFOs
    DECL_ID(lfo1_rate); DECL_ID(lfo1_mode); DECL_ID(lfo1_sync); DECL_ID(lfo1_div);
    DECL_ID(lfo2_rate); DECL_ID(lfo2_mode); DECL_ID(lfo2_sync); DECL_ID(lfo2_div);
    DECL_ID(lfo3_rate); DECL_ID(lfo3_mode); DECL_ID(lfo3_sync); DECL_ID(lfo3_div);

    // FX
    DECL_ID(fx_dist_enable);
    DECL_ID(fx_dist_type);
    DECL_ID(fx_dist_drive);
    DECL_ID(fx_dist_mix);
    DECL_ID(fx_chorus_enable);
    DECL_ID(fx_chorus_rate);
    DECL_ID(fx_chorus_depth);
    DECL_ID(fx_chorus_fb);
    DECL_ID(fx_chorus_mix);
    DECL_ID(fx_delay_enable);
    DECL_ID(fx_delay_time);
    DECL_ID(fx_delay_fb);
    DECL_ID(fx_delay_damp);
    DECL_ID(fx_delay_mix);
    DECL_ID(fx_reverb_enable);
    DECL_ID(fx_reverb_size);
    DECL_ID(fx_reverb_damp);
    DECL_ID(fx_reverb_width);
    DECL_ID(fx_reverb_mix);

    // Macros, Voicing & Master
    DECL_ID(macro1); DECL_ID(macro2); DECL_ID(macro3); DECL_ID(macro4);
    DECL_ID(master_vol);
    DECL_ID(glide_time);
    DECL_ID(voicing_mono);
    DECL_ID(voicing_legato);
    DECL_ID(voicing_poly);
    DECL_ID(voicing_pb_range);
    #undef DECL_ID
} // namespace ID

class ParameterHelper {
public:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout() {
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

        auto wtChoices = juce::StringArray{ "Basic Shapes", "Analog PWM", "Vocal Formant", "FM Metallic", "Harmonic Series", "Digital Sync", "User WAV A", "User WAV B" };
        auto warpChoices = juce::StringArray{ "Off", "Bend", "Sync", "PWM", "FM" };
        auto filterChoices = juce::StringArray{ "LP 12", "LP 24", "HP 12", "HP 24", "BP 12", "BP 24", "Notch" };
        auto subChoices = juce::StringArray{ "Sine", "Triangle", "Saw", "Square" };
        auto noiseChoices = juce::StringArray{ "White", "Pink", "Digital" };
        auto lfoModeChoices = juce::StringArray{ "Trigger", "Free", "Envelope" };
        auto lfoDivChoices = juce::StringArray{ "4/1", "2/1", "1/1", "1/2", "1/4", "1/4D", "1/4T", "1/8", "1/8D", "1/8T", "1/16", "1/16T", "1/32" };
        auto distTypeChoices = juce::StringArray{ "Soft Clip", "Hard Clip", "Wavefold", "Tape Sat" };

        // Osc A
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::oscA_enable, "Osc A Enable", true));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::oscA_table, "Osc A Table", wtChoices, 0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscA_pos, "Osc A WT Pos", 0.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterInt>(ID::oscA_oct, "Osc A Octave", -3, 3, 0));
        params.push_back(std::make_unique<juce::AudioParameterInt>(ID::oscA_semi, "Osc A Semitone", -12, 12, 0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscA_fine, "Osc A Fine", -100.0f, 100.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterInt>(ID::oscA_unison, "Osc A Unison", 1, 8, 1));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscA_detune, "Osc A Detune", 0.0f, 1.0f, 0.15f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscA_blend, "Osc A Blend", 0.0f, 1.0f, 1.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscA_pan, "Osc A Pan", -1.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscA_level, "Osc A Level", 0.0f, 1.0f, 0.8f));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::oscA_warpMode, "Osc A Warp Mode", warpChoices, 0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscA_warpAmt, "Osc A Warp Amount", 0.0f, 1.0f, 0.0f));

        // Osc B
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::oscB_enable, "Osc B Enable", false));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::oscB_table, "Osc B Table", wtChoices, 1));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscB_pos, "Osc B WT Pos", 0.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterInt>(ID::oscB_oct, "Osc B Octave", -3, 3, 0));
        params.push_back(std::make_unique<juce::AudioParameterInt>(ID::oscB_semi, "Osc B Semitone", -12, 12, 0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscB_fine, "Osc B Fine", -100.0f, 100.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterInt>(ID::oscB_unison, "Osc B Unison", 1, 8, 1));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscB_detune, "Osc B Detune", 0.0f, 1.0f, 0.15f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscB_blend, "Osc B Blend", 0.0f, 1.0f, 1.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscB_pan, "Osc B Pan", -1.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscB_level, "Osc B Level", 0.0f, 1.0f, 0.8f));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::oscB_warpMode, "Osc B Warp Mode", warpChoices, 0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::oscB_warpAmt, "Osc B Warp Amount", 0.0f, 1.0f, 0.0f));

        // Sub & Noise
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::sub_enable, "Sub Enable", false));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::sub_shape, "Sub Shape", subChoices, 0));
        params.push_back(std::make_unique<juce::AudioParameterInt>(ID::sub_oct, "Sub Octave", -2, -1, -1));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::sub_pan, "Sub Pan", -1.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::sub_level, "Sub Level", 0.0f, 1.0f, 0.5f));

        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::noise_enable, "Noise Enable", false));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::noise_type, "Noise Type", noiseChoices, 0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::noise_pan, "Noise Pan", -1.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::noise_level, "Noise Level", 0.0f, 1.0f, 0.3f));

        // Filter
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::filter_enable, "Filter Enable", true));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::filter_type, "Filter Type", filterChoices, 0));
        auto cutoffRange = juce::NormalisableRange<float>(20.0f, 20000.0f, 1.0f, 0.25f);
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::filter_cutoff, "Filter Cutoff", cutoffRange, 2500.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::filter_res, "Filter Resonance", 0.0f, 0.98f, 0.25f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::filter_drive, "Filter Drive", 0.0f, 36.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::filter_keytrack, "Filter Keytrack", 0.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::filter_route_sub, "Filter Route Sub", true));
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::filter_route_oscA, "Filter Route Osc A", true));
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::filter_route_oscB, "Filter Route Osc B", true));
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::filter_route_noise, "Filter Route Noise", true));

        // Envelopes (Attack, Hold, Decay, Sustain, Release, Curve Tension)
        auto timeRange = juce::NormalisableRange<float>(0.001f, 10.0f, 0.001f, 0.25f);
        auto holdRange = juce::NormalisableRange<float>(0.0f, 5.0f, 0.001f, 0.35f);
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env1_a, "Env 1 Attack", timeRange, 0.01f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env1_h, "Env 1 Hold", holdRange, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env1_d, "Env 1 Decay", timeRange, 0.35f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env1_s, "Env 1 Sustain", 0.0f, 1.0f, 0.75f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env1_r, "Env 1 Release", timeRange, 0.25f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env1_tension, "Env 1 Curve", -0.95f, 0.95f, 0.0f));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env2_a, "Env 2 Attack", timeRange, 0.01f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env2_h, "Env 2 Hold", holdRange, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env2_d, "Env 2 Decay", timeRange, 0.40f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env2_s, "Env 2 Sustain", 0.0f, 1.0f, 0.20f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env2_r, "Env 2 Release", timeRange, 0.30f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env2_tension, "Env 2 Curve", -0.95f, 0.95f, 0.0f));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env3_a, "Env 3 Attack", timeRange, 0.05f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env3_h, "Env 3 Hold", holdRange, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env3_d, "Env 3 Decay", timeRange, 0.50f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env3_s, "Env 3 Sustain", 0.0f, 1.0f, 0.50f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env3_r, "Env 3 Release", timeRange, 0.50f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::env3_tension, "Env 3 Curve", -0.95f, 0.95f, 0.0f));

        // LFO rates, modes, tempo sync, and divisions
        auto lfoRateRange = juce::NormalisableRange<float>(0.05f, 30.0f, 0.01f, 0.35f);
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::lfo1_rate, "LFO 1 Rate", lfoRateRange, 1.5f));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::lfo1_mode, "LFO 1 Mode", lfoModeChoices, 0));
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::lfo1_sync, "LFO 1 Sync", false));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::lfo1_div, "LFO 1 Division", lfoDivChoices, 4));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::lfo2_rate, "LFO 2 Rate", lfoRateRange, 0.5f));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::lfo2_mode, "LFO 2 Mode", lfoModeChoices, 0));
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::lfo2_sync, "LFO 2 Sync", false));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::lfo2_div, "LFO 2 Division", lfoDivChoices, 4));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::lfo3_rate, "LFO 3 Rate", lfoRateRange, 2.0f));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::lfo3_mode, "LFO 3 Mode", lfoModeChoices, 0));
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::lfo3_sync, "LFO 3 Sync", false));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::lfo3_div, "LFO 3 Division", lfoDivChoices, 4));

        // FX (Default disabled so Init Patch is clean & dry)
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::fx_dist_enable, "Distortion Enable", false));
        params.push_back(std::make_unique<juce::AudioParameterChoice>(ID::fx_dist_type, "Distortion Type", distTypeChoices, 0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_dist_drive, "Distortion Drive", 0.0f, 36.0f, 6.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_dist_mix, "Distortion Mix", 0.0f, 1.0f, 0.25f));

        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::fx_chorus_enable, "Chorus Enable", false));
        auto chorusRateRange = juce::NormalisableRange<float>(0.05f, 10.0f, 0.01f, 0.4f);
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_chorus_rate, "Chorus Rate", chorusRateRange, 1.2f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_chorus_depth, "Chorus Depth", 0.0f, 1.0f, 0.60f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_chorus_fb, "Chorus Feedback", 0.0f, 0.95f, 0.25f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_chorus_mix, "Chorus Mix", 0.0f, 1.0f, 0.35f));

        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::fx_delay_enable, "Delay Enable", false));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_delay_time, "Delay Time", 0.01f, 1.5f, 0.35f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_delay_fb, "Delay Feedback", 0.0f, 0.95f, 0.40f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_delay_damp, "Delay Damp", 0.0f, 0.99f, 0.40f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_delay_mix, "Delay Mix", 0.0f, 1.0f, 0.20f));

        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::fx_reverb_enable, "Reverb Enable", false));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_reverb_size, "Reverb Size", 0.0f, 1.0f, 0.65f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_reverb_damp, "Reverb Damp", 0.0f, 1.0f, 0.35f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_reverb_width, "Reverb Width", 0.0f, 1.0f, 1.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::fx_reverb_mix, "Reverb Mix", 0.0f, 1.0f, 0.25f));

        // Macros, Voicing & Master
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::macro1, "Macro 1", 0.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::macro2, "Macro 2", 0.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::macro3, "Macro 3", 0.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::macro4, "Macro 4", 0.0f, 1.0f, 0.0f));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::master_vol, "Master Volume", -36.0f, 12.0f, -3.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(ID::glide_time, "Glide Time", 0.0f, 2.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::voicing_mono, "Mono Mode", false));
        params.push_back(std::make_unique<juce::AudioParameterBool>(ID::voicing_legato, "Legato Mode", false));
        params.push_back(std::make_unique<juce::AudioParameterInt>(ID::voicing_poly, "Polyphony Limit", 1, 16, 16));
        params.push_back(std::make_unique<juce::AudioParameterInt>(ID::voicing_pb_range, "Pitch Bend Range", 1, 24, 2));

        return { params.begin(), params.end() };
    }
};

} // namespace vexel
