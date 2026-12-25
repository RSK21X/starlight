#include "PluginProcessor.h"
#include "audio/AudioAnalyzer.h"
#include "audio/CacheManager.h"
#include "audio/Exporter.h"
#include "audio/OfflineSlicer.h"
#include "dsp/LfoEngine.h"
#include "dsp/MusicalTime.h"
#include "dsp/RelayArbiter.h"
#include "dsp/SeedRng.h"
#include "model/StarlightState.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>

using namespace starlight;

static int gFailures = 0;

#define EXPECT_TRUE(cond, msg) \
    do { if (!(cond)) { std::cerr << "[FAIL] " << msg << " (" << __FILE__ << ":" << __LINE__ << ")\n"; ++gFailures; } } while (false)

#define EXPECT_NEAR(a, b, eps, msg) \
    EXPECT_TRUE(std::abs((a) - (b)) <= (eps), msg)

static std::shared_ptr<PreparedAudioBuffer> makeTestBuffer(double sr, float freqHz, int numSeconds, PoolCategory cat = PoolCategory::Melodic)
{
    const int frames = static_cast<int>(sr * numSeconds);
    juce::AudioBuffer<float> raw(2, frames);
    for (int i = 0; i < frames; ++i)
    {
        const float v = 0.5f * std::sin(2.0f * 3.14159265f * freqHz * static_cast<float>(i) / static_cast<float>(sr));
        raw.setSample(0, i, v);
        raw.setSample(1, i, v);
    }
    return CacheManager::prepareAudioOffline(raw, sr, 120.0, 120.0, 0, sr, SliceMode::Grid, cat, 1);
}

static AudioEngineSnapshot makeTestSnapshot(int numLanes, double sr = 44100.0)
{
    AudioEngineSnapshot snap;
    snap.globalSeed = 424242ULL;
    snap.relay.relayEnabled = true;
    snap.relay.routingMode = RoutingMode::PoolWeighted;
    snap.relay.relayRate = DivisionId::Eighth;
    snap.relay.antiRepeat = true;
    snap.relay.transitionPolicy = TransitionPolicy::Choke;
    snap.relay.crossfadeMs = 5.0f;
    snap.relay.gateLength = 0.9f;
    snap.relay.chaos = 0.25f;

    for (int i = 0; i < numLanes && i < kMaxLanes; ++i)
    {
        auto& l = snap.lanes[static_cast<size_t>(i)];
        l.occupied = true;
        l.enabled = true;
        l.gainLinear = 1.0f;
        l.gravityWeight = 0.5f;
        l.category = (i == 0) ? PoolCategory::Drum : PoolCategory::Melodic;
        l.buffer = makeTestBuffer(sr, 220.0f + static_cast<float>(i) * 110.0f, 2, l.category);
    }
    return snap;
}

static void testExtendedSubdivisions()
{
    EXPECT_NEAR(divisionToQuarterNotes(DivisionId::Bar1, 4, 4), 4.0, 1e-9, "1 Bar in 4/4 == 4.0 beats");
    EXPECT_NEAR(divisionToQuarterNotes(DivisionId::Bar1, 3, 4), 3.0, 1e-9, "1 Bar in 3/4 == 3.0 beats");
    EXPECT_NEAR(divisionToQuarterNotes(DivisionId::Bars2, 7, 8), 7.0, 1e-9, "2 Bars in 7/8 == 7.0 beats");
    EXPECT_NEAR(divisionToQuarterNotes(DivisionId::Quarter, 4, 4), 1.0, 1e-9, "1/4 == 1.0");
    EXPECT_NEAR(divisionToQuarterNotes(DivisionId::SixtyFourth, 4, 4), 0.0625, 1e-9, "1/64 == 1/16 beat");
    EXPECT_NEAR(divisionToQuarterNotes(DivisionId::EighthT, 4, 4), 1.0 / 3.0, 1e-9, "1/8T == 1/3 beat");
    EXPECT_NEAR(divisionToQuarterNotes(DivisionId::SixteenthD, 4, 4), 0.375, 1e-9, "1/16D == 3/8 beat");

    // Swing applies ONLY to straight subdivisions
    EXPECT_TRUE(swingOffsetQuarterNotes(1, DivisionId::Eighth, 0.5, 0.5) > 0.0, "Swing affects odd 1/8 step");
    EXPECT_NEAR(swingOffsetQuarterNotes(0, DivisionId::Eighth, 0.5, 0.5), 0.0, 1e-9, "Swing does not affect even step");
    EXPECT_NEAR(swingOffsetQuarterNotes(1, DivisionId::EighthT, 1.0 / 3.0, 1.0), 0.0, 1e-9, "Swing does not affect triplet");
    EXPECT_NEAR(swingOffsetQuarterNotes(1, DivisionId::EighthD, 0.75, 1.0), 0.0, 1e-9, "Swing does not affect dotted");
}

static void testStrictChokeAndMicroXFade()
{
    const double sr = 44100.0;
    auto snap = makeTestSnapshot(4, sr);
    snap.relay.transitionPolicy = TransitionPolicy::Choke;
    snap.relay.relayRate = DivisionId::Sixteenth;

    RelayArbiter arbiter;
    arbiter.prepare(sr, 512);

    const double bpm = 120.0;
    const double ppqPerSample = bpm / (60.0 * sr);
    double ppq = 0.0;
    juce::AudioBuffer<float> buf(2, 512);

    int totalSteps = 0;
    for (int block = 0; block < 120; ++block)
    {
        RelayArbiter::TransportInfo t{ true, bpm, ppq, 4, 4 };
        RelayArbiter::BlockAudit audit;
        arbiter.processBlock(buf, snap, t, nullptr, &audit);
        EXPECT_TRUE(audit.maxSimultaneousLanes <= 1, "Strict Choke must have <= 1 active lane per sample");
        EXPECT_TRUE(audit.overlapSamples == 0, "Strict Choke must have 0 overlap samples");
        totalSteps += audit.stepsTriggered;
        ppq += 512.0 * ppqPerSample;
    }
    EXPECT_TRUE(totalSteps >= 8, "Relay triggered multiple steps in Choke mode");

    // Now verify Micro-XFade bounded overlap
    snap.relay.transitionPolicy = TransitionPolicy::MicroXFade;
    snap.relay.crossfadeMs = 5.0f;
    arbiter.reset();
    ppq = 0.0;
    int maxLanesSeen = 0;
    int totalOverlap = 0;
    int totalTransitions = 0;
    for (int block = 0; block < 120; ++block)
    {
        RelayArbiter::TransportInfo t{ true, bpm, ppq, 4, 4 };
        RelayArbiter::BlockAudit audit;
        arbiter.processBlock(buf, snap, t, nullptr, &audit);
        maxLanesSeen = std::max(maxLanesSeen, audit.maxSimultaneousLanes);
        totalOverlap += audit.overlapSamples;
        totalTransitions += audit.stepsTriggered;
        ppq += 512.0 * ppqPerSample;
    }
    EXPECT_TRUE(maxLanesSeen <= 2, "Micro-XFade never accumulates >2 voices");
    const int maxAllowedPerTransition = static_cast<int>(std::ceil(sr * 0.0055));
    EXPECT_TRUE(totalOverlap <= totalTransitions * maxAllowedPerTransition, "Micro-XFade overlap stays within configured ms bound");
}

