#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "audio/AudioAnalyzer.h"
#include "audio/Exporter.h"
#include "audio/OfflineSlicer.h"
#include "ui/Localization.h"

namespace starlight
{

juce::AudioProcessorValueTreeState::ParameterLayout StarlightAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "relay_enabled", 1 }, "Relay Mode", true));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "routing_mode", 1 }, "Routing Mode",
        juce::StringArray{ "Round-Robin", "Seeded Random", "Pool-Weighted" }, 2));
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{ "relay_rate", 1 }, "Relay Rate", 0, kNumDivisions - 1, static_cast<int>(DivisionId::Eighth)));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "anti_repeat", 1 }, "Anti-Repeat", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "transition_policy", 1 }, "Transition Policy",
        juce::StringArray{ "Choke/Cut", "Micro-XFade" }, 1));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "crossfade_ms", 1 }, "Crossfade",
        juce::NormalisableRange<float>(3.0f, 10.0f, 0.1f), 6.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "gate_length", 1 }, "Gate Length",
        juce::NormalisableRange<float>(0.01f, 1.0f, 0.01f), 0.85f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "swing", 1 }, "Swing",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "relay_density", 1 }, "Density",
        juce::NormalisableRange<float>(0.10f, 1.0f, 0.01f), 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "chaos", 1 }, "Chaos",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.35f));
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{ "target_key", 1 }, "Target Key", 0, 11, 0));

    return { params.begin(), params.end() };
}

StarlightAudioProcessor::StarlightAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STARLIGHT_PARAMS", createParameterLayout())
{
    for (int i = 0; i < kMaxLanes; ++i)
    {
        auto& l = lanes[static_cast<size_t>(i)];
        l.laneIndex = i;
        computeDefaultOrbitalPosition(i, 4, l.canvasX, l.canvasY);
        l.gravityWeight = gravityDistanceToWeight(l.canvasX, l.canvasY);
    }

    for (int i = 0; i < kSequenceLength; ++i)
        sequenceSteps[static_cast<size_t>(i)].stepIndex = i;

    const char labels[kNumVariations] = { 'A', 'B', 'C', 'D' };
    for (int i = 0; i < kNumVariations; ++i)
    {
        variations[static_cast<size_t>(i)].label = labels[i];
        variations[static_cast<size_t>(i)].name = juce::String("Var ") + labels[i];
    }

    lfoConfigs[0].id = 0;
    lfoConfigs[0].waveform = LfoWaveform::Sine;
    lfoConfigs[0].syncRate = LfoDivisionId::Bars2;
    lfoConfigs[0].depth = 0.55f;

    lfoConfigs[1].id = 1;
    lfoConfigs[1].waveform = LfoWaveform::SampleAndHold;
    lfoConfigs[1].syncRate = LfoDivisionId::Bar1;
    lfoConfigs[1].depth = 0.45f;

    publishAudioSnapshot();
    startTimerHz(10); // Deferred reclamation + bar-quantized commit UI finalization + completion flash
}

StarlightAudioProcessor::~StarlightAudioProcessor()
{
    stopTimer();
    exportPool.removeAllJobs(true, 3000);
    importPool.removeAllJobs(true, 3000);
    prefetchPool.removeAllJobs(true, 3000);
}

void StarlightAudioProcessor::timerCallback()
{
    // 1. Safely destroy retired AudioEngineSnapshots on the message thread (never audio thread)
    std::vector<std::shared_ptr<const AudioEngineSnapshot>> toFree;
    {
        std::lock_guard<std::mutex> lock(retiredMutex);
        toFree.swap(retiredSnapshots);
    }
    toFree.clear();

    // 2. Finalize UI state after audio thread committed a bar-quantized Quick Load
    applyPendingBarCommitIfReady();

    // 2.5 Sync DAW host BPM into offline time-stretch cache automatically (prevents tempo drift!)
    const double hostBpm = detectedHostBpm.load(std::memory_order_relaxed);
    if (hostBpm >= 40.0 && hostBpm <= 240.0 && std::abs(hostBpm - previewBpm.load(std::memory_order_relaxed)) >= 0.25)
        setPreviewBpm(hostBpm);

    // 3. Decay brief Completed visual confirmation back to Ready
    int ticks = completedFlashTicks.load(std::memory_order_relaxed);
    if (ticks > 0)
    {
        if (completedFlashTicks.fetch_sub(1, std::memory_order_relaxed) == 1)
        {
            if (quickLoadStatus.load(std::memory_order_relaxed) == QuickLoadStatus::Completed)
                quickLoadStatus.store(libraryScanner.getIndexedFiles().empty()
                                          ? QuickLoadStatus::Unavailable
                                          : QuickLoadStatus::Ready,
                                      std::memory_order_relaxed);
        }
    }
}

void StarlightAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    currentBlockSize = std::max(32, samplesPerBlock);
    relayArbiter.prepare(currentSampleRate, currentBlockSize);
    internalPreviewPpq = 0.0;
}

void StarlightAudioProcessor::releaseResources()
{
    relayArbiter.reset();
}

bool StarlightAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void StarlightAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midiMessages*/)
{
    juce::ScopedNoDenormals noDenormals;

    // Acquire current immutable snapshot lock-free via atomic load
    auto snap = std::atomic_load_explicit(&activeAudioSnapshot, std::memory_order_acquire);
    if (!snap)
    {
        buffer.clear();
        return;
    }

    RelayArbiter::TransportInfo transport;
    bool gotHostTransport = false;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())
            {
                transport.bpm = *bpm;
                if (*bpm >= 40.0 && *bpm <= 240.0)
                    detectedHostBpm.store(*bpm, std::memory_order_relaxed);
            }
            if (auto ts = pos->getTimeSignature())
            {
                transport.timeSigNum = ts->numerator;
                transport.timeSigDen = ts->denominator;
            }
            if (pos->getIsPlaying())
            {
                gotHostTransport = true;
                transport.isPlaying = true;
                transport.ppqPosition = pos->getPpqPosition().orFallback(internalPreviewPpq);
            }
        }
    }

    if (!gotHostTransport)
    {
        transport.bpm = previewBpm.load(std::memory_order_relaxed);
        transport.isPlaying = previewPlaying.load(std::memory_order_relaxed);
        transport.ppqPosition = internalPreviewPpq;
        if (transport.isPlaying)
        {
            const double ppqDelta = (transport.bpm / (60.0 * currentSampleRate)) * static_cast<double>(buffer.getNumSamples());
            internalPreviewPpq += ppqDelta;
        }
    }

    // Lock-free bar-quantized Quick Load commit on audio thread (zero allocations, zero I/O)
    if (hasQueuedBarSnapshot.load(std::memory_order_acquire))
    {
        bool shouldSwap = !transport.isPlaying;
        if (transport.isPlaying)
        {
            const double barQ = quarterNotesPerBar(transport.timeSigNum, transport.timeSigDen);
            const double blockEndPpq = transport.ppqPosition
                + (transport.bpm / (60.0 * currentSampleRate)) * static_cast<double>(buffer.getNumSamples());
            if (lastBarCheckPpq >= 0.0)
            {
                const int64_t prevBar = static_cast<int64_t>(std::floor(lastBarCheckPpq / barQ));
                const int64_t nextBar = static_cast<int64_t>(std::floor(blockEndPpq / barQ));
                if (nextBar != prevBar)
                    shouldSwap = true;
            }
            lastBarCheckPpq = blockEndPpq;
        }
        if (shouldSwap)
        {
            auto queued = std::atomic_load_explicit(&queuedBarAudioSnapshot, std::memory_order_acquire);
            if (queued)
            {
                std::atomic_store_explicit(&activeAudioSnapshot, queued, std::memory_order_release);
                snap = queued;
            }
            hasQueuedBarSnapshot.store(false, std::memory_order_release);
            barSnapshotCommitted.store(true, std::memory_order_release);
            lastBarCheckPpq = -1.0;
        }
    }
    else if (transport.isPlaying)
    {
        lastBarCheckPpq = transport.ppqPosition;
    }

    relayArbiter.processBlock(buffer, *snap, transport, &telemetry, nullptr);
    // Note: snap stays alive until here; because activeAudioSnapshot & retiredSnapshots hold refs,
    // refcount never drops to 0 on the audio thread as long as retiredSnapshots is flushed on timer.
}

void StarlightAudioProcessor::publishAudioSnapshot()
{
    auto next = std::make_shared<AudioEngineSnapshot>();
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        next->version = ++snapshotVersion;
        next->globalSeed = globalSeed;
        next->collisionCount = collisionCount;
        next->seedLocked = seedLocked;
        next->targetKey = targetKey;
        next->previewBpm = previewBpm.load();
        next->previewPlaying = previewPlaying.load();
        next->relay = relayConfig;
        next->lfos = lfoConfigs;
        next->modMatrix = modMatrix;
        next->lockedSteps = sequenceSteps;

        for (int i = 0; i < kMaxLanes; ++i)
        {
            const auto& src = lanes[static_cast<size_t>(i)];
            auto& dst = next->lanes[static_cast<size_t>(i)];
            dst.occupied = src.occupied;
            dst.enabled = src.enabled;
            dst.mute = src.mute;
            dst.solo = src.solo;
            dst.locked = src.locked;
            dst.category = src.category;
            dst.gainLinear = juce::Decibels::decibelsToGain(src.gainDb);
            dst.pan = src.pan;
            dst.filterCutoffHz = src.filterCutoffHz;
            dst.filterResonance = src.filterResonance;
            dst.textureMod = src.textureMod;
            dst.gravityWeight = src.gravityWeight;
            dst.sliceStartNorm = src.sliceStartNorm;
            dst.sliceLengthBeats = src.sliceLengthBeats;
            dst.triggerProbability = src.triggerProbability;
            dst.laneSeedOffset = src.laneSeedOffset;
            dst.buffer = laneAudioData[static_cast<size_t>(i)].prepared;
        }
    }

    auto prev = std::atomic_exchange_explicit(&activeAudioSnapshot, std::shared_ptr<const AudioEngineSnapshot>(next), std::memory_order_acq_rel);
    if (prev)
    {
        std::lock_guard<std::mutex> lock(retiredMutex);
        retiredSnapshots.push_back(std::move(prev));
    }
}

