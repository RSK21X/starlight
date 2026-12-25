#include "dsp/RelayArbiter.h"
#include <algorithm>
#include <bitset>
#include <cmath>

namespace starlight
{

void RelayArbiter::prepare(double sampleRate, int /*maxBlockSize*/) noexcept
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    lfoEngine.prepare(sr);
    voicePlayer.prepare(sr);
    reset();
}

void RelayArbiter::reset() noexcept
{
    lfoEngine.reset();
    voicePlayer.stopAll();
    wasPlaying = false;
    lastPpq = -1.0;
    nextStepPpq = 0.0;
    currentStepCounter = 0;
    roundRobinCursor = 0;
    previousLane = -1;
    lastObservedSeed = 0;
    lastObservedCollisionCount = 0;
}

int RelayArbiter::selectLane(int64_t stepCounter,
                             const AudioEngineSnapshot& snapshot,
                             const std::array<int, kMaxLanes>& eligibleLanes,
                             int eligibleCount,
                             const std::array<double, kMaxLanes>& effectiveWeights) noexcept
{
    if (eligibleCount <= 0)
        return -1;
    if (eligibleCount == 1)
        return eligibleLanes[0];

    const auto mode = snapshot.relay.routingMode;
    const bool applyAntiRepeat = snapshot.relay.antiRepeat && (eligibleCount > 1) && (previousLane >= 0);

    // Build filtered candidate list if Anti-Repeat is active (single bounded pass, never an unbounded retry loop)
    std::array<int, kMaxLanes> candidates {};
    std::array<double, kMaxLanes> candWeights {};
    int candCount = 0;

    for (int i = 0; i < eligibleCount; ++i)
    {
        const int lane = eligibleLanes[static_cast<size_t>(i)];
        if (applyAntiRepeat && lane == previousLane)
            continue;
        candidates[static_cast<size_t>(candCount)] = lane;
        candWeights[static_cast<size_t>(candCount)] = effectiveWeights[static_cast<size_t>(lane)];
        ++candCount;
    }

    if (candCount <= 0)
    {
        // Fallback if somehow all were filtered
        candidates = eligibleLanes;
        candCount = eligibleCount;
        for (int i = 0; i < candCount; ++i)
            candWeights[static_cast<size_t>(i)] = effectiveWeights[static_cast<size_t>(candidates[static_cast<size_t>(i)])];
    }

    const int stepInPattern = static_cast<int>(((stepCounter % static_cast<int64_t>(kSequenceLength)) + kSequenceLength) % kSequenceLength);

    if (mode == RoutingMode::RoundRobin)
    {
        // Stable sequential order across eligible lanes, rotated deterministically by globalSeed on Collide
        const int seedOffset = static_cast<int>(snapshot.globalSeed % static_cast<uint64_t>(eligibleCount));
        const int idx = (stepInPattern + seedOffset) % eligibleCount;
        int picked = eligibleLanes[static_cast<size_t>(idx)];
        if (applyAntiRepeat && picked == previousLane)
            picked = eligibleLanes[static_cast<size_t>((idx + 1) % eligibleCount)];
        roundRobinCursor = (idx + 1) % eligibleCount;
        return picked;
    }

    // Use 16-step musical pattern index so each Seed forms a memorable, repeatable groove matching Collage Flow
    const uint64_t streamSeed = SeedRng::deriveStream(
        snapshot.globalSeed, SeedRng::kDomainRelayLane, static_cast<uint64_t>(stepInPattern));
    SeedRng rng(streamSeed);

    if (mode == RoutingMode::SeededRandom)
    {
        // Unweighted deterministic selection: Gravity does NOT affect Seeded Random mode.
        return candidates[static_cast<size_t>(rng.nextInt(candCount))];
    }

    // PoolWeighted Relay mode: Gravity + LFO SourceWeight modulation
    const int wIdx = rng.weightedIndex(candWeights.data(), candCount);
    return wIdx >= 0 ? candidates[static_cast<size_t>(wIdx)] : candidates[0];
}

