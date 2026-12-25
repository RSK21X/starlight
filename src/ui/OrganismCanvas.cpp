#include "ui/OrganismCanvas.h"
#include "ui/Icons.h"
#include "ui/Localization.h"
#include <cmath>

namespace starlight
{

OrganismCanvas::OrganismCanvas(StarlightAudioProcessor& proc)
    : processor(proc)
{
    state = processor.getUiStateCopy();
    lastCollisionCount = state.collisionCount;
}

void OrganismCanvas::setInspectorRightInset(float rightInsetPx)
{
    if (std::abs(inspectorRightInset - rightInsetPx) > 0.5f)
    {
        inspectorRightInset = rightInsetPx;
        repaint();
    }
}

juce::Rectangle<float> OrganismCanvas::getActiveFieldRect() const
{
    // Reserve left margin for orbital LFOs; keep radius stable even when floating inspector opens
    auto r = getLocalBounds().toFloat();
    r.removeFromLeft(96.0f);
    return r.reduced(16.0f, 12.0f);
}

juce::Point<float> OrganismCanvas::getNucleusCenter() const
{
    // Subtle horizontal offset when floating inspector is open, without squeezing field radii!
    auto c = getActiveFieldRect().getCentre();
    c.x -= inspectorRightInset * 0.55f;
    return c;
}

float OrganismCanvas::getFieldRadiusX() const
{
    return std::max(110.0f, getActiveFieldRect().getWidth() * 0.44f);
}

float OrganismCanvas::getFieldRadiusY() const
{
    return std::max(95.0f, getActiveFieldRect().getHeight() * 0.43f);
}

float OrganismCanvas::getCoreBaseRadius() const
{
    return std::clamp(std::min(getFieldRadiusX(), getFieldRadiusY()) * 0.24f, 40.0f, 54.0f);
}

juce::Point<float> OrganismCanvas::laneNormToScreen(float nx, float ny) const
{
    const auto c = getNucleusCenter();
    return { c.x + nx * getFieldRadiusX(), c.y + ny * getFieldRadiusY() };
}

void OrganismCanvas::screenToLaneNorm(juce::Point<float> pt, float& outX, float& outY) const
{
    const auto c = getNucleusCenter();
    outX = std::clamp((pt.x - c.x) / std::max(1.0f, getFieldRadiusX()), -0.92f, 0.92f);
    outY = std::clamp((pt.y - c.y) / std::max(1.0f, getFieldRadiusY()), -0.92f, 0.92f);
}

juce::Point<float> OrganismCanvas::getLfoCenter(int lfoIndex) const
{
    const float x = 52.0f;
    const float y = (lfoIndex == 0) ? (getHeight() * 0.31f) : (getHeight() * 0.69f);
    return { x, y };
}

void OrganismCanvas::setSelectedTarget(InspectorTarget t)
{
    selected = t;
    repaint();
}

void OrganismCanvas::spawnCollisionParticles()
{
    if (reducedMotionMode)
        return;
    const auto center = getNucleusCenter();
    particles.clear();
    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& l = state.lanes[static_cast<size_t>(i)];
        if (!l.occupied || l.mute)
            continue;
        const auto pt = laneNormToScreen(l.canvasX, l.canvasY);
        const auto col = theme::sourceColor(i);
        for (int p = 0; p < 6; ++p)
        {
            const float a = static_cast<float>(p) * 1.05f + static_cast<float>(i);
            CollisionParticle cp;
            cp.startX = pt.x + std::cos(a) * 18.0f;
            cp.startY = pt.y + std::sin(a) * 18.0f;
            cp.x = cp.startX;
            cp.y = cp.startY;
            cp.targetX = center.x + std::cos(a + 1.2f) * 10.0f;
            cp.targetY = center.y + std::sin(a + 1.2f) * 10.0f;
            // Curved trajectory control point
            cp.ctrlX = 0.5f * (cp.startX + cp.targetX) + std::cos(a + 1.57f) * 42.0f;
            cp.ctrlY = 0.5f * (cp.startY + cp.targetY) + std::sin(a + 1.57f) * 42.0f;
            cp.progress = 0.0f;
            cp.color = col;
            particles.push_back(cp);
        }
    }
    collisionPulse = 1.0f;
}