void StarlightAudioProcessor::regeneratePreviewSequenceLocked()
{
    // Build a quick deterministic preview sequence for Collage Flow & Precision Mode
    // preserving locked steps.
    std::array<int, kMaxLanes> eligible {};
    std::array<double, kMaxLanes> weights {};
    int count = 0;
    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& l = lanes[static_cast<size_t>(i)];
        if (l.occupied && l.enabled && !l.mute)
        {
            eligible[static_cast<size_t>(count)] = i;
            weights[static_cast<size_t>(count)] = static_cast<double>(l.gravityWeight);
            ++count;
        }
    }

    int prevLane = -1;
    for (int s = 0; s < kSequenceLength; ++s)
    {
        auto& step = sequenceSteps[static_cast<size_t>(s)];
        step.stepIndex = s;
        step.division = relayConfig.relayRate;
        if (step.locked && step.laneIndex >= 0 && lanes[static_cast<size_t>(step.laneIndex)].occupied)
        {
            prevLane = step.laneIndex;
            continue;
        }
        if (count == 0 || !shouldPlayStepForDensity(globalSeed, s, relayConfig.density))
        {
            step.laneIndex = -1;
            continue;
        }

        int picked = eligible[0];
        if (relayConfig.routingMode == RoutingMode::RoundRobin)
        {
            const int seedOffset = static_cast<int>(globalSeed % static_cast<uint64_t>(count));
            picked = eligible[static_cast<size_t>((s + seedOffset) % count)];
            if (relayConfig.antiRepeat && count > 1 && picked == prevLane)
                picked = eligible[static_cast<size_t>((s + seedOffset + 1) % count)];
        }
        else
        {
            // Match RelayArbiter::selectLane Anti-Repeat candidate filtering so preview == live audio 1:1
            std::array<int, kMaxLanes> cands {};
            std::array<double, kMaxLanes> cWeights {};
            int cCount = 0;
            const bool applyAR = relayConfig.antiRepeat && (count > 1) && (prevLane >= 0);
            for (int i = 0; i < count; ++i)
            {
                if (applyAR && eligible[static_cast<size_t>(i)] == prevLane)
                    continue;
                cands[static_cast<size_t>(cCount)] = eligible[static_cast<size_t>(i)];
                cWeights[static_cast<size_t>(cCount)] = weights[static_cast<size_t>(i)];
                ++cCount;
            }
            if (cCount <= 0) { cands = eligible; cWeights = weights; cCount = count; }

            SeedRng rng(SeedRng::deriveStream(globalSeed, SeedRng::kDomainRelayLane, static_cast<uint64_t>(s)));
            if (relayConfig.routingMode == RoutingMode::SeededRandom)
                picked = cands[static_cast<size_t>(rng.nextInt(cCount))];
            else
            {
                const int idx = rng.weightedIndex(cWeights.data(), cCount);
                picked = idx >= 0 ? cands[static_cast<size_t>(idx)] : cands[0];
            }
        }

        step.laneIndex = picked;
        const int numSlices = std::max(1, static_cast<int>(lanes[static_cast<size_t>(picked)].slices.size()));
        SeedRng srng(SeedRng::deriveStream(globalSeed ^ lanes[static_cast<size_t>(picked)].laneSeedOffset,
                                           SeedRng::kDomainSlicePick, static_cast<uint64_t>(s) * 17ULL + static_cast<uint64_t>(picked)));
        step.sliceIndex = srng.nextInt(numSlices);
        step.gateLength = relayConfig.gateLength;
        prevLane = picked;
    }
}

void StarlightAudioProcessor::requestCacheForLane(int laneIndex)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes)
        return;

    CacheKey key;
    std::shared_ptr<const juce::AudioBuffer<float>> raw;
    double sourceSr = 44100.0;
    double sourceBpm = 0.0;

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        auto& lane = lanes[static_cast<size_t>(laneIndex)];
        auto& entry = laneAudioData[static_cast<size_t>(laneIndex)];
        if (!lane.occupied || !entry.rawAudio)
            return;

        lane.cacheStatus = CacheStatus::Caching;
        raw = entry.rawAudio;
        sourceSr = entry.record.sampleRate;
        sourceBpm = entry.record.effectiveBpm();

        int pitchOffset = 0;
        // Key transposition applies ONLY to Melodic and tonal Texture sources whose key is KNOWN (never blindly assume C Major!)
        if (entry.record.shouldFollowTargetKey(lane.category) && entry.record.effectiveKey() >= 0)
        {
            const int srcKey = entry.record.effectiveKey();
            const KeyMode srcMode = entry.record.effectiveKeyMode();
            pitchOffset = computeRelativeKeyTranspose(srcKey, srcMode, targetKey, targetKeyMode);
        }
        if (lane.category != PoolCategory::Drum)
            pitchOffset = std::clamp(pitchOffset + lane.octaveShift * 12, -18, 18);
        lane.detectedKey = entry.record.detectedKey;
        lane.detectedKeyMode = entry.record.detectedKeyMode;
        lane.overrideKey = entry.record.overrideKey;
        lane.overrideKeyMode = entry.record.overrideKeyMode;
        lane.isTonal = entry.record.isTonal;
        lane.appliedTransposeSemitones = pitchOffset;

        key.sampleId = entry.record.sampleId;
        key.revision = entry.record.revision;
        key.targetBpmTenths = static_cast<int>(std::round(previewBpm.load() * 10.0));
        key.pitchSemitones = pitchOffset;
        key.targetSampleRate = static_cast<int>(std::round(currentSampleRate));
        key.sliceMode = static_cast<int>(lane.sliceMode);
        key.category = static_cast<int>(lane.category);
    }

    auto cached = cacheManager.getOrPrepareAsync(
        key, raw, sourceSr, sourceBpm,
        [this, laneIndex](std::shared_ptr<const PreparedAudioBuffer> prepared) {
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                if (laneIndex >= 0 && laneIndex < kMaxLanes && lanes[static_cast<size_t>(laneIndex)].occupied)
                {
                    laneAudioData[static_cast<size_t>(laneIndex)].prepared = prepared;
                    lanes[static_cast<size_t>(laneIndex)].slices = prepared->slices;
                    lanes[static_cast<size_t>(laneIndex)].cacheStatus = CacheStatus::Ready;
                    regeneratePreviewSequenceLocked();
                }
            }
            publishAudioSnapshot();
        });

    if (cached)
    {
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            laneAudioData[static_cast<size_t>(laneIndex)].prepared = cached;
            lanes[static_cast<size_t>(laneIndex)].slices = cached->slices;
            lanes[static_cast<size_t>(laneIndex)].cacheStatus = CacheStatus::Ready;
            regeneratePreviewSequenceLocked();
        }
        publishAudioSnapshot();
    }
}

bool StarlightAudioProcessor::importAudioFile(const juce::File& file, int preferredLane, bool preserveExistingSettings)
{
    if (!LibraryScanner::isSupportedAudioFile(file))
        return false;

    SampleRecord rec;
    auto rawBuf = std::make_shared<juce::AudioBuffer<float>>();
    if (!AudioAnalyzer::analyzeFile(file, rec, *rawBuf))
        return false;

    // Merge any persisted manual classification or key overrides from the library index
    if (const auto indexed = libraryScanner.getRecordByPath(file.getFullPathName()))
    {
        if (indexed->manualTypeOverride >= 0) rec.manualTypeOverride = indexed->manualTypeOverride;
        if (indexed->manualCategoryOverride >= 0) rec.manualCategoryOverride = indexed->manualCategoryOverride;
        if (indexed->overrideKey >= 0) { rec.overrideKey = indexed->overrideKey; rec.isTonal = true; }
        if (indexed->overrideKeyMode >= 0) rec.overrideKeyMode = indexed->overrideKeyMode;
    }

    int targetLane = preferredLane;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (targetLane < 0 || targetLane >= kMaxLanes)
        {
            for (int i = 0; i < kMaxLanes; ++i)
            {
                if (!lanes[static_cast<size_t>(i)].occupied)
                {
                    targetLane = i;
                    break;
                }
            }
            if (targetLane < 0)
                targetLane = 0; // Replace lane 0 if all 8 full
        }

        auto& lane = lanes[static_cast<size_t>(targetLane)];
        lane.occupied = true;
        lane.sampleId = rec.sampleId;
        lane.displayName = rec.displayName;
        lane.filePath = rec.filePath;
        lane.sampleType = rec.effectiveSampleType();
        lane.soundCategory = rec.effectiveSoundCategory();
        lane.sampleTypeConfidence = rec.sampleTypeConfidence;
        lane.categoryConfidence = rec.categoryConfidence;
        lane.classificationEvidence = rec.classificationEvidence;
        lane.manualTypeOverride = rec.manualTypeOverride;
        lane.manualCategoryOverride = rec.manualCategoryOverride;
        lane.detectedBpm = rec.effectiveBpm();
        lane.detectedKey = rec.detectedKey;
        lane.detectedKeyMode = rec.detectedKeyMode;
        lane.isTonal = rec.isTonal;

        if (preserveExistingSettings)
        {
            // Keep saved mute, solo, locked, category, overrideKey, overrideKeyMode, sliceMode, gain/pan/filter, canvasX/Y!
            if (lane.overrideKey >= 0)
            {
                rec.overrideKey = lane.overrideKey;
                rec.isTonal = true;
                lane.isTonal = true;
            }
            if (lane.overrideKeyMode >= 0)
                rec.overrideKeyMode = lane.overrideKeyMode;
        }
        else
        {
            lane.enabled = true;
            lane.mute = false;
            lane.solo = false;
            lane.category = rec.effectiveCategory();
            lane.overrideKey = rec.overrideKey;
            lane.overrideKeyMode = rec.overrideKeyMode;
            lane.octaveShift = 0;
            lane.sliceMode = (lane.category == PoolCategory::Drum) ? SliceMode::Transient
                           : (lane.category == PoolCategory::Texture ? SliceMode::Texture : SliceMode::Grid);
        }
        lane.cacheStatus = CacheStatus::Caching;

        for (size_t b = 0; b < lane.waveformPreview.size(); ++b)
            lane.waveformPreview[b] = rec.waveformPreview[(b * rec.waveformPreview.size()) / lane.waveformPreview.size()];

        if (!preserveExistingSettings)
        {
            // Reposition active lanes gracefully if newly added
            int activeCount = 0;
            for (const auto& l : lanes)
                if (l.occupied) ++activeCount;
            int ord = 0;
            for (auto& l : lanes)
            {
                if (l.occupied)
                {
                    computeDefaultOrbitalPosition(ord++, activeCount, l.canvasX, l.canvasY);
                    l.gravityWeight = gravityDistanceToWeight(l.canvasX, l.canvasY);
                }
            }
        }

        laneAudioData[static_cast<size_t>(targetLane)].record = rec;
        laneAudioData[static_cast<size_t>(targetLane)].rawAudio = rawBuf;
    }

    requestCacheForLane(targetLane);
    return true;
}