void RelayArbiter::handleStepBoundary(int64_t stepCounter,
                                      double stepPpq,
                                      double stepDurationQ,
                                      int stepDurationSamples,
                                      const AudioEngineSnapshot& snapshot,
                                      const TransportInfo& transport,
                                      VisualTelemetry* telemetry,
                                      DivisionId& outNextDivision) noexcept
{
    const auto& lfoVals = lfoEngine.getValues();

    // 1. Resolve next discrete Relay Rate at this musical boundary (with quantization & hysteresis)
    const float rateMod = snapshot.modMatrix.computeModulation(ModDestId::RelayRate, -1, lfoVals);
    outNextDivision = lfoEngine.resolveDiscreteDivision(
        snapshot.relay.relayRate, rateMod, snapshot.relay.discreteRateMod);

    // 2. Build eligible source set & check Solo state
    bool anySolo = false;
    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& l = snapshot.lanes[static_cast<size_t>(i)];
        if (l.occupied && l.enabled && l.solo)
        {
            anySolo = true;
            break;
        }
    }

    std::array<int, kMaxLanes> eligibleLanes {};
    std::array<double, kMaxLanes> effectiveWeights {};
    int eligibleCount = 0;

    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& l = snapshot.lanes[static_cast<size_t>(i)];
        const bool soloOk = !anySolo || l.solo;
        const bool hasAudio = (l.buffer != nullptr && l.buffer->audio.getNumSamples() > 0 && !l.buffer->slices.empty());
        const bool isEligible = l.occupied && l.enabled && !l.mute && soloOk && hasAudio;

        // Effective weight for Pool-Weighted Relay & telemetry
        const float wMod = snapshot.modMatrix.computeModulation(ModDestId::SourceWeight, i, lfoVals);
        const float effW = std::clamp(l.gravityWeight + wMod * 0.5f, 0.02f, 1.0f);
        effectiveWeights[static_cast<size_t>(i)] = static_cast<double>(effW);

        if (telemetry != nullptr)
            telemetry->laneEffectiveWeight[static_cast<size_t>(i)].store(effW, std::memory_order_relaxed);

        if (isEligible)
            eligibleLanes[static_cast<size_t>(eligibleCount++)] = i;
    }

    const int stepInBar = static_cast<int>(stepCounter % static_cast<int64_t>(kSequenceLength));

    if (eligibleCount == 0)
    {
        // No eligible sources -> output silence (choke outgoing if relay mode)
        if (snapshot.relay.relayEnabled)
            voicePlayer.stopAll();
        if (telemetry != nullptr)
        {
            telemetry->activeLane.store(-1, std::memory_order_relaxed);
            telemetry->activeStep.store(stepInBar, std::memory_order_relaxed);
            telemetry->recentStepLane[static_cast<size_t>(stepInBar)].store(-1, std::memory_order_relaxed);
            telemetry->stepTriggerCount.fetch_add(1, std::memory_order_relaxed);
        }
        return;
    }

    // Effective Gate Length (1% .. 100%)
    const float gateMod = snapshot.modMatrix.computeModulation(ModDestId::GateLength, -1, lfoVals);
    const float effGate = std::clamp(snapshot.relay.gateLength + gateMod * 0.5f, 0.01f, 1.0f);
    if (telemetry != nullptr)
    {
        telemetry->effectiveGateLength.store(effGate, std::memory_order_relaxed);
        telemetry->effectiveDivision.store(static_cast<int>(outNextDivision), std::memory_order_relaxed);
    }

    auto triggerLaneVoice = [&](int laneIdx, int forcedSliceIdx, float stepGate) {
        const auto& lane = snapshot.lanes[static_cast<size_t>(laneIdx)];
        const auto& buf = *lane.buffer;
        const int numSlices = static_cast<int>(buf.slices.size());
        if (numSlices <= 0)
            return;

        // Trigger probability check (including Texture pool gating & LFO TriggerProbability modulation)
        const float probMod = snapshot.modMatrix.computeModulation(ModDestId::TriggerProbability, laneIdx, lfoVals);
        const float effProb = std::clamp(lane.triggerProbability + probMod * 0.5f, 0.0f, 1.0f);
        if (effProb < 0.999f)
        {
            const uint64_t pSeed = SeedRng::deriveStream(
                snapshot.globalSeed ^ lane.laneSeedOffset, SeedRng::kDomainTriggerPrb, static_cast<uint64_t>(stepInBar));
            SeedRng prng(pSeed);
            if (prng.nextFloat01() > effProb)
                return;
        }

        // Select slice start position deterministically per step:
        // - By default (Slice Start == 0 & no LFO override), every unlocked step picks a deterministic
        //   randomized slice start across the entire loop so samples NEVER sound stuck on a fixed start!
        // - When the user drags Slice Start (> 0.01) or modulates SlicePosition, it anchors around effPos
        //   and spreads around it according to Chaos.
        // - Automatically skips near-silent slices so the collage never drops out unexpectedly.
        int sliceIdx = forcedSliceIdx;
        if (sliceIdx < 0)
        {
            const float posMod = snapshot.modMatrix.computeModulation(ModDestId::SlicePosition, laneIdx, lfoVals);
            const float effPos = std::clamp(lane.sliceStartNorm + posMod * 0.5f, 0.0f, 0.999f);
            const bool userPinnedStart = (lane.sliceStartNorm > 0.01f) || (std::abs(posMod) > 0.01f);

            int baseSlice = 0;
            if (!userPinnedStart && numSlices > 1)
            {
                // True unconstrained deterministic random slice start across the entire loop
                // (Frozen lanes keep their laneSeedOffset stable across Collides, rather than collapsing to Slice 0!)
                const uint64_t sSeed = SeedRng::deriveStream(
                    snapshot.globalSeed ^ lane.laneSeedOffset, SeedRng::kDomainSlicePick,
                    static_cast<uint64_t>(stepInBar) * 31ULL + static_cast<uint64_t>(laneIdx) * 7ULL);
                SeedRng srng(sSeed);
                baseSlice = srng.nextInt(numSlices);
            }
            else
            {
                // User explicitly set Slice Start or LFO SlicePosition: anchor around effPos, spread by Chaos
                const int anchorSlice = static_cast<int>(effPos * static_cast<float>(numSlices));
                baseSlice = anchorSlice;
                if (snapshot.relay.chaos > 0.01f && numSlices > 1)
                {
                    const uint64_t sSeed = SeedRng::deriveStream(
                        snapshot.globalSeed ^ lane.laneSeedOffset, SeedRng::kDomainSlicePick,
                        static_cast<uint64_t>(stepInBar) * 31ULL + static_cast<uint64_t>(laneIdx) * 7ULL);
                    SeedRng srng(sSeed);
                    const int spread = std::max(1, static_cast<int>(std::round(snapshot.relay.chaos * static_cast<float>(numSlices - 1))));
                    const int delta = srng.nextInt(spread * 2 + 1) - spread;
                    baseSlice = ((anchorSlice + delta) % numSlices + numSlices) % numSlices;
                }
            }
            sliceIdx = std::clamp(baseSlice, 0, numSlices - 1);

            // Auto-skip silent/dead slices (peakEnergy < 0.025) to keep musical energy continuous
            constexpr float kMinSliceEnergy = 0.025f;
            if (buf.slices[static_cast<size_t>(sliceIdx)].peakEnergy < kMinSliceEnergy && numSlices > 1)
            {
                int bestIdx = sliceIdx;
                float bestEnergy = buf.slices[static_cast<size_t>(sliceIdx)].peakEnergy;
                for (int off = 1; off < numSlices; ++off)
                {
                    const int cand = (sliceIdx + off) % numSlices;
                    const float e = buf.slices[static_cast<size_t>(cand)].peakEnergy;
                    if (e >= kMinSliceEnergy)
                    {
                        bestIdx = cand;
                        break;
                    }
                    if (e > bestEnergy)
                    {
                        bestEnergy = e;
                        bestIdx = cand;
                    }
                }
                sliceIdx = bestIdx;
            }
        }
        else
        {
            sliceIdx = std::clamp(sliceIdx, 0, numSlices - 1);
        }

        const auto& slice = buf.slices[static_cast<size_t>(sliceIdx)];

        // Subtle musical Groove Accent (downbeats breathe with slight presence + brightness, off-beats groove)
        const float grooveGain = ((stepInBar % 4) == 0) ? 1.12f : (((stepInBar % 2) == 0) ? 0.98f : 0.90f);
        const float grooveFilter = ((stepInBar % 4) == 0) ? 1.10f : 1.0f;

        // Apply secondary audio LFO modulations (Filter, Gain, Pan, opt-in Pitch)
        const float cutoffMod = snapshot.modMatrix.computeModulation(ModDestId::FilterCutoff, laneIdx, lfoVals);
        const float effCutoff = std::clamp(lane.filterCutoffHz * grooveFilter * std::pow(2.0f, cutoffMod * 3.0f), 80.0f, 20000.0f);

        const float gainMod = snapshot.modMatrix.computeModulation(ModDestId::LaneGain, laneIdx, lfoVals);
        const float effGain = std::clamp(lane.gainLinear * grooveGain * std::pow(10.0f, (gainMod * 12.0f) / 20.0f), 0.0f, 2.0f);

        const float panMod = snapshot.modMatrix.computeModulation(ModDestId::LanePan, laneIdx, lfoVals);
        const float effPan = std::clamp(lane.pan + panMod, -1.0f, 1.0f);

        // Category Safety Rule: Drum sources NEVER receive melodic/chromatic pitch modulation.
        double pitchRatio = 1.0;
        if (snapshot.relay.allowChromaticPitchMod && lane.category != PoolCategory::Drum)
        {
            const float pitchMod = snapshot.modMatrix.computeModulation(ModDestId::PitchChromatic, laneIdx, lfoVals);
            if (std::abs(pitchMod) > 1e-4f)
            {
                const double semitones = std::round(static_cast<double>(pitchMod) * 12.0);
                pitchRatio = std::pow(2.0, semitones / 12.0);
            }
        }

        VoiceTriggerParams vtp;
        vtp.laneIndex = laneIdx;
        vtp.sliceIndex = sliceIdx;
        vtp.buffer = lane.buffer.get();
        vtp.startFrame = slice.startFrame;
        // Allow voice to flow continuously through the loop (wrapping seamlessly at loop end)
        // so long Relay Rates (1/4, 1/2, 1 Bar) play full musical phrases instead of cutting off at slice.endFrame.
        vtp.endFrame = buf.audio.getNumSamples();
        vtp.gateSamples = std::max(32, static_cast<int>(std::round(static_cast<double>(stepDurationSamples) * static_cast<double>(stepGate))));
        vtp.gainLinear = effGain;
        vtp.pan = effPan;
        vtp.filterCutoffHz = effCutoff;
        vtp.filterResonance = lane.filterResonance;
        vtp.textureMod = (lane.category == PoolCategory::Texture) ? lane.textureMod : 0.0f;
        vtp.pitchRatio = pitchRatio;

        if (snapshot.relay.relayEnabled)
        {
            voicePlayer.triggerRelayVoice(
                vtp, snapshot.relay.transitionPolicy, snapshot.relay.crossfadeMs, stepDurationSamples);
            previousLane = laneIdx;
        }
        else
        {
            voicePlayer.triggerPolyVoice(vtp);
        }

        if (telemetry != nullptr)
        {
            telemetry->previousLane.store(telemetry->activeLane.load(std::memory_order_relaxed), std::memory_order_relaxed);
            telemetry->activeLane.store(laneIdx, std::memory_order_relaxed);
            telemetry->activeSlice.store(sliceIdx, std::memory_order_relaxed);
            telemetry->activeStep.store(stepInBar, std::memory_order_relaxed);
            telemetry->recentStepLane[static_cast<size_t>(stepInBar)].store(laneIdx, std::memory_order_relaxed);
            telemetry->recentStepSlice[static_cast<size_t>(stepInBar)].store(sliceIdx, std::memory_order_relaxed);
            telemetry->recentStepGate[static_cast<size_t>(stepInBar)].store(stepGate, std::memory_order_relaxed);
            telemetry->recentStepDiv[static_cast<size_t>(stepInBar)].store(static_cast<int>(activeStepDivision), std::memory_order_relaxed);
            telemetry->stepTriggerCount.fetch_add(1, std::memory_order_relaxed);
        }
    };

    if (!snapshot.relay.relayEnabled)
    {
        if (!shouldPlayStepForDensity(snapshot.globalSeed, stepInBar, snapshot.relay.density))
        {
            if (telemetry != nullptr)
            {
                telemetry->activeLane.store(-1, std::memory_order_relaxed);
                telemetry->activeStep.store(stepInBar, std::memory_order_relaxed);
                telemetry->recentStepLane[static_cast<size_t>(stepInBar)].store(-1, std::memory_order_relaxed);
                telemetry->stepTriggerCount.fetch_add(1, std::memory_order_relaxed);
            }
            return;
        }
        // Non-Relay Mode: allow all eligible lanes to trigger polyphonically
        for (int i = 0; i < eligibleCount; ++i)
            triggerLaneVoice(eligibleLanes[static_cast<size_t>(i)], -1, effGate);
        return;
    }

    // Exclusive Relay Mode: check locked sequence step first (Freeze always overrides global Density rests)
    const auto& lockedStep = snapshot.lockedSteps[static_cast<size_t>(stepInBar)];
    int chosenLane = -1;
    int forcedSlice = -1;
    float chosenGate = effGate;

    if (lockedStep.locked && lockedStep.laneIndex >= 0 && lockedStep.laneIndex < kMaxLanes)
    {
        // Verify locked lane is currently eligible
        bool lockedIsEligible = false;
        for (int i = 0; i < eligibleCount; ++i)
            if (eligibleLanes[static_cast<size_t>(i)] == lockedStep.laneIndex)
                lockedIsEligible = true;

        if (lockedIsEligible)
        {
            chosenLane = lockedStep.laneIndex;
            forcedSlice = lockedStep.sliceIndex;
            chosenGate = std::clamp(lockedStep.gateLength, 0.01f, 1.0f);
        }
    }

    if (chosenLane < 0)
    {
        // Global Density / Rest gate: breathe naturally with syncopated musical rests
        if (!shouldPlayStepForDensity(snapshot.globalSeed, stepInBar, snapshot.relay.density))
        {
            if (snapshot.relay.transitionPolicy == TransitionPolicy::Choke)
                voicePlayer.stopAll();
            if (telemetry != nullptr)
            {
                telemetry->activeLane.store(-1, std::memory_order_relaxed);
                telemetry->activeStep.store(stepInBar, std::memory_order_relaxed);
                telemetry->recentStepLane[static_cast<size_t>(stepInBar)].store(-1, std::memory_order_relaxed);
                telemetry->stepTriggerCount.fetch_add(1, std::memory_order_relaxed);
            }
            return;
        }
        chosenLane = selectLane(stepCounter, snapshot, eligibleLanes, eligibleCount, effectiveWeights);
    }

    if (chosenLane >= 0)
        triggerLaneVoice(chosenLane, forcedSlice, chosenGate);

    (void)stepPpq;
    (void)stepDurationQ;
    (void)transport;
}

