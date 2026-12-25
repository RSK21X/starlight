#pragma once

#include "audio/CacheManager.h"
#include "audio/LibraryScanner.h"
#include "dsp/RelayArbiter.h"
#include "model/StarlightState.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <deque>
#include <mutex>

namespace starlight
{

class StarlightAudioProcessor : public juce::AudioProcessor,
                                private juce::Timer
{
public:
    StarlightAudioProcessor();
    ~StarlightAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "starlight"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.25; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // --- Creative Actions (called from UI thread) ---
    bool importAudioFile(const juce::File& file, int preferredLane = -1, bool preserveExistingSettings = false);
    void importAudioFiles(const juce::StringArray& paths);
    void importSampleFolder(const juce::File& folder);
    void addLibraryFolder(const juce::File& folder, bool autoPopulateIfEmpty = true);
    void removeLibraryFolder(int folderIndex);
    void reanalyzeLibrary();
    void triggerQuickLoad();
    void populateLanesFromLibrary(int desiredCount, int filterMode = 0);
    void clearLibraryFolders();

    // Shared Quick Load, Custom Mix & Library settings (single source of truth)
    QuickLoadSettings getQuickLoadSettings() const;
    void setQuickLoadSettings(const QuickLoadSettings& s);
    QuickLoadStatus getQuickLoadStatus() const noexcept { return quickLoadStatus.load(std::memory_order_relaxed); }
    juce::String getQuickLoadMessage() const;
    EligibleCountInfo getEligibleSampleCount() const;
    FilterCountsSnapshot getFilterCountsSnapshot() const;
    int getFrozenLaneCount() const;

    struct LoadValidationResult
    {
        bool canLoad = false;
        bool hasWarning = false;
        int retainedFrozenOutsideFilter = 0;
        juce::String warningMessage;
    };
    LoadValidationResult validateLoadConfig(const QuickLoadSettings& settings) const;

    void setAutoImportCount(int count);
    int getAutoImportCount() const noexcept { return getQuickLoadSettings().sourceCount; }

    struct LibraryStats
    {
        int numFolders = 0;
        int numFiles = 0;
        bool isScanning = false;
        bool isAnalyzing = false;
        juce::StringArray folderNames;
        juce::StringArray folderPaths;
    };
    LibraryStats getLibraryStats() const;
    void removeLane(int laneIndex);
    void setLaneCanvasPosition(int laneIndex, float normX, float normY);
    void setLaneMute(int laneIndex, bool mute);
    void setLaneSolo(int laneIndex, bool solo);
    void setLaneLock(int laneIndex, bool locked);
    void setLaneCategory(int laneIndex, PoolCategory cat);
    void setLaneClassificationOverride(int laneIndex, int typeOverride, int categoryOverride);
    void reanalyzeLaneSample(int laneIndex);
    void setLaneKeyOverride(int laneIndex, int keyMinus1To11, int modeMinus1To1 = -1);
    void setLaneOctaveShift(int laneIndex, int octMinus1ToPlus1);
    void alignPoolToLaneKey(int laneIndex);
    void setLaneSliceMode(int laneIndex, SliceMode mode);
    void setLaneGainDb(int laneIndex, float db);
    void setLanePan(int laneIndex, float pan);
    void setLaneFilterCutoff(int laneIndex, float hz);
    void setLaneTextureMod(int laneIndex, float amount);
    void setLaneSliceStart(int laneIndex, float norm);
    void setLaneTriggerProb(int laneIndex, float prob);

    // Collision & Freeze
    void triggerGlobalCollision();
    void triggerLaneCollision(int laneIndex);
    void triggerStepReroll(int stepIndex);
    void toggleStepLock(int stepIndex);
    void setStepAssignment(int stepIndex, int laneIndex, int sliceIndex, float gateLength);

    // Relay & Global Controls
    void setRelayEnabled(bool enabled);
    void setRoutingMode(RoutingMode mode);
    void setRelayRate(DivisionId div);
    void setAntiRepeat(bool enabled);
    void setTransitionPolicy(TransitionPolicy policy);
    void setCrossfadeMs(float ms);
    void setGateLength(float gate01);
    void setSwing(float swing01);
    void setDensity(float density01);
    void setChaos(float chaos01);
    void setTargetKey(int key0to11);
    void setTargetKeyAndMode(int key0to11, KeyMode mode);
    void setGlobalSeed(uint64_t seed);
    void setSeedLocked(bool locked);
    void setAllowChromaticPitchMod(bool allow);
    void setDiscreteRateMask(uint32_t mask);

    // Preview Transport (when DAW transport is stopped or in Standalone)
    void setPreviewPlaying(bool playing);
    void setPreviewBpm(double bpm);
    bool isPreviewPlaying() const noexcept { return previewPlaying.load(); }
    double getPreviewBpm() const noexcept { return previewBpm.load(); }

    // LFO & Modulation
    void updateLfoConfig(int lfoIndex, const LfoConfig& cfg);
    void triggerLfoManualRetrigger(int lfoIndex);
    int addOrUpdateModRoute(int lfoId, ModDestId dest, int laneIndex, float amount, bool bipolar = true);
    void removeModRoute(int routeIndex);

    // Variations (A, B, C, D)
    void saveVariation(int slotIndex);
    void recallVariation(int slotIndex);
    void clearVariation(int slotIndex);

    // Undo / Redo
    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();

    // Auditioning single lane or slice (offline preview trigger)
    void auditionLane(int laneIndex);

    // Export (runs asynchronously on background thread)
    void exportCollageWavAsync(const juce::File& file, int numBars, std::function<void(bool)> onDone);
    void exportCollageMidiAsync(const juce::File& file, int numBars, std::function<void(bool)> onDone);

    // Thread-safe UI state snapshot accessors
    struct UiStateCopy
    {
        uint64_t globalSeed = 104729ULL;
        bool seedLocked = false;
        int targetKey = 0;
        KeyMode targetKeyMode = KeyMode::Major;
        RelayConfig relay;
        std::array<LfoConfig, kNumLfos> lfos;
        ModulationMatrix modMatrix;
        std::array<SourceLaneState, kMaxLanes> lanes;
        std::array<SequenceStep, kSequenceLength> steps;
        std::array<VariationSlot, kNumVariations> variations;
        uint64_t collisionCount = 0;
    };

    UiStateCopy getUiStateCopy() const;
    const VisualTelemetry& getTelemetry() const noexcept { return telemetry; }
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    int getActiveLaneCount() const;

    // Generates a brief built-in musical test kit of 3 harmonic/percussive loops on disk?
    // No fake audio: users import real local WAV/AIFF/FLAC files.

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void timerCallback() override;
    void pushUndoSnapshot();
    void publishAudioSnapshot();
    void requestCacheForLane(int laneIndex);
    void regeneratePreviewSequenceLocked();

    juce::AudioProcessorValueTreeState apvts;
    CacheManager cacheManager;
    LibraryScanner libraryScanner;
    RelayArbiter relayArbiter;
    VisualTelemetry telemetry;

    mutable std::mutex stateMutex;
    uint64_t globalSeed = 104729ULL;
    bool seedLocked = false;
    int targetKey = 0;
    KeyMode targetKeyMode = KeyMode::Major;
    uint64_t snapshotVersion = 1;
    uint64_t collisionCount = 0;

    RelayConfig relayConfig;
    std::array<LfoConfig, kNumLfos> lfoConfigs;
    ModulationMatrix modMatrix;
    std::array<SourceLaneState, kMaxLanes> lanes;
    std::array<SequenceStep, kSequenceLength> sequenceSteps;
    std::array<VariationSlot, kNumVariations> variations;

    struct RawSampleEntry
    {
        SampleRecord record;
        std::shared_ptr<const juce::AudioBuffer<float>> rawAudio;
        std::shared_ptr<const PreparedAudioBuffer> prepared;
    };
    std::array<RawSampleEntry, kMaxLanes> laneAudioData;

    struct PreparedCombination
    {
        uint64_t generation = 0;
        QuickLoadSettings settings;
        double targetBpm = 120.0;
        int targetKey = 0;
        KeyMode targetKeyMode = KeyMode::Major;
        uint64_t libraryRevision = 0;
        std::array<bool, kMaxLanes> frozenMask {};
        std::array<SourceLaneState, kMaxLanes> lanes {};
        std::array<RawSampleEntry, kMaxLanes> audioData {};
        std::vector<juce::String> chosenPaths;
        juce::String notice;
        bool valid = false;
    };

    PreparedCombination buildCombinationOffline(const QuickLoadSettings& settings,
                                                uint64_t generation,
                                                uint64_t pickSeed,
                                                bool isPrefetch);
    void invalidatePrefetch();
    void schedulePrefetch();
    void commitPreparedCombination(PreparedCombination combo, bool quantizeToBar);
    void applyPendingBarCommitIfReady();
    std::shared_ptr<const AudioEngineSnapshot> buildAudioSnapshotFromLanes(
        const std::array<SourceLaneState, kMaxLanes>& targetLanes,
        const std::array<RawSampleEntry, kMaxLanes>& targetAudio,
        const std::array<SequenceStep, kSequenceLength>& targetSteps) const;

    // Undo / Redo stacks (bounded to 32 entries) — stores full lane combination for undoable Quick Load
    struct UndoEntry
    {
        uint64_t globalSeed;
        RelayConfig relay;
        std::array<SequenceStep, kSequenceLength> steps;
        std::array<SourceLaneState, kMaxLanes> lanes;
        std::array<RawSampleEntry, kMaxLanes> audioData;
    };
    std::deque<UndoEntry> undoStack;
    std::deque<UndoEntry> redoStack;

    // Real-time safe double-buffered snapshot handoff + bar-quantized queued snapshot + deferred reclamation
    std::shared_ptr<const AudioEngineSnapshot> activeAudioSnapshot;
    std::shared_ptr<const AudioEngineSnapshot> queuedBarAudioSnapshot;
    std::atomic<bool> hasQueuedBarSnapshot { false };
    std::atomic<bool> barSnapshotCommitted { false };
    double lastBarCheckPpq = -1.0;

    std::mutex retiredMutex;
    std::vector<std::shared_ptr<const AudioEngineSnapshot>> retiredSnapshots;

    // Quick Load & Prefetch state
    QuickLoadSettings quickLoadSettings;
    std::atomic<QuickLoadStatus> quickLoadStatus { QuickLoadStatus::Unavailable };
    juce::String quickLoadMessage;
    std::atomic<uint64_t> quickLoadGeneration { 1 };
    std::atomic<uint64_t> prefetchGeneration { 1 };
    std::atomic<uint64_t> libraryRevision { 1 };
    std::atomic<int> completedFlashTicks { 0 };
    std::deque<juce::String> recentLoadedPaths;
    std::optional<PreparedCombination> prefetchedCombo;
    std::optional<PreparedCombination> pendingBarCombo;

    std::atomic<bool> previewPlaying { false };
    std::atomic<double> previewBpm { 120.0 };
    std::atomic<double> detectedHostBpm { 0.0 };
    std::atomic<uint64_t> libraryPickNonce { 1 };
    double internalPreviewPpq = 0.0;
    double currentSampleRate = 44100.0;
    int currentBlockSize = 512;

    juce::ThreadPool exportPool { 1 };
    juce::ThreadPool importPool { 1 };
    juce::ThreadPool prefetchPool { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StarlightAudioProcessor)
};

} // namespace starlight