void OrganismCanvas::updateSnapshot(const StarlightAudioProcessor::UiStateCopy& stateCopy, float dtSec, bool reducedMotion)
{
    state = stateCopy;
    reducedMotionMode = reducedMotion;

    if (!reducedMotionMode)
        animTime += dtSec;

    // Smooth live audio telemetry on UI thread
    const auto& tel = processor.getTelemetry();
    const float rawOut = tel.outputRms.load(std::memory_order_relaxed);
    smoothedOutRms += (rawOut - smoothedOutRms) * std::min(1.0f, dtSec * 14.0f);
    for (int i = 0; i < kMaxLanes; ++i)
    {
        const float raw = tel.laneRms[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        smoothedLaneRms[static_cast<size_t>(i)] += (raw - smoothedLaneRms[static_cast<size_t>(i)]) * std::min(1.0f, dtSec * 16.0f);
    }

    if (state.collisionCount != lastCollisionCount)
    {
        lastCollisionCount = state.collisionCount;
        spawnCollisionParticles();
    }

    if (collisionPulse > 0.0f)
        collisionPulse = std::max(0.0f, collisionPulse - dtSec * 2.0f);

    for (auto& p : particles)
    {
        p.progress += dtSec * 2.2f;
        const float t = std::clamp(p.progress, 0.0f, 1.0f);
        const float inv = 1.0f - t;
        p.x = inv * inv * p.startX + 2.0f * inv * t * p.ctrlX + t * t * p.targetX;
        p.y = inv * inv * p.startY + 2.0f * inv * t * p.ctrlY + t * t * p.targetY;
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(),
                                   [](const CollisionParticle& p) { return p.progress >= 1.0f; }),
                    particles.end());
}