void RelayArbiter::processBlock(juce::AudioBuffer<float>& outputBuffer,
                                const AudioEngineSnapshot& snapshot,
                                const TransportInfo& transport,
                                VisualTelemetry* telemetry,
                                BlockAudit* outAudit) noexcept
{
    const int numSamples = outputBuffer.getNumSamples();
    const int numChannels = outputBuffer.getNumChannels();
    outputBuffer.clear();

    if (outAudit != nullptr)
        *outAudit = BlockAudit{};

    if (!transport.isPlaying || numSamples <= 0 || numChannels <= 0)
    {
        if (wasPlaying)
        {
            voicePlayer.stopAll();
            wasPlaying = false;
        }
        if (telemetry != nullptr)
        {
            telemetry->isPlaying.store(false, std::memory_order_relaxed);
            telemetry->outputRms.store(0.0f, std::memory_order_relaxed);
            for (int i = 0; i < kMaxLanes; ++i)
                telemetry->laneRms[static_cast<size_t>(i)].store(0.0f, std::memory_order_relaxed);
        }
        return;
    }

    const double bpm = std::clamp(transport.bpm, 20.0, 300.0);
    const double ppqPerSample = bpm / (60.0 * sr);
    const double blockStartPpq = std::max(0.0, transport.ppqPosition);
    const bool justStarted = !wasPlaying;

    // Detect host seek or loop wraparound
    const bool jumped = !justStarted && (std::abs(blockStartPpq - lastPpq) > std::max(0.05, ppqPerSample * numSamples * 4.0));
    if (justStarted || jumped)
    {
        voicePlayer.stopAll();
        activeStepDivision = snapshot.relay.relayRate;
        const double baseStepQ = std::max(0.03125, divisionToQuarterNotes(activeStepDivision, transport.timeSigNum, transport.timeSigDen));
        currentStepCounter = static_cast<int64_t>(std::floor(blockStartPpq / baseStepQ));
        nextStepPpq = static_cast<double>(currentStepCounter) * baseStepQ
                    + swingOffsetQuarterNotes(currentStepCounter, activeStepDivision, baseStepQ, snapshot.relay.swing);
        if (nextStepPpq < blockStartPpq - 1e-6)
        {
            ++currentStepCounter;
            nextStepPpq = static_cast<double>(currentStepCounter) * baseStepQ
                        + swingOffsetQuarterNotes(currentStepCounter, activeStepDivision, baseStepQ, snapshot.relay.swing);
        }
        if (justStarted || blockStartPpq < 1e-4)
        {
            previousLane = -1;
            roundRobinCursor = 0;
        }
    }
    wasPlaying = true;

    // Evaluate LFOs at block start BEFORE live-Collide check so modulation values are always fresh
    lfoEngine.evaluate(snapshot.lfos, snapshot.globalSeed, blockStartPpq, bpm,
                       transport.timeSigNum, transport.timeSigDen,
                       static_cast<double>(numSamples) / sr, justStarted || jumped);

    // Detect live Collide (global, seed-locked, or per-lane reroll) during playback:
    // immediately trigger a fresh collage voice on this block UNLESS a normal step boundary
    // is already about to fire inside this exact block (prevents double-trigger within 10ms!).
    const double blockEndPpq = blockStartPpq + static_cast<double>(numSamples) * ppqPerSample;
    const bool liveSeedChanged = (lastObservedSeed != 0 && snapshot.globalSeed != lastObservedSeed);
    const bool liveCollisionChanged = (lastObservedSeed != 0 && snapshot.collisionCount != lastObservedCollisionCount);
    if (!justStarted && (liveSeedChanged || liveCollisionChanged))
    {
        lastObservedSeed = snapshot.globalSeed;
        lastObservedCollisionCount = snapshot.collisionCount;
        if (nextStepPpq > blockEndPpq + 1e-6)
        {
            const double curStepQ = std::max(0.03125, divisionToQuarterNotes(activeStepDivision, transport.timeSigNum, transport.timeSigDen));
            const int curStepSamples = std::max(32, static_cast<int>(std::round(curStepQ / ppqPerSample)));
            DivisionId nextDiv = activeStepDivision;
            handleStepBoundary(currentStepCounter, blockStartPpq, curStepQ, curStepSamples,
                               snapshot, transport, telemetry, nextDiv);
            activeStepDivision = nextDiv;
        }
    }
    else
    {
        lastObservedSeed = snapshot.globalSeed;
        lastObservedCollisionCount = snapshot.collisionCount;
    }

    float* outL = outputBuffer.getWritePointer(0);
    float* outR = numChannels > 1 ? outputBuffer.getWritePointer(1) : outL;

    std::array<float, kMaxLanes> laneEnergyAccum {};
    double outEnergyAccum = 0.0;

    for (int s = 0; s < numSamples; ++s)
    {
        const double samplePpq = blockStartPpq + static_cast<double>(s) * ppqPerSample;

        // Sample-accurate step boundary check (supports multiple boundaries in one audio block)
        int safetyGuard = 0;
        while (samplePpq >= nextStepPpq - 1e-9 && safetyGuard < 8)
        {
            ++safetyGuard;
            // Re-evaluate LFOs at exact boundary PPQ for deterministic discrete modulation
            lfoEngine.evaluate(snapshot.lfos, snapshot.globalSeed, nextStepPpq, bpm,
                               transport.timeSigNum, transport.timeSigDen, 0.0, false);

            const double curStepQ = std::max(0.03125, divisionToQuarterNotes(activeStepDivision, transport.timeSigNum, transport.timeSigDen));
            const int curStepSamples = std::max(32, static_cast<int>(std::round(curStepQ / ppqPerSample)));

            DivisionId nextDiv = activeStepDivision;
            handleStepBoundary(currentStepCounter, nextStepPpq, curStepQ, curStepSamples,
                               snapshot, transport, telemetry, nextDiv);

            if (outAudit != nullptr)
            {
                ++outAudit->stepsTriggered;
                outAudit->lastSelectedLane = previousLane;
            }

            // Advance to next step boundary using newly resolved subdivision
            const double prevSwing = swingOffsetQuarterNotes(currentStepCounter, activeStepDivision, curStepQ, snapshot.relay.swing);
            const double unswungCurPpq = nextStepPpq - prevSwing;
            ++currentStepCounter;
            activeStepDivision = nextDiv;
            const double nextStepQ = std::max(0.03125, divisionToQuarterNotes(activeStepDivision, transport.timeSigNum, transport.timeSigDen));
            const double nextSwing = swingOffsetQuarterNotes(currentStepCounter, activeStepDivision, nextStepQ, snapshot.relay.swing);
            nextStepPpq = unswungCurPpq + curStepQ + nextSwing;
        }

        float l = 0.0f, r = 0.0f;
        uint8_t laneMask = 0;
        voicePlayer.renderSample(l, r, laneMask, laneEnergyAccum, snapshot.relay.relayEnabled);

        // Transparent master soft-clip / glue ceiling above 0.85 (-1.4 dBFS) to prevent harsh digital clipping
        auto softClip = [](float x) noexcept -> float {
            const float ax = std::abs(x);
            if (ax <= 0.85f) return x;
            const float excess = (ax - 0.85f) / 0.15f;
            const float shaped = 0.85f + 0.14f * std::tanh(excess);
            return x >= 0.0f ? shaped : -shaped;
        };
        l = softClip(l);
        r = softClip(r);

        outL[s] = l;
        if (numChannels > 1)
            outR[s] = r;

        outEnergyAccum += 0.5 * (static_cast<double>(l) * l + static_cast<double>(r) * r);

        if (outAudit != nullptr)
        {
            const int activeLanes = static_cast<int>(std::bitset<8>(laneMask).count());
            if (activeLanes > outAudit->maxSimultaneousLanes)
                outAudit->maxSimultaneousLanes = activeLanes;
            if (activeLanes > 1)
                ++outAudit->overlapSamples;
        }
    }

    lastPpq = blockStartPpq + static_cast<double>(numSamples) * ppqPerSample;

    if (telemetry != nullptr)
    {
        telemetry->isPlaying.store(true, std::memory_order_relaxed);
        telemetry->bpm.store(bpm, std::memory_order_relaxed);
        telemetry->ppqPosition.store(lastPpq, std::memory_order_relaxed);
        telemetry->outputRms.store(static_cast<float>(std::sqrt(outEnergyAccum / static_cast<double>(numSamples))), std::memory_order_relaxed);

        const double curQ = std::max(0.03125, divisionToQuarterNotes(activeStepDivision, transport.timeSigNum, transport.timeSigDen));
        const float prog = static_cast<float>(std::clamp(1.0 - (nextStepPpq - lastPpq) / curQ, 0.0, 1.0));
        telemetry->stepProgress.store(prog, std::memory_order_relaxed);

        for (int i = 0; i < kMaxLanes; ++i)
            telemetry->laneRms[static_cast<size_t>(i)].store(
                static_cast<float>(std::sqrt(laneEnergyAccum[static_cast<size_t>(i)] / static_cast<float>(numSamples))),
                std::memory_order_relaxed);

        for (int i = 0; i < kNumLfos; ++i)
        {
            telemetry->lfoPhase[static_cast<size_t>(i)].store(lfoEngine.getPhase(i), std::memory_order_relaxed);
            telemetry->lfoValue[static_cast<size_t>(i)].store(lfoEngine.getValue(i), std::memory_order_relaxed);
        }
    }
}