static void testAntiRepeatAndEdgeCases()
{
    const double sr = 44100.0;
    auto snap = makeTestSnapshot(4, sr);
    snap.relay.antiRepeat = true;
    snap.relay.routingMode = RoutingMode::SeededRandom;

    RelayArbiter arbiter;
    arbiter.prepare(sr, 512);
    const auto events = arbiter.simulateSequenceEvents(snap, 120.0, 16.0, 4, 4);
    EXPECT_TRUE(events.size() >= 16, "Simulated at least 16 events");
    for (size_t i = 1; i < events.size(); ++i)
        EXPECT_TRUE(events[i].laneIndex != events[i - 1].laneIndex, "Anti-Repeat prevents consecutive identical lanes with N>1");

    // Single source with Anti-Repeat ON must not hang or return -1
    auto snapOne = makeTestSnapshot(1, sr);
    snapOne.relay.antiRepeat = true;
    const auto oneEvents = arbiter.simulateSequenceEvents(snapOne, 120.0, 4.0, 4, 4);
    EXPECT_TRUE(!oneEvents.empty() && oneEvents[0].laneIndex == 0, "Single source plays cleanly with Anti-Repeat ON");

    // All sources muted -> silence
    for (auto& l : snap.lanes)
        l.mute = true;
    juce::AudioBuffer<float> buf(2, 512);
    arbiter.reset();
    RelayArbiter::TransportInfo t{ true, 120.0, 0.0, 4, 4 };
    arbiter.processBlock(buf, snap, t, nullptr, nullptr);
    EXPECT_NEAR(buf.getMagnitude(0, 512), 0.0f, 1e-6f, "All sources muted produces exact silence");

    // Missing cache / null buffer fallback
    auto snapNull = makeTestSnapshot(2, sr);
    snapNull.lanes[0].buffer.reset();
    const auto nullEvents = arbiter.simulateSequenceEvents(snapNull, 120.0, 4.0, 4, 4);
    for (const auto& ev : nullEvents)
        EXPECT_TRUE(ev.laneIndex == 1, "Unavailable cache lane is skipped cleanly");

    // Locked step precedence
    auto snapLock = makeTestSnapshot(4, sr);
    snapLock.lockedSteps[0].locked = true;
    snapLock.lockedSteps[0].laneIndex = 3;
    snapLock.lockedSteps[0].sliceIndex = 0;
    const auto lockEvents = arbiter.simulateSequenceEvents(snapLock, 120.0, 2.0, 4, 4);
    EXPECT_TRUE(!lockEvents.empty() && lockEvents[0].laneIndex == 3, "Locked step forces lane 3");
}

static void testDeterminismAcrossBufferSizesAndSerialization()
{
    const double sr = 44100.0;
    auto snap = makeTestSnapshot(4, sr);
    snap.relay.transitionPolicy = TransitionPolicy::Choke;

    auto renderAll = [&](int blockSize) {
        RelayArbiter arbiter;
        arbiter.prepare(sr, blockSize);
        const int total = 44100; // 1 second
        juce::AudioBuffer<float> full(2, total);
        full.clear();
        const double ppqPerSample = 120.0 / (60.0 * sr);
        for (int off = 0; off < total; off += blockSize)
        {
            const int n = std::min(blockSize, total - off);
            juce::AudioBuffer<float> view(full.getArrayOfWritePointers(), 2, off, n);
            RelayArbiter::TransportInfo t{ true, 120.0, static_cast<double>(off) * ppqPerSample, 4, 4 };
            arbiter.processBlock(view, snap, t, nullptr, nullptr);
        }
        return full;
    };

    const auto buf256 = renderAll(256);
    const auto buf512 = renderAll(512);
    float maxDiff = 0.0f;
    for (int i = 0; i < buf256.getNumSamples(); ++i)
        maxDiff = std::max(maxDiff, std::abs(buf256.getSample(0, i) - buf512.getSample(0, i)));
    EXPECT_NEAR(maxDiff, 0.0f, 1e-5f, "Identical seed produces identical audio across 256 & 512 buffer sizes");

    // XML state serialization round-trip
    std::array<LfoConfig, kNumLfos> lfos;
    lfos[0].waveform = LfoWaveform::SampleAndHold;
    lfos[1].freeRateHz = 3.25f;
    ModulationMatrix mat;
    mat.addOrUpdateRoute(0, ModDestId::RelayRate, -1, 0.75f, true);
    std::array<SourceLaneState, kMaxLanes> lanes;
    lanes[0].occupied = true;
    lanes[0].displayName = "test_loop";
    std::array<SequenceStep, kSequenceLength> steps;
    steps[2].locked = true;
    steps[2].laneIndex = 0;
    std::array<VariationSlot, kNumVariations> vars;
    vars[0].populated = true;
    vars[0].globalSeed = 99999ULL;

    auto xml = serializeStateToXml(77777ULL, true, 5, snap.relay, lfos, mat, lanes, steps, vars);
    uint64_t outSeed = 0;
    bool outSeedLock = false;
    int outKey = 0;
    RelayConfig outRelay;
    std::array<LfoConfig, kNumLfos> outLfos;
    ModulationMatrix outMat;
    std::array<SourceLaneState, kMaxLanes> outLanes;
    std::array<SequenceStep, kSequenceLength> outSteps;
    std::array<VariationSlot, kNumVariations> outVars;

    const bool ok = deserializeStateFromXml(*xml, outSeed, outSeedLock, outKey, outRelay, outLfos, outMat, outLanes, outSteps, outVars);
    EXPECT_TRUE(ok, "XML deserialization succeeded");
    EXPECT_TRUE(outSeed == 77777ULL && outSeedLock && outKey == 5, "Seed & target key round-tripped");
    EXPECT_TRUE(outLfos[0].waveform == LfoWaveform::SampleAndHold, "LFO waveform round-tripped");
    EXPECT_TRUE(outMat.countActiveRoutesForLfo(0) == 1, "Modulation route round-tripped");
    EXPECT_TRUE(outSteps[2].locked && outSteps[2].laneIndex == 0, "Locked step round-tripped");
}

