#pragma once

#include "PluginProcessor.h"
#include "ui/Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace starlight
{

// Layer C — Collage Flow + Miniature Visual Variation Slots (A, B, C, D)
class CollageFlowComponent : public juce::Component
{
public:
    explicit CollageFlowComponent(StarlightAudioProcessor& proc);

    void updateSnapshot(const StarlightAudioProcessor::UiStateCopy& stateCopy);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

    std::function<void()> onExportClicked;
    std::function<void(int)> onStepSelected;

private:
    juce::Rectangle<float> getFlowArea() const;
    juce::Rectangle<float> getVariationSlotRect(int slotIndex) const;

    StarlightAudioProcessor& processor;
    StarlightAudioProcessor::UiStateCopy state;
    int hoveredStep = -1;
    int activeVariationSlot = -1;
    std::array<std::pair<float, float>, kSequenceLength> renderedStepX {};
};

} // namespace starlight