void StarlightAudioProcessor::importAudioFiles(const juce::StringArray& paths)
{
    for (const auto& p : paths)
    {
        juce::File f(p);
        if (f.isDirectory())
            importSampleFolder(f);
        else
            importAudioFile(f);
    }
}

void StarlightAudioProcessor::importSampleFolder(const juce::File& folder)
{
    addLibraryFolder(folder, true);
}

void StarlightAudioProcessor::addLibraryFolder(const juce::File& folder, bool autoPopulateIfEmpty)
{
    if (!folder.isDirectory())
        return;

    libraryScanner.scanFolderAsync(folder, [this, autoPopulateIfEmpty](std::vector<juce::File> files) {
        libraryRevision.fetch_add(1);
        invalidatePrefetch();
        if (files.empty())
            return;

        if (quickLoadStatus.load(std::memory_order_relaxed) == QuickLoadStatus::Unavailable)
            quickLoadStatus.store(QuickLoadStatus::Ready, std::memory_order_relaxed);

        if (autoPopulateIfEmpty && getActiveLaneCount() == 0)
            triggerQuickLoad();
        else
            schedulePrefetch();
    });
}

QuickLoadSettings StarlightAudioProcessor::getQuickLoadSettings() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return quickLoadSettings;
}

void StarlightAudioProcessor::setQuickLoadSettings(const QuickLoadSettings& s)
{
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        QuickLoadSettings clamped = s;
        clamped.sourceCount = std::clamp(clamped.sourceCount, 1, kMaxLanes);
        if (quickLoadSettings != clamped)
        {
            quickLoadSettings = clamped;
            changed = true;
        }
    }
    if (changed)
    {
        invalidatePrefetch();
        schedulePrefetch();
    }
}

juce::String StarlightAudioProcessor::getQuickLoadMessage() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return quickLoadMessage;
}

EligibleCountInfo StarlightAudioProcessor::getEligibleSampleCount() const
{
    QuickLoadSettings ql;
    std::deque<juce::String> recent;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        ql = quickLoadSettings;
        recent = recentLoadedPaths;
    }
    return libraryScanner.countEligible(ql, recent);
}

FilterCountsSnapshot StarlightAudioProcessor::getFilterCountsSnapshot() const
{
    QuickLoadSettings ql;
    std::deque<juce::String> recent;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        ql = quickLoadSettings;
        recent = recentLoadedPaths;
    }
    return libraryScanner.computeFilterCounts(ql, recent);
}

int StarlightAudioProcessor::getFrozenLaneCount() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    int n = 0;
    for (const auto& l : lanes)
        if (l.occupied && l.locked) ++n;
    return n;
}

StarlightAudioProcessor::LoadValidationResult StarlightAudioProcessor::validateLoadConfig(const QuickLoadSettings& settings) const
{
    LoadValidationResult res;
    const auto counts = libraryScanner.computeFilterCounts(settings, [this]() {
        std::lock_guard<std::mutex> lock(stateMutex);
        return recentLoadedPaths;
    }());

    const auto totalFiles = static_cast<int>(libraryScanner.getIndexedFiles().size());
    if (totalFiles == 0)
    {
        res.canLoad = false;
        res.hasWarning = true;
        res.warningMessage = "No sample folders linked";
        return res;
    }

    std::array<SourceLaneState, kMaxLanes> curLanes;
    std::array<RawSampleEntry, kMaxLanes> curAudio;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        curLanes = lanes;
        curAudio = laneAudioData;
    }

    int frozenCount = 0;
    std::array<int, 4> frozenMatchedPerRow {};
    int frozenOutsideCustomMix = 0;
    int frozenOutsideQuick = 0;

    if (settings.preserveFrozen)
    {
        for (int i = 0; i < kMaxLanes; ++i)
        {
            if (!curLanes[static_cast<size_t>(i)].occupied || !curLanes[static_cast<size_t>(i)].locked)
                continue;
            ++frozenCount;
            const auto& rec = curAudio[static_cast<size_t>(i)].record;
            if (!rec.matchesStrictFilter(settings))
                ++frozenOutsideQuick;

            bool matchedRow = false;
            for (int r = 0; r < 4; ++r)
            {
                const auto& row = settings.customMix.categories[static_cast<size_t>(r)];
                if (row.quantity > 0 && rec.matchesCategoryAndType(soundCategoryToQuickLoadPool(row.category), row.sampleType))
                {
                    ++frozenMatchedPerRow[static_cast<size_t>(r)];
                    matchedRow = true;
                    break;
                }
            }
            if (!matchedRow)
                ++frozenOutsideCustomMix;
        }
    }

    const int reqTotal = settings.requestedTotalCount();
    if (reqTotal <= 0)
    {
        res.canLoad = false;
        res.hasWarning = true;
        res.warningMessage = "Assign at least 1 source to load";
        return res;
    }

    if (settings.preserveFrozen && frozenCount > reqTotal)
    {
        res.canLoad = false;
        res.hasWarning = true;
        res.warningMessage = "Frozen sources (" + juce::String(frozenCount) + ") exceed requested count (" + juce::String(reqTotal) + ")";
        return res;
    }

    if (settings.mode == LoadMode::QuickLoad)
    {
        const int neededNew = std::max(0, reqTotal - frozenCount);
        res.retainedFrozenOutsideFilter = frozenOutsideQuick;
        if (neededNew > 0 && counts.totalMatching < neededNew)
        {
            res.canLoad = false;
            res.hasWarning = true;
            if (counts.totalMatching == 0)
                res.warningMessage = "No matching samples";
            else
                res.warningMessage = "Need " + juce::String(neededNew) + " matching samples, only " + juce::String(counts.totalMatching) + " available";
            return res;
        }
        res.canLoad = true;
        if (frozenOutsideQuick > 0)
        {
            res.hasWarning = true;
            res.warningMessage = juce::String(frozenOutsideQuick) + " frozen source(s) retained outside filter";
        }
        return res;
    }

    // Mode B — Custom Mix validation
    if (settings.preserveFrozen)
    {
        if (frozenOutsideCustomMix > 0)
        {
            res.canLoad = false;
            res.hasWarning = true;
            res.warningMessage = juce::String(frozenOutsideCustomMix) + " frozen source(s) conflict with Custom Mix";
            return res;
        }
        for (int r = 0; r < 4; ++r)
        {
            const auto& row = settings.customMix.categories[static_cast<size_t>(r)];
            if (frozenMatchedPerRow[static_cast<size_t>(r)] > row.quantity)
            {
                res.canLoad = false;
                res.hasWarning = true;
                res.warningMessage = "Frozen " + juce::String(soundCategoryLabel(row.category).data())
                    + " (" + juce::String(frozenMatchedPerRow[static_cast<size_t>(r)]) + ") exceeds requested ("
                    + juce::String(row.quantity) + ")";
                return res;
            }
        }
    }

    for (int r = 0; r < 4; ++r)
    {
        const auto& row = settings.customMix.categories[static_cast<size_t>(r)];
        const int neededNew = std::max(0, row.quantity - frozenMatchedPerRow[static_cast<size_t>(r)]);
        if (neededNew > 0 && counts.customMixAvailable[static_cast<size_t>(r)] < neededNew)
        {
            res.canLoad = false;
            res.hasWarning = true;
            const juce::String catName = (row.category == SoundCategory::Melodic) ? i18n::tr("Melodic", "\xe6\x97\x8b\xe5\xbe\x8b")
                                       : (row.category == SoundCategory::Drums)   ? i18n::tr("Drum", "\xe9\xbc\x93\xe7\xbb\x84")
                                       : (row.category == SoundCategory::Texture) ? i18n::tr("Texture", "\xe8\xb4\xa8\xe6\x84\x9f")
                                                                                  : i18n::tr("FX", "\xe9\x9f\xb3\xe6\x95\x88");
            const juce::String typeStr = (row.sampleType == QuickLoadTypeFilter::Loops)    ? i18n::tr("Loop", "\xe5\xbe\xaa\xe7\x8e\xaf")
                                       : (row.sampleType == QuickLoadTypeFilter::Phrases)  ? i18n::tr("Phrase", "\xe4\xb9\x90\xe5\x8f\xa5")
                                       : (row.sampleType == QuickLoadTypeFilter::OneShots) ? i18n::tr("One Shot", "\xe5\x8d\x95\xe6\xac\xa1\xe9\x87\x87\xe6\xa0\xb7")
                                                                                           : i18n::tr("Sample", "\xe9\x87\x87\xe6\xa0\xb7");
            res.warningMessage = i18n::isChinese()
                ? (juce::String::fromUTF8("\xe9\x9c\x80\xe8\xa6\x81 ") + juce::String(neededNew) + juce::String::fromUTF8(" \xe4\xb8\xaa") + catName + typeStr
                   + juce::String::fromUTF8("\xef\xbc\x8c\xe5\xbd\x93\xe5\x89\x8d\xe4\xbb\x85\xe6\x9c\x89 ") + juce::String(counts.customMixAvailable[static_cast<size_t>(r)]) + juce::String::fromUTF8(" \xe4\xb8\xaa"))
                : ("Need " + juce::String(neededNew) + " " + catName + " " + typeStr
                   + ", only " + juce::String(counts.customMixAvailable[static_cast<size_t>(r)]) + " available");
            return res;
        }
    }

    res.canLoad = true;
    return res;
}

void StarlightAudioProcessor::removeLibraryFolder(int folderIndex)
{
    const auto folders = libraryScanner.getWatchedFolders();
    if (folderIndex < 0 || folderIndex >= static_cast<int>(folders.size()))
        return;
    libraryScanner.removeFolder(folders[static_cast<size_t>(folderIndex)]);
    libraryRevision.fetch_add(1);
    invalidatePrefetch();
    if (libraryScanner.getIndexedFiles().empty())
        quickLoadStatus.store(QuickLoadStatus::Unavailable, std::memory_order_relaxed);
}

