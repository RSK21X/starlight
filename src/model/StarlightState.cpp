#include "model/StarlightState.h"

namespace starlight
{

void computeDefaultOrbitalPosition(int laneIndex, int totalActive, float& outX, float& outY) noexcept
{
    // Deterministic asymmetrical golden-angle composition with natural spatial balance
    // (avoids rigid 4-cardinal NSEW layout and prevents overlap for 1..8 sources).
    static constexpr float kPresetX[8] = { -0.52f,  0.54f, -0.36f,  0.46f, -0.74f,  0.76f,  0.04f, -0.08f };
    static constexpr float kPresetY[8] = { -0.44f, -0.34f,  0.50f,  0.48f,  0.08f,  0.04f, -0.66f,  0.66f };
    (void)totalActive;
    const int idx = std::clamp(laneIndex, 0, 7);
    outX = kPresetX[idx];
    outY = kPresetY[idx];
}

std::unique_ptr<juce::XmlElement> serializeStateToXml(
    uint64_t globalSeed,
    bool seedLocked,
    int targetKey,
    const RelayConfig& relay,
    const std::array<LfoConfig, kNumLfos>& lfos,
    const ModulationMatrix& modMatrix,
    const std::array<SourceLaneState, kMaxLanes>& lanes,
    const std::array<SequenceStep, kSequenceLength>& steps,
    const std::array<VariationSlot, kNumVariations>& variations)
{
    auto root = std::make_unique<juce::XmlElement>("starlightState");
    root->setAttribute("schemaVersion", kSchemaVersion);
    root->setAttribute("rngVersion", static_cast<int>(SeedRng::kAlgorithmVersion));
    root->setAttribute("globalSeed", juce::String(globalSeed));
    root->setAttribute("seedLocked", seedLocked);
    root->setAttribute("targetKey", targetKey);

    auto* relayEl = root->createNewChildElement("relay");
    relayEl->setAttribute("enabled", relay.relayEnabled);
    relayEl->setAttribute("routingMode", static_cast<int>(relay.routingMode));
    relayEl->setAttribute("relayRate", static_cast<int>(relay.relayRate));
    relayEl->setAttribute("antiRepeat", relay.antiRepeat);
    relayEl->setAttribute("transitionPolicy", static_cast<int>(relay.transitionPolicy));
    relayEl->setAttribute("crossfadeMs", static_cast<double>(relay.crossfadeMs));
    relayEl->setAttribute("gateLength", static_cast<double>(relay.gateLength));
    relayEl->setAttribute("swing", static_cast<double>(relay.swing));
    relayEl->setAttribute("density", static_cast<double>(relay.density));
    relayEl->setAttribute("chaos", static_cast<double>(relay.chaos));
    relayEl->setAttribute("allowChromaticPitchMod", relay.allowChromaticPitchMod);
    relayEl->setAttribute("allowedRateMask", static_cast<int>(relay.discreteRateMod.allowedMask));
    relayEl->setAttribute("rateHysteresis", static_cast<double>(relay.discreteRateMod.hysteresis));

    auto* lfosEl = root->createNewChildElement("lfos");
    for (const auto& lfo : lfos)
    {
        auto* e = lfosEl->createNewChildElement("lfo");
        e->setAttribute("id", lfo.id);
        e->setAttribute("enabled", lfo.enabled);
        e->setAttribute("waveform", static_cast<int>(lfo.waveform));
        e->setAttribute("tempoSync", lfo.tempoSync);
        e->setAttribute("syncRate", static_cast<int>(lfo.syncRate));
        e->setAttribute("freeRateHz", static_cast<double>(lfo.freeRateHz));
        e->setAttribute("depth", static_cast<double>(lfo.depth));
        e->setAttribute("phaseOffset", static_cast<double>(lfo.phaseOffset));
        e->setAttribute("phaseMode", static_cast<int>(lfo.phaseMode));
        e->setAttribute("bipolar", lfo.bipolar);
        e->setAttribute("transportRetrigger", lfo.transportRetrigger);
    }

    auto* routesEl = root->createNewChildElement("modRoutes");
    for (const auto& r : modMatrix.routes)
    {
        if (!r.enabled || r.destination == ModDestId::None)
            continue;
        auto* e = routesEl->createNewChildElement("route");
        e->setAttribute("modId", r.modulatorId);
        e->setAttribute("dest", static_cast<int>(r.destination));
        e->setAttribute("lane", r.laneIndex);
        e->setAttribute("amount", static_cast<double>(r.amount));
        e->setAttribute("bipolar", r.bipolar);
        e->setAttribute("enabled", r.enabled);
    }

    auto* lanesEl = root->createNewChildElement("lanes");
    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& lane = lanes[static_cast<size_t>(i)];
        auto* e = lanesEl->createNewChildElement("lane");
        e->setAttribute("index", i);
        e->setAttribute("occupied", lane.occupied);
        e->setAttribute("enabled", lane.enabled);
        e->setAttribute("mute", lane.mute);
        e->setAttribute("solo", lane.solo);
        e->setAttribute("locked", lane.locked);
        e->setAttribute("sampleId", lane.sampleId);
        e->setAttribute("displayName", lane.displayName);
        e->setAttribute("filePath", lane.filePath);
        e->setAttribute("category", static_cast<int>(lane.category));
        e->setAttribute("overrideKey", lane.overrideKey);
        e->setAttribute("overrideKeyMode", lane.overrideKeyMode);
        e->setAttribute("octaveShift", lane.octaveShift);
        e->setAttribute("sliceMode", static_cast<int>(lane.sliceMode));
        e->setAttribute("gainDb", static_cast<double>(lane.gainDb));
        e->setAttribute("pan", static_cast<double>(lane.pan));
        e->setAttribute("filterCutoffHz", static_cast<double>(lane.filterCutoffHz));
        e->setAttribute("filterResonance", static_cast<double>(lane.filterResonance));
        e->setAttribute("textureMod", static_cast<double>(lane.textureMod));
        e->setAttribute("sliceStartNorm", static_cast<double>(lane.sliceStartNorm));
        e->setAttribute("sliceLengthBeats", static_cast<double>(lane.sliceLengthBeats));
        e->setAttribute("triggerProbability", static_cast<double>(lane.triggerProbability));
        e->setAttribute("canvasX", static_cast<double>(lane.canvasX));
        e->setAttribute("canvasY", static_cast<double>(lane.canvasY));
        e->setAttribute("laneSeedOffset", juce::String(lane.laneSeedOffset));
    }