static void testLfoAndCategorySafety()
{
    LfoEngine lfo;
    lfo.prepare(44100.0);

    // Deterministic Sample & Hold
    const float sh1 = LfoEngine::evaluateWaveform(LfoWaveform::SampleAndHold, 0.3, 4, 12345ULL, 0);
    const float sh2 = LfoEngine::evaluateWaveform(LfoWaveform::SampleAndHold, 0.8, 4, 12345ULL, 0);
    EXPECT_NEAR(sh1, sh2, 1e-6f, "Sample & Hold holds deterministic value within same cycle");

    // Discrete Relay Rate modulation
    DiscreteRateModConfig cfg;
    const auto fastDiv = lfo.resolveDiscreteDivision(DivisionId::Eighth, 1.0f, cfg);
    const auto slowDiv = lfo.resolveDiscreteDivision(DivisionId::Eighth, -1.0f, cfg);
    EXPECT_TRUE(fastDiv != slowDiv, "Discrete Relay Rate modulation selects distinct valid subdivisions");

    // Category Safety: Drum pool NEVER gets melodic pitch shift in offline cache
    juce::AudioBuffer<float> drumRaw(2, 44100);
    drumRaw.clear();
    auto drumPrepared = CacheManager::prepareAudioOffline(drumRaw, 44100.0, 120.0, 120.0, +7, 44100.0, SliceMode::Transient, PoolCategory::Drum, 1);
    EXPECT_TRUE(drumPrepared->pitchSemitones == 0, "Drum category ignores melodic pitch transposition");

    // Key detection & Melodic pitch transposition test (A major triad: A4=440, C#5=554.37, E5=659.25)
    juce::AudioBuffer<float> triad(2, 88200);
    for (int i = 0; i < 88200; ++i)
    {
        const double t = static_cast<double>(i) / 44100.0;
        const float v = static_cast<float>(0.3 * std::sin(2.0 * 3.14159265 * 440.0 * t)
                                         + 0.25 * std::sin(2.0 * 3.14159265 * 554.365 * t)
                                         + 0.25 * std::sin(2.0 * 3.14159265 * 659.255 * t));
        triad.setSample(0, i, v);
        triad.setSample(1, i, v);
    }
    SampleRecord triadRec;
    AudioAnalyzer::analyzeBuffer(triad, 44100.0, "unnamed_synth_loop", triadRec);
    EXPECT_TRUE(triadRec.detectedKey == 9 && triadRec.detectedKeyMode == KeyMode::Major, "Krumhansl-Schmuckler detects A Major for A-major triad");
    EXPECT_TRUE(!triadRec.isOneShot && triadRec.autoCategory == PoolCategory::Melodic, "2s tonal synth loop is classified as Melodic loop");

    // Verify A minor triad (A4=440, C5=523.25, E5=659.25) detects A Minor and relative Major/Minor transpose
    juce::AudioBuffer<float> minorTriad(2, 88200);
    for (int i = 0; i < 88200; ++i)
    {
        const double t = static_cast<double>(i) / 44100.0;
        const float v = static_cast<float>(0.3 * std::sin(2.0 * 3.14159265 * 440.0 * t)
                                         + 0.25 * std::sin(2.0 * 3.14159265 * 523.251 * t)
                                         + 0.25 * std::sin(2.0 * 3.14159265 * 659.255 * t));
        minorTriad.setSample(0, i, v);
        minorTriad.setSample(1, i, v);
    }
    SampleRecord minorRec;
    AudioAnalyzer::analyzeBuffer(minorTriad, 44100.0, "120_pad_loop", minorRec);
    EXPECT_TRUE(minorRec.detectedKey == 9 && minorRec.detectedKeyMode == KeyMode::Minor, "Detects A Minor for A-minor triad");
    EXPECT_TRUE(computeRelativeKeyTranspose(9, KeyMode::Minor, 0, KeyMode::Major) == 0, "A Min -> C Maj relative shift == 0 st");
    EXPECT_TRUE(computeRelativeKeyTranspose(9, KeyMode::Minor, 2, KeyMode::Major) == 2, "A Min -> D Maj relative shift == +2 st");
    EXPECT_TRUE(minorRec.shouldFollowTargetKey(PoolCategory::Texture), "Tonal Texture follows Target Key");
    EXPECT_TRUE(!minorRec.shouldFollowTargetKey(PoolCategory::Drum), "Drum never follows Target Key");

    // Verify short drum one-shot is detected as One-Shot and NEVER classified as Melodic
    juce::AudioBuffer<float> shortHit(2, 11025); // 0.25s
    for (int i = 0; i < 11025; ++i)
    {
        const float env = std::exp(-static_cast<float>(i) / 1400.0f);
        const float v = env * std::sin(2.0f * 3.14159265f * 75.0f * static_cast<float>(i) / 44100.0f);
        shortHit.setSample(0, i, v);
        shortHit.setSample(1, i, v);
    }
    SampleRecord hitRec;
    AudioAnalyzer::analyzeBuffer(shortHit, 44100.0, "Drums/One Shots/BD_01", hitRec);
    EXPECT_TRUE(hitRec.isOneShot && hitRec.autoCategory == PoolCategory::Drum, "Short BD one-shot is rejected as One-Shot Drum, never Melodic");

    // Verify 2.5s decaying reverb stab (no 'loop' tag) is caught as One-Shot via decay-tail detector
    juce::AudioBuffer<float> reverbStab(2, 110250); // 2.5s
    for (int i = 0; i < 110250; ++i)
    {
        const float env = std::exp(-static_cast<float>(i) / 14000.0f);
        const float v = env * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / 44100.0f);
        reverbStab.setSample(0, i, v);
        reverbStab.setSample(1, i, v);
    }
    SampleRecord stabRec;
    AudioAnalyzer::analyzeBuffer(reverbStab, 44100.0, "Synth_Note_A", stabRec);
    EXPECT_TRUE(stabRec.isOneShot, "2.5s decaying single-hit synth stab is detected as One-Shot");

    // Key filename-first parser regression tests (folder names, E_Piano, CM vs Cm, Part_A)
    {
        int k = -1;
        KeyMode m = KeyMode::Major;
        EXPECT_TRUE(AudioAnalyzer::parseKeyAndModeFromFilename("Splice/A_Pack/Vol_B/E_Piano_120_F#m.wav", k, m)
                    && k == 6 && m == KeyMode::Minor,
                    "Filename F#m wins over folder A_Pack/Vol_B and E_Piano");
        EXPECT_TRUE(AudioAnalyzer::parseKeyAndModeFromFilename("Loops/120_CM_Synth_Loop.wav", k, m)
                    && k == 0 && m == KeyMode::Major,
                    "Uppercase CM parses as C Major, never C Minor");
        EXPECT_TRUE(AudioAnalyzer::parseKeyAndModeFromFilename("Loops/120_Bbmin_Pad.wav", k, m)
                    && k == 10 && m == KeyMode::Minor,
                    "Bbmin parses as A#/Bb Minor (10)");
        EXPECT_TRUE(!AudioAnalyzer::parseKeyAndModeFromFilename("Splice/A_Pack/E_Piano_Part_B_Loop.wav", k, m),
                    "E_Piano and Part_B do NOT trigger false E Major or B Major");

        // P0 BPM filename parser tests (leading BPM + folder isolation)
        EXPECT_NEAR(AudioAnalyzer::parseBpmFromFilename("Pack_100/128_Am_Synth_Pad.wav"), 128.0, 0.01,
                    "Leading BPM 128 in filename wins over folder Pack_100");
        EXPECT_NEAR(AudioAnalyzer::parseBpmFromFilename("Loops/Funk_Drum_Break_124.wav"), 124.0, 0.01,
                    "Trailing BPM 124 in filename parses cleanly");
    }

    // Verify Melodic transposition (+3 semitones -> C) actually shifts pitch in CacheManager
    auto shifted = CacheManager::prepareAudioOffline(triad, 44100.0, 120.0, 120.0, +3, 44100.0, SliceMode::Grid, PoolCategory::Melodic, 1);
    EXPECT_TRUE(shifted->pitchSemitones == 3, "Melodic cache records +3 semitones");
    SampleRecord shiftedRec;
    AudioAnalyzer::analyzeBuffer(shifted->audio, 44100.0, "shifted", shiftedRec);
    EXPECT_TRUE(shiftedRec.detectedKey == 0, "Transposing A major by +3 semitones shifts detected key to C (0)");
}