void OrganismCanvas::paint(juce::Graphics& g)
{
    // Subtle atmospheric radial backdrop centered on the Collision Core (no flat dead void, no mechanical rings)
    const auto center = getNucleusCenter();
    const float bgR = std::max(getWidth(), getHeight()) * 0.65f;
    juce::ColourGradient bgGrad(theme::kCanvasCenterBg, center.x, center.y,
                                theme::kCanvasBg, center.x + bgR, center.y, true);
    g.setGradientFill(bgGrad);
    g.fillAll();

    const auto& tel = processor.getTelemetry();
    const bool playing = tel.isPlaying.load(std::memory_order_relaxed);
    const int activeLane = tel.activeLane.load(std::memory_order_relaxed);
    const int activeSlice = tel.activeSlice.load(std::memory_order_relaxed);
    const float coreR = getCoreBaseRadius();

    // 1. Subtle Gravitational Field Lines from each occupied source to the Collision Core
    int activeCount = 0;
    float totalWeight = 0.0f;
    for (const auto& l : state.lanes)
    {
        if (l.occupied)
        {
            ++activeCount;
            if (!l.mute)
                totalWeight += l.gravityWeight;
        }
    }

    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& lane = state.lanes[static_cast<size_t>(i)];
        if (!lane.occupied) continue;
        const auto pt = laneNormToScreen(lane.canvasX, lane.canvasY);
        const auto col = theme::sourceColor(i);
        const bool isRelayingNow = playing && state.relay.relayEnabled && (activeLane == i);

        if (isRelayingNow)
        {
            // Active relay emission energy tether
            juce::Path beam;
            beam.startNewSubPath(pt);
            const auto mid = (pt + center) * 0.5f + juce::Point<float>((center.y - pt.y) * 0.08f, (pt.x - center.x) * 0.08f);
            beam.quadraticTo(mid, center);
            juce::ColourGradient grad(col.withAlpha(0.85f), pt.x, pt.y, col.withAlpha(0.18f), center.x, center.y, false);
            g.setGradientFill(grad);
            g.strokePath(beam, juce::PathStrokeType(2.4f));
        }
        else if (!lane.mute && (draggingLane == i || (selected.kind == InspectorTargetKind::Lane && selected.index == i)))
        {
            // Subtle gravity tension line when inspecting/dragging a source
            g.setColour(col.withAlpha(0.24f));
            g.drawLine(pt.x, pt.y, center.x, center.y, 1.0f);
        }
    }

    // 2. Real Active LFO Modulation Connections (never decorative)
    for (const auto& route : state.modMatrix.routes)
    {
        if (!route.enabled || route.destination == ModDestId::None)
            continue;
        const auto lfoPt = getLfoCenter(route.modulatorId) + juce::Point<float>(37.0f, 0.0f);
        const auto lfoCol = (route.modulatorId == 0) ? theme::kLfo1Color : theme::kLfo2Color;

        juce::Point<float> dstPt = center;
        if (route.laneIndex >= 0 && route.laneIndex < kMaxLanes && state.lanes[static_cast<size_t>(route.laneIndex)].occupied)
        {
            const auto& l = state.lanes[static_cast<size_t>(route.laneIndex)];
            dstPt = laneNormToScreen(l.canvasX, l.canvasY);
        }

        const float livePhase = tel.lfoPhase[static_cast<size_t>(route.modulatorId)].load(std::memory_order_relaxed);
        const bool isSel = (selected.kind == InspectorTargetKind::Lfo && selected.index == route.modulatorId);
        SoundMatterRenderer::drawModulationConnection(g, lfoPt, dstPt, lfoCol, livePhase, route.amount, isSel);
    }

    // Active drag-to-assign modulation line
    if (draggingLfoHandle >= 0)
    {
        const auto lfoPt = getLfoCenter(draggingLfoHandle) + juce::Point<float>(37.0f, 0.0f);
        const auto lfoCol = (draggingLfoHandle == 0) ? theme::kLfo1Color : theme::kLfo2Color;
        g.setColour(lfoCol.withAlpha(0.9f));
        g.drawLine(lfoPt.x, lfoPt.y, dragCursor.x, dragCursor.y, 1.7f);
        g.fillEllipse(dragCursor.x - 4.5f, dragCursor.y - 4.5f, 9.0f, 9.0f);
    }

    // 3. Signature Central Collision Core
    SoundMatterRenderer::drawCollisionCore(
        g, center, coreR, smoothedOutRms, collisionPulse, animTime,
        coreHovered, corePressed,
        selected.kind == InspectorTargetKind::CollisionRelay,
        coreSettingsHovered,
        reducedMotionMode, state.lanes, activeLane);

    // 4. Layered Organic Sound Objects (1..8 active sources)
    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& lane = state.lanes[static_cast<size_t>(i)];
        if (!lane.occupied) continue;

        SoundMatterRenderer::SoundObjectRenderState rs;
        rs.laneIndex = i;
        rs.center = laneNormToScreen(lane.canvasX, lane.canvasY);
        const float effW = tel.laneEffectiveWeight[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        rs.weightModDelta = effW - lane.gravityWeight;
        rs.baseRadius = 36.0f + effW * 13.0f + (playing && activeLane == i ? 4.5f : 0.0f);
        rs.rmsEnergy = smoothedLaneRms[static_cast<size_t>(i)];
        rs.animTime = animTime;
        rs.isRelayingNow = playing && state.relay.relayEnabled && (activeLane == i);
        rs.isDimmed = (playing && state.relay.relayEnabled && activeLane >= 0 && activeLane != i) || lane.mute;
        rs.isSelected = (selected.kind == InspectorTargetKind::Lane && selected.index == i);
        rs.isHovered = (hoveredLane == i);
        rs.showGravityPct = (rs.isSelected || draggingLane == i) && state.relay.routingMode == RoutingMode::PoolWeighted && totalWeight > 0.0f;
        rs.gravityPercent = totalWeight > 0.0f ? (lane.gravityWeight / totalWeight) * 100.0f : 0.0f;
        rs.reducedMotion = reducedMotionMode;
        rs.activeSliceIndex = activeSlice;

        SoundMatterRenderer::drawSoundObject(g, lane, rs);
    }

    // 5. Curved Collision Convergence Particles
    for (const auto& p : particles)
    {
        const float alpha = std::sin(std::clamp(p.progress, 0.0f, 1.0f) * juce::MathConstants<float>::pi);
        g.setColour(p.color.withAlpha(alpha * 0.9f));
        g.fillEllipse(p.x - 3.0f, p.y - 3.0f, 6.0f, 6.0f);
    }

    // 6. Two Orbital LFO Modulation Entities
    for (int i = 0; i < kNumLfos; ++i)
    {
        const auto lfoPt = getLfoCenter(i);
        const auto& cfg = state.lfos[static_cast<size_t>(i)];
        const auto lfoCol = (i == 0) ? theme::kLfo1Color : theme::kLfo2Color;
        const float ph = tel.lfoPhase[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        const float val = tel.lfoValue[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        const int routes = state.modMatrix.countActiveRoutesForLfo(i);

        SoundMatterRenderer::drawLfoOrb(
            g, lfoPt, cfg, ph, val, lfoCol,
            selected.kind == InspectorTargetKind::Lfo && selected.index == i,
            hoveredLfo == i, routes);
    }

    // 7. Clean Empty-State Invitation when 0 sources loaded
    if (activeCount == 0)
    {
        const auto t1 = i18n::tr("Drop WAV, AIFF, or FLAC loops onto the canvas", "\xe6\x8b\x96\xe5\x85\xa5 WAV / AIFF / FLAC Loop \xe5\x88\xb0\xe7\x94\xbb\xe5\xb8\x83");
        const auto t2 = i18n::tr("or click Library in the toolbar to link a folder and auto-load 1-8 loops", "\xe6\x88\x96\xe7\x82\xb9\xe5\x87\xbb\xe9\xa1\xb6\xe9\x83\xa8\xe2\x80\x9c\xe9\x87\x87\xe6\xa0\xb7\xe5\xba\x93\xe2\x80\x9d\xe5\x85\xb3\xe8\x81\x94\xe7\x9b\xae\xe5\xbd\x95\xe5\xb9\xb6\xe8\x87\xaa\xe5\x8a\xa8\xe5\x8a\xa0\xe8\xbd\xbd 1-8 \xe4\xb8\xaa Loop");
        g.setFont(theme::fontForText(t1, theme::uiFont(14.0f)));
        g.setColour(theme::kTextPrimary.withAlpha(0.84f));
        g.drawText(t1, juce::Rectangle<float>(center.x - 220.0f, center.y + coreR + 28.0f, 440.0f, 22.0f),
                   juce::Justification::centred);
        g.setFont(theme::fontForText(t2, theme::paramLabelFont()));
        g.setColour(theme::kTextSecondary);
        g.drawText(t2, juce::Rectangle<float>(center.x - 240.0f, center.y + coreR + 50.0f, 480.0f, 18.0f),
                   juce::Justification::centred);
    }

    if (isFileDragOver)
    {
        g.setColour(theme::kAccent.withAlpha(0.07f));
        g.fillAll();
        g.setColour(theme::kAccent.withAlpha(0.55f));
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(8.0f), 12.0f, 1.6f);
    }
}

