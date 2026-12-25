#pragma once

#include "dsp/MusicalTime.h"
#include "dsp/SeedRng.h"
#include "model/StarlightState.h"
#include <array>

namespace starlight
{

class LfoEngine
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Evaluates both LFOs at a specific musical position & delta time.
    // Real-time safe: bounded, zero allocations.
    void evaluate(const std::array<LfoConfig, kNumLfos>& configs,
                  uint64_t globalSeed,
                  double ppqPosition,
                  double bpm,
                  int timeSigNum,
                  int timeSigDen,
                  double deltaSeconds,
                  bool transportJustStarted) noexcept;

    // Returns bipolar value in [-1, 1] scaled by LFO depth (0 if disabled).
    float getValue(int lfoIndex) const noexcept
    {
        if (lfoIndex < 0 || lfoIndex >= kNumLfos) return 0.0f;
        return currentValues[static_cast<size_t>(lfoIndex)];
    }

    float getPhase(int lfoIndex) const noexcept
    {
        if (lfoIndex < 0 || lfoIndex >= kNumLfos) return 0.0f;
        return currentPhases[static_cast<size_t>(lfoIndex)];
    }

    const std::array<float, kNumLfos>& getValues() const noexcept { return currentValues; }

    // Discrete Relay Rate Modulation with quantization & hysteresis.
    // Evaluated ONLY at musical step boundaries.
    DivisionId resolveDiscreteDivision(DivisionId baseDivision,
                                       float modOffset,
                                       const DiscreteRateModConfig& cfg) noexcept;

    static float evaluateWaveform(LfoWaveform wf,
                                  double phase01,
                                  uint64_t cycleIndex,
                                  uint64_t globalSeed,
                                  int lfoId) noexcept;

private:
    double sr = 44100.0;
    std::array<double, kNumLfos> freePhases { 0.0, 0.0 };
    std::array<uint64_t, kNumLfos> freeCycles { 0, 0 };
    std::array<uint32_t, kNumLfos> lastManualRetrig { 0, 0 };
    std::array<float, kNumLfos> currentValues { 0.0f, 0.0f };
    std::array<float, kNumLfos> currentPhases { 0.0f, 0.0f };
    int lastDiscreteIndex = -1;
};

} // namespace starlight