static juce::AudioBuffer<float> makeDecayHit(double sr, double sec, double freqHz, double tauSec, bool noisy = false)
{
    const int n = static_cast<int>(sr * sec);
    juce::AudioBuffer<float> buf(2, n);
    uint32_t rng = 0x12345678u;
    for (int i = 0; i < n; ++i)
    {
        const double t = static_cast<double>(i) / sr;
        const float env = static_cast<float>(std::exp(-t / tauSec));
        float sig = static_cast<float>(std::sin(2.0 * 3.14159265 * freqHz * t));
        if (noisy)
        {
            rng = rng * 1664525u + 1013904223u;
            const float wn = (static_cast<float>((rng >> 8) & 0xFFFF) / 32768.0f) - 1.0f;
            sig = 0.25f * sig + 0.75f * wn;
        }
        buf.setSample(0, i, env * sig);
        buf.setSample(1, i, env * sig);
    }
    return buf;
}

static juce::AudioBuffer<float> makeRiserBuffer(double sr, double sec)
{
    const int n = static_cast<int>(sr * sec);
    juce::AudioBuffer<float> buf(2, n);
    uint32_t rng = 0x98765432u;
    double phase = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double u = static_cast<double>(i) / static_cast<double>(std::max(1, n - 1));
        const float env = static_cast<float>(0.05 + 0.90 * u * u);
        const double f = 180.0 + 1800.0 * u * u;
        phase += 2.0 * 3.14159265 * f / sr;
        rng = rng * 1664525u + 1013904223u;
        const float wn = (static_cast<float>((rng >> 8) & 0xFFFF) / 32768.0f) - 1.0f;
        const float v = env * (0.4f * static_cast<float>(std::sin(phase)) + 0.6f * wn);
        buf.setSample(0, i, v);
        buf.setSample(1, i, v);
    }
    return buf;
}

static juce::AudioBuffer<float> makePeriodicDrumLoop(double sr, double sec, double bpm)
{
    const int n = static_cast<int>(sr * sec);
    juce::AudioBuffer<float> buf(2, n);
    buf.clear();
    const int stepSamples = std::max(1, static_cast<int>(sr * (60.0 / bpm) * 0.5)); // 1/8th hits
    uint32_t rng = 0xCAFEBABEu;
    for (int pos = 0; pos < n; pos += stepSamples)
    {
        const bool isKick = ((pos / stepSamples) % 2 == 0);
        const int hitLen = std::min(n - pos, static_cast<int>(sr * 0.14));
        for (int i = 0; i < hitLen; ++i)
        {
            const double t = static_cast<double>(i) / sr;
            const float env = static_cast<float>(std::exp(-t / (isKick ? 0.045 : 0.022)));
            rng = rng * 1664525u + 1013904223u;
            const float wn = (static_cast<float>((rng >> 8) & 0xFFFF) / 32768.0f) - 1.0f;
            const float v = isKick
                ? env * static_cast<float>(std::sin(2.0 * 3.14159265 * (55.0 + 70.0 * std::exp(-t / 0.02)) * t))
                : env * wn * 0.85f;
            buf.addSample(0, pos + i, v);
            buf.addSample(1, pos + i, v);
        }
    }
    return buf;
}

static juce::AudioBuffer<float> makeHarmonicLoop(double sr, double sec, double f1, double f2, double f3, bool pulsed)
{
    const int n = static_cast<int>(sr * sec);
    juce::AudioBuffer<float> buf(2, n);
    for (int i = 0; i < n; ++i)
    {
        const double t = static_cast<double>(i) / sr;
        const float env = pulsed ? static_cast<float>(0.45 + 0.50 * std::abs(std::sin(2.0 * 3.14159265 * 2.0 * t))) : 0.72f;
        const float v = env * static_cast<float>(0.35 * std::sin(2.0 * 3.14159265 * f1 * t)
                                               + 0.25 * std::sin(2.0 * 3.14159265 * f2 * t)
                                               + 0.20 * std::sin(2.0 * 3.14159265 * f3 * t));
        buf.setSample(0, i, v);
        buf.setSample(1, i, v);
    }
    return buf;
}