void StarlightAudioProcessor::reanalyzeLibrary()
{
    libraryScanner.reanalyzeAllAsync([this]() {
        libraryRevision.fetch_add(1);
        invalidatePrefetch();
    });
}

void StarlightAudioProcessor::setAutoImportCount(int count)
{
    auto s = getQuickLoadSettings();
    s.sourceCount = std::clamp(count, 1, kMaxLanes);
    setQuickLoadSettings(s);
}

void StarlightAudioProcessor::clearLibraryFolders()
{
    libraryScanner.clearAll();
    libraryRevision.fetch_add(1);
    invalidatePrefetch();
    quickLoadStatus.store(QuickLoadStatus::Unavailable, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        quickLoadMessage.clear();
    }
}

StarlightAudioProcessor::LibraryStats StarlightAudioProcessor::getLibraryStats() const
{
    LibraryStats st;
    const auto folders = libraryScanner.getWatchedFolders();
    const auto files = libraryScanner.getIndexedFiles();
    st.numFolders = static_cast<int>(folders.size());
    st.numFiles = static_cast<int>(files.size());
    st.isScanning = libraryScanner.isScanning();
    st.isAnalyzing = libraryScanner.isAnalyzing();
    for (const auto& f : folders)
    {
        st.folderNames.add(f.getFileName());
        st.folderPaths.add(f.getFullPathName());
    }
    return st;
}

void StarlightAudioProcessor::invalidatePrefetch()
{
    prefetchGeneration.fetch_add(1);
    std::lock_guard<std::mutex> lock(stateMutex);
    prefetchedCombo.reset();
}

std::shared_ptr<const AudioEngineSnapshot> StarlightAudioProcessor::buildAudioSnapshotFromLanes(
    const std::array<SourceLaneState, kMaxLanes>& targetLanes,
    const std::array<RawSampleEntry, kMaxLanes>& targetAudio,
    const std::array<SequenceStep, kSequenceLength>& targetSteps) const
{
    auto next = std::make_shared<AudioEngineSnapshot>();
    std::lock_guard<std::mutex> lock(stateMutex);
    next->version = snapshotVersion + 1;
    next->globalSeed = globalSeed;
    next->seedLocked = seedLocked;
    next->targetKey = targetKey;
    next->previewBpm = previewBpm.load();
    next->previewPlaying = previewPlaying.load();
    next->relay = relayConfig;
    next->lfos = lfoConfigs;
    next->modMatrix = modMatrix;
    next->lockedSteps = targetSteps;

    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& src = targetLanes[static_cast<size_t>(i)];
        auto& dst = next->lanes[static_cast<size_t>(i)];
        dst.occupied = src.occupied;
        dst.enabled = src.enabled;
        dst.mute = src.mute;
        dst.solo = src.solo;
        dst.locked = src.locked;
        dst.category = src.category;
        dst.gainLinear = juce::Decibels::decibelsToGain(src.gainDb);
        dst.pan = src.pan;
        dst.filterCutoffHz = src.filterCutoffHz;
        dst.filterResonance = src.filterResonance;
        dst.textureMod = src.textureMod;
        dst.gravityWeight = src.gravityWeight;
        dst.sliceStartNorm = src.sliceStartNorm;
        dst.sliceLengthBeats = src.sliceLengthBeats;
        dst.triggerProbability = src.triggerProbability;
        dst.laneSeedOffset = src.laneSeedOffset;
        dst.buffer = targetAudio[static_cast<size_t>(i)].prepared;
    }
    return next;
}

StarlightAudioProcessor::PreparedCombination StarlightAudioProcessor::buildCombinationOffline(
    const QuickLoadSettings& settings,
    uint64_t generation,
    uint64_t pickSeed,
    bool isPrefetch)
{
    PreparedCombination result;
    result.generation = generation;
    result.settings = settings;
    result.targetBpm = previewBpm.load();
    result.libraryRevision = libraryRevision.load();

    const auto allRecords = libraryScanner.getIndexedRecords();
    if (allRecords.empty())
    {
        result.notice = "No sample folders linked";
        return result;
    }

    // Snapshot current lanes, target key, and recently loaded paths
    std::array<SourceLaneState, kMaxLanes> baseLanes;
    std::array<RawSampleEntry, kMaxLanes> baseAudio;
    std::deque<juce::String> recentPaths;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        result.targetKey = targetKey;
        result.targetKeyMode = targetKeyMode;
        baseLanes = lanes;
        baseAudio = laneAudioData;
        recentPaths = recentLoadedPaths;
    }

    const int targetCount = settings.requestedTotalCount();
    if (targetCount <= 0)
    {
        result.valid = false;
        result.notice = "Assign at least 1 source to load";
        return result;
    }

    // Identify frozen lanes to preserve (never overwritten when preserveFrozen is enabled)
    bool hasFrozenOutsideFilter = false;
    int frozenCount = 0;
    std::array<int, 4> frozenMatchedPerRow {};
    int frozenOutsideCustomMix = 0;
    std::vector<juce::String> frozenPaths;
    std::vector<int> unlockedSlots;

    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& bl = baseLanes[static_cast<size_t>(i)];
        const bool keepFrozen = settings.preserveFrozen && bl.occupied && bl.locked;
        result.frozenMask[static_cast<size_t>(i)] = keepFrozen;
        if (keepFrozen)
        {
            ++frozenCount;
            result.lanes[static_cast<size_t>(i)] = bl;
            result.audioData[static_cast<size_t>(i)] = baseAudio[static_cast<size_t>(i)];
            frozenPaths.push_back(bl.filePath);
            const auto& rec = baseAudio[static_cast<size_t>(i)].record;
            if (!rec.matchesStrictFilter(settings))
                hasFrozenOutsideFilter = true;

            bool matchedRow = false;
            for (int r = 0; r < 4; ++r)
            {
                const auto& row = settings.customMix.categories[static_cast<size_t>(r)];
                if (row.quantity > 0 && rec.matchesCategoryAndType(soundCategoryToQuickLoadPool(row.category), row.sampleType))
                {
                    ++frozenMatchedPerRow[static_cast<size_t>(r)];
                    matchedRow = true;
                    break;
                }
            }
            if (!matchedRow)
                ++frozenOutsideCustomMix;
        }
        else
        {
            result.lanes[static_cast<size_t>(i)] = SourceLaneState{};
            result.lanes[static_cast<size_t>(i)].laneIndex = i;
        }
    }

    if (settings.preserveFrozen && frozenCount > targetCount)
    {
        result.valid = false;
        result.notice = "Frozen sources (" + juce::String(frozenCount) + ") exceed requested count (" + juce::String(targetCount) + ")";
        return result;
    }

    // Determine exact unlocked lane slots to fill so total active sources == targetCount (never exceeding 8)
    const int slotsToFill = std::max(0, targetCount - frozenCount);
    for (int i = 0; i < kMaxLanes && static_cast<int>(unlockedSlots.size()) < slotsToFill; ++i)
    {
        if (!result.frozenMask[static_cast<size_t>(i)])
        {
            result.lanes[static_cast<size_t>(i)] = baseLanes[static_cast<size_t>(i)];
            result.lanes[static_cast<size_t>(i)].laneIndex = i;
            result.lanes[static_cast<size_t>(i)].occupied = false;
            unlockedSlots.push_back(i);
        }
    }

    auto isRecentPath = [&](const juce::String& p) {
        return std::find(recentPaths.begin(), recentPaths.end(), p) != recentPaths.end();
    };
    auto isAlreadyUsed = [&](const juce::String& p) {
        return std::find(frozenPaths.begin(), frozenPaths.end(), p) != frozenPaths.end()
            || std::find(result.chosenPaths.begin(), result.chosenPaths.end(), p) != result.chosenPaths.end();
    };

    SeedRng rng(pickSeed);
    auto shuffleVec = [&](std::vector<SampleRecord>& v) {
        for (int i = static_cast<int>(v.size()) - 1; i > 0; --i)
        {
            const int j = rng.nextInt(i + 1);
            std::swap(v[static_cast<size_t>(i)], v[static_cast<size_t>(j)]);
        }
    };

    // Helper: load & prepare one verified unique sample matching (reqPool, reqType) into laneIdx
    auto fillSlotFromPool = [&](int laneIdx, QuickLoadPool reqPool, QuickLoadTypeFilter reqType,
                                std::vector<SampleRecord>& candidates, size_t& cursor) -> bool {
        while (cursor < candidates.size())
        {
            if ((!isPrefetch && generation != quickLoadGeneration.load())
                || (isPrefetch && generation != prefetchGeneration.load()))
                return false;

            const auto indexedRec = candidates[cursor++];
            if (isAlreadyUsed(indexedRec.filePath))
                continue;

            const juce::File file(indexedRec.filePath);
            SampleRecord rec = indexedRec;
            auto rawBuf = std::make_shared<juce::AudioBuffer<float>>();
            if (!AudioAnalyzer::analyzeFile(file, rec, *rawBuf))
                continue;

            rec.manualTypeOverride = indexedRec.manualTypeOverride;
            rec.manualCategoryOverride = indexedRec.manualCategoryOverride;
            rec.overrideCategory = indexedRec.overrideCategory;
            rec.overrideKey = indexedRec.overrideKey;
            rec.overrideKeyMode = indexedRec.overrideKeyMode;

            // Strict 2D verification — NEVER silently substitute another category or type!
            if (!rec.matchesCategoryAndType(reqPool, reqType))
                continue;

            const PoolCategory actualCat = rec.effectiveCategory();
            const SliceMode slMode = (actualCat == PoolCategory::Drum) ? SliceMode::Transient
                                   : (actualCat == PoolCategory::Texture ? SliceMode::Texture : SliceMode::Grid);

            int pitchOffset = 0;
            if (rec.shouldFollowTargetKey(actualCat) && rec.effectiveKey() >= 0)
            {
                const int srcKey = rec.effectiveKey();
                const KeyMode srcMode = rec.effectiveKeyMode();
                pitchOffset = computeRelativeKeyTranspose(srcKey, srcMode, result.targetKey, result.targetKeyMode);
            }

            auto prepared = CacheManager::prepareAudioOffline(
                *rawBuf, rec.sampleRate, rec.effectiveBpm(),
                result.targetBpm, pitchOffset, currentSampleRate,
                slMode, actualCat, rec.revision);

            auto& lane = result.lanes[static_cast<size_t>(laneIdx)];
            const bool hadPos = baseLanes[static_cast<size_t>(laneIdx)].occupied;
            lane.laneIndex = laneIdx;
            lane.occupied = true;
            lane.enabled = true;
            lane.mute = false;
            lane.solo = false;
            lane.locked = false;
            lane.sampleId = rec.sampleId;
            lane.displayName = rec.displayName;
            lane.filePath = rec.filePath;
            lane.category = actualCat;
            lane.sampleType = rec.effectiveSampleType();
            lane.soundCategory = rec.effectiveSoundCategory();
            lane.sampleTypeConfidence = rec.sampleTypeConfidence;
            lane.categoryConfidence = rec.categoryConfidence;
            lane.classificationEvidence = rec.classificationEvidence;
            lane.manualTypeOverride = rec.manualTypeOverride;
            lane.manualCategoryOverride = rec.manualCategoryOverride;
            lane.detectedBpm = rec.effectiveBpm();
            lane.detectedKey = rec.detectedKey;
            lane.detectedKeyMode = rec.detectedKeyMode;
            lane.overrideKey = rec.overrideKey;
            lane.overrideKeyMode = rec.overrideKeyMode;
            lane.octaveShift = 0;
            lane.isTonal = rec.isTonal;
            lane.appliedTransposeSemitones = pitchOffset;
            lane.sliceMode = slMode;
            lane.cacheStatus = CacheStatus::Ready;
            lane.slices = prepared->slices;
            for (size_t b = 0; b < lane.waveformPreview.size(); ++b)
                lane.waveformPreview[b] = rec.waveformPreview[(b * rec.waveformPreview.size()) / lane.waveformPreview.size()];

            if (!hadPos)
            {
                computeDefaultOrbitalPosition(laneIdx, targetCount, lane.canvasX, lane.canvasY);
                lane.gravityWeight = gravityDistanceToWeight(lane.canvasX, lane.canvasY);
            }

            result.audioData[static_cast<size_t>(laneIdx)].record = rec;
            result.audioData[static_cast<size_t>(laneIdx)].rawAudio = rawBuf;
            result.audioData[static_cast<size_t>(laneIdx)].prepared = prepared;
            result.chosenPaths.push_back(file.getFullPathName());
            return true;
        }
        return false;
    };

    auto buildOrderedCandidates = [&](QuickLoadPool reqPool, QuickLoadTypeFilter reqType, int& outPending) {
        std::vector<SampleRecord> fresh;
        std::vector<SampleRecord> recent;
        for (const auto& rec : allRecords)
        {
            if (rec.analysisStatus == AnalysisStatus::Pending || rec.analysisStatus == AnalysisStatus::Analyzing)
            {
                ++outPending;
                continue;
            }
            if (!rec.matchesCategoryAndType(reqPool, reqType))
                continue;
            if (!juce::File(rec.filePath).existsAsFile())
                continue;
            if (settings.avoidRecent && isRecentPath(rec.filePath))
                recent.push_back(rec);
            else
                fresh.push_back(rec);
        }
        shuffleVec(fresh);
        shuffleVec(recent);
        std::vector<SampleRecord> ordered;
        ordered.reserve(fresh.size() + recent.size());
        ordered.insert(ordered.end(), fresh.begin(), fresh.end());
        ordered.insert(ordered.end(), recent.begin(), recent.end());
        return ordered;
    };

    int pendingCount = 0;
    if (settings.mode == LoadMode::QuickLoad)
    {
        auto candidates = buildOrderedCandidates(settings.pool, settings.typeFilter, pendingCount);
        size_t cursor = 0;
        int filledNew = 0;
        for (int laneIdx : unlockedSlots)
        {
            if (fillSlotFromPool(laneIdx, settings.pool, settings.typeFilter, candidates, cursor))
                ++filledNew;
        }
        if (slotsToFill > 0 && filledNew < slotsToFill)
        {
            result.valid = false;
            if (pendingCount > 0)
                result.notice = "Analyzing library (" + juce::String(pendingCount) + " left)...";
            else if (filledNew == 0)
                result.notice = "No matching samples";
            else
                result.notice = "Need " + juce::String(slotsToFill) + " matching samples, only " + juce::String(filledNew) + " available";
            return result;
        }
        result.valid = true;
        if (hasFrozenOutsideFilter)
            result.notice = "Frozen sources kept outside filter";
        return result;
    }

    // Mode B — Custom Mix: strict per-category composition (never substitute another category!)
    if (settings.preserveFrozen && frozenOutsideCustomMix > 0)
    {
        result.valid = false;
        result.notice = juce::String(frozenOutsideCustomMix) + " frozen source(s) conflict with Custom Mix";
        return result;
    }
    for (int r = 0; r < 4; ++r)
    {
        const auto& row = settings.customMix.categories[static_cast<size_t>(r)];
        if (settings.preserveFrozen && frozenMatchedPerRow[static_cast<size_t>(r)] > row.quantity)
        {
            result.valid = false;
            result.notice = "Frozen " + juce::String(soundCategoryLabel(row.category).data())
                + " exceeds requested quantity";
            return result;
        }
    }

    size_t slotCursor = 0;
    for (int r = 0; r < 4; ++r)
    {
        const auto& row = settings.customMix.categories[static_cast<size_t>(r)];
        const int neededForRow = std::max(0, row.quantity - (settings.preserveFrozen ? frozenMatchedPerRow[static_cast<size_t>(r)] : 0));
        if (neededForRow <= 0)
            continue;

        const auto reqPool = soundCategoryToQuickLoadPool(row.category);
        auto candidates = buildOrderedCandidates(reqPool, row.sampleType, pendingCount);
        size_t candCursor = 0;
        int filledRow = 0;
        for (int k = 0; k < neededForRow && slotCursor < unlockedSlots.size(); ++k)
        {
            if (fillSlotFromPool(unlockedSlots[slotCursor], reqPool, row.sampleType, candidates, candCursor))
            {
                ++slotCursor;
                ++filledRow;
            }
        }
        if (filledRow < neededForRow)
        {
            result.valid = false;
            const juce::String typeStr = (row.sampleType == QuickLoadTypeFilter::Loops)    ? "Loop"
                                       : (row.sampleType == QuickLoadTypeFilter::Phrases)  ? "Phrase"
                                       : (row.sampleType == QuickLoadTypeFilter::OneShots) ? "One Shot"
                                                                                           : "Sample";
            result.notice = "Need " + juce::String(neededForRow) + " "
                + juce::String(soundCategoryLabel(row.category).data()) + " " + typeStr
                + ", only " + juce::String(filledRow) + " available";
            return result;
        }
    }

    result.valid = true;
    return result;
}

