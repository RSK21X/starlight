#include "ui/CollageFlowComponent.h"
#include "ui/Icons.h"
#include "ui/Localization.h"

namespace starlight
{

CollageFlowComponent::CollageFlowComponent(StarlightAudioProcessor& proc)
    : processor(proc)
{
    state = processor.getUiStateCopy();
}

void CollageFlowComponent::updateSnapshot(const StarlightAudioProcessor::UiStateCopy& stateCopy)
{
    state = stateCopy;
}

juce::Rectangle<float> CollageFlowComponent::getFlowArea() const
{
    auto b = getLocalBounds().toFloat().reduced(tokens::kSpaceLGf, tokens::kSpaceSMf);
    // Compact right area (196 px + 16px group gap) for 4 circular miniature Variation medallions (A, B, C, D)
    return b.withTrimmedRight(212.0f);
}

juce::Rectangle<float> CollageFlowComponent::getVariationSlotRect(int slotIndex) const
{
    auto b = getLocalBounds().toFloat().reduced(tokens::kSpaceLGf, tokens::kSpaceSMf);
    auto varArea = b.removeFromRight(196.0f);
    varArea.removeFromTop(24.0f);
    const float gap = tokens::kSpaceSMf;
    const float w = (varArea.getWidth() - gap * 3.0f) * 0.25f;
    return juce::Rectangle<float>(varArea.getX() + static_cast<float>(slotIndex) * (w + gap),
                                  varArea.getY(), w, varArea.getHeight());
}

void CollageFlowComponent::paint(juce::Graphics& g)
{
    // Subtle hairline top separator
    g.setColour(theme::kHairlineSubtle);
    g.drawHorizontalLine(0, tokens::kSpaceLGf, static_cast<float>(getWidth()) - tokens::kSpaceLGf);

    const auto& tel = processor.getTelemetry();
    const bool playing = tel.isPlaying.load(std::memory_order_relaxed);
    const int activeStep = tel.activeStep.load(std::memory_order_relaxed);
    const float stepProg = tel.stepProgress.load(std::memory_order_relaxed);
    const auto effDiv = static_cast<DivisionId>(tel.effectiveDivision.load(std::memory_order_relaxed));

    // --- Left: Continuous Organic Sound Ribbon (Slice Sequence) ---
    auto flowOuter = getFlowArea();
    auto header = flowOuter.removeFromTop(24.0f);

    const auto flowTitle = i18n::tr("SLICE SEQUENCE", "\xe5\x88\x87\xe7\x89\x87\xe5\xba\x8f\xe5\x88\x97");
    const float titleW = typography::Fonts::instance().measureTextWidth(flowTitle, theme::groupLabelFont(), true) + tokens::kSpaceMDf;
    theme::drawText(g, flowTitle, header.removeFromLeft(titleW), theme::groupLabelFont(),
                    theme::kTextSecondary, juce::Justification::centredLeft, false, true);

    juce::String rateText = juce::String(divisionLabel(effDiv).data())
                          + theme::middleDot()
                          + juce::String(static_cast<int>(tel.effectiveGateLength.load(std::memory_order_relaxed) * 100.0f)) + "% Gate";
    theme::drawText(g, rateText, header.removeFromLeft(160.0f), theme::monoFont(11.0f),
                    theme::kTextMuted, juce::Justification::centredLeft, false);

    // Compact Export icon + label on right of Slice Sequence header (aligned to shared centerline)
    const auto expLabel = i18n::tr("Export", "\xe5\xaf\xbc\xe5\x87\xba");
    const float expTextW = typography::Fonts::instance().measureTextWidth(expLabel, theme::secondaryMetaFont(), true);
    auto exportRect = header.removeFromRight(tokens::kIconStandard + tokens::kSpaceXSf + expTextW + 4.0f);
    auto expIcon = juce::Rectangle<float>(exportRect.getX(), exportRect.getCentreY() - tokens::kIconStandard * 0.5f,
                                          tokens::kIconStandard, tokens::kIconStandard);
    icons::drawIcon(g, icons::Kind::Export, expIcon, theme::kAccent.withAlpha(0.85f), 1.45f);
    theme::drawText(g, expLabel, exportRect.withTrimmedLeft(tokens::kIconStandard + tokens::kSpaceXSf),
                    theme::secondaryMetaFont(), theme::kAccent.withAlpha(0.9f),
                    juce::Justification::centredLeft, false, true);

    // Subtle dark ribbon bed (12px panel radius)
    g.setColour(theme::kSurface.withAlpha(0.75f));
    g.fillRoundedRectangle(flowOuter, tokens::kRadiusPanel);

    // Compute variable segment widths from actual musical step durations
    std::array<float, kSequenceLength> segDurs {};
    float totalDur = 0.0f;
    for (int s = 0; s < kSequenceLength; ++s)
    {
        auto div = state.steps[static_cast<size_t>(s)].division;
        if (playing)
        {
            const int liveDiv = tel.recentStepDiv[static_cast<size_t>(s)].load(std::memory_order_relaxed);
            if (liveDiv >= 0 && liveDiv < kNumDivisions)
                div = static_cast<DivisionId>(liveDiv);
        }
        segDurs[static_cast<size_t>(s)] = static_cast<float>(std::max(0.0625, divisionToQuarterNotes(div)));
        totalDur += segDurs[static_cast<size_t>(s)];
    }

    const float ribbonX = flowOuter.getX() + 6.0f;
    const float ribbonW = std::max(10.0f, flowOuter.getWidth() - 12.0f);
    const float cy = flowOuter.getCentreY();
    const float maxAmpH = flowOuter.getHeight() * 0.40f;

    // Subtle center horizon line
    g.setColour(theme::kHairlineSubtle.withAlpha(0.65f));
    g.drawLine(ribbonX, cy, ribbonX + ribbonW, cy, 1.0f);

    float curX = ribbonX;
    float playheadX = -1.0f;

    for (int s = 0; s < kSequenceLength; ++s)
    {
        const float segW = (segDurs[static_cast<size_t>(s)] / std::max(0.01f, totalDur)) * ribbonW;
        renderedStepX[static_cast<size_t>(s)] = { curX, curX + segW };
        const auto& stepModel = state.steps[static_cast<size_t>(s)];
        int laneIdx = stepModel.laneIndex;
        int sliceIdx = stepModel.sliceIndex;
        float gate = stepModel.gateLength;

        if (playing)
        {
            const int liveLane = tel.recentStepLane[static_cast<size_t>(s)].load(std::memory_order_relaxed);
            if (liveLane >= 0)
            {
                laneIdx = liveLane;
                sliceIdx = tel.recentStepSlice[static_cast<size_t>(s)].load(std::memory_order_relaxed);
                gate = tel.recentStepGate[static_cast<size_t>(s)].load(std::memory_order_relaxed);
            }
        }

        const bool isCurrent = playing && (s == activeStep);
        if (isCurrent)
            playheadX = curX + stepProg * segW;

        // Subtle musical beat tick
        if (s > 0 && (s % 4) == 0)
        {
            g.setColour(theme::kHairline.withAlpha(0.55f));
            g.drawLine(curX, flowOuter.getY() + 6.0f, curX, flowOuter.getBottom() - 6.0f, 1.0f);
        }

        if (laneIdx >= 0 && laneIdx < kMaxLanes && state.lanes[static_cast<size_t>(laneIdx)].occupied)
        {
            const auto pal = theme::sourcePalette(laneIdx);
            const auto col = isCurrent ? pal.active : pal.base;
            const float gateW = std::max(4.0f, segW * std::clamp(gate, 0.08f, 1.0f));
            const auto& lane = state.lanes[static_cast<size_t>(laneIdx)];

            // Continuous organic wave-ribbon envelope for this segment
            juce::Path ribbon;
            const int pts = 10;
            const auto* slPtr = !lane.slices.empty()
                ? &lane.slices[static_cast<size_t>(std::clamp(sliceIdx, 0, static_cast<int>(lane.slices.size()) - 1))]
                : nullptr;

            ribbon.startNewSubPath(curX, cy);
            for (int p = 0; p <= pts; ++p)
            {
                const float t = static_cast<float>(p) / static_cast<float>(pts);
                const float envWin = std::sin(t * juce::MathConstants<float>::pi);
                float amp = 0.25f;
                if (slPtr != nullptr)
                {
                    const size_t bin = static_cast<size_t>(std::min<int>(31, static_cast<int>(t * 31.0f)));
                    amp = std::max(0.14f, slPtr->miniWaveform[bin]);
                }
                const float h = amp * maxAmpH * (0.45f + 0.55f * envWin);
                ribbon.lineTo(curX + t * gateW, cy - h);
            }
            for (int p = pts; p >= 0; --p)
            {
                const float t = static_cast<float>(p) / static_cast<float>(pts);
                const float envWin = std::sin(t * juce::MathConstants<float>::pi);
                float amp = 0.25f;
                if (slPtr != nullptr)
                {
                    const size_t bin = static_cast<size_t>(std::min<int>(31, static_cast<int>(t * 31.0f)));
                    amp = std::max(0.14f, slPtr->miniWaveform[bin]);
                }
                const float h = amp * maxAmpH * (0.45f + 0.55f * envWin);
                ribbon.lineTo(curX + t * gateW, cy + h);
            }
            ribbon.closeSubPath();

            juce::ColourGradient rg(pal.highlight.withAlpha(isCurrent ? 0.52f : 0.30f), curX, cy - maxAmpH,
                                    pal.shadow.withAlpha(isCurrent ? 0.42f : 0.18f), curX, cy + maxAmpH, false);
            g.setGradientFill(rg);
            g.fillPath(ribbon);

            g.setColour(col.withAlpha(isCurrent ? 0.96f : 0.72f));
            g.strokePath(ribbon, juce::PathStrokeType(isCurrent ? 1.4f : 1.0f));

            // Real fine slice waveform spine inside ribbon
            if (slPtr != nullptr)
            {
                const int drawBins = std::min(16, std::max(5, static_cast<int>(gateW * 0.35f)));
                g.setColour(pal.highlight.withAlpha(isCurrent ? 0.95f : 0.65f));
                for (int b = 0; b < drawBins; ++b)
                {
                    const float amp = slPtr->miniWaveform[static_cast<size_t>((b * 32) / drawBins)];
                    const float x = curX + 2.0f + (static_cast<float>(b) / static_cast<float>(drawBins)) * (gateW - 4.0f);
                    const float h = std::max(1.2f, amp * maxAmpH * 0.72f);
                    g.drawLine(x, cy - h, x, cy + h, 1.15f);
                }
            }

            // Frozen (locked) crest indicator at top of segment
            if (stepModel.locked)
            {
                g.setColour(theme::kAccent);
                g.fillRoundedRectangle(curX + 2.0f, flowOuter.getY() + 4.0f, std::max(6.0f, gateW - 4.0f), 2.5f, 1.2f);
            }
        }
        curX += segW;
    }

    // Smooth glowing playhead cursor
    if (playheadX >= ribbonX)
    {
        g.setColour(theme::kAccent.withAlpha(0.24f));
        g.drawLine(playheadX, flowOuter.getY() + 3.0f, playheadX, flowOuter.getBottom() - 3.0f, 5.0f);
        g.setColour(theme::kTextPrimary);
        g.drawLine(playheadX, flowOuter.getY() + 3.0f, playheadX, flowOuter.getBottom() - 3.0f, 1.5f);
    }

    // --- Right: Compact Miniature Organism Variations (A, B, C, D) ---
    auto varHeader = getLocalBounds().toFloat().reduced(tokens::kSpaceLGf, tokens::kSpaceSMf).removeFromRight(196.0f).removeFromTop(24.0f);
    const auto varTitle = i18n::tr("VARIATIONS", "\xe5\x8f\x98\xe4\xbd\x93");
    theme::drawText(g, varTitle, varHeader.removeFromLeft(96.0f), theme::groupLabelFont(),
                    theme::kTextSecondary, juce::Justification::centredLeft, false, true);

    for (int i = 0; i < kNumVariations; ++i)
    {
        const auto r = getVariationSlotRect(i);
        const auto& v = state.variations[static_cast<size_t>(i)];
        const juce::Point<float> c { r.getCentreX(), r.getCentreY() - 6.0f };
        const float rad = std::min(r.getWidth(), r.getHeight() - 16.0f) * 0.42f;

        const bool isActiveVar = (v.populated && activeVariationSlot == i);
        g.setColour(v.populated ? theme::kSurfaceElevated : theme::kSurface.withAlpha(0.75f));
        g.fillEllipse(c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
        g.setColour(isActiveVar ? theme::kAccent : (v.populated ? theme::kAccent.withAlpha(0.45f) : theme::kHairline));
        g.drawEllipse(c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f, isActiveVar ? 1.8f : 1.0f);

        if (v.populated)
        {
            // Miniature multi-color organism cluster representing saved source composition
            std::array<int, kMaxLanes> counts {};
            for (const auto& st : v.steps)
                if (st.laneIndex >= 0 && st.laneIndex < kMaxLanes)
                    ++counts[static_cast<size_t>(st.laneIndex)];

            int drawn = 0;
            for (int lane = 0; lane < kMaxLanes; ++lane)
            {
                if (counts[static_cast<size_t>(lane)] <= 0) continue;
                const float a = static_cast<float>(drawn) * 1.57f - 0.6f;
                const float dist = rad * 0.36f;
                const float pr = 3.0f + std::min(3.2f, static_cast<float>(counts[static_cast<size_t>(lane)]) * 0.42f);
                g.setColour(theme::sourceColor(lane).withAlpha(0.88f));
                g.fillEllipse(c.x + std::cos(a) * dist - pr, c.y + std::sin(a) * dist - pr, pr * 2.0f, pr * 2.0f);
                ++drawn;
            }
        }
        else
        {
            // Unified 16px '+' save icon for empty variation slots
            icons::drawIcon(g, icons::Kind::Plus,
                            juce::Rectangle<float>(c.x - tokens::kIconStandard * 0.5f, c.y - tokens::kIconStandard * 0.5f,
                                                   tokens::kIconStandard, tokens::kIconStandard),
                            theme::kTextMuted, 1.45f);
        }

        // Crisp slot label cleanly below the medallion (4px gap)
        theme::drawText(g, juce::String::charToString(v.label),
                        juce::Rectangle<float>(c.x - 10.0f, c.y + rad + tokens::kSpaceXSf, 20.0f, 14.0f),
                        theme::groupLabelFont(), v.populated ? theme::kTextPrimary : theme::kTextMuted,
                        juce::Justification::centred, false);
    }
}

void CollageFlowComponent::mouseDown(const juce::MouseEvent& e)
{
    const auto pos = e.position;

    auto flowOuter = getFlowArea();
    auto exportRect = flowOuter.removeFromTop(24.0f).removeFromRight(72.0f);
    if (exportRect.contains(pos))
    {
        if (onExportClicked) onExportClicked();
        return;
    }

    if (flowOuter.contains(pos))
    {
        // Use actual rendered variable-width segment bounds so click always hits the exact visual segment!
        int stepIdx = 0;
        for (int s = 0; s < kSequenceLength; ++s)
        {
            const auto [x0, x1] = renderedStepX[static_cast<size_t>(s)];
            if (x1 > x0 && pos.x >= x0 && pos.x <= x1)
            {
                stepIdx = s;
                break;
            }
            if (pos.x > x1)
                stepIdx = s;
        }
        if (e.mods.isPopupMenu() || e.mods.isShiftDown())
            processor.triggerStepReroll(stepIdx);
        else
            processor.toggleStepLock(stepIdx);
        if (onStepSelected) onStepSelected(stepIdx);
        repaint();
        return;
    }

    for (int i = 0; i < kNumVariations; ++i)
    {
        if (getVariationSlotRect(i).contains(pos))
        {
            const bool populated = state.variations[static_cast<size_t>(i)].populated;
            const juce::String slotChar = juce::String::charToString(state.variations[static_cast<size_t>(i)].label);
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu menu;
                menu.addItem(1, i18n::tr("Recall Variation ", "\xe8\xbd\xbd\xe5\x85\xa5\xe5\x8f\x98\xe4\xbd\x93 ") + slotChar, populated);
                menu.addItem(2, populated ? i18n::tr("Replace with Current", "\xe7\x94\xa8\xe5\xbd\x93\xe5\x89\x8d\xe6\x8b\xbc\xe8\xb4\xb4\xe8\xa6\x86\xe7\x9b\x96")
                                          : i18n::tr("Save Current Collage", "\xe4\xbf\x9d\xe5\xad\x98\xe5\xbd\x93\xe5\x89\x8d\xe6\x8b\xbc\xe8\xb4\xb4"));
                menu.addItem(3, i18n::tr("Clear Variation", "\xe6\xb8\x85\xe7\xa9\xba\xe5\x8f\x98\xe4\xbd\x93"), populated);
                menu.showMenuAsync(juce::PopupMenu::Options(), [this, i](int res) {
                    if (res == 1) { processor.recallVariation(i); activeVariationSlot = i; }
                    else if (res == 2) { processor.saveVariation(i); activeVariationSlot = i; }
                    else if (res == 3) { processor.clearVariation(i); if (activeVariationSlot == i) activeVariationSlot = -1; }
                    state = processor.getUiStateCopy();
                    repaint();
                });
            }
            else if (e.mods.isShiftDown() || !populated)
            {
                processor.saveVariation(i);
                activeVariationSlot = i;
                state = processor.getUiStateCopy();
                repaint();
            }
            else
            {
                processor.recallVariation(i);
                activeVariationSlot = i;
                state = processor.getUiStateCopy();
                repaint();
            }
            return;
        }
    }
}

} // namespace starlight