static void testClassificationRegression16Cases()
{
    const double sr = 44100.0;

    struct Fixture
    {
        const char* name;
        const char* pathHint;
        juce::AudioBuffer<float> audio;
        SampleType expectedType;
        SoundCategory expectedCat;
        bool isKnownOneShot;
        bool checkExact;
    };

    std::vector<Fixture> fixtures;
    fixtures.push_back({ "Kick One Shot", "Drums/One Shots/Kick_Punch_01", makeDecayHit(sr, 0.35, 62.0, 0.055, false), SampleType::OneShot, SoundCategory::Drums, true, true });
    fixtures.push_back({ "Snare One Shot", "Drums/One Shots/Snare_Crack_04", makeDecayHit(sr, 0.30, 195.0, 0.045, true), SampleType::OneShot, SoundCategory::Drums, true, true });
    fixtures.push_back({ "Pitched 808 One Shot", "808s/One Shots/808_Sub_C_OneShot", makeDecayHit(sr, 1.40, 65.41, 0.32, false), SampleType::OneShot, SoundCategory::Drums, true, true });
    fixtures.push_back({ "Synth One Shot", "Synths/One Shots/Synth_Stab_Am", makeDecayHit(sr, 1.60, 440.0, 0.25, false), SampleType::OneShot, SoundCategory::Melodic, true, true });
    fixtures.push_back({ "Long FX Impact", "FX/Impacts/Cinematic_Boom_Impact", makeDecayHit(sr, 3.80, 90.0, 0.75, true), SampleType::OneShot, SoundCategory::FX, true, true });
    fixtures.push_back({ "FX Riser", "FX/Risers/White_Sweep_Riser_128", makeRiserBuffer(sr, 4.0), SampleType::OneShot, SoundCategory::FX, true, true });
    fixtures.push_back({ "Short Melodic Loop", "Melodic/Loops/Arp_Lead_120_C", makeHarmonicLoop(sr, 2.0, 261.63, 329.63, 392.0, true), SampleType::Loop, SoundCategory::Melodic, false, true });
    fixtures.push_back({ "Sustained Pad Loop", "Pads/Loops/Warm_Pad_Loop_110_Am", makeHarmonicLoop(sr, 4.0, 220.0, 261.63, 329.63, false), SampleType::Loop, SoundCategory::Melodic, false, true });
    fixtures.push_back({ "Drum Break", "Drums/Breaks/Funk_Drum_Break_120", makePeriodicDrumLoop(sr, 4.0, 120.0), SampleType::Loop, SoundCategory::Drums, false, true });
    fixtures.push_back({ "Percussion Loop", "Drums/Perc/Top_Perc_Loop_124", makePeriodicDrumLoop(sr, 2.0, 124.0), SampleType::Loop, SoundCategory::Drums, false, true });
    fixtures.push_back({ "Vocal Phrase", "Vocals/Phrases/Soul_Vocal_Phrase_F", makeHarmonicLoop(sr, 2.8, 349.23, 440.0, 523.25, true), SampleType::Phrase, SoundCategory::Melodic, false, true });
    fixtures.push_back({ "Texture Loop", "Textures/Loops/Ambient_Drone_Texture_Loop", makeHarmonicLoop(sr, 4.0, 146.83, 220.0, 293.66, false), SampleType::Loop, SoundCategory::Texture, false, true });
    fixtures.push_back({ "Ambiguous Filename", "Unsorted/Sample_0042", makeDecayHit(sr, 0.55, 80.0, 0.08, true), SampleType::OneShot, SoundCategory::Drums, true, false });
    fixtures.push_back({ "Missing Metadata", "Misc/Untitled_Track_09", makeHarmonicLoop(sr, 4.0, 261.63, 329.63, 392.0, true), SampleType::Loop, SoundCategory::Melodic, false, false });
    fixtures.push_back({ "Incorrect BPM Metadata", "Pack/Kick_128bpm_Hit", makeDecayHit(sr, 0.35, 65.0, 0.05, false), SampleType::OneShot, SoundCategory::Drums, true, true });
    fixtures.push_back({ "Conflicting Folder/Name", "Drums/One Shots/Melodic_Pad_01", makeDecayHit(sr, 0.45, 110.0, 0.07, true), SampleType::OneShot, SoundCategory::Drums, true, false });

    QuickLoadSettings melodicLoopsFilter;
    melodicLoopsFilter.typeFilter = QuickLoadTypeFilter::Loops;
    melodicLoopsFilter.pool = QuickLoadPool::Melodic;

    int exactTotal = 0;
    int typeCorrect = 0;
    int catCorrect = 0;
    int unknownCount = 0;
    int oneShotTotal = 0;
    int oneShotLeakedIntoMelodicLoops = 0;

    const auto t0 = std::chrono::steady_clock::now();
    for (const auto& fx : fixtures)
    {
        SampleRecord rec;
        AudioAnalyzer::analyzeBuffer(fx.audio, sr, fx.pathHint, rec);
        const bool entersMelodicLoops = rec.matchesStrictFilter(melodicLoopsFilter);

        if (fx.isKnownOneShot)
        {
            ++oneShotTotal;
            if (entersMelodicLoops)
            {
                ++oneShotLeakedIntoMelodicLoops;
                std::cerr << "[LEAK] One-shot '" << fx.name << "' entered Melodic+Loops! Evidence: "
                          << rec.classificationEvidence << "\n";
            }
        }
        if (rec.sampleType == SampleType::Unknown || rec.soundCategory == SoundCategory::Unknown)
            ++unknownCount;

        if (fx.checkExact)
        {
            ++exactTotal;
            if (rec.sampleType == fx.expectedType) ++typeCorrect;
            else std::cerr << "[MISMATCH Type] " << fx.name << ": got " << sampleTypeLabel(rec.sampleType)
                           << " expected " << sampleTypeLabel(fx.expectedType) << " (" << rec.classificationEvidence << ")\n";
            if (rec.soundCategory == fx.expectedCat) ++catCorrect;
            else std::cerr << "[MISMATCH Cat] " << fx.name << ": got " << soundCategoryLabel(rec.soundCategory)
                           << " expected " << soundCategoryLabel(fx.expectedCat) << " (" << rec.classificationEvidence << ")\n";
        }
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

    const double typeAcc = exactTotal > 0 ? (100.0 * typeCorrect / exactTotal) : 0.0;
    const double catAcc  = exactTotal > 0 ? (100.0 * catCorrect / exactTotal) : 0.0;
    const double unknownRate = 100.0 * unknownCount / static_cast<double>(fixtures.size());
    const double leakRate = oneShotTotal > 0 ? (100.0 * oneShotLeakedIntoMelodicLoops / oneShotTotal) : 0.0;

    std::cout << "[Classification 16-Case Metrics] "
              << "TypeAcc=" << typeAcc << "% (" << typeCorrect << "/" << exactTotal << "), "
              << "CatAcc=" << catAcc << "% (" << catCorrect << "/" << exactTotal << "), "
              << "UnknownRate=" << unknownRate << "%, "
              << "OneShotLeakage=" << leakRate << "% (" << oneShotLeakedIntoMelodicLoops << "/" << oneShotTotal << "), "
              << "Time=" << elapsedMs << " ms (" << (elapsedMs / static_cast<double>(fixtures.size())) << " ms/sample)\n";

    EXPECT_TRUE(oneShotLeakedIntoMelodicLoops == 0, "Melodic+Loops NEVER includes any known Drum/FX/Synth/808 One Shot (0% leakage)");
    EXPECT_TRUE(typeAcc >= 85.0, "SampleType accuracy >= 85% across labeled regression fixtures");
    EXPECT_TRUE(catAcc >= 85.0, "SoundCategory accuracy >= 85% across labeled regression fixtures");
}

static void testStrictFilterAndFrozenExceptions()
{
    SampleRecord rec;
    rec.analysisStatus = AnalysisStatus::Ready;
    rec.sampleType = SampleType::Loop;
    rec.sampleTypeConfidence = 0.80f;
    rec.soundCategory = SoundCategory::Melodic;
    rec.categoryConfidence = 0.85f;

    QuickLoadSettings ql;
    ql.typeFilter = QuickLoadTypeFilter::Loops;
    ql.pool = QuickLoadPool::Melodic;
    EXPECT_TRUE(rec.matchesStrictFilter(ql), "High-confidence Melodic Loop passes Melodic+Loops filter");

    rec.categoryConfidence = 0.30f;
    EXPECT_TRUE(!rec.matchesStrictFilter(ql), "Low-confidence Melodic sample rejected by strict filter");

    rec.manualCategoryOverride = static_cast<int>(SoundCategory::Melodic);
    EXPECT_TRUE(rec.matchesStrictFilter(ql), "Manual category override passes strict filter");

    rec.analysisStatus = AnalysisStatus::Analyzing;
    EXPECT_TRUE(!rec.matchesStrictFilter(ql), "Analyzing sample excluded from strict filter");

    SampleRecord frozenDrum;
    frozenDrum.analysisStatus = AnalysisStatus::Ready;
    frozenDrum.sampleType = SampleType::Loop;
    frozenDrum.sampleTypeConfidence = 0.90f;
    frozenDrum.soundCategory = SoundCategory::Drums;
    frozenDrum.categoryConfidence = 0.92f;
    EXPECT_TRUE(!frozenDrum.matchesStrictFilter(ql), "Frozen Drum source cleanly identified as outside Melodic+Loops filter");
}

static void testMusicalityEnhancements()
{
    const double sr = 44100.0;

    // 1. Slice progression (never stuck on slice 0 at Chaos = 0) & Texture slice density >= 4
    auto snap = makeTestSnapshot(2, sr);
    snap.relay.chaos = 0.0f;
    snap.relay.routingMode = RoutingMode::RoundRobin;
    RelayArbiter arbiter;
    arbiter.prepare(sr, 256);
    const auto evs = arbiter.simulateSequenceEvents(snap, 120.0, 16.0, 4, 4); // 32 eighth steps (2 cycles of 16)
    EXPECT_TRUE(evs.size() >= 32, "Simulated 32 steps for musicality verification");
    int distinctSlices = 0;
    std::array<bool, 32> seenSlice {};
    for (int i = 0; i < 16; ++i)
    {
        const int sl = evs[static_cast<size_t>(i)].sliceIndex;
        if (sl >= 0 && sl < 32 && !seenSlice[static_cast<size_t>(sl)])
        {
            seenSlice[static_cast<size_t>(sl)] = true;
            ++distinctSlices;
        }
    }
    EXPECT_TRUE(distinctSlices >= 3, "At Chaos=0, slice start advances across multiple slices instead of sticking to slice 0");

    // 2. 16-step repeatable groove (step i == step i + 16 for same seed)
    bool repeats16 = true;
    for (int i = 0; i < 16; ++i)
    {
        if (evs[static_cast<size_t>(i)].laneIndex != evs[static_cast<size_t>(i + 16)].laneIndex
            || evs[static_cast<size_t>(i)].sliceIndex != evs[static_cast<size_t>(i + 16)].sliceIndex)
        {
            repeats16 = false;
            break;
        }
    }
    EXPECT_TRUE(repeats16, "16-step collage groove repeats identically every 16 steps for the same seed");

    // 3. Long Relay Rate (1 Bar) plays continuously past slice.endFrame without cutting to silence
    auto longSnap = makeTestSnapshot(1, sr);
    longSnap.relay.relayRate = DivisionId::Bar1;
    longSnap.relay.gateLength = 0.95f;
    arbiter.reset();
    juce::AudioBuffer<float> block(2, 512);
    RelayArbiter::TransportInfo t;
    t.isPlaying = true;
    t.bpm = 120.0;
    double lateEnergy = 0.0;
    // Render 1.5 seconds (3 beats > 0.5-beat slice duration) and measure energy in the last 0.3s
    for (int b = 0; b < 130; ++b)
    {
        t.ppqPosition = (static_cast<double>(b * 512) / sr) * (120.0 / 60.0);
        arbiter.processBlock(block, longSnap, t, nullptr, nullptr);
        if (b >= 100)
        {
            for (int i = 0; i < 512; ++i)
                lateEnergy += std::abs(block.getSample(0, i));
        }
    }
    EXPECT_TRUE(lateEnergy > 50.0, "1-Bar Relay step flows continuously through loop past single slice endFrame");

    // 4. Texture loop gets >= 4 slices & Silent slices are automatically skipped
    juce::AudioBuffer<float> texBuf(2, static_cast<int>(sr * 2.0));
    texBuf.clear();
    // Put audio ONLY in second half (first half silent)
    for (int i = static_cast<int>(sr); i < static_cast<int>(sr * 2.0); ++i)
    {
        const float v = 0.4f * static_cast<float>(std::sin(2.0 * 3.14159265 * 220.0 * static_cast<double>(i) / sr));
        texBuf.setSample(0, i, v);
        texBuf.setSample(1, i, v);
    }
    auto texPrep = CacheManager::prepareAudioOffline(texBuf, sr, 120.0, 120.0, 0, sr, SliceMode::Texture, PoolCategory::Texture, 1);
    EXPECT_TRUE(texPrep->slices.size() >= 4, "2s Texture loop has at least 4 slices");

    AudioEngineSnapshot silentSnap;
    silentSnap.lanes[0].occupied = true;
    silentSnap.lanes[0].enabled = true;
    silentSnap.lanes[0].buffer = texPrep;
    silentSnap.relay.chaos = 0.0f;
    arbiter.reset();
    const auto silEvs = arbiter.simulateSequenceEvents(silentSnap, 120.0, 4.0, 4, 4);
    bool skippedSilent = true;
    for (const auto& e : silEvs)
        if (e.sliceIndex >= 0 && texPrep->slices[static_cast<size_t>(e.sliceIndex)].peakEnergy < 0.025f)
            skippedSilent = false;
    EXPECT_TRUE(skippedSilent, "Silent/dead slices are automatically skipped during playback");

    // 5. Gentle RMS loudness normalization brings quiet & loud loops within 3 dB without clipping
    juce::AudioBuffer<float> quietLoop(2, static_cast<int>(sr * 2.0));
    juce::AudioBuffer<float> loudLoop(2, static_cast<int>(sr * 2.0));
    for (int i = 0; i < quietLoop.getNumSamples(); ++i)
    {
        const float s = static_cast<float>(std::sin(2.0 * 3.14159265 * 330.0 * static_cast<double>(i) / sr));
        quietLoop.setSample(0, i, s * 0.04f);
        quietLoop.setSample(1, i, s * 0.04f);
        loudLoop.setSample(0, i, s * 0.90f);
        loudLoop.setSample(1, i, s * 0.90f);
    }
    auto qPrep = CacheManager::prepareAudioOffline(quietLoop, sr, 120.0, 120.0, 0, sr, SliceMode::Grid, PoolCategory::Melodic, 1);
    auto lPrep = CacheManager::prepareAudioOffline(loudLoop, sr, 120.0, 120.0, 0, sr, SliceMode::Grid, PoolCategory::Melodic, 2);
    const float qRms = qPrep->audio.getRMSLevel(0, 0, qPrep->audio.getNumSamples());
    const float lRms = lPrep->audio.getRMSLevel(0, 0, lPrep->audio.getNumSamples());
    const float ratioDb = std::abs(20.0f * std::log10(std::max(1e-5f, lRms) / std::max(1e-5f, qRms)));
    EXPECT_TRUE(ratioDb < 3.5f, "RMS normalization balances quiet and loud loops within 3.5 dB");
    EXPECT_TRUE(lPrep->audio.getMagnitude(0, lPrep->audio.getNumSamples()) <= 0.93f, "Peak ceiling prevents clipping after normalization");
}

static void writeWavFile(const juce::File& file, const juce::AudioBuffer<float>& buf, double sr)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> out(file.createOutputStream());
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(out.get(), sr, static_cast<unsigned int>(buf.getNumChannels()), 16, {}, 0));
    if (w)
    {
        out.release();
        w->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples());
    }
}