void StarlightAudioProcessor::commitPreparedCombination(PreparedCombination combo, bool quantizeToBar)
{
    if (!combo.valid)
    {
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            quickLoadMessage = combo.notice;
        }
        quickLoadStatus.store(QuickLoadStatus::Error, std::memory_order_relaxed);
        return;
    }

    // Build preview sequence for the new combination while preserving locked steps
    std::array<SequenceStep, kSequenceLength> nextSteps;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        nextSteps = sequenceSteps;
        std::array<int, kMaxLanes> eligible {};
        std::array<double, kMaxLanes> weights {};
        int count = 0;
        for (int i = 0; i < kMaxLanes; ++i)
        {
            const auto& l = combo.lanes[static_cast<size_t>(i)];
            if (l.occupied && l.enabled && !l.mute)
            {
                eligible[static_cast<size_t>(count)] = i;
                weights[static_cast<size_t>(count)] = static_cast<double>(l.gravityWeight);
                ++count;
            }
        }
        int prevLane = -1;
        for (int s = 0; s < kSequenceLength; ++s)
        {
            auto& st = nextSteps[static_cast<size_t>(s)];
            st.stepIndex = s;
            st.division = relayConfig.relayRate;
            if (st.locked && st.laneIndex >= 0 && combo.lanes[static_cast<size_t>(st.laneIndex)].occupied)
            {
                prevLane = st.laneIndex;
                continue;
            }
            if (count == 0) { st.laneIndex = -1; continue; }
            int picked = eligible[static_cast<size_t>(s % count)];
            if (relayConfig.routingMode != RoutingMode::RoundRobin)
            {
                SeedRng rng(SeedRng::deriveStream(globalSeed, SeedRng::kDomainRelayLane, static_cast<uint64_t>(s)));
                if (relayConfig.routingMode == RoutingMode::SeededRandom)
                    picked = eligible[static_cast<size_t>(rng.nextInt(count))];
                else
                {
                    const int idx = rng.weightedIndex(weights.data(), count);
                    picked = idx >= 0 ? eligible[static_cast<size_t>(idx)] : eligible[0];
                }
            }
            if (relayConfig.antiRepeat && count > 1 && picked == prevLane)
                picked = eligible[static_cast<size_t>((s + 1) % count)];
            st.laneIndex = picked;
            const int nSl = std::max(1, static_cast<int>(combo.lanes[static_cast<size_t>(picked)].slices.size()));
            SeedRng srng(SeedRng::deriveStream(globalSeed ^ combo.lanes[static_cast<size_t>(picked)].laneSeedOffset,
                                               SeedRng::kDomainSlicePick, static_cast<uint64_t>(s) * 17ULL + static_cast<uint64_t>(picked)));
            st.sliceIndex = srng.nextInt(nSl);
            st.gateLength = relayConfig.gateLength;
            prevLane = picked;
        }
    }

    auto nextSnap = buildAudioSnapshotFromLanes(combo.lanes, combo.audioData, nextSteps);

    if (quantizeToBar && telemetry.isPlaying.load(std::memory_order_relaxed))
    {
        // Queue atomic audio swap for the next bar boundary (keep current combination playing until then!)
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            pendingBarCombo = std::move(combo);
            quickLoadMessage = pendingBarCombo->notice;
        }
        std::atomic_store_explicit(&queuedBarAudioSnapshot, nextSnap, std::memory_order_release);
        barSnapshotCommitted.store(false, std::memory_order_release);
        hasQueuedBarSnapshot.store(true, std::memory_order_release);
        quickLoadStatus.store(QuickLoadStatus::Queued, std::memory_order_relaxed);
        return;
    }

    // Immediate commit when transport is stopped
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        pushUndoSnapshot();
        lanes = combo.lanes;
        laneAudioData = combo.audioData;
        sequenceSteps = nextSteps;
        quickLoadMessage = combo.notice;
        for (const auto& p : combo.chosenPaths)
        {
            recentLoadedPaths.push_back(p);
            if (recentLoadedPaths.size() > 32)
                recentLoadedPaths.pop_front();
        }
    }
    publishAudioSnapshot();
    quickLoadStatus.store(QuickLoadStatus::Completed, std::memory_order_relaxed);
    completedFlashTicks.store(12, std::memory_order_relaxed); // ~1.2s brief confirmation
    schedulePrefetch();
}