    auto* stepsEl = root->createNewChildElement("steps");
    for (int i = 0; i < kSequenceLength; ++i)
    {
        const auto& s = steps[static_cast<size_t>(i)];
        auto* e = stepsEl->createNewChildElement("step");
        e->setAttribute("index", i);
        e->setAttribute("lane", s.laneIndex);
        e->setAttribute("slice", s.sliceIndex);
        e->setAttribute("locked", s.locked);
        e->setAttribute("gate", static_cast<double>(s.gateLength));
        e->setAttribute("start", static_cast<double>(s.sliceStartNorm));
        e->setAttribute("div", static_cast<int>(s.division));
    }

    auto* varsEl = root->createNewChildElement("variations");
    for (int i = 0; i < kNumVariations; ++i)
    {
        const auto& v = variations[static_cast<size_t>(i)];
        auto* e = varsEl->createNewChildElement("variation");
        e->setAttribute("slot", i);
        e->setAttribute("name", v.name);
        e->setAttribute("populated", v.populated);
        e->setAttribute("globalSeed", juce::String(v.globalSeed));
        e->setAttribute("routingMode", static_cast<int>(v.relay.routingMode));
        e->setAttribute("relayRate", static_cast<int>(v.relay.relayRate));
        if (v.populated)
        {
            e->setAttribute("relayEnabled", v.relay.relayEnabled);
            e->setAttribute("antiRepeat", v.relay.antiRepeat);
            e->setAttribute("transitionPolicy", static_cast<int>(v.relay.transitionPolicy));
            e->setAttribute("crossfadeMs", static_cast<double>(v.relay.crossfadeMs));
            e->setAttribute("gateLength", static_cast<double>(v.relay.gateLength));
            e->setAttribute("swing", static_cast<double>(v.relay.swing));
            e->setAttribute("density", static_cast<double>(v.relay.density));
            e->setAttribute("chaos", static_cast<double>(v.relay.chaos));

            auto* vlEl = e->createNewChildElement("varLanes");
            for (int l = 0; l < kMaxLanes; ++l)
            {
                auto* le = vlEl->createNewChildElement("l");
                le->setAttribute("i", l);
                le->setAttribute("lock", v.laneLocks[static_cast<size_t>(l)]);
                le->setAttribute("x", static_cast<double>(v.laneCanvasX[static_cast<size_t>(l)]));
                le->setAttribute("y", static_cast<double>(v.laneCanvasY[static_cast<size_t>(l)]));
            }
            auto* vsEl = e->createNewChildElement("varSteps");
            for (int s = 0; s < kSequenceLength; ++s)
            {
                const auto& st = v.steps[static_cast<size_t>(s)];
                auto* se = vsEl->createNewChildElement("s");
                se->setAttribute("i", s);
                se->setAttribute("lane", st.laneIndex);
                se->setAttribute("slice", st.sliceIndex);
                se->setAttribute("lock", st.locked);
                se->setAttribute("gate", static_cast<double>(st.gateLength));
            }
        }
    }

