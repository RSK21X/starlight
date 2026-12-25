#pragma once

#include "dsp/ModulationMatrix.h"
#include "dsp/MusicalTime.h"
#include "dsp/SeedRng.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <optional>
#include <vector>

namespace starlight
{

static constexpr int kSchemaVersion = 2;
static constexpr int kClassifierVersion = 3; // bumped for filename-first Key/Mode parser
static constexpr float kStrictConfidenceThreshold = 0.50f;
static constexpr int kSequenceLength = 16;
static constexpr int kNumVariations = 4;

enum class PoolCategory : int
{
    Melodic = 0,
    Drum = 1,
    Texture = 2
};

// Two-Dimensional Sample Classification (Refactoring Spec Section 3)
enum class SampleType : int
{
    Unknown = 0,
    Loop = 1,
    OneShot = 2,
    Phrase = 3
};

enum class SoundCategory : int
{
    Unknown = 0,
    Melodic = 1,
    Drums = 2,
    Texture = 3,
    FX = 4
};

enum class AnalysisStatus : int
{
    Pending = 0,
    Analyzing = 1,
    Ready = 2,
    Error = 3
};

inline constexpr PoolCategory soundCategoryToPool(SoundCategory c) noexcept
{
    switch (c)
    {
        case SoundCategory::Drums:   return PoolCategory::Drum;
        case SoundCategory::Texture: return PoolCategory::Texture;
        case SoundCategory::FX:      return PoolCategory::Texture;
        case SoundCategory::Melodic: return PoolCategory::Melodic;
        case SoundCategory::Unknown:
        default:                     return PoolCategory::Texture;
    }
}

inline constexpr std::string_view sampleTypeLabel(SampleType t) noexcept
{
    switch (t)
    {
        case SampleType::Loop:    return "Loop";
        case SampleType::OneShot: return "One Shot";
        case SampleType::Phrase:  return "Phrase";
        case SampleType::Unknown:
        default:                  return "Unknown";
    }
}

inline constexpr std::string_view soundCategoryLabel(SoundCategory c) noexcept
{
    switch (c)
    {
        case SoundCategory::Melodic: return "Melodic";
        case SoundCategory::Drums:   return "Drums";
        case SoundCategory::Texture: return "Texture";
        case SoundCategory::FX:      return "FX";
        case SoundCategory::Unknown:
        default:                     return "Unknown";
    }
}

enum class RoutingMode : int
{
    RoundRobin = 0,
    SeededRandom = 1,
    PoolWeighted = 2
};

enum class TransitionPolicy : int
{
    Choke = 0,
    MicroXFade = 1
};

enum class SliceMode : int
{
    Grid = 0,
    Transient = 1,
    Phrase = 2,
    Texture = 3
};

enum class LfoWaveform : int
{
    Sine = 0,
    Triangle,
    SawUp,
    SawDown,
    Square,
    SampleAndHold,
    Count
};

enum class LfoPhaseMode : int
{
    HostSync = 0,
    FreeRunning = 1
};

enum class CacheStatus : int
{
    Empty = 0,
    Analyzing,
    Caching,
    Ready,
    Missing,
    Error
};

enum class QuickLoadTypeFilter : int
{
    Loops = 0,
    Phrases = 1,
    OneShots = 2,
    Any = 3
};

enum class QuickLoadPool : int
{
    All = 0,
    Melodic = 1,
    Drums = 2,
    Texture = 3,
    FX = 4
};

enum class QuickLoadStatus : int
{
    Unavailable = 0,
    Ready,
    Preparing,
    Queued,
    Completed,
    Error
};

enum class LoadMode : int
{
    QuickLoad = 0,
    CustomMix = 1
};

struct CategoryMixConfig
{
    SoundCategory category = SoundCategory::Melodic;
    QuickLoadTypeFilter sampleType = QuickLoadTypeFilter::Loops;
    int quantity = 0; // 0..8

