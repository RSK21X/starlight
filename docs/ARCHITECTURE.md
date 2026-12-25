# starlight — Technical Architecture & Threading Model

## 1. Execution Domains & Real-Time Safety

`starlight` strictly separates three execution domains:

```
┌─────────────────────────────────────────────────────────────────────────┐
│                         UI / Rendering Thread                           │
│  OrganismCanvas · PrecisionMode · CollageFlow · ContextualInspector     │
│  - 30 Hz Timer reads lock-free VisualTelemetry atomics                  │
│  - Publishes immutable AudioEngineSnapshot via std::atomic_exchange     │
│  - Reclaims retired snapshots on 4 Hz message-thread timer              │
└──────────────────┬───────────────────────────────────▲──────────────────┘
                   │ atomic_exchange(snapshot)         │ relaxed atomics
                   ▼                                   │ (VisualTelemetry)
┌──────────────────────────────────────────────────────┴──────────────────┐
│                       Real-Time Audio Thread                            │
│  StarlightAudioProcessor::processBlock -> RelayArbiter -> VoicePlayer   │
│  - ZERO heap allocations, ZERO mutex locks, ZERO file I/O               │
│  - Sample-accurate step scheduling & LFO evaluation                     │
│  - Never drops the last shared_ptr reference to PreparedAudioBuffer     │
└──────────────────────────────────────────────────────▲──────────────────┘
                                                       │ ready callback
┌──────────────────────────────────────────────────────┴──────────────────┐
│                        Background Worker Pools                          │
│  LibraryScanner (1 thread) · CacheManager (2 threads) · Exporter (1)    │
│  - Audio decoding (WAV/AIFF/FLAC), BPM/Key analysis, OfflineSlicer      │
│  - WSOLA time-stretch & cubic pitch-shift bounded LRU cache (128 MB)    │
│  - 24-bit WAV & MIDI slice-event rendering                              │
└─────────────────────────────────────────────────────────────────────────┘
```

## 2. Exclusive Arbiter State Machine

At each sample offset inside `RelayArbiter::processBlock`:

1. Resolve host transport (`bpm`, `ppqPosition`, `timeSigNum/Den`) or internal preview clock.
2. Detect seek / loop wraparound -> choke active voices and resync `currentStepCounter` & `nextStepPpq`.
3. When `samplePpq >= nextStepPpq`:
   - Evaluate `LfoEngine` at exact `nextStepPpq` (host-synchronized default; deterministic `Sample & Hold` via `xoshiro256**`).
   - Resolve next discrete `DivisionId` using `DiscreteRateModConfig::allowedMask` + hysteresis (current step completes its already-scheduled duration; next step adopts the new division).
   - Build eligible source lane set (`occupied && enabled && !mute && soloOk && bufferReady`).
   - Apply locked sequence step if eligible; otherwise apply `Round-Robin`, `Seeded Random` (unweighted), or `Pool-Weighted` (Gravity + LFO `SourceWeight`).
   - Apply bounded single-pass `Anti-Repeat` when `eligibleCount > 1`.
   - Select slice (`sliceStartNorm` + LFO `SlicePosition` + `chaos` deterministic variation) and compute effective `Gate Length`.
   - Enforce category safety: `PoolCategory::Drum` never receives melodic pitch transposition or chromatic pitch modulation.
   - Trigger `VoicePlayer`:
     - `TransitionPolicy::Choke`: kills active voice immediately -> 0 sample overlap.
     - `TransitionPolicy::MicroXFade`: moves active voice to single `relayOutgoing` slot with bounded `3–10 ms` fade-out clamped to `stepDurationSamples / 2`; terminates any prior fading voice so voices never accumulate.
   - Advance `nextStepPpq` with optional Swing offset (straight subdivisions only).
   - Publish lock-free telemetry (`activeLane`, `activeStep`, `laneRms`, `lfoPhase`, `recentStepLane`).

## 3. Deterministic Seed Architecture

- PRNG: `xoshiro256**` seeded via `SplitMix64` (`SeedRng::kAlgorithmVersion = 1`).
- Domain-separated streams (`kDomainRelayLane`, `kDomainSlicePick`, `kDomainTriggerPrb`, `kDomainLfoSH`) prevent unrelated parameter edits from mutating locked streams.
- No wall-clock time or unordered container iteration is ever used for musical decisions.