static void testSampleLoadingWorkflow()
{
    const double sr = 44100.0;
    const auto tmpRoot = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("starlight_load_workflow_test");
    tmpRoot.deleteRecursively();
    tmpRoot.createDirectory();

    // Populate a realistic mini sample library across all 4 categories & types
    for (int i = 1; i <= 5; ++i)
        writeWavFile(tmpRoot.getChildFile("Melodic/Loops/Arp_Lead_120_C_" + juce::String(i) + ".wav"),
                     makeHarmonicLoop(sr, 2.0, 261.63 + i * 10.0, 329.63, 392.0, true), sr);
    for (int i = 1; i <= 3; ++i)
        writeWavFile(tmpRoot.getChildFile("Drums/Loops/Funk_Drum_Break_120_" + juce::String(i) + ".wav"),
                     makePeriodicDrumLoop(sr, 2.0, 120.0), sr);
    for (int i = 1; i <= 3; ++i)
        writeWavFile(tmpRoot.getChildFile("Textures/Loops/Ambient_Drone_Texture_Loop_" + juce::String(i) + ".wav"),
                     makeHarmonicLoop(sr, 2.0, 146.83 + i * 5.0, 220.0, 293.66, false), sr);
    for (int i = 1; i <= 2; ++i)
        writeWavFile(tmpRoot.getChildFile("FX/Impacts/Cinematic_Boom_Impact_OneShot_" + juce::String(i) + ".wav"),
                     makeDecayHit(sr, 1.5, 90.0, 0.35, true), sr);
    // Add drum one-shots that MUST NEVER enter Melodic Loops
    for (int i = 1; i <= 3; ++i)
        writeWavFile(tmpRoot.getChildFile("Drums/One Shots/Kick_Punch_OneShot_" + juce::String(i) + ".wav"),
                     makeDecayHit(sr, 0.35, 62.0, 0.055, false), sr);

    StarlightAudioProcessor proc;
    proc.prepareToPlay(sr, 512);

    // Edge case 1: Empty library cannot load
    {
        const auto v = proc.validateLoadConfig(proc.getQuickLoadSettings());
        EXPECT_TRUE(!v.canLoad && v.hasWarning, "Empty library reports cannot load with warning");
    }

    proc.addLibraryFolder(tmpRoot, false);
    // Wait for background scan + classification
    for (int w = 0; w < 60; ++w)
    {
        juce::Thread::sleep(50);
        const auto st = proc.getLibraryStats();
        if (st.numFiles >= 16 && !st.isScanning && !st.isAnalyzing)
            break;
    }

    // Test Quick Load: Melodic + Loop + 4
    QuickLoadSettings ql = proc.getQuickLoadSettings();
    ql.mode = LoadMode::QuickLoad;
    ql.pool = QuickLoadPool::Melodic;
    ql.typeFilter = QuickLoadTypeFilter::Loops;
    ql.sourceCount = 4;
    proc.setQuickLoadSettings(ql);

    const auto counts = proc.getFilterCountsSnapshot();
    EXPECT_TRUE(counts.categoryCounts[1] == 5, "Dynamic filter count accurately reports 5 Melodic Loops");
    EXPECT_TRUE(counts.categoryCounts[2] == 3, "Dynamic filter count accurately reports 3 Drum Loops");
    EXPECT_TRUE(counts.categoryCounts[3] == 3, "Dynamic filter count accurately reports 3 Texture Loops");

    proc.triggerQuickLoad();
    for (int w = 0; w < 40 && proc.getQuickLoadStatus() == QuickLoadStatus::Preparing; ++w)
        juce::Thread::sleep(40);

    {
        const auto ui = proc.getUiStateCopy();
        int melodicLoops = 0;
        for (int i = 0; i < 4; ++i)
        {
            const auto& l = ui.lanes[static_cast<size_t>(i)];
            if (l.occupied && l.soundCategory == SoundCategory::Melodic && l.sampleType == SampleType::Loop)
                ++melodicLoops;
        }
        EXPECT_TRUE(melodicLoops == 4, "Quick Load Melodic+Loop+4 loads exactly 4 Melodic Loops and 0 One Shots");
    }

    // Test Custom Mix: 3 Melodic Loops + 2 Drum Loops + 2 Texture Loops + 1 FX One Shot
    ql.mode = LoadMode::CustomMix;
    ql.customMix.categories[0] = { SoundCategory::Melodic, QuickLoadTypeFilter::Loops,    3 };
    ql.customMix.categories[1] = { SoundCategory::Drums,   QuickLoadTypeFilter::Loops,    2 };
    ql.customMix.categories[2] = { SoundCategory::Texture, QuickLoadTypeFilter::Loops,    2 };
    ql.customMix.categories[3] = { SoundCategory::FX,      QuickLoadTypeFilter::OneShots, 1 };
    proc.setQuickLoadSettings(ql);

    const auto mixValid = proc.validateLoadConfig(ql);
    EXPECT_TRUE(mixValid.canLoad, "Custom Mix 3M+2D+2T+1FX validates cleanly against indexed library");

    proc.triggerQuickLoad();
    for (int w = 0; w < 40 && proc.getQuickLoadStatus() == QuickLoadStatus::Preparing; ++w)
        juce::Thread::sleep(40);

    {
        const auto ui = proc.getUiStateCopy();
        int nM = 0, nD = 0, nT = 0, nFX = 0;
        for (const auto& l : ui.lanes)
        {
            if (!l.occupied) continue;
            if (l.soundCategory == SoundCategory::Melodic && l.sampleType == SampleType::Loop) ++nM;
            else if (l.soundCategory == SoundCategory::Drums && l.sampleType == SampleType::Loop) ++nD;
            else if (l.soundCategory == SoundCategory::Texture && l.sampleType == SampleType::Loop) ++nT;
            else if (l.soundCategory == SoundCategory::FX && l.sampleType == SampleType::OneShot) ++nFX;
        }
        EXPECT_TRUE(nM == 3 && nD == 2 && nT == 2 && nFX == 1,
                    "Custom Mix produces exact 3 Melodic Loops, 2 Drum Loops, 2 Texture Loops, 1 FX One Shot");
    }

    // Edge case 2: Insufficient samples rejected without silent substitution
    auto tooManyFx = ql;
    tooManyFx.customMix.categories[0].quantity = 1;
    tooManyFx.customMix.categories[1].quantity = 1;
    tooManyFx.customMix.categories[2].quantity = 1;
    tooManyFx.customMix.categories[3].quantity = 5; // only 2 FX One Shots exist!
    const auto insuffRes = proc.validateLoadConfig(tooManyFx);
    EXPECT_TRUE(!insuffRes.canLoad && insuffRes.hasWarning, "Insufficient Custom Mix category is blocked with warning");

    // Edge case 3: Frozen count > requested source count is blocked
    for (int i = 0; i < 4; ++i)
        proc.setLaneLock(i, true);
    auto smallQuick = ql;
    smallQuick.mode = LoadMode::QuickLoad;
    smallQuick.sourceCount = 2; // 4 frozen > 2 requested!
    const auto frozenConflict = proc.validateLoadConfig(smallQuick);
    EXPECT_TRUE(!frozenConflict.canLoad && frozenConflict.hasWarning, "Frozen count exceeding requested count is blocked");

    // Live-playback Collide test: calling triggerGlobalCollision() while playing changes sequence immediately
    // and clears stale recentStepLane telemetry without needing to pause!
    proc.setPreviewPlaying(true);
    juce::AudioBuffer<float> liveBuf(2, 512);
    juce::MidiBuffer liveMidi;
    for (int b = 0; b < 30; ++b)
        proc.processBlock(liveBuf, liveMidi);
    const auto beforeUi = proc.getUiStateCopy();
    proc.triggerGlobalCollision();
    const auto afterUi = proc.getUiStateCopy();
    EXPECT_TRUE(afterUi.globalSeed != beforeUi.globalSeed, "Live Collide advances globalSeed while playing");
    EXPECT_TRUE(proc.getTelemetry().recentStepLane[0].load() == -1,
                "Live Collide immediately clears stale Collage Flow step telemetry without pausing");
    int changedSteps = 0;
    for (int s = 0; s < kSequenceLength; ++s)
        if (afterUi.steps[static_cast<size_t>(s)].laneIndex != beforeUi.steps[static_cast<size_t>(s)].laneIndex
            || afterUi.steps[static_cast<size_t>(s)].sliceIndex != beforeUi.steps[static_cast<size_t>(s)].sliceIndex)
            ++changedSteps;
    EXPECT_TRUE(changedSteps > 0, "Live Collide generates a genuinely different lane/slice sequence");
    proc.setPreviewPlaying(false);

    // Edge case 4: State save & restore preserves both Quick Load, Custom Mix, AND per-lane overrides/mute/canvasPos
    proc.setLaneMute(0, true);
    proc.setLaneKeyOverride(0, 7, 1); // G Minor
    proc.setLaneCanvasPosition(0, 0.22f, -0.31f);
    proc.alignPoolToLaneKey(0);
    EXPECT_TRUE(proc.getUiStateCopy().targetKey == 7 && proc.getUiStateCopy().targetKeyMode == KeyMode::Minor,
                "alignPoolToLaneKey sets global Target Key & Mode to the anchor sample's key");

    juce::MemoryBlock saved;
    proc.getStateInformation(saved);
    StarlightAudioProcessor restored;
    restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    const auto rql = restored.getQuickLoadSettings();
    const auto rui = restored.getUiStateCopy();
    EXPECT_TRUE(rql.mode == LoadMode::CustomMix && rql.sourceCount == 4
                && rql.customMix.categories[0].quantity == 3 && rql.customMix.categories[3].quantity == 1,
                "Project state save/restore preserves both Quick Load and Custom Mix configurations");
    EXPECT_TRUE(rui.lanes[0].mute && rui.lanes[0].overrideKey == 7 && rui.lanes[0].overrideKeyMode == 1
                && std::abs(rui.lanes[0].canvasX - 0.22f) < 0.02f,
                "Project state reload preserves lane mute, manual Key/Mode override, and Gravity canvas position");

    tmpRoot.deleteRecursively();
}