std::vector<RelayArbiter::SimulatedEvent> RelayArbiter::simulateSequenceEvents(
    const AudioEngineSnapshot& snapshot,
    double bpm,
    double totalQuarterNotes,
    int timeSigNum,
    int timeSigDen)
{
    std::vector<SimulatedEvent> events;
    reset();
    const double safeBpm = std::clamp(bpm, 20.0, 300.0);
    double ppq = 0.0;
    int64_t stepCounter = 0;
    DivisionId curDiv = snapshot.relay.relayRate;

    VisualTelemetry dummyTelemetry;
    TransportInfo t;
    t.isPlaying = true;
    t.bpm = safeBpm;
    t.timeSigNum = timeSigNum;
    t.timeSigDen = timeSigDen;

    while (ppq < totalQuarterNotes - 1e-6 && events.size() < 256)
    {
        t.ppqPosition = ppq;
        lfoEngine.evaluate(snapshot.lfos, snapshot.globalSeed, ppq, safeBpm, timeSigNum, timeSigDen, 0.0, stepCounter == 0);
        const double stepQ = std::max(0.03125, divisionToQuarterNotes(curDiv, timeSigNum, timeSigDen));
        const int stepSamples = std::max(32, static_cast<int>(std::round(stepQ * (60.0 / safeBpm) * sr)));

        DivisionId nextDiv = curDiv;
        activeStepDivision = curDiv;
        handleStepBoundary(stepCounter, ppq, stepQ, stepSamples, snapshot, t, &dummyTelemetry, nextDiv);

        SimulatedEvent ev;
        ev.stepCounter = stepCounter;
        ev.startPpq = ppq;
        ev.durationPpq = stepQ * static_cast<double>(dummyTelemetry.effectiveGateLength.load());
        ev.laneIndex = dummyTelemetry.activeLane.load();
        ev.sliceIndex = dummyTelemetry.activeSlice.load();
        ev.division = curDiv;
        ev.gateLength = dummyTelemetry.effectiveGateLength.load();
        events.push_back(ev);

        ppq += stepQ;
        ++stepCounter;
        curDiv = nextDiv;
    }
    return events;
}

} // namespace starlight