void OrganismCanvas::mouseMove(const juce::MouseEvent& e)
{
    const auto pos = e.position;
    const auto center = getNucleusCenter();
    const float coreR = getCoreBaseRadius();

    int newHovLane = -1;
    int newHovLfo = -1;

    for (int i = 0; i < kNumLfos; ++i)
        if (pos.getDistanceFrom(getLfoCenter(i)) <= 40.0f)
            newHovLfo = i;

    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& l = state.lanes[static_cast<size_t>(i)];
        if (!l.occupied) continue;
        if (pos.getDistanceFrom(laneNormToScreen(l.canvasX, l.canvasY)) <= 64.0f)
        {
            newHovLane = i;
            break;
        }
    }

    const bool newSettingsHov = pos.getDistanceFrom(SoundMatterRenderer::getCoreSettingsHandle(center, coreR)) <= 16.0f;
    const bool newCoreHov = !newSettingsHov && pos.getDistanceFrom(center) <= coreR + 6.0f;

    if (newHovLane != hoveredLane || newHovLfo != hoveredLfo || newCoreHov != coreHovered || newSettingsHov != coreSettingsHovered)
    {
        hoveredLane = newHovLane;
        hoveredLfo = newHovLfo;
        coreHovered = newCoreHov;
        coreSettingsHovered = newSettingsHov;
        setMouseCursor((hoveredLane >= 0 || hoveredLfo >= 0 || coreHovered || coreSettingsHovered)
                           ? juce::MouseCursor::PointingHandCursor
                           : juce::MouseCursor::NormalCursor);

        if (hoveredLane >= 0 && hoveredLane < kMaxLanes && state.lanes[static_cast<size_t>(hoveredLane)].occupied)
        {
            const auto& l = state.lanes[static_cast<size_t>(hoveredLane)];
            juce::String tip = l.displayName;
            if (l.detectedBpm > 0.0)
                tip += theme::middleDot() + juce::String(std::round(l.detectedBpm), 0) + " BPM";
            const int k = (l.overrideKey >= 0) ? l.overrideKey : l.detectedKey;
            const auto km = (l.overrideKeyMode >= 0) ? static_cast<KeyMode>(l.overrideKeyMode) : l.detectedKeyMode;
            if (k >= 0)
                tip += theme::middleDot() + juce::String(musicalKeyName(k).data())
                     + (km == KeyMode::Minor ? " Minor" : " Major");
            setTooltip(tip);
        }
        else if (coreHovered)
        {
            setTooltip(i18n::tr("Collide: generate a new slice sequence", "\xe7\xa2\xb0\xe6\x92\x9e\xef\xbc\x9a\xe7\x94\x9f\xe6\x88\x90\xe6\x96\xb0\xe7\x9a\x84\xe5\x88\x87\xe7\x89\x87\xe6\x8e\x92\xe5\x88\x97"));
        }
        else
        {
            setTooltip({});
        }
        repaint();
    }
}

