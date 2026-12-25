#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace starlight
{

static constexpr int kNumLfos = 2;
static constexpr int kMaxRoutesPerLfo = 8;
static constexpr int kMaxTotalModRoutes = kNumLfos * kMaxRoutesPerLfo;
static constexpr int kMaxLanes = 8;

enum class ModDestId : int
{
    None = 0,

    // Primary Creative Destinations
    RelayRate,
    SourceWeight,
    SlicePosition,
    GateLength,
    TriggerProbability,

    // Secondary Audio Destinations
    FilterCutoff,
    LaneGain,
    LanePan,
    PitchChromatic, // Opt-in, strictly blocked for Drum category

    Count
};

inline constexpr std::string_view modDestLabel(ModDestId dest) noexcept
{
    switch (dest)
    {
        case ModDestId::RelayRate:          return "Relay Rate";
        case ModDestId::SourceWeight:       return "Source Weight";
        case ModDestId::SlicePosition:      return "Slice Position";
        case ModDestId::GateLength:         return "Gate Length";
        case ModDestId::TriggerProbability: return "Trigger Prob";
        case ModDestId::FilterCutoff:       return "Filter Cutoff";
        case ModDestId::LaneGain:           return "Lane Gain";
        case ModDestId::LanePan:            return "Lane Pan";
        case ModDestId::PitchChromatic:     return "Pitch (Chromatic)";
        default:                            return "None";
    }
}

inline constexpr std::string_view modDestParamId(ModDestId dest) noexcept
{
    switch (dest)
    {
        case ModDestId::RelayRate:          return "relay_rate";
        case ModDestId::SourceWeight:       return "source_weight";
        case ModDestId::SlicePosition:      return "slice_position";
        case ModDestId::GateLength:         return "gate_length";
        case ModDestId::TriggerProbability: return "trigger_prob";
        case ModDestId::FilterCutoff:       return "filter_cutoff";
        case ModDestId::LaneGain:           return "lane_gain";
        case ModDestId::LanePan:            return "lane_pan";
        case ModDestId::PitchChromatic:     return "pitch_chromatic";
        default:                            return "none";
    }
}

inline constexpr bool modDestSupportsLaneTarget(ModDestId dest) noexcept
{
    switch (dest)
    {
        case ModDestId::SourceWeight:
        case ModDestId::SlicePosition:
        case ModDestId::TriggerProbability:
        case ModDestId::FilterCutoff:
        case ModDestId::LaneGain:
        case ModDestId::LanePan:
        case ModDestId::PitchChromatic:
            return true;
        default:
            return false;
    }
}

struct ModRoute
{
    int modulatorId = 0;            // 0 = LFO 1, 1 = LFO 2
    ModDestId destination = ModDestId::None;
    int laneIndex = -1;             // -1 = global, 0..7 = specific lane
    float amount = 0.0f;            // -1.0 .. +1.0
    bool bipolar = true;
    bool enabled = false;
};

struct ModulationMatrix
{
    std::array<ModRoute, kMaxTotalModRoutes> routes {};

    // Evaluates total modulation offset for a given destination & optional lane.
    // Real-time safe: bounded loop, zero allocations.
    float computeModulation(ModDestId dest, int laneIndex, const std::array<float, kNumLfos>& lfoBipolarValues) const noexcept
    {
        float sum = 0.0f;
        for (const auto& r : routes)
        {
            if (!r.enabled || r.destination != dest)
                continue;
            if (r.modulatorId < 0 || r.modulatorId >= kNumLfos)
                continue;
            if (r.laneIndex != -1 && r.laneIndex != laneIndex)
                continue;

            const float raw = lfoBipolarValues[static_cast<size_t>(r.modulatorId)];
            const float val = r.bipolar ? raw : (raw * 0.5f + 0.5f);
            sum += val * r.amount;
        }
        return sum;
    }

    int countActiveRoutesForLfo(int lfoId) const noexcept
    {
        int count = 0;
        for (const auto& r : routes)
            if (r.enabled && r.modulatorId == lfoId && r.destination != ModDestId::None)
                ++count;
        return count;
    }

    int addOrUpdateRoute(int lfoId, ModDestId dest, int laneIndex, float amount, bool bipolar = true) noexcept
    {
        if (lfoId < 0 || lfoId >= kNumLfos || dest == ModDestId::None)
            return -1;
        // Check existing matching route first
        for (int i = 0; i < kMaxTotalModRoutes; ++i)
        {
            auto& r = routes[static_cast<size_t>(i)];
            if (r.enabled && r.modulatorId == lfoId && r.destination == dest && r.laneIndex == laneIndex)
            {
                r.amount = amount;
                r.bipolar = bipolar;
                return i;
            }
        }
        if (countActiveRoutesForLfo(lfoId) >= kMaxRoutesPerLfo)
            return -1;
        for (int i = 0; i < kMaxTotalModRoutes; ++i)
        {
            auto& r = routes[static_cast<size_t>(i)];
            if (!r.enabled || r.destination == ModDestId::None)
            {
                r.modulatorId = lfoId;
                r.destination = dest;
                r.laneIndex = laneIndex;
                r.amount = amount;
                r.bipolar = bipolar;
                r.enabled = true;
                return i;
            }
        }
        return -1;
    }

    void removeRoute(int index) noexcept
    {
        if (index >= 0 && index < kMaxTotalModRoutes)
            routes[static_cast<size_t>(index)] = ModRoute{};
    }
};

} // namespace starlight
