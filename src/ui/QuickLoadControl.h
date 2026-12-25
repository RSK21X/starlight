#pragma once

#include "PluginProcessor.h"
#include "ui/DesignTokens.h"
#include "ui/Icons.h"
#include "ui/LayoutDebugOverlay.h"
#include "ui/LayoutUtils.h"
#include "ui/ParameterControls.h"
#include "ui/StarlightLookAndFeel.h"
#include "ui/Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace starlight
{

// Primary accent (#DCE8D7) compact split-button for Load in the top toolbar.
// Left segment: Shuffle icon + "Load" (immediate load using current saved config).
// Right segment: Chevron-down (opens Quick Load / Custom Mix configuration popover).
class QuickLoadSplitButton : public juce::Component,
                             public juce::SettableTooltipClient
{
public:
    explicit QuickLoadSplitButton(StarlightAudioProcessor& proc);

    void refreshState();
    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    std::function<void()> onQuickLoadClicked;
    std::function<void()> onTogglePopover;

private:
    float splitX() const noexcept { return static_cast<float>(getWidth()) - 24.0f; }

    StarlightAudioProcessor& processor;
    QuickLoadStatus status = QuickLoadStatus::Unavailable;
    juce::String lastTooltip;
    bool hoverPrimary = false;
    bool hoverChevron = false;
    bool downPrimary = false;
    float spinPhase = 0.0f;
};

// Redesigned content-driven Load Configuration Popover supporting:
// - Mode A: Quick Load (Sound Category -> Sample Type -> Matching Summary -> Source Count -> Load)
// - Mode B: Custom Mix (Visual Composition Preview -> 4 Category Rows -> Inline Warnings -> Load)
// - Secondary Loading Preferences (Gear toggle: Preserve Frozen Sources & Avoid Recent Samples)
class QuickLoadPopover : public juce::Component
{
public:
    explicit QuickLoadPopover(StarlightAudioProcessor& proc);

    void syncFromProcessor();
    void setUiScale(float scale);
    int getDesiredWidth() const noexcept;
    int getDesiredHeight() const noexcept;

    void setModeForSnapshot(LoadMode mode);
    void setPreferencesOpenForSnapshot(bool open);
    std::vector<LayoutDebugOverlay::ColumnGuide> getCustomMixColumnGuides() const;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;

    std::function<void()> onSettingsChanged;
    std::function<void()> onLayoutNeedsUpdate;
    std::function<void()> onDismissRequested;

private:
    void applySettings(const QuickLoadSettings& next);
    void paintQuickLoad(juce::Graphics& g, float pad, float w);
    void paintCustomMix(juce::Graphics& g, float pad, float w);
    void paintPrimaryLoadButton(juce::Graphics& g, juce::Rectangle<float> r);

    juce::Rectangle<float> modeTabRect() const;
    juce::Rectangle<float> primaryLoadRect() const;
    juce::Rectangle<float> mixRowRect(int rowIdx) const;
    juce::Rectangle<float> mixTypePillRect(int rowIdx) const;
    juce::Rectangle<float> mixMinusRect(int rowIdx) const;
    juce::Rectangle<float> mixPlusRect(int rowIdx) const;

    StarlightAudioProcessor& processor;
    QuickLoadSettings settings;
    FilterCountsSnapshot counts;
    StarlightAudioProcessor::LoadValidationResult validation;

    float uiScale = 1.0f;
    bool prefsOpen = false;
    bool hoverLoadBtn = false;

    CategoryGlyphSelector poolSelector;
    SampleTypeSelector typeSelector;
    SourceCountSelector countSelector;
    StarlightIconButton gearBtn { icons::Kind::Settings, {}, true };
    juce::ToggleButton preserveFrozenToggle { "Preserve Frozen Sources" };
    juce::ToggleButton avoidRecentToggle { "Avoid Recent Samples" };
};

} // namespace starlight