void OrganismCanvas::mouseExit(const juce::MouseEvent&)
{
    hoveredLane = -1;
    hoveredLfo = -1;
    coreHovered = false;
    coreSettingsHovered = false;
    repaint();
}

void OrganismCanvas::mouseDown(const juce::MouseEvent& e)
{
    const auto pos = e.position;
    const auto center = getNucleusCenter();
    const float coreR = getCoreBaseRadius();
    draggingLane = -1;
    draggingLfoHandle = -1;
    corePressed = false;

    // 1. Check LFO drag handle & LFO orb
    for (int i = 0; i < kNumLfos; ++i)
    {
        const auto lfoPt = getLfoCenter(i);
        const juce::Point<float> handlePt(lfoPt.x + 37.0f, lfoPt.y);
        if (pos.getDistanceFrom(handlePt) <= 12.0f)
        {
            draggingLfoHandle = i;
            dragCursor = pos;
            return;
        }
        if (pos.getDistanceFrom(lfoPt) <= 30.0f)
        {
            selected = { InspectorTargetKind::Lfo, i };
            if (onTargetSelected) onTargetSelected(selected);
            repaint();
            return;
        }
    }

    // 2. Check micro-action satellites on hovered/selected Sound Object first
    const auto& tel = processor.getTelemetry();
    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& l = state.lanes[static_cast<size_t>(i)];
        if (!l.occupied) continue;
        const bool isVis = (hoveredLane == i) || (selected.kind == InspectorTargetKind::Lane && selected.index == i);
        if (!isVis) continue;
        const auto pt = laneNormToScreen(l.canvasX, l.canvasY);
        const float effW = tel.laneEffectiveWeight[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        const float r = 36.0f + effW * 13.0f;
        const auto sats = SoundMatterRenderer::getSatellitePositions(pt, r);
        for (int s = 0; s < 4; ++s)
        {
            if (pos.getDistanceFrom(sats[static_cast<size_t>(s)]) <= 12.5f)
            {
                if (s == 0) processor.setLaneLock(i, !l.locked);
                else if (s == 1) processor.setLaneMute(i, !l.mute);
                else if (s == 2) processor.setLaneSolo(i, !l.solo);
                else if (s == 3) processor.triggerLaneCollision(i);
                state = processor.getUiStateCopy();
                repaint();
                return;
            }
        }
    }

    // 3. Check Sound Objects body (defer opening Inspector until mouseUp if clean click,
    //    so dragging Gravity NEVER shifts the canvas inset underneath the user's cursor!)
    for (int i = 0; i < kMaxLanes; ++i)
    {
        const auto& l = state.lanes[static_cast<size_t>(i)];
        if (!l.occupied) continue;
        if (pos.getDistanceFrom(laneNormToScreen(l.canvasX, l.canvasY)) <= 48.0f)
        {
            draggingLane = i;
            laneDragStartPos = pos;
            didDragLane = false;
            repaint();
            return;
        }
    }

    // 4. Separate Relay Settings Handle on Collision Core rim
    if (pos.getDistanceFrom(SoundMatterRenderer::getCoreSettingsHandle(center, coreR)) <= 16.0f)
    {
        selected = { InspectorTargetKind::CollisionRelay, 0 };
        if (onTargetSelected) onTargetSelected(selected);
        repaint();
        return;
    }

    // 5. Primary Collision Core click -> if 0 sources loaded, open Library onboarding; otherwise Collide!
    if (pos.getDistanceFrom(center) <= coreR + 6.0f)
    {
        int activeCount = 0;
        for (const auto& l : state.lanes)
            if (l.occupied) ++activeCount;
        if (activeCount == 0)
        {
            if (onImportRequested) onImportRequested();
            return;
        }
        corePressed = true;
        processor.triggerGlobalCollision();
        state = processor.getUiStateCopy();
        lastCollisionCount = state.collisionCount;
        spawnCollisionParticles();
        repaint();
        return;
    }

    // 6. Empty canvas space -> dismiss inspector
    selected = { InspectorTargetKind::None, -1 };
    if (onTargetSelected) onTargetSelected(selected);
    repaint();
}