void StarlightAudioProcessor::applyPendingBarCommitIfReady()
{
    if (!barSnapshotCommitted.exchange(false, std::memory_order_acq_rel))
        return;

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (pendingBarCombo.has_value())
        {
            pushUndoSnapshot();
            lanes = pendingBarCombo->lanes;
            laneAudioData = pendingBarCombo->audioData;
            quickLoadMessage = pendingBarCombo->notice;
            for (const auto& p : pendingBarCombo->chosenPaths)
            {
                recentLoadedPaths.push_back(p);
                if (recentLoadedPaths.size() > 32)
                    recentLoadedPaths.pop_front();
            }
            regeneratePreviewSequenceLocked();
            pendingBarCombo.reset();
        }
    }
    quickLoadStatus.store(QuickLoadStatus::Completed, std::memory_order_relaxed);
    completedFlashTicks.store(12, std::memory_order_relaxed);
    schedulePrefetch();
}

void StarlightAudioProcessor::schedulePrefetch()
{
    if (libraryScanner.getIndexedFiles().empty())
        return;

    const uint64_t pGen = prefetchGeneration.fetch_add(1) + 1;
    const auto settings = getQuickLoadSettings();
    const uint64_t seed = SeedRng::deriveStream(globalSeed, SeedRng::kDomainPerLane, libraryPickNonce.fetch_add(1) + 7919ULL);

    prefetchPool.addJob([this, settings, pGen, seed]() {
        auto combo = buildCombinationOffline(settings, pGen, seed, true);
        if (pGen != prefetchGeneration.load() || !combo.valid)
            return;
        std::lock_guard<std::mutex> lock(stateMutex);
        prefetchedCombo = std::move(combo);
    });
}

void StarlightAudioProcessor::triggerQuickLoad()
{
    if (libraryScanner.getIndexedFiles().empty())
    {
        quickLoadStatus.store(QuickLoadStatus::Unavailable, std::memory_order_relaxed);
        return;
    }

    const uint64_t reqGen = quickLoadGeneration.fetch_add(1) + 1;
    const auto settings = getQuickLoadSettings();
    const double curBpm = previewBpm.load();
    const uint64_t curLibRev = libraryRevision.load();

    // Check if we already have a matching valid prefetched combination ready!
    std::optional<PreparedCombination> readyPrefetch;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (prefetchedCombo.has_value() && prefetchedCombo->valid
            && prefetchedCombo->settings == settings
            && std::abs(prefetchedCombo->targetBpm - curBpm) < 0.05
            && prefetchedCombo->targetKey == targetKey
            && prefetchedCombo->targetKeyMode == targetKeyMode
            && prefetchedCombo->libraryRevision == curLibRev)
        {
            bool frozenMatch = true;
            for (int i = 0; i < kMaxLanes; ++i)
            {
                const bool curFrozen = settings.preserveFrozen && lanes[static_cast<size_t>(i)].occupied && lanes[static_cast<size_t>(i)].locked;
                if (curFrozen != prefetchedCombo->frozenMask[static_cast<size_t>(i)])
                {
                    frozenMatch = false;
                    break;
                }
            }
            if (frozenMatch)
            {
                readyPrefetch = std::move(prefetchedCombo);
                prefetchedCombo.reset();
            }
        }
    }

    if (readyPrefetch.has_value())
    {
        commitPreparedCombination(std::move(*readyPrefetch), true);
        return;
    }

    quickLoadStatus.store(QuickLoadStatus::Preparing, std::memory_order_relaxed);
    const uint64_t seed = SeedRng::deriveStream(globalSeed, SeedRng::kDomainPerLane, libraryPickNonce.fetch_add(1));

    importPool.addJob([this, settings, reqGen, seed]() {
        auto combo = buildCombinationOffline(settings, reqGen, seed, false);
        // Coalesce/discard if a newer Quick Load request arrived while preparing
        if (reqGen != quickLoadGeneration.load())
            return;
        commitPreparedCombination(std::move(combo), true);
    });
}

void StarlightAudioProcessor::populateLanesFromLibrary(int desiredCount, int filterMode)
{
    auto s = getQuickLoadSettings();
    s.sourceCount = std::clamp(desiredCount, 1, kMaxLanes);
    s.pool = static_cast<QuickLoadPool>(std::clamp(filterMode, 0, 4));
    setQuickLoadSettings(s);
    triggerQuickLoad();
}

void StarlightAudioProcessor::removeLane(int laneIndex)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes)
        return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        auto& l = lanes[static_cast<size_t>(laneIndex)];
        l = SourceLaneState{};
        l.laneIndex = laneIndex;
        laneAudioData[static_cast<size_t>(laneIndex)] = RawSampleEntry{};
        for (auto& s : sequenceSteps)
            if (s.laneIndex == laneIndex)
                s.laneIndex = -1;
        regeneratePreviewSequenceLocked();
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLaneCanvasPosition(int laneIndex, float normX, float normY)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes)
        return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        auto& l = lanes[static_cast<size_t>(laneIndex)];
        l.canvasX = std::clamp(normX, -0.95f, 0.95f);
        l.canvasY = std::clamp(normY, -0.95f, 0.95f);
        l.gravityWeight = gravityDistanceToWeight(l.canvasX, l.canvasY);
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLaneMute(int laneIndex, bool mute)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].mute = mute;
        regeneratePreviewSequenceLocked();
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLaneSolo(int laneIndex, bool solo)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].solo = solo;
        regeneratePreviewSequenceLocked();
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLaneLock(int laneIndex, bool locked)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].locked = locked;
    }
    invalidatePrefetch();
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLaneCategory(int laneIndex, PoolCategory cat)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    juce::String path;
    int soundCatOverride = (cat == PoolCategory::Drum)    ? static_cast<int>(SoundCategory::Drums)
                         : (cat == PoolCategory::Texture) ? static_cast<int>(SoundCategory::Texture)
                                                          : static_cast<int>(SoundCategory::Melodic);
    int curTypeOverride = -1;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        auto& l = lanes[static_cast<size_t>(laneIndex)];
        auto& rec = laneAudioData[static_cast<size_t>(laneIndex)].record;
        l.category = cat;
        l.soundCategory = static_cast<SoundCategory>(soundCatOverride);
        l.manualCategoryOverride = soundCatOverride;
        rec.overrideCategory = static_cast<int>(cat);
        rec.manualCategoryOverride = soundCatOverride;
        curTypeOverride = rec.manualTypeOverride;
        path = l.filePath;
    }
    if (path.isNotEmpty())
        libraryScanner.setManualOverride(path, curTypeOverride, soundCatOverride);
    invalidatePrefetch();
    requestCacheForLane(laneIndex);
}

void StarlightAudioProcessor::setLaneClassificationOverride(int laneIndex, int typeOverride, int categoryOverride)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    juce::String path;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        auto& l = lanes[static_cast<size_t>(laneIndex)];
        auto& rec = laneAudioData[static_cast<size_t>(laneIndex)].record;
        rec.manualTypeOverride = (typeOverride >= 0 && typeOverride <= 3) ? typeOverride : -1;
        rec.manualCategoryOverride = (categoryOverride >= 0 && categoryOverride <= 4) ? categoryOverride : -1;
        rec.overrideCategory = (rec.manualCategoryOverride >= 0) ? static_cast<int>(soundCategoryToPool(static_cast<SoundCategory>(rec.manualCategoryOverride))) : -1;
        l.manualTypeOverride = rec.manualTypeOverride;
        l.manualCategoryOverride = rec.manualCategoryOverride;
        l.sampleType = rec.effectiveSampleType();
        l.soundCategory = rec.effectiveSoundCategory();
        l.category = rec.effectiveCategory();
        path = l.filePath;
    }
    if (path.isNotEmpty())
        libraryScanner.setManualOverride(path, typeOverride, categoryOverride);
    invalidatePrefetch();
    requestCacheForLane(laneIndex);
}

void StarlightAudioProcessor::reanalyzeLaneSample(int laneIndex)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    juce::File file;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        file = juce::File(lanes[static_cast<size_t>(laneIndex)].filePath);
    }
    if (!file.existsAsFile())
        return;

    libraryScanner.reanalyzeFileAsync(file, [this, laneIndex](SampleRecord rec) {
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            if (laneIndex >= 0 && laneIndex < kMaxLanes && lanes[static_cast<size_t>(laneIndex)].filePath == rec.filePath)
            {
                auto& l = lanes[static_cast<size_t>(laneIndex)];
                l.sampleType = rec.effectiveSampleType();
                l.soundCategory = rec.effectiveSoundCategory();
                l.category = rec.effectiveCategory();
                l.sampleTypeConfidence = rec.sampleTypeConfidence;
                l.categoryConfidence = rec.categoryConfidence;
                l.classificationEvidence = rec.classificationEvidence;
                l.manualTypeOverride = rec.manualTypeOverride;
                l.manualCategoryOverride = rec.manualCategoryOverride;
                l.detectedBpm = rec.effectiveBpm();
                l.detectedKey = rec.detectedKey;
                l.detectedKeyMode = rec.detectedKeyMode;
                l.isTonal = rec.isTonal;
                laneAudioData[static_cast<size_t>(laneIndex)].record = rec;
            }
        }
        invalidatePrefetch();
        requestCacheForLane(laneIndex);
    });
}

void StarlightAudioProcessor::setLaneKeyOverride(int laneIndex, int keyMinus1To11, int modeMinus1To1)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    juce::String path;
    int clampedK = -1;
    int clampedM = -1;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        clampedK = std::clamp(keyMinus1To11, -1, 11);
        clampedM = std::clamp(modeMinus1To1, -1, 1);
        auto& l = lanes[static_cast<size_t>(laneIndex)];
        auto& rec = laneAudioData[static_cast<size_t>(laneIndex)].record;
        l.overrideKey = clampedK;
        l.overrideKeyMode = clampedM;
        rec.overrideKey = clampedK;
        rec.overrideKeyMode = clampedM;
        if (clampedK >= 0)
        {
            l.isTonal = true;
            rec.isTonal = true;
        }
        path = l.filePath;
    }
    if (path.isNotEmpty())
        libraryScanner.setManualKeyOverride(path, clampedK, clampedM);
    invalidatePrefetch();
    requestCacheForLane(laneIndex);
}

