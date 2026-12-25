#pragma once

#include "dsp/LfoEngine.h"
#include "dsp/MusicalTime.h"
#include "dsp/SeedRng.h"
#include "dsp/VoicePlayer.h"
#include "model/StarlightState.h"
#include <vector>

namespace starlight
{

// Exclusive Arbiter State Machine (Master Spec Section 12 & V1 Scope Section 8).
// Sample-accurate musical step scheduling, zero allocations in processBlock.
class RelayArbiter
{
public:
    struct TransportInfo
    {
        bool isPlaying = false;
        double bpm = 120.0;
        double ppqPosition = 0.0;
        int timeSigNum = 4;
        int timeSigDen = 4;
    };

    struct SimulatedEvent
    {
        int64_t stepCounter = 0;
        double startPpq = 0.0;
        double durationPpq = 0.5;
        int laneIndex = -1;
        int sliceIndex = 0;
        DivisionId division = DivisionId::Eighth;
        float gateLength = 0.85f;
    };

    // Per-block diagnostics for automated verification tests
    struct BlockAudit
    {
        int maxSimultaneousLanes = 0;
        int overlapSamples = 0;
        int stepsTriggered = 0;
        int lastSelectedLane = -1;
    };

    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    void processBlock(juce::AudioBuffer<float>& outputBuffer,
                      const AudioEngineSnapshot& snapshot,
                      const TransportInfo& transport,
                      VisualTelemetry* telemetry,
                      BlockAudit* outAudit = nullptr) noexcept;

    // Offline deterministic sequence simulation for MIDI export and tests.
    std::vector<SimulatedEvent> simulateSequenceEvents(const AudioEngineSnapshot& snapshot,
                                                       double bpm,
                                                       double totalQuarterNotes,
                                                       int timeSigNum = 4,
                                                       int timeSigDen = 4);

private:
    void handleStepBoundary(int64_t stepCounter,
                            double stepPpq,
                            double stepDurationQ,
                            int stepDurationSamples,
                            const AudioEngineSnapshot& snapshot,
                            const TransportInfo& transport,
                            VisualTelemetry* telemetry,
                            DivisionId& outNextDivision) noexcept;

    int selectLane(int64_t stepCounter,
                   const AudioEngineSnapshot& snapshot,
                   const std::array<int, kMaxLanes>& eligibleLanes,
                   int eligibleCount,
                   const std::array<double, kMaxLanes>& effectiveWeights) noexcept;

    double sr = 44100.0;
    LfoEngine lfoEngine;
    VoicePlayer voicePlayer;

    bool wasPlaying = false;
    double lastPpq = -1.0;
    double nextStepPpq = 0.0;
    int64_t currentStepCounter = 0;
    DivisionId activeStepDivision = DivisionId::Eighth;
    int roundRobinCursor = 0;
    int previousLane = -1;
    uint64_t lastObservedSeed = 0;
    uint64_t lastObservedCollisionCount = 0;
};

} // namespace starlight
