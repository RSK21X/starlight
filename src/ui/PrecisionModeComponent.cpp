#include "ui/PrecisionModeComponent.h"
#include "ui/Icons.h"
#include "ui/Localization.h"

namespace starlight
{

PrecisionModeComponent::PrecisionModeComponent(StarlightAudioProcessor& proc)
    : processor(proc)
{
    state = processor.getUiStateCopy();
}

void PrecisionModeComponent::updateSnapshot(const StarlightAudioProcessor::UiStateCopy& stateCopy)
{
    state = stateCopy;
}

void PrecisionModeComponent::paint(juce::Graphics& g)
{
    g.fillAll(theme::kCanvasBg);

    auto area = getLocalBounds().toFloat().reduced(20.0f, 14.0f);
    auto header = area.removeFromTop(28.0f);

    const auto titleTxt = i18n::tr("Precision Timeline", "\xe7\xb2\xbe\xe7\xa1\xae\xe6\x97\xb6\xe9\x97\xb4\xe8\xbd\xb4");
    g.setFont(theme::fontForText(titleTxt, theme::sectionTitleFont()));
    g.setColour(theme::kTextPrimary);
    g.drawText(titleTxt, header.removeFromLeft(160.0f), juce::Justification::centredLeft);

    const auto hintTxt = i18n::tr("Click step to assign/lock", "\xe7\x82\xb9\xe5\x87\xbb\xe6\xad\xa5\xe8\xbf\x9b\xe5\x88\x86\xe9\x85\x8d/\xe9\x94\x81\xe5\xae\x9a")
                       + theme::middleDot()
                       + i18n::tr("Shift+Click to cycle slice", "Shift+\xe7\x82\xb9\xe5\x87\xbb\xe5\x88\x87\xe6\x8d\xa2\xe5\x88\x87\xe7\x89\x87")
                       + theme::middleDot()
                       + i18n::tr("Right-Click to unlock", "\xe5\x8f\xb3\xe9\x94\xae\xe8\xa7\xa3\xe9\x94\x81");
    g.setFont(theme::fontForText(hintTxt, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(hintTxt, header, juce::Justification::centredLeft);

    // Collect occupied lanes
    std::vector<int> activeLanes;
    for (int i = 0; i < kMaxLanes; ++i)
        if (state.lanes[static_cast<size_t>(i)].occupied)
            activeLanes.push_back(i);

    if (activeLanes.empty())
    {
        const auto emptyTxt = i18n::tr("No audio sources loaded yet. Import WAV, AIFF, or FLAC files to edit slices on the timeline.",
                                       "\xe5\xb0\x9a\xe6\x9c\xaa\xe5\x8a\xa0\xe8\xbd\xbd\xe9\x9f\xb3\xe9\xa2\x91\xe5\xa3\xb0\xe6\xba\x90\xe3\x80\x82\xe8\xaf\xb7\xe5\x85\x88\xe5\xaf\xbc\xe5\x85\xa5 WAV/AIFF/FLAC \xe6\x88\x96\xe7\x82\xb9\xe5\x87\xbb\xe9\x9a\x8f\xe6\x9c\xba\xe5\x8a\xa0\xe8\xbd\xbd\xe3\x80\x82");
        g.setColour(theme::kTextSecondary);
        g.setFont(theme::fontForText(emptyTxt, theme::uiFont(13.0f)));
        g.drawText(emptyTxt, area, juce::Justification::centred);
        return;
    }

    const auto& tel = processor.getTelemetry();
    const bool playing = tel.isPlaying.load(std::memory_order_relaxed);
    const int activeStep = tel.activeStep.load(std::memory_order_relaxed);
    const float stepProg = tel.stepProgress.load(std::memory_order_relaxed);

    // Beat header ruler
    auto ruler = area.removeFromTop(22.0f);
    const float labelColW = 190.0f;
    auto gridHeader = ruler.withTrimmedLeft(labelColW);
    const float colW = gridHeader.getWidth() / static_cast<float>(kSequenceLength);

    g.setFont(theme::monoFont(11.0f));
    for (int s = 0; s < kSequenceLength; ++s)
    {
        const float x = gridHeader.getX() + static_cast<float>(s) * colW;
        g.setColour((s % 4 == 0) ? theme::kTextPrimary : theme::kTextSecondary.withAlpha(0.6f));
        g.drawText(juce::String(s + 1), juce::Rectangle<float>(x, gridHeader.getY(), colW, gridHeader.getHeight()),
                   juce::Justification::centred);
    }

    const float rowH = std::min(58.0f, area.getHeight() / static_cast<float>(activeLanes.size()));

    for (size_t row = 0; row < activeLanes.size(); ++row)
    {
        const int laneIdx = activeLanes[row];
        const auto& lane = state.lanes[static_cast<size_t>(laneIdx)];
        const auto col = theme::sourceColor(laneIdx);
        auto rowRect = juce::Rectangle<float>(area.getX(), area.getY() + static_cast<float>(row) * rowH,
                                              area.getWidth(), rowH - 4.0f);

        // Left lane metadata strip
        auto meta = rowRect.removeFromLeft(labelColW - 8.0f);
        g.setColour(theme::kSurface);
        g.fillRoundedRectangle(meta, 6.0f);
        g.setColour(col);
        g.fillRoundedRectangle(meta.withWidth(4.0f), 2.0f);

        g.setFont(theme::fontForText(lane.displayName, theme::sourceNameFont(false)));
        g.setColour(lane.mute ? theme::kTextSecondary : theme::kTextPrimary);
        g.drawText(theme::shortSourceName(lane.displayName, labelColW - 28.0f),
                   meta.withTrimmedLeft(12.0f).withTrimmedRight(8.0f).removeFromTop(24.0f),
                   juce::Justification::centredLeft, true);

        g.setFont(theme::monoFont(11.0f));
        g.setColour(theme::kTextSecondary);
        juce::String sub = (lane.category == PoolCategory::Drum ? i18n::tr("Drum", "\xe9\xbc\x93\xe7\xbb\x84")
                         : (lane.category == PoolCategory::Texture ? i18n::tr("Texture", "\xe8\xb4\xa8\xe6\x84\x9f")
                                                                   : i18n::tr("Melodic", "\xe6\x97\x8b\xe5\xbe\x8b")))
                         + theme::middleDot() + juce::String(static_cast<int>(lane.gravityWeight * 100.0f)) + "%"
                         + theme::middleDot() + juce::String(lane.gainDb, 1) + "dB";
        g.drawText(sub, meta.withTrimmedLeft(12.0f).withTrimmedTop(24.0f), juce::Justification::centredLeft);

        rowRect.removeFromLeft(8.0f);

        // Step cells
        g.setColour(theme::kSurface.withAlpha(0.7f));
        g.fillRoundedRectangle(rowRect, 6.0f);

        for (int s = 0; s < kSequenceLength; ++s)
        {
            auto cell = juce::Rectangle<float>(rowRect.getX() + static_cast<float>(s) * colW,
                                               rowRect.getY(), colW, rowRect.getHeight()).reduced(1.5f, 3.0f);

            if (s > 0 && (s % 4) == 0)
            {
                g.setColour(theme::kHairline);
                g.drawVerticalLine(static_cast<int>(rowRect.getX() + static_cast<float>(s) * colW),
                                   rowRect.getY() + 2.0f, rowRect.getBottom() - 2.0f);
            }

            const auto& step = state.steps[static_cast<size_t>(s)];
            if (step.laneIndex == laneIdx)
            {
                const bool isActive = playing && (s == activeStep);
                auto gateRect = cell.withWidth(std::max(6.0f, cell.getWidth() * std::clamp(step.gateLength, 0.1f, 1.0f)));
                g.setColour(col.withAlpha(isActive ? 0.42f : 0.22f));
                g.fillRoundedRectangle(gateRect, 4.0f);

                // Actual waveform for assigned slice
                if (!lane.slices.empty())
                {
                    const auto& sl = lane.slices[static_cast<size_t>(std::clamp(step.sliceIndex, 0, static_cast<int>(lane.slices.size()) - 1))];
                    const float cy = gateRect.getCentreY();
                    const float mh = gateRect.getHeight() * 0.38f;
                    g.setColour(col.withAlpha(0.9f));
                    const int bins = static_cast<int>(sl.miniWaveform.size());
                    const int drawBins = std::min(bins, std::max(6, static_cast<int>(gateRect.getWidth() * 0.45f)));
                    for (int b = 0; b < drawBins; ++b)
                    {
                        const float amp = sl.miniWaveform[static_cast<size_t>((b * bins) / drawBins)];
                        const float x = gateRect.getX() + 2.0f + (static_cast<float>(b) / static_cast<float>(drawBins)) * (gateRect.getWidth() - 4.0f);
                        g.drawLine(x, cy - amp * mh, x, cy + amp * mh, 1.3f);
                    }
                }

                if (step.locked)
                {
                    g.setColour(theme::kAccent);
                    g.drawRoundedRectangle(cell, 4.0f, 1.2f);
                }
            }
        }
    }

    // Playback cursor across all rows
    if (playing && activeStep >= 0 && activeStep < kSequenceLength)
    {
        const float px = gridHeader.getX() + (static_cast<float>(activeStep) + stepProg) * colW;
        g.setColour(theme::kTextPrimary.withAlpha(0.85f));
        g.drawLine(px, area.getY(), px, area.getY() + static_cast<float>(activeLanes.size()) * rowH, 1.5f);
    }
}

void PrecisionModeComponent::mouseDown(const juce::MouseEvent& e)
{
    auto area = getLocalBounds().toFloat().reduced(20.0f, 14.0f);
    area.removeFromTop(50.0f);

    std::vector<int> activeLanes;
    for (int i = 0; i < kMaxLanes; ++i)
        if (state.lanes[static_cast<size_t>(i)].occupied)
            activeLanes.push_back(i);
    if (activeLanes.empty())
        return;

    const float labelColW = 190.0f;
    const float rowH = std::min(58.0f, area.getHeight() / static_cast<float>(activeLanes.size()));
    const auto gridX = area.getX() + labelColW;
    const auto gridW = area.getWidth() - labelColW;
    const int row = static_cast<int>((e.position.y - area.getY()) / rowH);
    if (row < 0 || row >= static_cast<int>(activeLanes.size()))
        return;
    const int laneIdx = activeLanes[static_cast<size_t>(row)];

    // Clicking the left lane label strip toggles Mute cleanly
    if (e.position.x < gridX)
    {
        processor.setLaneMute(laneIdx, !state.lanes[static_cast<size_t>(laneIdx)].mute);
        state = processor.getUiStateCopy();
        repaint();
        return;
    }

    const int stepIdx = std::clamp(static_cast<int>(((e.position.x - gridX) / gridW) * kSequenceLength), 0, kSequenceLength - 1);
    const auto& curStep = state.steps[static_cast<size_t>(stepIdx)];

    if (e.mods.isPopupMenu())
    {
        processor.toggleStepLock(stepIdx);
    }
    else if (e.mods.isShiftDown() && curStep.laneIndex == laneIdx)
    {
        const int numSlices = std::max(1, static_cast<int>(state.lanes[static_cast<size_t>(laneIdx)].slices.size()));
        processor.setStepAssignment(stepIdx, laneIdx, (curStep.sliceIndex + 1) % numSlices, curStep.gateLength);
    }
    else
    {
        processor.setStepAssignment(stepIdx, laneIdx, curStep.sliceIndex, state.relay.gateLength);
    }

    state = processor.getUiStateCopy();
    repaint();
}

} // namespace starlight