void StarlightAudioProcessor::setLaneOctaveShift(int laneIndex, int octMinus1ToPlus1)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].octaveShift = std::clamp(octMinus1ToPlus1, -1, 1);
    }
    requestCacheForLane(laneIndex);
}

void StarlightAudioProcessor::alignPoolToLaneKey(int laneIndex)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    int effKey = -1;
    KeyMode effMode = KeyMode::Major;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        const auto& rec = laneAudioData[static_cast<size_t>(laneIndex)].record;
        effKey = rec.effectiveKey();
        effMode = rec.effectiveKeyMode();
    }
    if (effKey >= 0)
        setTargetKeyAndMode(effKey, effMode);
}

void StarlightAudioProcessor::setLaneSliceMode(int laneIndex, SliceMode mode)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].sliceMode = mode;
    }
    requestCacheForLane(laneIndex);
}

void StarlightAudioProcessor::setLaneGainDb(int laneIndex, float db)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].gainDb = std::clamp(db, -24.0f, 6.0f);
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLanePan(int laneIndex, float pan)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].pan = std::clamp(pan, -1.0f, 1.0f);
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLaneFilterCutoff(int laneIndex, float hz)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].filterCutoffHz = std::clamp(hz, 80.0f, 20000.0f);
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLaneTextureMod(int laneIndex, float amount)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].textureMod = std::clamp(amount, 0.0f, 1.0f);
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLaneSliceStart(int laneIndex, float norm)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].sliceStartNorm = std::clamp(norm, 0.0f, 1.0f);
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setLaneTriggerProb(int laneIndex, float prob)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lanes[static_cast<size_t>(laneIndex)].triggerProbability = std::clamp(prob, 0.0f, 1.0f);
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::pushUndoSnapshot()
{
    UndoEntry e;
    e.globalSeed = globalSeed;
    e.relay = relayConfig;
    e.steps = sequenceSteps;
    e.lanes = lanes;
    e.audioData = laneAudioData;
    undoStack.push_back(std::move(e));
    if (undoStack.size() > 32)
        undoStack.pop_front();
    redoStack.clear();
}

void StarlightAudioProcessor::triggerGlobalCollision()
{
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        pushUndoSnapshot();
        if (!seedLocked)
        {
            SplitMix64 sm(globalSeed ^ (collisionCount + 1) * 0x9e3779b97f4a7c15ULL);
            uint64_t nextSeed = sm.next() % 999999ULL + 1ULL;
            if (nextSeed == globalSeed)
                nextSeed = (nextSeed % 999998ULL) + 1ULL;
            globalSeed = nextSeed;
        }
        // Also roll unlocked per-lane slice offsets so Collide creates immediate sonic variety
        for (int i = 0; i < kMaxLanes; ++i)
        {
            auto& l = lanes[static_cast<size_t>(i)];
            if (l.occupied && !l.locked)
            {
                SplitMix64 lsm(globalSeed ^ l.laneSeedOffset ^ (static_cast<uint64_t>(i + 1) * 0x517cc1b727220a95ULL));
                l.laneSeedOffset = lsm.next();
            }
        }
        ++collisionCount;
        regeneratePreviewSequenceLocked();
    }
    // Clear live step telemetry immediately so Collage Flow reflects the new sequence WITHOUT needing to pause!
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::triggerLaneCollision(int laneIndex)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        auto& l = lanes[static_cast<size_t>(laneIndex)];
        if (l.locked) return;
        pushUndoSnapshot();
        SplitMix64 sm(l.laneSeedOffset ^ globalSeed ^ (collisionCount + 17));
        l.laneSeedOffset = sm.next();
        ++collisionCount;
        regeneratePreviewSequenceLocked();
    }
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::triggerStepReroll(int stepIndex)
{
    if (stepIndex < 0 || stepIndex >= kSequenceLength) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        auto& s = sequenceSteps[static_cast<size_t>(stepIndex)];
        if (s.locked) return;
        pushUndoSnapshot();
        std::vector<int> active;
        for (int i = 0; i < kMaxLanes; ++i)
            if (lanes[static_cast<size_t>(i)].occupied && !lanes[static_cast<size_t>(i)].mute)
                active.push_back(i);
        if (!active.empty())
        {
            SeedRng rng(SeedRng::deriveStream(globalSeed, SeedRng::kDomainSlicePick,
                                              static_cast<uint64_t>(stepIndex) + (++collisionCount) * 31ULL));
            s.laneIndex = active[static_cast<size_t>(rng.nextInt(static_cast<int>(active.size())))];
            const int numSlices = std::max(1, static_cast<int>(lanes[static_cast<size_t>(s.laneIndex)].slices.size()));
            s.sliceIndex = rng.nextInt(numSlices);
        }
    }
    telemetry.recentStepLane[static_cast<size_t>(stepIndex)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::toggleStepLock(int stepIndex)
{
    if (stepIndex < 0 || stepIndex >= kSequenceLength) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        sequenceSteps[static_cast<size_t>(stepIndex)].locked = !sequenceSteps[static_cast<size_t>(stepIndex)].locked;
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setStepAssignment(int stepIndex, int laneIndex, int sliceIndex, float gateLength)
{
    if (stepIndex < 0 || stepIndex >= kSequenceLength) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        auto& s = sequenceSteps[static_cast<size_t>(stepIndex)];
        s.laneIndex = std::clamp(laneIndex, -1, kMaxLanes - 1);
        s.sliceIndex = std::max(0, sliceIndex);
        s.gateLength = std::clamp(gateLength, 0.01f, 1.0f);
        s.locked = true;
    }
    telemetry.recentStepLane[static_cast<size_t>(stepIndex)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setRelayEnabled(bool enabled)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.relayEnabled = enabled; }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setRoutingMode(RoutingMode mode)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.routingMode = mode; regeneratePreviewSequenceLocked(); }
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setRelayRate(DivisionId div)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.relayRate = div; regeneratePreviewSequenceLocked(); }
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setAntiRepeat(bool enabled)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.antiRepeat = enabled; regeneratePreviewSequenceLocked(); }
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setTransitionPolicy(TransitionPolicy policy)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.transitionPolicy = policy; }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setCrossfadeMs(float ms)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.crossfadeMs = std::clamp(ms, 3.0f, 10.0f); }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setGateLength(float gate01)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.gateLength = std::clamp(gate01, 0.01f, 1.0f); }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setSwing(float swing01)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.swing = std::clamp(swing01, 0.0f, 1.0f); }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setDensity(float density01)
{
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        relayConfig.density = std::clamp(density01, 0.10f, 1.0f);
        regeneratePreviewSequenceLocked();
    }
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setChaos(float chaos01)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.chaos = std::clamp(chaos01, 0.0f, 1.0f); }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setTargetKey(int key0to11)
{
    setTargetKeyAndMode(key0to11, targetKeyMode);
}

void StarlightAudioProcessor::setTargetKeyAndMode(int key0to11, KeyMode mode)
{
    const int clamped = std::clamp(key0to11, 0, 11);
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        targetKey = clamped;
        targetKeyMode = mode;
    }
    if (auto* p = apvts.getParameter("target_key"))
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(clamped)));

    invalidatePrefetch();
    for (int i = 0; i < kMaxLanes; ++i)
    {
        bool shouldRecache = false;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            const auto& l = lanes[static_cast<size_t>(i)];
            const auto& rec = laneAudioData[static_cast<size_t>(i)].record;
            shouldRecache = l.occupied && rec.shouldFollowTargetKey(l.category);
        }
        if (shouldRecache)
            requestCacheForLane(i);
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setGlobalSeed(uint64_t seed)
{
    { std::lock_guard<std::mutex> lock(stateMutex); globalSeed = seed; regeneratePreviewSequenceLocked(); }
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setSeedLocked(bool locked)
{
    { std::lock_guard<std::mutex> lock(stateMutex); seedLocked = locked; }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setAllowChromaticPitchMod(bool allow)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.allowChromaticPitchMod = allow; }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setDiscreteRateMask(uint32_t mask)
{
    { std::lock_guard<std::mutex> lock(stateMutex); relayConfig.discreteRateMod.allowedMask = mask; }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setPreviewPlaying(bool playing)
{
    if (playing && !previewPlaying.load())
        internalPreviewPpq = 0.0;
    previewPlaying.store(playing);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::setPreviewBpm(double bpm)
{
    previewBpm.store(std::clamp(bpm, 40.0, 240.0));
    invalidatePrefetch();
    for (int i = 0; i < kMaxLanes; ++i)
        if (lanes[static_cast<size_t>(i)].occupied)
            requestCacheForLane(i);
}

void StarlightAudioProcessor::updateLfoConfig(int lfoIndex, const LfoConfig& cfg)
{
    if (lfoIndex < 0 || lfoIndex >= kNumLfos) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        lfoConfigs[static_cast<size_t>(lfoIndex)] = cfg;
        lfoConfigs[static_cast<size_t>(lfoIndex)].id = lfoIndex;
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::triggerLfoManualRetrigger(int lfoIndex)
{
    if (lfoIndex < 0 || lfoIndex >= kNumLfos) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        ++lfoConfigs[static_cast<size_t>(lfoIndex)].manualRetriggerCounter;
    }
    publishAudioSnapshot();
}

int StarlightAudioProcessor::addOrUpdateModRoute(int lfoId, ModDestId dest, int laneIndex, float amount, bool bipolar)
{
    int idx = -1;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        idx = modMatrix.addOrUpdateRoute(lfoId, dest, laneIndex, amount, bipolar);
    }
    publishAudioSnapshot();
    return idx;
}

void StarlightAudioProcessor::removeModRoute(int routeIndex)
{
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        modMatrix.removeRoute(routeIndex);
    }
    publishAudioSnapshot();
}

void StarlightAudioProcessor::saveVariation(int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= kNumVariations) return;
    std::lock_guard<std::mutex> lock(stateMutex);
    auto& v = variations[static_cast<size_t>(slotIndex)];
    v.populated = true;
    v.hasSavedPositions = true;
    v.globalSeed = globalSeed;
    v.relay = relayConfig;
    v.steps = sequenceSteps;
    for (int i = 0; i < kMaxLanes; ++i)
    {
        v.laneLocks[static_cast<size_t>(i)] = lanes[static_cast<size_t>(i)].locked;
        v.laneCanvasX[static_cast<size_t>(i)] = lanes[static_cast<size_t>(i)].canvasX;
        v.laneCanvasY[static_cast<size_t>(i)] = lanes[static_cast<size_t>(i)].canvasY;
    }
}

