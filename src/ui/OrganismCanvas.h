#pragma once

#include "PluginProcessor.h"
#include "ui/ContextualInspector.h"
#include "ui/SoundMatterRenderer.h"
#include "ui/Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace starlight
{

// Layer B — Sonic Organism Canvas.
// Separates logical canvas coordinates (Gravity weights) from rendered screen coordinates
// so opening an inspector or resizing never alters source weights or covers objects.
class OrganismCanvas : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       public juce::SettableTooltipClient
{
public:
    explicit OrganismCanvas(StarlightAudioProcessor& proc);

    void updateSnapshot(const StarlightAudioProcessor::UiStateCopy& stateCopy, float dtSec, bool reducedMotion);
    void setSelectedTarget(InspectorTarget t);
    void setInspectorRightInset(float rightInsetPx);

    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { isFileDragOver = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { isFileDragOver = false; repaint(); }
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    std::function<void(InspectorTarget)> onTargetSelected;
    std::function<void()> onImportRequested;

private:
    struct CollisionParticle
    {
        float x = 0.0f, y = 0.0f;
        float ctrlX = 0.0f, ctrlY = 0.0f;
        float startX = 0.0f, startY = 0.0f;
        float targetX = 0.0f, targetY = 0.0f;
        float progress = 0.0f;
        juce::Colour color;
    };

    juce::Rectangle<float> getActiveFieldRect() const;
    juce::Point<float> getNucleusCenter() const;
    float getFieldRadiusX() const;
    float getFieldRadiusY() const;
    float getCoreBaseRadius() const;
    juce::Point<float> laneNormToScreen(float nx, float ny) const;
    void screenToLaneNorm(juce::Point<float> pt, float& outX, float& outY) const;
    juce::Point<float> getLfoCenter(int lfoIndex) const;

    void spawnCollisionParticles();

    StarlightAudioProcessor& processor;
    StarlightAudioProcessor::UiStateCopy state;
    InspectorTarget selected;

    float animTime = 0.0f;
    float collisionPulse = 0.0f;
    uint64_t lastCollisionCount = 0;
    float inspectorRightInset = 0.0f;
    bool reducedMotionMode = false;
    bool isFileDragOver = false;

    int hoveredLane = -1;
    int hoveredLfo = -1;
    bool coreHovered = false;
    bool corePressed = false;
    bool coreSettingsHovered = false;
    juce::Point<float> laneDragStartPos {};
    bool didDragLane = false;

    int draggingLane = -1;
    int draggingLfoHandle = -1;
    juce::Point<float> dragCursor;

    std::array<float, kMaxLanes> smoothedLaneRms {};
    float smoothedOutRms = 0.0f;
    std::vector<CollisionParticle> particles;
};

} // namespace starlight
