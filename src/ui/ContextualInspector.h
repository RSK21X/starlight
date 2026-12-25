#pragma once

#include "PluginProcessor.h"
#include "ui/StarlightLookAndFeel.h"
#include "ui/Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace starlight
{

enum class InspectorTargetKind
{
    None,
    CollisionRelay,
    Lane,
    Lfo,
    Library,
    Export
};

struct InspectorTarget
{
    InspectorTargetKind kind = InspectorTargetKind::None;
    int index = -1;
};

// Layer D — Redesigned Grouped Floating Contextual Inspector.
// Uses rotary arc knobs, segmented controls, grouped musical division picker,
// live waveform visualizers, and scrollable Viewport overflow safety.
class ContextualInspector : public juce::Component
{
public:
    explicit ContextualInspector(StarlightAudioProcessor& proc);

    void setTarget(InspectorTarget newTarget);
    InspectorTarget getTarget() const noexcept { return target; }
    void refreshFromProcessor();
    void setUiScale(float scale);
    void refreshLanguage();
    int getDesiredHeight(int maxAvailableHeight) const noexcept;

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void()> onDismiss;
    std::function<void()> onOpenLoadConfig;

private:
    struct LayoutItem
    {
        juce::Component* comp = nullptr;
        int height = 26;
        int topGap = 4;
    };

    void rebuildControls();
    template <typename T>
    T* addItem(T* ptr, int height, int topGap = 4)
    {
        dynamicControls.add(ptr);
        contentHolder.addAndMakeVisible(ptr);
        layoutItems.push_back({ ptr, height, topGap });
        return ptr;
    }

    void addGroupHeading(const juce::String& title, int topGap = 10);
    void styleCombo(juce::ComboBox& c);
    void styleButton(juce::TextButton& b, bool accent = false);

    StarlightAudioProcessor& processor;
    InspectorTarget target;
    StarlightAudioProcessor::UiStateCopy state;

    int lastLibFileCount = -1;
    int lastEligibleCount = -1;
    bool lastLibScanning = false;
    bool advancedExpanded = false;
    bool diagExpanded = false;
    float uiScale = 1.0f;

    StarlightIconButton closeBtn { icons::Kind::Close };
    juce::Viewport viewport;
    juce::Component contentHolder;
    juce::OwnedArray<juce::Component> dynamicControls;
    std::vector<LayoutItem> layoutItems;
    std::unique_ptr<juce::FileChooser> fileChooser;
};

} // namespace starlight