void StarlightAudioProcessor::recallVariation(int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= kNumVariations) return;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        const auto& v = variations[static_cast<size_t>(slotIndex)];
        if (!v.populated) return;
        pushUndoSnapshot();
        globalSeed = v.globalSeed;
        relayConfig = v.relay;
        sequenceSteps = v.steps;
        if (v.hasSavedPositions)
        {
            for (int i = 0; i < kMaxLanes; ++i)
            {
                lanes[static_cast<size_t>(i)].locked = v.laneLocks[static_cast<size_t>(i)];
                lanes[static_cast<size_t>(i)].canvasX = v.laneCanvasX[static_cast<size_t>(i)];
                lanes[static_cast<size_t>(i)].canvasY = v.laneCanvasY[static_cast<size_t>(i)];
                lanes[static_cast<size_t>(i)].gravityWeight = gravityDistanceToWeight(
                    lanes[static_cast<size_t>(i)].canvasX, lanes[static_cast<size_t>(i)].canvasY);
            }
        }
        ++collisionCount;
    }
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    publishAudioSnapshot();
}

void StarlightAudioProcessor::clearVariation(int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= kNumVariations) return;
    std::lock_guard<std::mutex> lock(stateMutex);
    variations[static_cast<size_t>(slotIndex)].populated = false;
}

bool StarlightAudioProcessor::canUndo() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return !undoStack.empty();
}

bool StarlightAudioProcessor::canRedo() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return !redoStack.empty();
}

void StarlightAudioProcessor::undo()
{
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (undoStack.empty()) return;
        UndoEntry cur;
        cur.globalSeed = globalSeed;
        cur.relay = relayConfig;
        cur.steps = sequenceSteps;
        cur.lanes = lanes;
        cur.audioData = laneAudioData;
        redoStack.push_back(std::move(cur));

        auto prev = std::move(undoStack.back());
        undoStack.pop_back();
        globalSeed = prev.globalSeed;
        relayConfig = prev.relay;
        sequenceSteps = prev.steps;
        lanes = std::move(prev.lanes);
        laneAudioData = std::move(prev.audioData);
        ++collisionCount;
    }
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    invalidatePrefetch();
    publishAudioSnapshot();
}

void StarlightAudioProcessor::redo()
{
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (redoStack.empty()) return;
        UndoEntry cur;
        cur.globalSeed = globalSeed;
        cur.relay = relayConfig;
        cur.steps = sequenceSteps;
        cur.lanes = lanes;
        cur.audioData = laneAudioData;
        undoStack.push_back(std::move(cur));

        auto next = std::move(redoStack.back());
        redoStack.pop_back();
        globalSeed = next.globalSeed;
        relayConfig = next.relay;
        sequenceSteps = next.steps;
        lanes = std::move(next.lanes);
        laneAudioData = std::move(next.audioData);
        ++collisionCount;
    }
    for (int s = 0; s < kSequenceLength; ++s)
        telemetry.recentStepLane[static_cast<size_t>(s)].store(-1, std::memory_order_relaxed);
    invalidatePrefetch();
    publishAudioSnapshot();
}

void StarlightAudioProcessor::auditionLane(int laneIndex)
{
    if (laneIndex < 0 || laneIndex >= kMaxLanes) return;
    // Solo-audition via preview playback if not already playing
    if (!previewPlaying.load())
        setPreviewPlaying(true);
}

void StarlightAudioProcessor::exportCollageWavAsync(const juce::File& file, int numBars, std::function<void(bool)> onDone)
{
    auto snap = std::atomic_load_explicit(&activeAudioSnapshot, std::memory_order_acquire);
    const double bpm = previewBpm.load();
    const double sr = currentSampleRate;
    exportPool.addJob([file, snap, bpm, sr, numBars, onDone = std::move(onDone)]() {
        const bool ok = Exporter::exportWav(file, snap, bpm, sr, numBars);
        if (onDone)
            juce::MessageManager::callAsync([onDone, ok]() { onDone(ok); });
    });
}

void StarlightAudioProcessor::exportCollageMidiAsync(const juce::File& file, int numBars, std::function<void(bool)> onDone)
{
    auto snap = std::atomic_load_explicit(&activeAudioSnapshot, std::memory_order_acquire);
    const double bpm = previewBpm.load();
    exportPool.addJob([file, snap, bpm, numBars, onDone = std::move(onDone)]() {
        const bool ok = Exporter::exportMidi(file, snap, bpm, numBars);
        if (onDone)
            juce::MessageManager::callAsync([onDone, ok]() { onDone(ok); });
    });
}

StarlightAudioProcessor::UiStateCopy StarlightAudioProcessor::getUiStateCopy() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    UiStateCopy c;
    c.globalSeed = globalSeed;
    c.seedLocked = seedLocked;
    c.targetKey = targetKey;
    c.targetKeyMode = targetKeyMode;
    c.relay = relayConfig;
    c.lfos = lfoConfigs;
    c.modMatrix = modMatrix;
    c.lanes = lanes;
    c.steps = sequenceSteps;
    c.variations = variations;
    c.collisionCount = collisionCount;
    return c;
}

int StarlightAudioProcessor::getActiveLaneCount() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    int n = 0;
    for (const auto& l : lanes)
        if (l.occupied) ++n;
    return n;
}

void StarlightAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    std::unique_ptr<juce::XmlElement> xml;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        xml = serializeStateToXml(globalSeed, seedLocked, targetKey, relayConfig,
                                  lfoConfigs, modMatrix, lanes, sequenceSteps, variations);
    }
    const auto ql = getQuickLoadSettings();
    xml->setAttribute("targetKeyMode", static_cast<int>(targetKeyMode));
    xml->setAttribute("loadMode", static_cast<int>(ql.mode));
    xml->setAttribute("quickLoadCount", ql.sourceCount);
    xml->setAttribute("quickLoadTypeFilter", static_cast<int>(ql.typeFilter));
    xml->setAttribute("quickLoadPool", static_cast<int>(ql.pool));
    xml->setAttribute("quickLoadPreserveFrozen", ql.preserveFrozen);
    xml->setAttribute("quickLoadAvoidRecent", ql.avoidRecent);
    for (int r = 0; r < 4; ++r)
    {
        xml->setAttribute("customMixType" + juce::String(r), static_cast<int>(ql.customMix.categories[static_cast<size_t>(r)].sampleType));
        xml->setAttribute("customMixQty" + juce::String(r), ql.customMix.categories[static_cast<size_t>(r)].quantity);
    }
    auto* foldersEl = xml->createNewChildElement("libraryFolders");
    for (const auto& f : libraryScanner.getWatchedFolders())
    {
        auto* fe = foldersEl->createNewChildElement("folder");
        fe->setAttribute("path", f.getFullPathName());
    }
    copyXmlToBinary(*xml, destData);
}

void StarlightAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml)
        return;

    std::vector<std::pair<int, juce::File>> filesToReload;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (!deserializeStateFromXml(*xml, globalSeed, seedLocked, targetKey, relayConfig,
                                     lfoConfigs, modMatrix, lanes, sequenceSteps, variations))
            return;

        // Restore targetKeyMode BEFORE reloading files so pitch-shift caches use the saved Major/Minor mode!
        targetKeyMode = static_cast<KeyMode>(std::clamp(xml->getIntAttribute("targetKeyMode", 0), 0, 1));

        for (int i = 0; i < kMaxLanes; ++i)
        {
            const auto& l = lanes[static_cast<size_t>(i)];
            if (l.occupied && l.filePath.isNotEmpty())
            {
                juce::File f(l.filePath);
                if (f.existsAsFile())
                    filesToReload.emplace_back(i, f);
                else
                    lanes[static_cast<size_t>(i)].cacheStatus = CacheStatus::Missing;
            }
        }
    }

    for (const auto& [laneIdx, file] : filesToReload)
        importAudioFile(file, laneIdx, true);

    QuickLoadSettings ql;
    ql.mode = static_cast<LoadMode>(std::clamp(xml->getIntAttribute("loadMode", 0), 0, 1));
    ql.sourceCount = std::clamp(xml->getIntAttribute("quickLoadCount", xml->getIntAttribute("autoImportCount", 4)), 1, kMaxLanes);
    ql.typeFilter = static_cast<QuickLoadTypeFilter>(std::clamp(xml->getIntAttribute("quickLoadTypeFilter", 0), 0, 3));
    ql.pool = static_cast<QuickLoadPool>(std::clamp(xml->getIntAttribute("quickLoadPool", 0), 0, 4));
    ql.preserveFrozen = xml->getBoolAttribute("quickLoadPreserveFrozen", true);
    ql.avoidRecent = xml->getBoolAttribute("quickLoadAvoidRecent", true);
    for (int r = 0; r < 4; ++r)
    {
        const int defType = static_cast<int>(ql.customMix.categories[static_cast<size_t>(r)].sampleType);
        const int defQty  = ql.customMix.categories[static_cast<size_t>(r)].quantity;
        ql.customMix.categories[static_cast<size_t>(r)].sampleType = static_cast<QuickLoadTypeFilter>(
            std::clamp(xml->getIntAttribute("customMixType" + juce::String(r), defType), 0, 3));
        ql.customMix.categories[static_cast<size_t>(r)].quantity = std::clamp(
            xml->getIntAttribute("customMixQty" + juce::String(r), defQty), 0, kMaxLanes);
    }
    setQuickLoadSettings(ql);

    if (auto* foldersEl = xml->getChildByName("libraryFolders"))
    {
        for (auto* fe : foldersEl->getChildIterator())
        {
            juce::File dir(fe->getStringAttribute("path"));
            if (dir.isDirectory())
                addLibraryFolder(dir, false);
        }
    }

    publishAudioSnapshot();
}

juce::AudioProcessorEditor* StarlightAudioProcessor::createEditor()
{
    return new StarlightAudioProcessorEditor(*this);
}

} // namespace starlight

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new starlight::StarlightAudioProcessor();
}
