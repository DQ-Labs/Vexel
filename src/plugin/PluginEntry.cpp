#include "PluginProcessor.h"
#include "gui/PluginEditor.h"

namespace vexel {

// Plugin subclass that attaches the JUCE GUI editor while keeping vexel_core strictly GUI-free.
class VexelPluginProcessor final : public VexelAudioProcessor {
public:
    using VexelAudioProcessor::VexelAudioProcessor;

    juce::AudioProcessorEditor* createEditor() override {
        return new PluginEditor(*this);
    }
};

} // namespace vexel

// Plugin export entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new vexel::VexelPluginProcessor();
}
