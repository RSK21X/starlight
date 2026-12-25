#include "dsp/LfoEngine.h"
#include <algorithm>
#include <cmath>

namespace starlight
{

void LfoEngine::prepare(double sampleRate) noexcept
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
}

void LfoEngine::reset() noexcept
{
    freePhases.fill(0.0);
    freeCycles.fill(0);
    currentValues.fill(0.0f);
    currentPhases.fill(0.0f);
    lastDiscreteIndex = -1;
}

float LfoEngine::evaluateWaveform(LfoWaveform wf,
                                  double phase01,
                                  uint64_t cycleIndex,
                                  uint64_t globalSeed,
                                  int lfoId) noexcept
{
    const double p = phase01 - std::floor(phase01);
    switch (wf)
    {
        case LfoWaveform::Sine:
            return static_cast<float>(std::sin(p * 2.0 * 3.14159265358979323846));
        case LfoWaveform::Triangle:
        {
            const double t = p < 0.25 ? (p * 4.0)
                           : (p < 0.75 ? (2.0 - p * 4.0) : (p * 4.0 - 4.0));
            return static_cast<float>(t);
        }
        case LfoWaveform::SawUp:
            return static_cast<float>(p * 2.0 - 1.0);
        case LfoWaveform::SawDown:
            return static_cast<float>(1.0 - p * 2.0);
        case LfoWaveform::Square:
            return p < 0.5 ? 1.0f : -1.0f;
        case LfoWaveform::SampleAndHold:
        {
            // Deterministic S&H derived from globalSeed, LFO id, and cycle index
            const uint64_t streamSeed = SeedRng::deriveStream(
                globalSeed, SeedRng::kDomainLfoSH,
                (static_cast<uint64_t>(lfoId) << 48) ^ cycleIndex);
            SeedRng rng(streamSeed);
            return rng.nextFloat01() * 2.0f - 1.0f;
        }
        default:
            return 0.0f;
    }
}

void LfoEngine::evaluate(const std::array<LfoConfig, kNumLfos>& configs,
                         uint64_t globalSeed,
                         double ppqPosition,
                         double bpm,
                         int timeSigNum,
                         int timeSigDen,
                         double deltaSeconds,
                         bool transportJustStarted) noexcept
{
    const double safeBpm = std::clamp(bpm, 20.0, 300.0);

    for (int i = 0; i < kNumLfos; ++i)
    {
        const size_t idx = static_cast<size_t>(i);
        const auto& cfg = configs[idx];

        if (cfg.manualRetriggerCounter != lastManualRetrig[idx])
        {
            lastManualRetrig[idx] = cfg.manualRetriggerCounter;
            freePhases[idx] = 0.0;
            freeCycles[idx] = 0;
        }

        if (transportJustStarted && cfg.transportRetrigger)
        {
            freePhases[idx] = 0.0;
            freeCycles[idx] = 0;
        }

        if (!cfg.enabled || cfg.depth <= 0.0001f)
        {
            currentValues[idx] = 0.0f;
            continue;
        }

        double phase01 = 0.0;
        uint64_t cycleIdx = 0;

        if (cfg.phaseMode == LfoPhaseMode::HostSync && cfg.tempoSync)
        {
            const double periodQ = std::max(0.0625, lfoDivisionToQuarterNotes(cfg.syncRate, timeSigNum, timeSigDen));
            const double totalCycles = std::max(0.0, ppqPosition / periodQ) + static_cast<double>(cfg.phaseOffset);
            cycleIdx = static_cast<uint64_t>(std::floor(totalCycles));
            phase01 = totalCycles - std::floor(totalCycles);
        }
        else
        {
            double hz = static_cast<double>(std::clamp(cfg.freeRateHz, 0.01f, 20.0f));
            if (cfg.tempoSync)
            {
                const double periodQ = std::max(0.0625, lfoDivisionToQuarterNotes(cfg.syncRate, timeSigNum, timeSigDen));
                const double periodSec = periodQ * (60.0 / safeBpm);
                hz = 1.0 / std::max(0.01, periodSec);
            }
            freePhases[idx] += hz * std::max(0.0, deltaSeconds);
            if (freePhases[idx] >= 1.0)
            {
                const uint64_t wraps = static_cast<uint64_t>(std::floor(freePhases[idx]));
                freeCycles[idx] += wraps;
                freePhases[idx] -= static_cast<double>(wraps);
            }
            const double shifted = freePhases[idx] + static_cast<double>(cfg.phaseOffset);
            cycleIdx = freeCycles[idx] + static_cast<uint64_t>(std::floor(shifted));
            phase01 = shifted - std::floor(shifted);
        }

        currentPhases[idx] = static_cast<float>(phase01);
        const float raw = evaluateWaveform(cfg.waveform, phase01, cycleIdx, globalSeed, i);
        const float shaped = cfg.bipolar ? raw : (raw * 0.5f + 0.5f);
        currentValues[idx] = std::clamp(shaped * cfg.depth, -1.0f, 1.0f);
    }
}

DivisionId LfoEngine::resolveDiscreteDivision(DivisionId baseDivision,
                                              float modOffset,
                                              const DiscreteRateModConfig& cfg) noexcept
{
    if (std::abs(modOffset) < 1e-4f || cfg.allowedMask == 0u)
    {
        lastDiscreteIndex = -1;
        return baseDivision;
    }

    // Build fixed-size sorted array of allowed divisions (zero heap allocation)
    std::array<DivisionId, kNumDivisions> allowed {};
    int count = 0;
    int basePos = 0;
    int bestDist = 999;

    for (int d = 0; d < kNumDivisions; ++d)
    {
        if ((cfg.allowedMask & (1u << d)) != 0u)
        {
            allowed[static_cast<size_t>(count)] = static_cast<DivisionId>(d);
            const int dist = std::abs(d - static_cast<int>(baseDivision));
            if (dist < bestDist)
            {
                bestDist = dist;
                basePos = count;
            }
            ++count;
        }
    }

    if (count <= 1)
        return count == 1 ? allowed[0] : baseDivision;

    const float baseNorm = static_cast<float>(basePos) / static_cast<float>(count - 1);
    const float targetNorm = std::clamp(baseNorm + modOffset * 0.5f, 0.0f, 1.0f);
    const float scaled = targetNorm * static_cast<float>(count - 1);

    int chosen = static_cast<int>(std::round(scaled));
    chosen = std::clamp(chosen, 0, count - 1);

    // Apply hysteresis around adjacent bin boundary to prevent chattering
    if (lastDiscreteIndex >= 0 && lastDiscreteIndex < count && chosen != lastDiscreteIndex)
    {
        const float boundary = 0.5f * (static_cast<float>(lastDiscreteIndex) + static_cast<float>(chosen));
        const float hyst = std::clamp(cfg.hysteresis, 0.0f, 0.25f);
        if (std::abs(scaled - boundary) < hyst)
            chosen = lastDiscreteIndex;
    }

    lastDiscreteIndex = chosen;
    return allowed[static_cast<size_t>(chosen)];
}

} // namespace starlight
