#pragma once

#include "PluginProcessor.h"
#include "ui/Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace starlight
{

// Expandable Precision Mode (Master Spec Section 6.2).
// Shares the exact same StarlightAudioProcessor state as the Sonic Organism Canvas.
class PrecisionModeComponent : public juce::Component
{
public:
    explicit PrecisionModeComponent(StarlightAudioProcessor& proc);

    void updateSnapshot(const StarlightAudioProcessor::UiStateCopy& stateCopy);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    StarlightAudioProcessor& processor;
    StarlightAudioProcessor::UiStateCopy state;
    int selectedStep = -1;
};

} // namespace starlight
