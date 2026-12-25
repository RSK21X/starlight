#pragma once

#include "PluginProcessor.h"
#include "ui/CollageFlowComponent.h"
#include "ui/ContextualInspector.h"
#include "ui/DesignTokens.h"
#include "ui/LayoutDebugOverlay.h"
#include "ui/LayoutUtils.h"
#include "ui/OrganismCanvas.h"
#include "ui/PrecisionModeComponent.h"
#include "ui/QuickLoadControl.h"
#include "ui/StarlightLookAndFeel.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace starlight
{

class StarlightAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit StarlightAudioProcessorEditor(StarlightAudioProcessor& p);
    ~StarlightAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

    // Public helpers for automated visual verification snapshots
    void openInspectorForSnapshot(InspectorTarget target);
    void setPrecisionModeForSnapshot(bool enabled);
    void setQuickLoadPopoverVisibleForSnapshot(bool visible);
    void setQuickLoadModeForSnapshot(LoadMode mode);
    void setQuickLoadPrefsForSnapshot(bool open);
    void setThemeModeForSnapshot(theme::Mode mode);
    void tickVisualsForCapture() { timerCallback(); }
#if defined(STARLIGHT_ENABLE_LAYOUT_DEBUG)
    void setLayoutDebugOverlayForSnapshot(bool enabled);
#endif

private:
    void timerCallback() override;
    void applyThemeAndLanguage();
#if defined(STARLIGHT_ENABLE_LAYOUT_DEBUG)
    void refreshLayoutDebugGuides();
#endif

    StarlightAudioProcessor& processor;
    StarlightLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 550 };

    // Layer A — Borderless Icon-First Global Toolbar
    StarlightIconButton libraryBtn { icons::Kind::FolderPlus, "Library" };
    QuickLoadSplitButton quickLoadBtn;
    QuickLoadPopover quickLoadPopover;
    juce::Slider bpmSlider;
    juce::ComboBox keySelector;
    juce::TextButton keyModeBtn;
    StarlightIconButton playBtn { icons::Kind::Play, {}, true };
    juce::TextButton relayStatusBtn;
    StarlightIconButton undoBtn { icons::Kind::Undo };
    StarlightIconButton redoBtn { icons::Kind::Redo };
    StarlightIconButton precisionBtn { icons::Kind::Precision, {}, true };
    StarlightIconButton motionBtn { icons::Kind::Motion, {}, true };
    StarlightIconButton themeBtn { icons::Kind::Sun };
    juce::TextButton langBtn;

    // Layer B / Precision Mode / Layer C / Layer D
    OrganismCanvas organismCanvas;
    PrecisionModeComponent precisionMode;
    CollageFlowComponent collageFlow;
    ContextualInspector inspector;

    bool inPrecisionMode = false;
    bool reducedMotion = false;
    int lastActiveLaneCount = -1;

    // Shared paint/layout rects computed in resized() (zero hardcoded magic numbers in paint())
    juce::Rectangle<int> wordmarkBounds;
    juce::Rectangle<int> countBadgeBounds;

#if defined(STARLIGHT_ENABLE_LAYOUT_DEBUG)
    LayoutDebugOverlay debugOverlay;
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StarlightAudioProcessorEditor)
};

} // namespace starlight
