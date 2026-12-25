#include "ui/SoundMatterRenderer.h"
#include "ui/Localization.h"
#include <cmath>

namespace starlight
{

juce::Path SoundMatterRenderer::buildOrganicContour(juce::Point<float> center,
                                                    float radius,
                                                    float deformAmount,
                                                    float phase,
                                                    int harmonicSeed) noexcept
{
    juce::Path path;
    constexpr int pts = 28;
    std::array<juce::Point<float>, pts> ring {};
    const float s = static_cast<float>(harmonicSeed);

    for (int i = 0; i < pts; ++i)
    {
        const float a = (static_cast<float>(i) / static_cast<float>(pts)) * juce::MathConstants<float>::twoPi;
        const float w1 = std::sin(a * 2.0f + phase * 0.7f + s * 1.1f) * 0.42f;
        const float w2 = std::cos(a * 3.0f - phase * 1.0f + s * 2.3f) * 0.36f;
        const float w3 = std::sin(a * 5.0f + phase * 1.3f + s * 0.7f) * 0.22f;
        const float r = radius * (1.0f + (w1 + w2 + w3) * deformAmount);
        ring[static_cast<size_t>(i)] = { center.x + std::cos(a) * r, center.y + std::sin(a) * r };
    }

    path.startNewSubPath((ring[pts - 1] + ring[0]) * 0.5f);
    for (int i = 0; i < pts; ++i)
    {
        const auto& p0 = ring[static_cast<size_t>(i)];
        const auto& p1 = ring[static_cast<size_t>((i + 1) % pts)];
        path.quadraticTo(p0, (p0 + p1) * 0.5f);
    }
    path.closeSubPath();
    return path;
}

std::array<juce::Point<float>, 4> SoundMatterRenderer::getSatellitePositions(juce::Point<float> c, float r) noexcept
{
    const float sr = r + 15.0f;
    // 4 clean micro-actions tucked on the upper-right / lower-right arc: Freeze, Mute, Solo, Reroll
    constexpr float angles[4] = { -2.35f, -0.78f, -0.25f, 0.32f };
    return {
        juce::Point<float>{ c.x + std::cos(angles[0]) * sr, c.y + std::sin(angles[0]) * sr },
        juce::Point<float>{ c.x + std::cos(angles[1]) * sr, c.y + std::sin(angles[1]) * sr },
        juce::Point<float>{ c.x + std::cos(angles[2]) * sr, c.y + std::sin(angles[2]) * sr },
        juce::Point<float>{ c.x + std::cos(angles[3]) * sr, c.y + std::sin(angles[3]) * sr }
    };
}

juce::Point<float> SoundMatterRenderer::getCoreSettingsHandle(juce::Point<float> c, float r) noexcept
{
    const float a = 0.72f; // lower-right rim
    return { c.x + std::cos(a) * (r + 12.0f), c.y + std::sin(a) * (r + 12.0f) };
}

void SoundMatterRenderer::drawSoundObject(juce::Graphics& g,
                                          const SourceLaneState& lane,
                                          const SoundObjectRenderState& rs)
{
    const auto pal = theme::sourcePalette(rs.laneIndex);
    const auto mainCol = lane.mute ? pal.muted : (rs.isRelayingNow ? pal.active : pal.base);
    const float speed = rs.reducedMotion ? 0.0f : (rs.isRelayingNow ? 2.6f : (lane.locked ? 0.25f : 0.75f));
    const float phase = rs.animTime * speed;
    const float deform = lane.locked ? 0.035f : (rs.reducedMotion ? 0.045f : (0.065f + std::clamp(rs.rmsEnergy, 0.0f, 1.0f) * 0.16f));

    // 1. Modulated Gravitational Aura (expands/contracts with real LFO SourceWeight modulation or active relay)
    if (rs.isRelayingNow || rs.isSelected || rs.isHovered || std::abs(rs.weightModDelta) > 0.02f)
    {
        const float auraScale = 1.85f + std::clamp(rs.weightModDelta, -0.35f, 0.55f) + (rs.isRelayingNow ? 0.25f : 0.0f);
        const float auraR = rs.baseRadius * auraScale;
        const float alpha = rs.isRelayingNow ? 0.34f : (rs.isSelected ? 0.22f : 0.14f);
        juce::ColourGradient aura(mainCol.withAlpha(alpha), rs.center.x, rs.center.y,
                                  mainCol.withAlpha(0.0f), rs.center.x + auraR, rs.center.y, true);
        g.setGradientFill(aura);
        g.fillEllipse(rs.center.x - auraR, rs.center.y - auraR, auraR * 2.0f, auraR * 2.0f);
    }

    // 2. Outer Living Membrane with Radial Material Depth (Highlight -> Base -> Shadow)
    const auto outerBlob = buildOrganicContour(rs.center, rs.baseRadius, deform, phase, rs.laneIndex * 3 + 1);
    juce::ColourGradient outerGrad(
        pal.highlight.withAlpha(rs.isDimmed ? 0.18f : (rs.isRelayingNow ? 0.52f : 0.34f)),
        rs.center.x - rs.baseRadius * 0.35f, rs.center.y - rs.baseRadius * 0.35f,
        pal.shadow.withAlpha(rs.isDimmed ? 0.24f : 0.62f),
        rs.center.x + rs.baseRadius * 0.7f, rs.center.y + rs.baseRadius * 0.7f, true);
    g.setGradientFill(outerGrad);
    g.fillPath(outerBlob);

    // 3. Nested Inner Translucent Core Membrane (layered computational sculpture look)
    const auto innerBlob = buildOrganicContour(rs.center + juce::Point<float>(2.0f, -2.0f),
                                               rs.baseRadius * 0.72f, deform * 1.15f, -phase * 0.85f + 1.4f, rs.laneIndex * 5 + 7);
    juce::ColourGradient innerGrad(
        mainCol.withAlpha(rs.isDimmed ? 0.14f : (rs.isRelayingNow ? 0.45f : 0.28f)),
        rs.center.x, rs.center.y - rs.baseRadius * 0.2f,
        theme::kCanvasBg.withAlpha(0.55f),
        rs.center.x + rs.baseRadius * 0.75f, rs.center.y + rs.baseRadius * 0.75f, true);
    g.setGradientFill(innerGrad);
    g.fillPath(innerBlob);

    // Rim membrane stroke
    g.setColour(mainCol.withAlpha(rs.isDimmed ? 0.38f : (rs.isSelected ? 1.0f : (rs.isRelayingNow ? 0.95f : 0.72f))));
    g.strokePath(outerBlob, juce::PathStrokeType(rs.isSelected ? 2.1f : (rs.isRelayingNow ? 1.8f : 1.15f)));

    // 4. Real Audio Waveform integrated inside the organic matter
    const float wfW = rs.baseRadius * 1.32f;
    const float wfH = rs.baseRadius * 0.44f;
    const int drawBins = 28;
    const int numSlices = std::max(1, static_cast<int>(lane.slices.size()));
    const int hiSlice = (rs.activeSliceIndex >= 0 && rs.isRelayingNow)
        ? rs.activeSliceIndex
        : static_cast<int>(lane.sliceStartNorm * static_cast<float>(numSlices));

    for (int b = 0; b < drawBins; ++b)
    {
        const float normPos = static_cast<float>(b) / static_cast<float>(drawBins - 1);
        const float amp = lane.waveformPreview[static_cast<size_t>((b * lane.waveformPreview.size()) / drawBins)];
        const float x = rs.center.x - wfW * 0.5f + normPos * wfW;
        const float h = std::max(1.4f, amp * wfH * (rs.isRelayingNow ? (1.0f + rs.rmsEnergy * 0.45f) : 1.0f));
        const int sliceAtBin = std::min(numSlices - 1, static_cast<int>(normPos * static_cast<float>(numSlices)));
        const bool inActiveSlice = (sliceAtBin == hiSlice);

        g.setColour((inActiveSlice ? pal.highlight : mainCol).withAlpha(rs.isDimmed ? 0.34f : (inActiveSlice ? 0.98f : 0.62f)));
        g.drawLine(x, rs.center.y - h, x, rs.center.y + h, inActiveSlice ? 1.85f : 1.35f);
    }

    // 5. Orbiting Fragment Particles (actual prepared slices, highlighting active relay slice)
    const int numFrags = std::min(10, static_cast<int>(lane.slices.size()));
    for (int f = 0; f < numFrags; ++f)
    {
        const float a = static_cast<float>(f) * (juce::MathConstants<float>::twoPi / static_cast<float>(std::max(1, numFrags)))
                      + (rs.reducedMotion ? 0.0f : rs.animTime * (lane.locked ? 0.0f : 0.18f));
        const bool isActiveFrag = rs.isRelayingNow && (f == (rs.activeSliceIndex % std::max(1, numFrags)));
        const float fr = rs.baseRadius + (isActiveFrag ? 11.5f : 8.0f);
        const float fx = rs.center.x + std::cos(a) * fr;
        const float fy = rs.center.y + std::sin(a) * fr;
        const float dotR = isActiveFrag ? 3.4f : 2.0f;
        g.setColour((isActiveFrag ? pal.highlight : mainCol).withAlpha(rs.isDimmed ? 0.22f : (isActiveFrag ? 1.0f : 0.58f)));
        g.fillEllipse(fx - dotR, fy - dotR, dotR * 2.0f, dotR * 2.0f);
    }

    // 6. Distinct Non-Color State Indicators (Frozen, Soloed, Muted, Caching, Missing)
    if (lane.locked)
    {
        // Crisp crystalline freeze ring
        juce::Path freezeRing;
        freezeRing.addEllipse(rs.center.x - rs.baseRadius - 3.5f, rs.center.y - rs.baseRadius - 3.5f,
                              (rs.baseRadius + 3.5f) * 2.0f, (rs.baseRadius + 3.5f) * 2.0f);
        const float dashes[2] = { 4.0f, 3.5f };
        juce::Path dashed;
        juce::PathStrokeType(1.25f).createDashedStroke(dashed, freezeRing, dashes, 2);
        g.setColour(theme::kAccent.withAlpha(0.85f));
        g.fillPath(dashed);
    }

    if (lane.solo)
    {
        g.setColour(pal.highlight);
        g.drawEllipse(rs.center.x - rs.baseRadius - 6.0f, rs.center.y - rs.baseRadius - 6.0f,
                      (rs.baseRadius + 6.0f) * 2.0f, (rs.baseRadius + 6.0f) * 2.0f, 1.4f);
    }

    if (lane.cacheStatus == CacheStatus::Caching)
    {
        juce::Path arc;
        arc.addCentredArc(rs.center.x, rs.center.y, rs.baseRadius + 5.0f, rs.baseRadius + 5.0f,
                          0.0f, rs.animTime * 4.5f, rs.animTime * 4.5f + 2.2f, true);
        g.setColour(theme::kAccent);
        g.strokePath(arc, juce::PathStrokeType(1.8f));
    }
    else if (lane.cacheStatus == CacheStatus::Missing)
    {
        g.setColour(theme::kWarning);
        g.fillEllipse(rs.center.x + rs.baseRadius * 0.55f, rs.center.y - rs.baseRadius * 0.85f, 10.0f, 10.0f);
    }

    // 7. Contextual Micro-Action Satellites (visible ONLY on hover or selection)
    if (rs.isSelected || rs.isHovered)
    {
        const auto sats = getSatellitePositions(rs.center, rs.baseRadius);
        const icons::Kind kinds[4] = {
            lane.locked ? icons::Kind::Lock : icons::Kind::Unlock,
            icons::Kind::Mute,
            icons::Kind::Solo,
            icons::Kind::Collide
        };
        const bool activeFlags[4] = { lane.locked, lane.mute, lane.solo, false };
        for (int s = 0; s < 4; ++s)
        {
            const auto sp = sats[static_cast<size_t>(s)];
            g.setColour(activeFlags[s] ? mainCol.withAlpha(0.28f) : theme::kSurfaceElevated.withAlpha(0.92f));
            g.fillEllipse(sp.x - 10.5f, sp.y - 10.5f, 21.0f, 21.0f);
            g.setColour(activeFlags[s] ? mainCol : theme::kHairline);
            g.drawEllipse(sp.x - 10.5f, sp.y - 10.5f, 21.0f, 21.0f, 1.0f);
            icons::drawIcon(g, kinds[s], juce::Rectangle<float>(sp.x - 7.5f, sp.y - 7.5f, 15.0f, 15.0f),
                            activeFlags[s] ? theme::kTextPrimary : theme::kTextSecondary, 1.4f);
        }
    }

    // 8. Clean Sample Label + Category / Gravity Metadata (wider 184px default; expands to full pill up to 280px on hover/select)
    const auto cleanName = lane.displayName.replaceCharacters("_-", "  ").trim();
    const float nameY = rs.center.y + rs.baseRadius + tokens::kSpaceSMf;
    const bool expanded = rs.isHovered || rs.isSelected;
    const float maxNameW = expanded ? 280.0f : 184.0f;
    const auto displayName = theme::shortSourceName(cleanName, maxNameW);
    const float measuredW = std::min(maxNameW, typography::Fonts::instance().measureTextWidth(displayName, theme::sourceNameFont(rs.isSelected), true));

    if (expanded && measuredW > 120.0f)
    {
        auto pill = juce::Rectangle<float>(rs.center.x - measuredW * 0.5f - 8.0f, nameY - 2.0f, measuredW + 16.0f, 20.0f);
        g.setColour(theme::kSurfaceGlass);
        g.fillRoundedRectangle(pill, tokens::kRadiusCompact);
        g.setColour(mainCol.withAlpha(0.35f));
        g.drawRoundedRectangle(pill, tokens::kRadiusCompact, 1.0f);
    }

    theme::drawText(g, displayName,
                    juce::Rectangle<float>(rs.center.x - maxNameW * 0.5f - 4.0f, nameY, maxNameW + 8.0f, 16.0f),
                    theme::sourceNameFont(rs.isSelected),
                    rs.isDimmed ? theme::kTextSecondary.withAlpha(0.72f) : theme::kTextPrimary,
                    juce::Justification::centred, true, true);

    const float metaY = nameY + 16.0f + tokens::kSpaceXSf;
    if (rs.showGravityPct)
    {
        const auto wStr = juce::String(static_cast<int>(std::round(rs.gravityPercent))) + i18n::tr("% weight", "% \xe6\x9d\x83\xe9\x87\x8d");
        theme::drawText(g, wStr,
                        juce::Rectangle<float>(rs.center.x - 56.0f, metaY, 112.0f, 14.0f),
                        theme::monoFont(11.0f), mainCol, juce::Justification::centred, false);
    }
    else
    {
        juce::String catStr = (lane.category == PoolCategory::Drum)
            ? i18n::tr("Drums", "\xe9\xbc\x93\xe7\xbb\x84")
            : (lane.category == PoolCategory::Texture ? i18n::tr("Texture", "\xe7\xba\xb9\xe7\x90\x86")
                                                      : i18n::tr("Melodic", "\xe6\x97\x8b\xe5\xbe\x8b"));
        if (lane.category != PoolCategory::Drum && lane.appliedTransposeSemitones != 0)
            catStr += theme::middleDot() + juce::String(lane.appliedTransposeSemitones > 0 ? "+" : "") + juce::String(lane.appliedTransposeSemitones) + "st";
        theme::drawText(g, catStr,
                        juce::Rectangle<float>(rs.center.x - 60.0f, metaY, 120.0f, 14.0f),
                        theme::secondaryMetaFont(), theme::kTextMuted, juce::Justification::centred, false);
    }
}

void SoundMatterRenderer::drawCollisionCore(juce::Graphics& g,
                                            juce::Point<float> center,
                                            float baseRadius,
                                            float outRms,
                                            float collisionPulse,
                                            float animTime,
                                            bool hovered,
                                            bool pressed,
                                            bool settingsSelected,
                                            bool settingsHovered,
                                            bool reducedMotion,
                                            const std::array<SourceLaneState, kMaxLanes>& lanes,
                                            int activeLane)
{
    const float r = baseRadius + outRms * 13.0f + collisionPulse * 11.0f + (hovered ? 2.5f : 0.0f) - (pressed ? 3.0f : 0.0f);
    const auto activeCol = (activeLane >= 0 && activeLane < kMaxLanes) ? theme::sourceColor(activeLane) : theme::kAccent;

    // 1. Ambient interference field around the signature Collision Core
    juce::ColourGradient fieldGrad(activeCol.withAlpha(0.18f + collisionPulse * 0.24f + outRms * 0.14f),
                                   center.x, center.y,
                                   theme::kCanvasBg.withAlpha(0.0f),
                                   center.x + r * 2.5f, center.y, true);
    g.setGradientFill(fieldGrad);
    g.fillEllipse(center.x - r * 2.5f, center.y - r * 2.5f, r * 5.0f, r * 5.0f);

    // 2. Interacting source-color interference membranes (up to 3 active source tints layered)
    int layerIdx = 0;
    for (int i = 0; i < kMaxLanes && layerIdx < 3; ++i)
    {
        if (!lanes[static_cast<size_t>(i)].occupied || lanes[static_cast<size_t>(i)].mute)
            continue;
        const auto sc = theme::sourceColor(i);
        const float lp = reducedMotion ? static_cast<float>(layerIdx) : (animTime * (0.9f + 0.35f * static_cast<float>(layerIdx)) * (layerIdx % 2 == 0 ? 1.0f : -1.0f));
        const auto mem = buildOrganicContour(center, r * (1.12f - 0.08f * static_cast<float>(layerIdx)),
                                             0.09f + outRms * 0.12f + collisionPulse * 0.12f, lp, 21 + i * 4);
        g.setColour(sc.withAlpha(0.11f + collisionPulse * 0.12f));
        g.fillPath(mem);
        g.setColour(sc.withAlpha(0.32f + (i == activeLane ? 0.38f : 0.0f)));
        g.strokePath(mem, juce::PathStrokeType(1.0f));
        ++layerIdx;
    }

    // 3. Primary sculptural Collision Core body
    const auto coreBlob = buildOrganicContour(center, r * 0.88f, 0.055f + outRms * 0.08f,
                                              reducedMotion ? 0.0f : animTime * 1.1f, 37);
    juce::ColourGradient coreGrad(theme::kSurfaceElevated.brighter(hovered ? 0.18f : 0.08f),
                                  center.x - r * 0.3f, center.y - r * 0.3f,
                                  theme::kCanvasBg.brighter(0.04f),
                                  center.x + r * 0.8f, center.y + r * 0.8f, true);
    g.setGradientFill(coreGrad);
    g.fillPath(coreBlob);

    g.setColour((hovered || collisionPulse > 0.1f) ? activeCol : theme::kAccent.withAlpha(0.58f));
    g.strokePath(coreBlob, juce::PathStrokeType(hovered ? 2.0f : 1.4f));

    // Inner starburst & crisp COLLIDE action label
    icons::drawIcon(g, icons::Kind::Collide,
                    juce::Rectangle<float>(center.x - 14.0f, center.y - 19.0f, 28.0f, 28.0f),
                    hovered ? theme::kTextPrimary : theme::kAccent, 1.65f);
    const auto colTxt = i18n::tr("COLLIDE", "\xe7\xa2\xb0\xe6\x92\x9e");
    g.setFont(theme::fontForText(colTxt, theme::groupLabelFont()));
    g.setColour(hovered ? theme::kTextPrimary : theme::kTextSecondary);
    g.drawText(colTxt, juce::Rectangle<float>(center.x - 36.0f, center.y + 9.0f, 72.0f, 14.0f),
               juce::Justification::centred);

    // 4. Separate, discoverable Relay Settings Handle on lower-right rim (unambiguous vs Collide click!)
    const auto sh = getCoreSettingsHandle(center, baseRadius);
    g.setColour(settingsSelected ? theme::kAccent.withAlpha(0.24f)
                                 : (settingsHovered ? theme::kSurfaceElevated : theme::kSurface));
    g.fillEllipse(sh.x - 13.0f, sh.y - 13.0f, 26.0f, 26.0f);
    g.setColour(settingsSelected ? theme::kAccent : (settingsHovered ? theme::kTextSecondary : theme::kHairline));
    g.drawEllipse(sh.x - 13.0f, sh.y - 13.0f, 26.0f, 26.0f, 1.15f);
    icons::drawIcon(g, icons::Kind::Settings,
                    juce::Rectangle<float>(sh.x - 9.0f, sh.y - 9.0f, 18.0f, 18.0f),
                    settingsSelected ? theme::kAccent : theme::kTextSecondary, 1.45f);
}

void SoundMatterRenderer::drawLfoOrb(juce::Graphics& g,
                                     juce::Point<float> center,
                                     const LfoConfig& cfg,
                                     float livePhase,
                                     float liveValue,
                                     juce::Colour accent,
                                     bool selected,
                                     bool hovered,
                                     int routeCount)
{
    const float r = 27.0f;
    const float intensity = cfg.enabled ? std::abs(liveValue) : 0.0f;

    // Subtle field glow proportional to live modulation output
    if (cfg.enabled && (intensity > 0.05f || selected || hovered))
    {
        const float gr = r * (1.55f + intensity * 0.45f);
        juce::ColourGradient glow(accent.withAlpha(0.12f + intensity * 0.16f), center.x, center.y,
                                  accent.withAlpha(0.0f), center.x + gr, center.y, true);
        g.setGradientFill(glow);
        g.fillEllipse(center.x - gr, center.y - gr, gr * 2.0f, gr * 2.0f);
    }

    // Outer orbital ring
    g.setColour(theme::kSurface);
    g.fillEllipse(center.x - r, center.y - r, r * 2.0f, r * 2.0f);

    // Depth intensity arc
    if (cfg.enabled && cfg.depth > 0.01f)
    {
        juce::Path depthArc;
        const float startA = -juce::MathConstants<float>::halfPi;
        depthArc.addCentredArc(center.x, center.y, r + 3.0f, r + 3.0f, 0.0f,
                               startA, startA + cfg.depth * juce::MathConstants<float>::twoPi, true);
        g.setColour(accent.withAlpha(0.35f));
        g.strokePath(depthArc, juce::PathStrokeType(1.8f));
    }

    g.setColour(cfg.enabled ? accent.withAlpha(selected ? 1.0f : (hovered ? 0.85f : 0.55f)) : theme::kHairline);
    g.drawEllipse(center.x - r, center.y - r, r * 2.0f, r * 2.0f, selected ? 1.9f : 1.2f);

    // Live waveform inside orbital core
    icons::drawLfoWaveform(g, cfg.waveform,
                           juce::Rectangle<float>(center.x - 17.0f, center.y - 11.0f, 34.0f, 22.0f),
                           cfg.enabled ? accent : theme::kTextMuted, 1.5f);

    // Orbiting phase bead
    if (cfg.enabled)
    {
        const float a = livePhase * juce::MathConstants<float>::twoPi - juce::MathConstants<float>::halfPi;
        const float px = center.x + std::cos(a) * r;
        const float py = center.y + std::sin(a) * r;
        g.setColour(accent.brighter(0.25f));
        g.fillEllipse(px - 3.3f, py - 3.3f, 6.6f, 6.6f);
    }

    // Explicit drag-to-assign modulation handle on right rim
    const float hx = center.x + r + 10.0f;
    g.setColour(theme::kSurfaceElevated);
    g.fillEllipse(hx - 6.5f, center.y - 6.5f, 13.0f, 13.0f);
    g.setColour(accent.withAlpha(0.9f));
    g.drawEllipse(hx - 6.5f, center.y - 6.5f, 13.0f, 13.0f, 1.3f);
    g.fillEllipse(hx - 2.3f, center.y - 2.3f, 4.6f, 4.6f);

    // Compact label + active route count
    g.setFont(theme::groupLabelFont());
    g.setColour(selected ? theme::kTextPrimary : theme::kTextSecondary);
    juce::String lbl = "LFO " + juce::String(cfg.id + 1);
    if (routeCount > 0)
        lbl += " (" + juce::String(routeCount) + ")";
    g.drawText(lbl, juce::Rectangle<float>(center.x - 32.0f, center.y + r + 6.0f, 64.0f, 14.0f),
               juce::Justification::centred);
}

void SoundMatterRenderer::drawModulationConnection(juce::Graphics& g,
                                                   juce::Point<float> from,
                                                   juce::Point<float> to,
                                                   juce::Colour color,
                                                   float livePhase,
                                                   float amount,
                                                   bool selected)
{
    const auto mid = (from + to) * 0.5f + juce::Point<float>(0.0f, -26.0f);
    juce::Path curve;
    curve.startNewSubPath(from);
    curve.quadraticTo(mid, to);

    const float absAmt = std::clamp(std::abs(amount), 0.1f, 1.0f);
    g.setColour(color.withAlpha(selected ? 0.85f : (0.24f + absAmt * 0.34f)));
    g.strokePath(curve, juce::PathStrokeType(selected ? 2.0f : (1.1f + absAmt * 0.8f)));

    // Traveling phase pulse along the Bezier curve communicating direction & modulation phase
    const float t = amount >= 0.0f ? livePhase : (1.0f - livePhase);
    const float inv = 1.0f - t;
    const float px = inv * inv * from.x + 2.0f * inv * t * mid.x + t * t * to.x;
    const float py = inv * inv * from.y + 2.0f * inv * t * mid.y + t * t * to.y;
    g.setColour(color.brighter(0.3f).withAlpha(0.92f));
    g.fillEllipse(px - 3.2f, py - 3.2f, 6.4f, 6.4f);
}

} // namespace starlight