    bool operator==(const CategoryMixConfig& o) const noexcept
    {
        return category == o.category && sampleType == o.sampleType && quantity == o.quantity;
    }
    bool operator!=(const CategoryMixConfig& o) const noexcept { return !(*this == o); }
};

struct CustomMixConfig
{
    // Recommended default composition (Spec Section 12):
    // 3 Melodic Loops, 2 Drum Loops, 2 Texture Loops, 1 FX One Shot
    std::array<CategoryMixConfig, 4> categories {{
        { SoundCategory::Melodic, QuickLoadTypeFilter::Loops,    3 },
        { SoundCategory::Drums,   QuickLoadTypeFilter::Loops,    2 },
        { SoundCategory::Texture, QuickLoadTypeFilter::Loops,    2 },
        { SoundCategory::FX,      QuickLoadTypeFilter::OneShots, 1 }
    }};

    int totalQuantity() const noexcept
    {
        int sum = 0;
        for (const auto& c : categories)
            sum += std::clamp(c.quantity, 0, kMaxLanes);
        return sum;
    }

    bool operator==(const CustomMixConfig& o) const noexcept { return categories == o.categories; }
    bool operator!=(const CustomMixConfig& o) const noexcept { return !(*this == o); }
};

inline constexpr QuickLoadPool soundCategoryToQuickLoadPool(SoundCategory c) noexcept
{
    switch (c)
    {
        case SoundCategory::Melodic: return QuickLoadPool::Melodic;
        case SoundCategory::Drums:   return QuickLoadPool::Drums;
        case SoundCategory::Texture: return QuickLoadPool::Texture;
        case SoundCategory::FX:      return QuickLoadPool::FX;
        case SoundCategory::Unknown:
        default:                     return QuickLoadPool::All;
    }
}

// Single authoritative sample-loading configuration shared by Load split button,
// Quick Load / Custom Mix popover, Loading Preferences, and Library panel.
struct QuickLoadSettings
{
    LoadMode mode = LoadMode::QuickLoad;

    // Mode A — Quick Load
    int sourceCount = 4; // 1..8
    QuickLoadTypeFilter typeFilter = QuickLoadTypeFilter::Loops;
    QuickLoadPool pool = QuickLoadPool::All;

    // Mode B — Custom Mix (independently persisted when switching modes)
    CustomMixConfig customMix;

    // Secondary Loading Preferences
    bool preserveFrozen = true;
    bool avoidRecent = true;

    int requestedTotalCount() const noexcept
    {
        return (mode == LoadMode::CustomMix)
            ? std::clamp(customMix.totalQuantity(), 0, kMaxLanes)
            : std::clamp(sourceCount, 1, kMaxLanes);
    }