static void testOfflineExport()
{
    const double sr = 44100.0;
    auto snap = std::make_shared<AudioEngineSnapshot>(makeTestSnapshot(3, sr));
    const auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
    const auto wavFile = tmpDir.getChildFile("starlight_test_export.wav");
    const auto midFile = tmpDir.getChildFile("starlight_test_export.mid");

    EXPECT_TRUE(Exporter::exportWav(wavFile, snap, 120.0, sr, 1), "Offline WAV export succeeded");
    EXPECT_TRUE(wavFile.existsAsFile() && wavFile.getSize() > 10000, "Exported WAV is valid & non-empty");
    EXPECT_TRUE(Exporter::exportMidi(midFile, snap, 120.0, 1), "Offline MIDI export succeeded");
    EXPECT_TRUE(midFile.existsAsFile() && midFile.getSize() > 20, "Exported MIDI is valid & non-empty");

    wavFile.deleteFile();
    midFile.deleteFile();
}

int main()
{
    juce::ScopedJuceInitialiser_GUI guiInit;
    std::cout << "Running starlight DSP & Relay automated test suite...\n";
    testExtendedSubdivisions();
    testStrictChokeAndMicroXFade();
    testAntiRepeatAndEdgeCases();
    testDeterminismAcrossBufferSizesAndSerialization();
    testLfoAndCategorySafety();
    testClassificationRegression16Cases();
    testStrictFilterAndFrozenExceptions();
    testMusicalityEnhancements();
    testSampleLoadingWorkflow();
    testOfflineExport();

    if (gFailures == 0)
    {
        std::cout << "ALL STARLIGHT TESTS PASSED (0 failures).\n";
        return 0;
    }
    std::cerr << gFailures << " test(s) failed.\n";
    return 1;
}