void OrganismCanvas::mouseDrag(const juce::MouseEvent& e)
{
    if (draggingLane >= 0)
    {
        if (!didDragLane && e.position.getDistanceFrom(laneDragStartPos) < 5.0f)
            return;
        didDragLane = true;
        float nx = 0.0f, ny = 0.0f;
        screenToLaneNorm(e.position, nx, ny);
        processor.setLaneCanvasPosition(draggingLane, nx, ny);
        state = processor.getUiStateCopy();
        repaint();
        return;
    }
    if (draggingLfoHandle >= 0)
    {
        dragCursor = e.position;
        repaint();
    }
}

void OrganismCanvas::mouseUp(const juce::MouseEvent& e)
{
    corePressed = false;
    if (draggingLfoHandle >= 0)
    {
        const int lfoId = draggingLfoHandle;
        draggingLfoHandle = -1;

        if (e.position.getDistanceFrom(getNucleusCenter()) <= getCoreBaseRadius() + 14.0f)
        {
            processor.addOrUpdateModRoute(lfoId, ModDestId::RelayRate, -1, 0.65f, true);
            selected = { InspectorTargetKind::Lfo, lfoId };
            if (onTargetSelected) onTargetSelected(selected);
        }
        else
        {
            for (int i = 0; i < kMaxLanes; ++i)
            {
                const auto& l = state.lanes[static_cast<size_t>(i)];
                if (!l.occupied) continue;
                if (e.position.getDistanceFrom(laneNormToScreen(l.canvasX, l.canvasY)) <= 54.0f)
                {
                    processor.addOrUpdateModRoute(lfoId, ModDestId::SourceWeight, i, 0.7f, true);
                    selected = { InspectorTargetKind::Lfo, lfoId };
                    if (onTargetSelected) onTargetSelected(selected);
                    break;
                }
            }
        }
        state = processor.getUiStateCopy();
        repaint();
        return;
    }
    if (draggingLane >= 0)
    {
        const int clickedLane = draggingLane;
        draggingLane = -1;
        if (!didDragLane)
        {
            selected = { InspectorTargetKind::Lane, clickedLane };
            if (onTargetSelected) onTargetSelected(selected);
        }
        didDragLane = false;
        repaint();
        return;
    }
    repaint();
}

bool OrganismCanvas::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        juce::File file(f);
        if (file.isDirectory() || LibraryScanner::isSupportedAudioFile(file))
            return true;
    }
    return false;
}

void OrganismCanvas::filesDropped(const juce::StringArray& files, int, int)
{
    isFileDragOver = false;
    processor.importAudioFiles(files);
    state = processor.getUiStateCopy();
    repaint();
}

} // namespace starlight
