#pragma once

#include "model/StarlightState.h"
#include "ui/Icons.h"
#include "ui/Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace starlight
{

// Reusable procedural renderer for starlight's Sonic Organism living sound matter.
class SoundMatterRenderer
{
public:
    struct SoundObjectRenderState
    {
        int laneIndex = 0;
        juce::Point<float> center;
        float baseRadius = 42.0f;
        float rmsEnergy = 0.0f;
        float animTime = 0.0f;
        float gravityPercent = 0.0f;
        float weightModDelta = 0.0f;
        bool isRelayingNow = false;
        bool isDimmed = false;
        bool isSelected = false;
        bool isHovered = false;
        bool showGravityPct = false;
        bool reducedMotion = false;
        int activeSliceIndex = -1;
    };

    static juce::Path buildOrganicContour(juce::Point<float> center,
                                          float radius,
                                          float deformAmount,
                                          float phase,
                                          int harmonicSeed) noexcept;

    static void drawSoundObject(juce::Graphics& g,
                                const SourceLaneState& lane,
                                const SoundObjectRenderState& rs);

    static void drawCollisionCore(juce::Graphics& g,
                                  juce::Point<float> center,
                                  float baseRadius,
                                  float outRms,
                                  float collisionPulse,
                                  float animTime,
                                  bool hovered,
                                  bool pressed,
                                  bool settingsSelected,
                                  bool settingsHovered,
                                  bool reducedMotion,
                                  const std::array<SourceLaneState, kMaxLanes>& lanes,
                                  int activeLane);

    static void drawLfoOrb(juce::Graphics& g,
                           juce::Point<float> center,
                           const LfoConfig& cfg,
                           float livePhase,
                           float liveValue,
                           juce::Colour accent,
                           bool selected,
                           bool hovered,
                           int routeCount);

    static void drawModulationConnection(juce::Graphics& g,
                                         juce::Point<float> from,
                                         juce::Point<float> to,
                                         juce::Colour color,
                                         float livePhase,
                                         float amount,
                                         bool selected);

    // Satellite micro-action button geometry around a sound object (Freeze, Mute, Solo, Reroll)
    static std::array<juce::Point<float>, 4> getSatellitePositions(juce::Point<float> objCenter, float objRadius) noexcept;
    static juce::Point<float> getCoreSettingsHandle(juce::Point<float> coreCenter, float coreRadius) noexcept;
};

} // namespace starlight