    return root;
}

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
    std::array<VariationSlot, kNumVariations>& variations)
{
    if (!xml.hasTagName("starlightState"))
        return false;

    const int version = xml.getIntAttribute("schemaVersion", 1);
    if (version > kSchemaVersion)
        return false;

    globalSeed = static_cast<uint64_t>(xml.getStringAttribute("globalSeed", "104729").getLargeIntValue());
    seedLocked = xml.getBoolAttribute("seedLocked", false);
    targetKey = std::clamp(xml.getIntAttribute("targetKey", 0), 0, 11);

    if (auto* relayEl = xml.getChildByName("relay"))
    {
        relay.relayEnabled = relayEl->getBoolAttribute("enabled", true);
        relay.routingMode = static_cast<RoutingMode>(std::clamp(relayEl->getIntAttribute("routingMode", 2), 0, 2));
        relay.relayRate = static_cast<DivisionId>(std::clamp(relayEl->getIntAttribute("relayRate", static_cast<int>(DivisionId::Eighth)), 0, kNumDivisions - 1));
        relay.antiRepeat = relayEl->getBoolAttribute("antiRepeat", false);
        relay.transitionPolicy = static_cast<TransitionPolicy>(std::clamp(relayEl->getIntAttribute("transitionPolicy", 1), 0, 1));
        relay.crossfadeMs = static_cast<float>(std::clamp(relayEl->getDoubleAttribute("crossfadeMs", 6.0), 3.0, 10.0));
        relay.gateLength = static_cast<float>(std::clamp(relayEl->getDoubleAttribute("gateLength", 0.85), 0.01, 1.0));
        relay.swing = static_cast<float>(std::clamp(relayEl->getDoubleAttribute("swing", 0.0), 0.0, 1.0));
        relay.density = static_cast<float>(std::clamp(relayEl->getDoubleAttribute("density", 1.0), 0.10, 1.0));
        relay.chaos = static_cast<float>(std::clamp(relayEl->getDoubleAttribute("chaos", 0.35), 0.0, 1.0));
        relay.allowChromaticPitchMod = relayEl->getBoolAttribute("allowChromaticPitchMod", false);
        relay.discreteRateMod.allowedMask = static_cast<uint32_t>(relayEl->getIntAttribute("allowedRateMask", static_cast<int>(relay.discreteRateMod.allowedMask)));
        relay.discreteRateMod.hysteresis = static_cast<float>(std::clamp(relayEl->getDoubleAttribute("rateHysteresis", 0.08), 0.0, 0.25));
    }

    if (auto* lfosEl = xml.getChildByName("lfos"))
    {
        int idx = 0;
        for (auto* e : lfosEl->getChildIterator())
        {
            if (idx >= kNumLfos) break;
            auto& lfo = lfos[static_cast<size_t>(idx)];
            lfo.id = idx;
            lfo.enabled = e->getBoolAttribute("enabled", true);
            lfo.waveform = static_cast<LfoWaveform>(std::clamp(e->getIntAttribute("waveform", 0), 0, static_cast<int>(LfoWaveform::Count) - 1));
            lfo.tempoSync = e->getBoolAttribute("tempoSync", true);
            lfo.syncRate = static_cast<LfoDivisionId>(std::clamp(e->getIntAttribute("syncRate", static_cast<int>(LfoDivisionId::Bar1)), 0, kNumLfoDivisions - 1));
            lfo.freeRateHz = static_cast<float>(std::clamp(e->getDoubleAttribute("freeRateHz", 0.5), 0.01, 20.0));
            lfo.depth = static_cast<float>(std::clamp(e->getDoubleAttribute("depth", 0.5), 0.0, 1.0));
            lfo.phaseOffset = static_cast<float>(std::clamp(e->getDoubleAttribute("phaseOffset", 0.0), 0.0, 1.0));
            lfo.phaseMode = static_cast<LfoPhaseMode>(std::clamp(e->getIntAttribute("phaseMode", 0), 0, 1));
            lfo.bipolar = e->getBoolAttribute("bipolar", true);
            lfo.transportRetrigger = e->getBoolAttribute("transportRetrigger", true);
            ++idx;
        }
    }

    modMatrix = ModulationMatrix{};
    if (auto* routesEl = xml.getChildByName("modRoutes"))
    {
        for (auto* e : routesEl->getChildIterator())
        {
            modMatrix.addOrUpdateRoute(
                e->getIntAttribute("modId", 0),
                static_cast<ModDestId>(std::clamp(e->getIntAttribute("dest", 0), 0, static_cast<int>(ModDestId::Count) - 1)),
                std::clamp(e->getIntAttribute("lane", -1), -1, kMaxLanes - 1),
                static_cast<float>(std::clamp(e->getDoubleAttribute("amount", 0.0), -1.0, 1.0)),
                e->getBoolAttribute("bipolar", true));
        }
    }

    if (auto* lanesEl = xml.getChildByName("lanes"))
    {
        for (auto* e : lanesEl->getChildIterator())
        {
            const int i = e->getIntAttribute("index", -1);
            if (i < 0 || i >= kMaxLanes) continue;
            auto& lane = lanes[static_cast<size_t>(i)];
            lane.laneIndex = i;
            lane.occupied = e->getBoolAttribute("occupied", false);
            lane.enabled = e->getBoolAttribute("enabled", true);
            lane.mute = e->getBoolAttribute("mute", false);
            lane.solo = e->getBoolAttribute("solo", false);
            lane.locked = e->getBoolAttribute("locked", false);
            lane.sampleId = e->getStringAttribute("sampleId");
            lane.displayName = e->getStringAttribute("displayName");
            lane.filePath = e->getStringAttribute("filePath");
            lane.category = static_cast<PoolCategory>(std::clamp(e->getIntAttribute("category", 0), 0, 2));
            lane.overrideKey = std::clamp(e->getIntAttribute("overrideKey", -1), -1, 11);
            lane.overrideKeyMode = std::clamp(e->getIntAttribute("overrideKeyMode", -1), -1, 1);
            lane.octaveShift = std::clamp(e->getIntAttribute("octaveShift", 0), -1, 1);
            lane.sliceMode = static_cast<SliceMode>(std::clamp(e->getIntAttribute("sliceMode", 0), 0, 3));
            lane.gainDb = static_cast<float>(std::clamp(e->getDoubleAttribute("gainDb", 0.0), -24.0, 6.0));
            lane.pan = static_cast<float>(std::clamp(e->getDoubleAttribute("pan", 0.0), -1.0, 1.0));
            lane.filterCutoffHz = static_cast<float>(std::clamp(e->getDoubleAttribute("filterCutoffHz", 18000.0), 80.0, 20000.0));
            lane.filterResonance = static_cast<float>(std::clamp(e->getDoubleAttribute("filterResonance", 0.707), 0.5, 4.0));
            lane.textureMod = static_cast<float>(std::clamp(e->getDoubleAttribute("textureMod", 0.0), 0.0, 1.0));
            lane.sliceStartNorm = static_cast<float>(std::clamp(e->getDoubleAttribute("sliceStartNorm", 0.0), 0.0, 1.0));
            lane.sliceLengthBeats = static_cast<float>(std::clamp(e->getDoubleAttribute("sliceLengthBeats", 1.0), 0.125, 8.0));
            lane.triggerProbability = static_cast<float>(std::clamp(e->getDoubleAttribute("triggerProbability", 1.0), 0.0, 1.0));
            lane.canvasX = static_cast<float>(std::clamp(e->getDoubleAttribute("canvasX", 0.5), -1.0, 1.0));
            lane.canvasY = static_cast<float>(std::clamp(e->getDoubleAttribute("canvasY", 0.0), -1.0, 1.0));
            lane.gravityWeight = gravityDistanceToWeight(lane.canvasX, lane.canvasY);
            lane.laneSeedOffset = static_cast<uint64_t>(e->getStringAttribute("laneSeedOffset", "0").getLargeIntValue());
        }
    }

    if (auto* stepsEl = xml.getChildByName("steps"))
    {
        for (auto* e : stepsEl->getChildIterator())
        {
            const int i = e->getIntAttribute("index", -1);
            if (i < 0 || i >= kSequenceLength) continue;
            auto& s = steps[static_cast<size_t>(i)];
            s.stepIndex = i;
            s.laneIndex = std::clamp(e->getIntAttribute("lane", -1), -1, kMaxLanes - 1);
            s.sliceIndex = std::max(0, e->getIntAttribute("slice", 0));
            s.locked = e->getBoolAttribute("locked", false);
            s.gateLength = static_cast<float>(std::clamp(e->getDoubleAttribute("gate", 0.85), 0.01, 1.0));
            s.sliceStartNorm = static_cast<float>(std::clamp(e->getDoubleAttribute("start", 0.0), 0.0, 1.0));
            s.division = static_cast<DivisionId>(std::clamp(e->getIntAttribute("div", static_cast<int>(DivisionId::Eighth)), 0, kNumDivisions - 1));
        }
    }

    if (auto* varsEl = xml.getChildByName("variations"))
    {
        for (auto* e : varsEl->getChildIterator())
        {
            const int i = e->getIntAttribute("slot", -1);
            if (i < 0 || i >= kNumVariations) continue;
            auto& v = variations[static_cast<size_t>(i)];
            v.name = e->getStringAttribute("name");
            v.populated = e->getBoolAttribute("populated", false);
            v.globalSeed = static_cast<uint64_t>(e->getStringAttribute("globalSeed", "104729").getLargeIntValue());
            v.relay.routingMode = static_cast<RoutingMode>(std::clamp(e->getIntAttribute("routingMode", 2), 0, 2));
            v.relay.relayRate = static_cast<DivisionId>(std::clamp(e->getIntAttribute("relayRate", static_cast<int>(DivisionId::Eighth)), 0, kNumDivisions - 1));
            v.relay.relayEnabled = e->getBoolAttribute("relayEnabled", true);
            v.relay.antiRepeat = e->getBoolAttribute("antiRepeat", false);
            v.relay.transitionPolicy = static_cast<TransitionPolicy>(std::clamp(e->getIntAttribute("transitionPolicy", 1), 0, 1));
            v.relay.crossfadeMs = static_cast<float>(std::clamp(e->getDoubleAttribute("crossfadeMs", 6.0), 3.0, 10.0));
            v.relay.gateLength = static_cast<float>(std::clamp(e->getDoubleAttribute("gateLength", 0.85), 0.01, 1.0));
            v.relay.swing = static_cast<float>(std::clamp(e->getDoubleAttribute("swing", 0.0), 0.0, 1.0));
            v.relay.density = static_cast<float>(std::clamp(e->getDoubleAttribute("density", 1.0), 0.10, 1.0));
            v.relay.chaos = static_cast<float>(std::clamp(e->getDoubleAttribute("chaos", 0.35), 0.0, 1.0));

            v.hasSavedPositions = false;
            if (auto* vlEl = e->getChildByName("varLanes"))
            {
                v.hasSavedPositions = true;
                for (auto* le : vlEl->getChildIterator())
                {
                    const int l = le->getIntAttribute("i", -1);
                    if (l < 0 || l >= kMaxLanes) continue;
                    v.laneLocks[static_cast<size_t>(l)] = le->getBoolAttribute("lock", false);
                    v.laneCanvasX[static_cast<size_t>(l)] = static_cast<float>(std::clamp(le->getDoubleAttribute("x", 0.5), -1.0, 1.0));
                    v.laneCanvasY[static_cast<size_t>(l)] = static_cast<float>(std::clamp(le->getDoubleAttribute("y", 0.0), -1.0, 1.0));
                }
            }
            if (auto* vsEl = e->getChildByName("varSteps"))
            {
                for (auto* se : vsEl->getChildIterator())
                {
                    const int s = se->getIntAttribute("i", -1);
                    if (s < 0 || s >= kSequenceLength) continue;
                    auto& st = v.steps[static_cast<size_t>(s)];
                    st.stepIndex = s;
                    st.laneIndex = std::clamp(se->getIntAttribute("lane", -1), -1, kMaxLanes - 1);
                    st.sliceIndex = std::max(0, se->getIntAttribute("slice", 0));
                    st.locked = se->getBoolAttribute("lock", false);
                    st.gateLength = static_cast<float>(std::clamp(se->getDoubleAttribute("gate", 0.85), 0.01, 1.0));
                }
            }
        }
    }

    return true;
}

} // namespace starlight