    bool operator==(const QuickLoadSettings& o) const noexcept
    {
        return mode == o.mode
            && sourceCount == o.sourceCount
            && typeFilter == o.typeFilter
            && pool == o.pool
            && customMix == o.customMix
            && preserveFrozen == o.preserveFrozen
            && avoidRecent == o.avoidRecent;
    }
    bool operator!=(const QuickLoadSettings& o) const noexcept { return !(*this == o); }
};

inline constexpr std::string_view poolCategoryLabel(PoolCategory c) noexcept
{
    switch (c)
    {
        case PoolCategory::Melodic: return "Melodic";
        case PoolCategory::Drum:    return "Drum";
        case PoolCategory::Texture: return "Texture";
        default:                    return "Melodic";
    }
}

inline constexpr std::string_view routingModeLabel(RoutingMode m) noexcept
{
    switch (m)
    {
        case RoutingMode::RoundRobin:   return "Round-Robin";
        case RoutingMode::SeededRandom: return "Seeded Random";
        case RoutingMode::PoolWeighted: return "Pool-Weighted";
        default:                        return "Pool-Weighted";
    }
}

inline constexpr std::array<std::string_view, 12> kMusicalKeyNames {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

inline constexpr std::string_view musicalKeyName(int keyIndex) noexcept
{
    if (keyIndex < 0 || keyIndex >= 12)
        return "Unknown";
    return kMusicalKeyNames[static_cast<size_t>(keyIndex)];
}

enum class KeyMode : int
{
    Major = 0,
    Minor = 1
};

inline juce::String formatKeyWithMode(int keyIndex, KeyMode mode)
{
    if (keyIndex < 0 || keyIndex >= 12)
        return "Unknown";
    return juce::String(musicalKeyName(keyIndex).data()) + (mode == KeyMode::Minor ? " Min" : " Maj");
}

// Computes shortest chromatic semitone shift aligning relative Major/Minor scales:
// e.g. C Maj and A Min share the same pitch collection (0 st);
// A Min -> D Maj shifts +2 st (-> B Min, relative minor of D Maj).
inline int computeRelativeKeyTranspose(int srcKey, KeyMode srcMode, int targetKey, KeyMode targetMode) noexcept
{
    if (srcKey < 0 || srcKey >= 12 || targetKey < 0 || targetKey >= 12)
        return 0;
    const int srcRelMaj = (srcMode == KeyMode::Minor) ? ((srcKey + 3) % 12) : srcKey;
    const int dstRelMaj = (targetMode == KeyMode::Minor) ? ((targetKey + 3) % 12) : targetKey;
    int diff = dstRelMaj - srcRelMaj;
    while (diff > 6) diff -= 12;
    while (diff < -6) diff += 12;
    return diff;
}

// Deterministic Gravity distance-to-weight mapping.
// Distance from collision center (0,0) in normalized canvas coordinates [-1, 1].
// Closer to center => higher selection probability in Pool-Weighted Relay mode.
// Does NOT affect Round-Robin, Seeded Random, Gain, or Pan.
inline float gravityDistanceToWeight(float canvasX, float canvasY) noexcept
{
    const float dist = std::sqrt(canvasX * canvasX + canvasY * canvasY);
    const float clampedDist = std::clamp(dist, 0.12f, 1.0f);
    const float proximity = 1.0f - (clampedDist - 0.12f) / 0.88f; // 1 near center, 0 at rim
    const float shaped = std::pow(std::clamp(proximity, 0.0f, 1.0f), 1.55f);
    return std::clamp(0.05f + shaped * 0.95f, 0.05f, 1.0f);
}

struct SliceMeta
{
    int sliceId = 0;
    int64_t startFrame = 0;
    int64_t endFrame = 0;
    double musicalBeats = 0.5;
    float peakEnergy = 0.5f;
    bool locked = false;
    bool cacheReady = false;
    std::array<float, 32> miniWaveform {};
};

struct SampleRecord
{
    juce::String sampleId;
    juce::String filePath;
    juce::String fileName;
    juce::String displayName;
    juce::String fingerprint;
    int64_t fileSize = 0;
    int64_t lastModifiedMs = 0;
    uint32_t revision = 1;
    double sampleRate = 44100.0;
    int numChannels = 2;
    int64_t numFrames = 0;
    double durationSeconds = 0.0;
    double detectedBpm = 0.0;       // 0 = unknown
    double bpmConfidence = 0.0;     // 0..1
    double overrideBpm = 0.0;       // >0 overrides detected
    int detectedKey = -1;           // -1 = unknown, 0..11 = C..B
    KeyMode detectedKeyMode = KeyMode::Major;
    double keyConfidence = 0.0;
    int overrideKey = -1;           // >=0 overrides detected
    int overrideKeyMode = -1;       // -1 = auto, 0 = Major, 1 = Minor
    bool isOneShot = false;         // convenience mirror of effectiveSampleType() == OneShot
    bool isTonal = false;           // true when pitched/harmonic content is detected

    // Two-dimensional classification + heuristic confidence + overrides
    SampleType sampleType = SampleType::Unknown;
    float sampleTypeConfidence = 0.0f;
    SoundCategory soundCategory = SoundCategory::Unknown;
    float categoryConfidence = 0.0f;
    juce::String classificationEvidence;
    int manualTypeOverride = -1;     // -1 = auto, 0..3 = SampleType
    int manualCategoryOverride = -1; // -1 = auto, 0..4 = SoundCategory
    int classifierVersion = 0;
    AnalysisStatus analysisStatus = AnalysisStatus::Pending;

    PoolCategory autoCategory = PoolCategory::Melodic;
    int overrideCategory = -1;      // -1 = use auto, 0..2 = manual PoolCategory override
    std::array<float, 128> waveformPreview {};
    std::vector<SliceMeta> slices;

    SampleType effectiveSampleType() const noexcept
    {
        if (manualTypeOverride >= 0 && manualTypeOverride <= 3)
            return static_cast<SampleType>(manualTypeOverride);
        return sampleType;
    }

    SoundCategory effectiveSoundCategory() const noexcept
    {
        if (manualCategoryOverride >= 0 && manualCategoryOverride <= 4)
            return static_cast<SoundCategory>(manualCategoryOverride);
        return soundCategory;
    }

    bool isTypeOverridden() const noexcept { return manualTypeOverride >= 0 && manualTypeOverride <= 3; }
    bool isCategoryOverridden() const noexcept { return manualCategoryOverride >= 0 && manualCategoryOverride <= 4; }

    PoolCategory effectiveCategory() const noexcept
    {
        if (overrideCategory >= 0 && overrideCategory <= 2)
            return static_cast<PoolCategory>(overrideCategory);
        return soundCategoryToPool(effectiveSoundCategory());
    }

    double effectiveBpm() const noexcept
    {
        return overrideBpm > 20.0 ? overrideBpm : detectedBpm;
    }

    int effectiveKey() const noexcept
    {
        return (overrideKey >= 0 && overrideKey < 12) ? overrideKey : detectedKey;
    }

    KeyMode effectiveKeyMode() const noexcept
    {
        if (overrideKeyMode == 0) return KeyMode::Major;
        if (overrideKeyMode == 1) return KeyMode::Minor;
        return detectedKeyMode;
    }

    bool shouldFollowTargetKey(PoolCategory activeCategory) const noexcept
    {
        const auto sc = effectiveSoundCategory();
        if (activeCategory == PoolCategory::Drum || sc == SoundCategory::Drums || sc == SoundCategory::FX)
            return false;
        if (activeCategory == PoolCategory::Melodic || sc == SoundCategory::Melodic)
            return true;
        // Texture follows Target Key ONLY when it has a detected or user-overridden musical key
        return isTonal || effectiveKey() >= 0;
    }

    // Strict two-dimensional eligibility predicate for any (Category, SampleType) pair
    bool matchesCategoryAndType(QuickLoadPool reqPool,
                                QuickLoadTypeFilter reqTypeFilter,
                                float minConfidence = kStrictConfidenceThreshold) const noexcept
    {
        if (analysisStatus != AnalysisStatus::Ready)
            return false;

        const auto effType = effectiveSampleType();
        const auto effCat = effectiveSoundCategory();
        const float effTypeConf = isTypeOverridden() ? 1.0f : sampleTypeConfidence;
        const float effCatConf = isCategoryOverridden() ? 1.0f : categoryConfidence;

        // 1. Sample Type dimension
        if (reqTypeFilter != QuickLoadTypeFilter::Any)
        {
            const SampleType reqType = (reqTypeFilter == QuickLoadTypeFilter::Loops)    ? SampleType::Loop
                                     : (reqTypeFilter == QuickLoadTypeFilter::Phrases)  ? SampleType::Phrase
                                                                                        : SampleType::OneShot;
            if (effType != reqType || effTypeConf < minConfidence)
                return false;
        }

        // 2. Sound Category dimension
        if (reqPool != QuickLoadPool::All)
        {
            const SoundCategory reqCat = (reqPool == QuickLoadPool::Melodic) ? SoundCategory::Melodic
                                       : (reqPool == QuickLoadPool::Drums)   ? SoundCategory::Drums
                                       : (reqPool == QuickLoadPool::Texture) ? SoundCategory::Texture
                                                                             : SoundCategory::FX;
            if (effCat != reqCat || effCatConf < minConfidence)
                return false;
        }

        return true;
    }

    // Strict two-dimensional Quick Load eligibility predicate (Spec Section 6)
    bool matchesStrictFilter(const QuickLoadSettings& s, float minConfidence = kStrictConfidenceThreshold) const noexcept
    {
        return matchesCategoryAndType(s.pool, s.typeFilter, minConfidence);
    }
};

// Immutable prepared audio buffer for real-time safe playback.
// Destroyed ONLY on a background/UI thread via deferred reclamation queue.
struct PreparedAudioBuffer
{
    juce::AudioBuffer<float> audio;
    double sampleRate = 44100.0;
    double targetBpm = 120.0;
    int pitchSemitones = 0;
    uint32_t sourceRevision = 0;
    std::vector<SliceMeta> slices;
};

struct SourceLaneState
{
    int laneIndex = 0;
    bool occupied = false;
    bool enabled = true;
    bool mute = false;
    bool solo = false;
    bool locked = false;
    juce::String sampleId;
    juce::String displayName;
    juce::String filePath;
    PoolCategory category = PoolCategory::Melodic;
    SampleType sampleType = SampleType::Unknown;
    SoundCategory soundCategory = SoundCategory::Unknown;
    float sampleTypeConfidence = 0.0f;
    float categoryConfidence = 0.0f;
    juce::String classificationEvidence;
    int manualTypeOverride = -1;
    int manualCategoryOverride = -1;
    double detectedBpm = 0.0;
    SliceMode sliceMode = SliceMode::Grid;
    CacheStatus cacheStatus = CacheStatus::Empty;
    int detectedKey = -1;            // -1 = Unknown, 0..11 = C..B
    KeyMode detectedKeyMode = KeyMode::Major;
    int overrideKey = -1;            // -1 = Auto, 0..11 = manual override
    int overrideKeyMode = -1;        // -1 = Auto, 0 = Major, 1 = Minor
    int octaveShift = 0;             // -1, 0, +1 octave (-12, 0, +12 st) for Melodic/tonal Texture
    bool isTonal = false;
    int appliedTransposeSemitones = 0;

    float gainDb = 0.0f;            // -24 .. +6 dB
    float pan = 0.0f;               // -1 .. +1
    float filterCutoffHz = 18000.0f;// 80 .. 20000 Hz
    float filterResonance = 0.707f; // 0.5 .. 4.0
    float textureMod = 0.0f;        // 0 .. 1 (stereo/filter motion for Texture pool)
    float sliceStartNorm = 0.0f;    // 0 .. 1
    float sliceLengthBeats = 1.0f;  // 0.125 .. 8.0
    float triggerProbability = 1.0f;// 0 .. 1

    // Normalized position on Sonic Organism canvas in [-1, 1]
    float canvasX = 0.5f;
    float canvasY = 0.0f;
    float gravityWeight = 0.5f;

    uint64_t laneSeedOffset = 0;
    std::array<float, 96> waveformPreview {};
    std::vector<SliceMeta> slices;
};

struct LfoConfig
{
    int id = 0;
    bool enabled = true;
    LfoWaveform waveform = LfoWaveform::Sine;
    bool tempoSync = true;
    LfoDivisionId syncRate = LfoDivisionId::Bar1;
    float freeRateHz = 0.5f;        // 0.01 .. 20.0 Hz (log)
    float depth = 0.5f;             // 0 .. 1
    float phaseOffset = 0.0f;       // 0 .. 1
    LfoPhaseMode phaseMode = LfoPhaseMode::HostSync;
    bool bipolar = true;
    bool transportRetrigger = true;
    uint32_t manualRetriggerCounter = 0;
};

struct DiscreteRateModConfig
{
    // Bitmask of allowed DivisionId values for LFO -> Relay Rate modulation
    uint32_t allowedMask = (1u << static_cast<int>(DivisionId::Quarter))
                         | (1u << static_cast<int>(DivisionId::Eighth))
                         | (1u << static_cast<int>(DivisionId::Sixteenth))
                         | (1u << static_cast<int>(DivisionId::ThirtySecond));
    float hysteresis = 0.08f; // 0 .. 0.25 prevents chattering at boundaries
};

struct SequenceStep
{
    int stepIndex = 0;
    int laneIndex = -1;      // -1 = empty/silent
    int sliceIndex = 0;
    bool locked = false;
    float gateLength = 0.85f;
    float sliceStartNorm = 0.0f;
    DivisionId division = DivisionId::Eighth;
};

struct RelayConfig
{
    bool relayEnabled = true;
    RoutingMode routingMode = RoutingMode::PoolWeighted;
    DivisionId relayRate = DivisionId::Eighth;
    bool antiRepeat = false;
    TransitionPolicy transitionPolicy = TransitionPolicy::MicroXFade;
    float crossfadeMs = 6.0f;        // 3 .. 10 ms
    float gateLength = 0.85f;        // 0.01 .. 1.0 (1% .. 100%)
    float swing = 0.0f;              // 0.0 .. 1.0
    float density = 1.0f;            // 0.10 .. 1.0 (10% .. 100%, global rest/density)
    float chaos = 0.35f;             // 0.0 .. 1.0 (slice jump & trigger variation intensity)
    bool allowChromaticPitchMod = false; // Opt-in safety flag
    DiscreteRateModConfig discreteRateMod;
};

struct VariationSlot
{
    char label = 'A';
    juce::String name;
    bool populated = false;
    uint64_t globalSeed = 104729ULL;
    RelayConfig relay;
    std::array<SequenceStep, kSequenceLength> steps {};
    std::array<bool, kMaxLanes> laneLocks {};
    std::array<float, kMaxLanes> laneCanvasX {};
    std::array<float, kMaxLanes> laneCanvasY {};
    bool hasSavedPositions = false;
};

inline bool shouldPlayStepForDensity(uint64_t globalSeed, int stepInBar, float density01) noexcept
{
    const float d = std::clamp(density01, 0.0f, 1.0f);
    if (d >= 0.999f)
        return true;
    const int s = ((stepInBar % kSequenceLength) + kSequenceLength) % kSequenceLength;
    if (s == 0 && d >= 0.15f)
        return true;
    const float beatBias = ((s % 4) == 0) ? 0.12f : (((s % 2) == 0) ? 0.03f : -0.05f);
    const float effThreshold = std::clamp(d + beatBias, 0.05f, 0.98f);
    SeedRng rng(SeedRng::deriveStream(globalSeed, SeedRng::kDomainTriggerPrb,
                                      static_cast<uint64_t>(s) + 1000ULL));
    return rng.nextFloat01() <= effThreshold;
}

// Immutable playback snapshot consumed lock-free by the audio thread.
struct AudioEngineSnapshot
{
    uint64_t version = 1;
    uint64_t globalSeed = 104729ULL;
    uint64_t collisionCount = 0;
    bool seedLocked = false;
    int targetKey = 0; // 0 = C
    double previewBpm = 120.0;
    bool previewPlaying = false;

    RelayConfig relay;
    std::array<LfoConfig, kNumLfos> lfos;
    ModulationMatrix modMatrix;

    struct LaneAudioData
    {
        bool occupied = false;
        bool enabled = true;
        bool mute = false;
        bool solo = false;
        bool locked = false;
        PoolCategory category = PoolCategory::Melodic;
        float gainLinear = 1.0f;
        float pan = 0.0f;
        float filterCutoffHz = 18000.0f;
        float filterResonance = 0.707f;
        float textureMod = 0.0f;
        float gravityWeight = 0.5f;
        float sliceStartNorm = 0.0f;
        float sliceLengthBeats = 1.0f;
        float triggerProbability = 1.0f;
        uint64_t laneSeedOffset = 0;
        std::shared_ptr<const PreparedAudioBuffer> buffer;
    };

    std::array<LaneAudioData, kMaxLanes> lanes {};
    std::array<SequenceStep, kSequenceLength> lockedSteps {};
};

// Lock-free telemetry published from Audio Thread -> UI Thread.
struct CollageEventTelemetry
{
    int64_t stepCounter = 0;
    int stepInBar = 0;
    int laneIndex = -1;
    int sliceIndex = 0;
    float gateLength = 0.85f;
    float sliceStartNorm = 0.0f;
    DivisionId division = DivisionId::Eighth;
    bool locked = false;
    bool choked = false;
};

struct VisualTelemetry
{
    std::atomic<bool> isPlaying { false };
    std::atomic<double> bpm { 120.0 };
    std::atomic<double> ppqPosition { 0.0 };
    std::atomic<int> activeLane { -1 };
    std::atomic<int> previousLane { -1 };
    std::atomic<int> activeSlice { 0 };
    std::atomic<int> activeStep { 0 };
    std::atomic<float> stepProgress { 0.0f };
    std::atomic<float> outputRms { 0.0f };
    std::atomic<int> effectiveDivision { static_cast<int>(DivisionId::Eighth) };
    std::atomic<float> effectiveGateLength { 0.85f };

    std::array<std::atomic<float>, kMaxLanes> laneRms {};
    std::array<std::atomic<float>, kMaxLanes> laneEffectiveWeight {};
    std::array<std::atomic<float>, kNumLfos> lfoPhase {};
    std::array<std::atomic<float>, kNumLfos> lfoValue {};

    // Fixed ring buffer of recent collage steps (16 slots)
    std::array<std::atomic<int>, kSequenceLength> recentStepLane {};
    std::array<std::atomic<int>, kSequenceLength> recentStepSlice {};
    std::array<std::atomic<float>, kSequenceLength> recentStepGate {};
    std::array<std::atomic<int>, kSequenceLength> recentStepDiv {};
    std::atomic<uint64_t> stepTriggerCount { 0 };

    VisualTelemetry()
    {
        for (int i = 0; i < kMaxLanes; ++i)
        {
            laneRms[static_cast<size_t>(i)].store(0.0f);
            laneEffectiveWeight[static_cast<size_t>(i)].store(0.5f);
        }
        for (int i = 0; i < kNumLfos; ++i)
        {
            lfoPhase[static_cast<size_t>(i)].store(0.0f);
            lfoValue[static_cast<size_t>(i)].store(0.0f);
        }
        for (int i = 0; i < kSequenceLength; ++i)
        {
            recentStepLane[static_cast<size_t>(i)].store(-1);
            recentStepSlice[static_cast<size_t>(i)].store(0);
            recentStepGate[static_cast<size_t>(i)].store(0.85f);
            recentStepDiv[static_cast<size_t>(i)].store(static_cast<int>(DivisionId::Eighth));
        }
    }
};

// Default organic orbital placement for N active sources around the Collision Nucleus.
void computeDefaultOrbitalPosition(int laneIndex, int totalActive, float& outX, float& outY) noexcept;

// Serialization helpers (versioned XML, no raw pointers).
std::unique_ptr<juce::XmlElement> serializeStateToXml(
    uint64_t globalSeed,
    bool seedLocked,
    int targetKey,
    const RelayConfig& relay,
    const std::array<LfoConfig, kNumLfos>& lfos,
    const ModulationMatrix& modMatrix,
    const std::array<SourceLaneState, kMaxLanes>& lanes,
    const std::array<SequenceStep, kSequenceLength>& steps,
    const std::array<VariationSlot, kNumVariations>& variations);

bool deserializeStateFromXml(
    const juce::XmlElement& xml,
    uint64_t& globalSeed,
    bool& seedLocked,
    int& targetKey,
    RelayConfig& relay,
    std::array<LfoConfig, kNumLfos>& lfos,
    ModulationMatrix& modMatrix,
    std::array<SourceLaneState, kMaxLanes>& lanes,
    std::array<SequenceStep, kSequenceLength>& steps,
    std::array<VariationSlot, kNumVariations>& variations);

} // namespace starlight
