#include "ui/ParameterControls.h"
#include "ui/Localization.h"
#include <cmath>

namespace starlight
{

// ============================================================================
// 1. GainArcControl (-24 .. +6 dB)
// ============================================================================
GainArcControl::GainArcControl(float initialDb, juce::Colour accentCol, std::function<void(float)> onChangeCb)
    : valueDb(std::clamp(initialDb, -24.0f, 6.0f)), accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip("Gain (drag vertically, Shift for fine, double-click for 0 dB)");
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
}

void GainArcControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const auto lbl = i18n::tr("Gain", "\xe5\xa2\x9e\xe7\x9b\x8a");
    g.setFont(theme::fontForText(lbl, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(lbl, b.removeFromTop(14.0f), juce::Justification::centred);

    const auto valArea = b.removeFromBottom(15.0f);
    const auto c = b.getCentre();
    const float r = std::max(12.0f, std::min(b.getWidth(), b.getHeight()) * 0.44f);
    const float startA = 2.35f;
    const float endA = 2.35f + 4.7123889f; // 270 deg sweep
    const float norm = (valueDb + 24.0f) / 30.0f;
    const float curA = startA + norm * (endA - startA);
    const float zeroA = startA + (24.0f / 30.0f) * (endA - startA);

    g.setColour(theme::kCanvasBg);
    g.fillEllipse(c.x - r + 3.0f, c.y - r + 3.0f, (r - 3.0f) * 2.0f, (r - 3.0f) * 2.0f);

    juce::Path bg;
    bg.addCentredArc(c.x, c.y, r, r, 0.0f, startA, endA, true);
    g.setColour(theme::kHairline);
    g.strokePath(bg, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 0 dB unity tick
    g.setColour(theme::kTextMuted);
    g.drawLine(c.x + std::sin(zeroA) * (r - 3.0f), c.y - std::cos(zeroA) * (r - 3.0f),
               c.x + std::sin(zeroA) * (r + 3.0f), c.y - std::cos(zeroA) * (r + 3.0f), 1.2f);

    juce::Path fg;
    fg.addCentredArc(c.x, c.y, r, r, 0.0f, startA, curA, true);
    g.setColour(accent);
    g.strokePath(fg, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour(theme::kTextPrimary);
    g.fillEllipse(c.x + std::sin(curA) * (r * 0.65f) - 2.0f, c.y - std::cos(curA) * (r * 0.65f) - 2.0f, 4.0f, 4.0f);

    g.setFont(theme::numericFont());
    g.setColour(theme::kTextPrimary);
    g.drawText((valueDb > 0.05f ? "+" : "") + juce::String(valueDb, 1) + " dB", valArea, juce::Justification::centred);
}

void GainArcControl::mouseDown(const juce::MouseEvent& e)
{
    dragStartDb = valueDb;
    dragStartY = e.position.y;
}

void GainArcControl::mouseDrag(const juce::MouseEvent& e)
{
    const float sens = e.mods.isShiftDown() ? 0.05f : 0.22f;
    valueDb = std::clamp(dragStartDb + (dragStartY - e.position.y) * sens, -24.0f, 6.0f);
    repaint();
    if (onChange) onChange(valueDb);
}

void GainArcControl::mouseDoubleClick(const juce::MouseEvent&)
{
    valueDb = 0.0f;
    repaint();
    if (onChange) onChange(valueDb);
}

// ============================================================================
// 2. StereoFieldControl (-1 .. +1 Pan)
// ============================================================================
StereoFieldControl::StereoFieldControl(float initialPan, juce::Colour accentCol, std::function<void(float)> onChangeCb)
    : pan(std::clamp(initialPan, -1.0f, 1.0f)), accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip("Pan position (drag left/right, double-click to center)");
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
}

void StereoFieldControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto top = b.removeFromTop(15.0f);
    const auto panLbl = i18n::tr("Pan", "\xe5\xa3\xb0\xe5\x83\x8f");
    g.setFont(theme::fontForText(panLbl, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(panLbl, top.removeFromLeft(44.0f), juce::Justification::centredLeft);

    const juce::String valStr = (std::abs(pan) < 0.02f)
        ? "C"
        : (juce::String(pan < 0.0f ? "L" : "R") + juce::String(static_cast<int>(std::round(std::abs(pan) * 100.0f))));
    g.setFont(theme::numericFont());
    g.setColour(theme::kTextPrimary);
    g.drawText(valStr, top, juce::Justification::centredRight);

    auto field = b.reduced(0.0f, 2.0f);
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(field, 7.0f);

    const float cy = field.getCentreY();
    const float xL = field.getX() + 18.0f;
    const float xR = field.getRight() - 18.0f;
    const float xC = 0.5f * (xL + xR);
    const float xP = xC + pan * (xR - xC);

    // L / C / R markers
    g.setFont(theme::monoFont(9.5f));
    g.setColour(theme::kTextMuted);
    g.drawText("L", juce::Rectangle<float>(field.getX() + 4.0f, cy - 6.0f, 12.0f, 12.0f), juce::Justification::centred);
    g.drawText("R", juce::Rectangle<float>(field.getRight() - 16.0f, cy - 6.0f, 12.0f, 12.0f), juce::Justification::centred);

    g.setColour(theme::kHairline);
    g.drawLine(xL, cy, xR, cy, 1.5f);
    g.drawLine(xC, cy - 5.0f, xC, cy + 5.0f, 1.2f);

    // Active pan displacement bar from center
    g.setColour(accent.withAlpha(0.75f));
    g.drawLine(xC, cy, xP, cy, 2.6f);

    // Glowing sound position orb
    juce::ColourGradient glow(accent.withAlpha(0.45f), xP, cy, accent.withAlpha(0.0f), xP + 11.0f, cy, true);
    g.setGradientFill(glow);
    g.fillEllipse(xP - 11.0f, cy - 11.0f, 22.0f, 22.0f);
    g.setColour(theme::kTextPrimary);
    g.fillEllipse(xP - 4.0f, cy - 4.0f, 8.0f, 8.0f);
}

void StereoFieldControl::updateFromX(float x)
{
    const float xL = 18.0f;
    const float xR = std::max(xL + 1.0f, static_cast<float>(getWidth()) - 18.0f);
    const float norm = std::clamp((x - xL) / (xR - xL), 0.0f, 1.0f);
    pan = norm * 2.0f - 1.0f;
    if (std::abs(pan) < 0.03f) pan = 0.0f;
    repaint();
    if (onChange) onChange(pan);
}

void StereoFieldControl::mouseDown(const juce::MouseEvent& e) { updateFromX(e.position.x); }
void StereoFieldControl::mouseDrag(const juce::MouseEvent& e) { updateFromX(e.position.x); }
void StereoFieldControl::mouseDoubleClick(const juce::MouseEvent&)
{
    pan = 0.0f;
    repaint();
    if (onChange) onChange(pan);
}

// ============================================================================
// 3. FilterCurveControl (Actual 2-Pole TPT Lowpass Frequency Response)
// ============================================================================
FilterCurveControl::FilterCurveControl(float initialCutoffHz, float resonanceQ, juce::Colour accentCol, std::function<void(float)> onChangeCb)
    : cutoffHz(std::clamp(initialCutoffHz, 80.0f, 20000.0f)), q(std::clamp(resonanceQ, 0.5f, 4.0f)), accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip("Lowpass Filter Cutoff (drag horizontally, double-click for 18 kHz)");
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
}

float FilterCurveControl::freqToNorm(float hz) const noexcept
{
    return std::clamp(std::log(std::clamp(hz, 80.0f, 20000.0f) / 80.0f) / std::log(20000.0f / 80.0f), 0.0f, 1.0f);
}

float FilterCurveControl::normToFreq(float norm) const noexcept
{
    return 80.0f * std::pow(20000.0f / 80.0f, std::clamp(norm, 0.0f, 1.0f));
}

void FilterCurveControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto top = b.removeFromTop(15.0f);
    const auto fltLbl = i18n::tr("Filter", "\xe6\xbb\xa4\xe6\xb3\xa2");
    g.setFont(theme::fontForText(fltLbl, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(fltLbl, top.removeFromLeft(52.0f), juce::Justification::centredLeft);

    const juce::String hzStr = cutoffHz >= 1000.0f
        ? (juce::String(cutoffHz / 1000.0f, 1) + " kHz")
        : (juce::String(static_cast<int>(std::round(cutoffHz))) + " Hz");
    g.setFont(theme::numericFont());
    g.setColour(theme::kTextPrimary);
    g.drawText(hzStr, top, juce::Justification::centredRight);

    auto graph = b.reduced(0.0f, 2.0f);
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(graph, 8.0f);

    const auto inner = graph.reduced(6.0f, 6.0f);
    const float zeroDbY = inner.getY() + inner.getHeight() * 0.25f;

    // Reference 0 dB hairline
    g.setColour(theme::kHairlineSubtle);
    g.drawHorizontalLine(static_cast<int>(zeroDbY), inner.getX(), inner.getRight());

    // Actual 2-pole lowpass magnitude response |H(f)| matching VoicePlayer::TptFilter
    juce::Path curve;
    juce::Path fill;
    constexpr int steps = 48;
    for (int i = 0; i <= steps; ++i)
    {
        const float n = static_cast<float>(i) / static_cast<float>(steps);
        const float f = normToFreq(n);
        const float ratio = f / cutoffHz;
        const float r2 = ratio * ratio;
        const float denom = std::sqrt((1.0f - r2) * (1.0f - r2) + (ratio / q) * (ratio / q));
        const float mag = 1.0f / std::max(0.001f, denom);
        const float db = std::clamp(20.0f * std::log10(mag), -24.0f, 6.0f);
        const float y = zeroDbY - (db / 24.0f) * (inner.getHeight() * 0.72f);
        const float x = inner.getX() + n * inner.getWidth();
        const float clampedY = std::clamp(y, inner.getY(), inner.getBottom());

        if (i == 0)
        {
            curve.startNewSubPath(x, clampedY);
            fill.startNewSubPath(x, inner.getBottom());
            fill.lineTo(x, clampedY);
        }
        else
        {
            curve.lineTo(x, clampedY);
            fill.lineTo(x, clampedY);
        }
    }
    fill.lineTo(inner.getRight(), inner.getBottom());
    fill.closeSubPath();

    juce::ColourGradient grad(accent.withAlpha(0.24f), inner.getX(), inner.getY(),
                              accent.withAlpha(0.02f), inner.getX(), inner.getBottom(), false);
    g.setGradientFill(grad);
    g.fillPath(fill);

    g.setColour(accent);
    g.strokePath(curve, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Draggable cutoff control point
    const float cx = inner.getX() + freqToNorm(cutoffHz) * inner.getWidth();
    g.setColour(accent.withAlpha(0.35f));
    g.drawLine(cx, inner.getY(), cx, inner.getBottom(), 1.0f);
    g.setColour(theme::kTextPrimary);
    g.fillEllipse(cx - 4.0f, zeroDbY - 4.0f, 8.0f, 8.0f);
}

void FilterCurveControl::updateFromX(float x)
{
    const float x0 = 6.0f;
    const float w = std::max(1.0f, static_cast<float>(getWidth()) - 12.0f);
    cutoffHz = normToFreq((x - x0) / w);
    repaint();
    if (onChange) onChange(cutoffHz);
}

void FilterCurveControl::mouseDown(const juce::MouseEvent& e) { updateFromX(e.position.x); }
void FilterCurveControl::mouseDrag(const juce::MouseEvent& e) { updateFromX(e.position.x); }
void FilterCurveControl::mouseDoubleClick(const juce::MouseEvent&)
{
    cutoffHz = 18000.0f;
    repaint();
    if (onChange) onChange(cutoffHz);
}

// ============================================================================
// 4. WaveformRegionControl (Real Source Waveform + Interactive Slice Start)
// ============================================================================
WaveformRegionControl::WaveformRegionControl(const std::array<float, 96>& waveformIn,
                                             int numSlicesIn,
                                             float initialSliceStart,
                                             juce::Colour accentCol,
                                             std::function<void(float)> onChangeCb)
    : waveform(waveformIn), numSlices(std::max(1, numSlicesIn)), sliceStart(std::clamp(initialSliceStart, 0.0f, 1.0f)),
      accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip("Source Region (drag horizontally to set Slice Start, double-click to reset)");
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
}

void WaveformRegionControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(b, 8.0f);

    const auto inner = b.reduced(6.0f, 6.0f);
    const float cy = inner.getCentreY();
    const float mh = inner.getHeight() * 0.44f;

    // Slice boundary ticks
    const int nSl = std::min(16, numSlices);
    g.setColour(theme::kHairlineSubtle);
    for (int s = 1; s < nSl; ++s)
    {
        const float sx = inner.getX() + (static_cast<float>(s) / static_cast<float>(nSl)) * inner.getWidth();
        g.drawLine(sx, inner.getY(), sx, inner.getBottom(), 1.0f);
    }

    const bool isRandomStart = (sliceStart <= 0.01f);

    // Highlight selected slice region only when user explicitly pinned a start position
    const float sliceW = inner.getWidth() / static_cast<float>(std::max(1, numSlices));
    const float selX = inner.getX() + sliceStart * inner.getWidth();
    const float regW = std::min(sliceW, inner.getRight() - selX);
    if (!isRandomStart)
    {
        g.setColour(accent.withAlpha(0.18f));
        g.fillRoundedRectangle(selX, inner.getY(), std::max(4.0f, regW), inner.getHeight(), 4.0f);
    }

    // Real waveform bars
    const int drawBins = 64;
    for (int i = 0; i < drawBins; ++i)
    {
        const float norm = static_cast<float>(i) / static_cast<float>(drawBins - 1);
        const float amp = waveform[static_cast<size_t>((i * static_cast<int>(waveform.size())) / drawBins)];
        const float x = inner.getX() + norm * inner.getWidth();
        const bool inRegion = isRandomStart || (x >= selX && x <= selX + std::max(4.0f, regW));
        g.setColour(inRegion ? (isRandomStart ? accent.withAlpha(0.82f) : accent.brighter(0.32f)) : accent.withAlpha(0.45f));
        const float h = std::max(1.2f, amp * mh);
        g.drawLine(x, cy - h, x, cy + h, (!isRandomStart && inRegion) ? 1.6f : 1.3f);
    }

    // Draggable start handle (only show pinned cursor when user dragged > 0%)
    if (!isRandomStart)
    {
        g.setColour(theme::kTextPrimary);
        g.drawLine(selX, inner.getY(), selX, inner.getBottom(), 1.6f);
        g.fillEllipse(selX - 3.0f, inner.getY() - 1.5f, 6.0f, 6.0f);
    }

    // Clear readout: "Random Start" by default, "Start N%" when pinned (double-click resets to Random)
    const juce::String modeStr = isRandomStart
        ? i18n::tr("Random Start", "\xe9\x9a\x8f\xe6\x9c\xba\xe8\xb5\xb7\xe7\x82\xb9")
        : ("Start " + juce::String(static_cast<int>(std::round(sliceStart * 100.0f))) + "%");
    g.setFont(theme::fontForText(modeStr, theme::monoFont(11.0f)));
    g.setColour(isRandomStart ? accent : theme::kTextSecondary);
    g.drawText(modeStr, inner.withTrimmedTop(inner.getHeight() - 15.0f), juce::Justification::centredRight);
}

void WaveformRegionControl::updateFromX(float x)
{
    const float x0 = 6.0f;
    const float w = std::max(1.0f, static_cast<float>(getWidth()) - 12.0f);
    sliceStart = std::clamp((x - x0) / w, 0.0f, 0.99f);
    repaint();
    if (onChange) onChange(sliceStart);
}

void WaveformRegionControl::mouseDown(const juce::MouseEvent& e) { updateFromX(e.position.x); }
void WaveformRegionControl::mouseDrag(const juce::MouseEvent& e) { updateFromX(e.position.x); }
void WaveformRegionControl::mouseDoubleClick(const juce::MouseEvent&)
{
    sliceStart = 0.0f;
    repaint();
    if (onChange) onChange(sliceStart);
}

// ============================================================================
// 5. GatePatternControl (1-100% Rhythmic Duration Visualization)
// ============================================================================
GatePatternControl::GatePatternControl(float initialGate01, juce::Colour accentCol, std::function<void(float)> onChangeCb)
    : gate(std::clamp(initialGate01, 0.01f, 1.0f)), accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip("Gate Length (drag horizontally to shape active slice duration, double-click for 85%)");
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
}

void GatePatternControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto top = b.removeFromTop(15.0f);
    const auto gateLbl = i18n::tr("Gate", "\xe9\x97\xa8\xe9\x99\x90");
    g.setFont(theme::fontForText(gateLbl, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(gateLbl, top.removeFromLeft(44.0f), juce::Justification::centredLeft);

    g.setFont(theme::numericFont());
    g.setColour(theme::kTextPrimary);
    g.drawText(juce::String(static_cast<int>(std::round(gate * 100.0f))) + "%", top, juce::Justification::centredRight);

    auto track = b.reduced(0.0f, 2.0f);
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(track, 7.0f);

    const auto inner = track.reduced(5.0f, 5.0f);
    const int pulses = 4;
    const float slotW = inner.getWidth() / static_cast<float>(pulses);
    for (int i = 0; i < pulses; ++i)
    {
        auto slot = juce::Rectangle<float>(inner.getX() + static_cast<float>(i) * slotW, inner.getY(), slotW - 3.0f, inner.getHeight());
        g.setColour(theme::kHairlineSubtle);
        g.fillRoundedRectangle(slot, 3.0f);
        auto active = slot.withWidth(std::max(3.0f, slot.getWidth() * gate));
        g.setColour(accent.withAlpha(0.75f));
        g.fillRoundedRectangle(active, 3.0f);
    }
}

void GatePatternControl::mouseDown(const juce::MouseEvent& e) { dragStartVal = gate; dragStartX = e.position.x; }
void GatePatternControl::mouseDrag(const juce::MouseEvent& e)
{
    const float sens = e.mods.isShiftDown() ? 0.002f : 0.008f;
    gate = std::clamp(dragStartVal + (e.position.x - dragStartX) * sens, 0.01f, 1.0f);
    repaint();
    if (onChange) onChange(gate);
}
void GatePatternControl::mouseDoubleClick(const juce::MouseEvent&)
{
    gate = 0.85f;
    repaint();
    if (onChange) onChange(gate);
}

// ============================================================================
// 6. SwingTimingControl (Exact Odd-Step Swing Displacement)
// ============================================================================
SwingTimingControl::SwingTimingControl(float initialSwing01, bool straightEligible, juce::Colour accentCol, std::function<void(float)> onChangeCb)
    : swing(std::clamp(initialSwing01, 0.0f, 1.0f)), eligible(straightEligible), accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip("Swing on straight subdivisions (drag horizontally, double-click for 0%)");
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
}

void SwingTimingControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto top = b.removeFromTop(15.0f);
    const auto swLbl = i18n::tr("Swing", "\xe6\x91\x87\xe6\x91\x86");
    g.setFont(theme::fontForText(swLbl, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(swLbl, top.removeFromLeft(48.0f), juce::Justification::centredLeft);

    g.setFont(theme::numericFont());
    g.setColour(eligible ? theme::kTextPrimary : theme::kTextMuted);
    g.drawText(eligible ? (juce::String(static_cast<int>(std::round(swing * 100.0f))) + "%") : "Straight", top, juce::Justification::centredRight);

    auto track = b.reduced(0.0f, 2.0f);
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(track, 7.0f);

    const auto inner = track.reduced(8.0f, 5.0f);
    const float cy = inner.getCentreY();
    g.setColour(theme::kHairline);
    g.drawLine(inner.getX(), cy, inner.getRight(), cy, 1.2f);

    // 4 alternating steps: even steps (0, 2) stay fixed; odd steps (1, 3) displace by swing * (1/3) step
    const float stepW = inner.getWidth() / 4.0f;
    const float effSwing = eligible ? swing : 0.0f;
    for (int s = 0; s < 4; ++s)
    {
        const bool odd = (s % 2 == 1);
        const float baseX = inner.getX() + (static_cast<float>(s) + 0.3f) * stepW;
        const float dispX = baseX + (odd ? stepW * (effSwing * (1.0f / 3.0f)) : 0.0f);

        if (odd && effSwing > 0.01f)
        {
            g.setColour(theme::kHairline);
            g.drawLine(baseX, cy - 4.0f, baseX, cy + 4.0f, 1.0f);
            g.setColour(accent.withAlpha(0.5f));
            g.drawLine(baseX, cy, dispX, cy, 2.0f);
        }
        g.setColour(odd ? (eligible ? accent : theme::kTextMuted) : theme::kTextSecondary);
        g.fillEllipse(dispX - 3.5f, cy - 3.5f, 7.0f, 7.0f);
    }
}

void SwingTimingControl::mouseDown(const juce::MouseEvent& e) { dragStartVal = swing; dragStartX = e.position.x; }
void SwingTimingControl::mouseDrag(const juce::MouseEvent& e)
{
    if (!eligible) return;
    const float sens = e.mods.isShiftDown() ? 0.002f : 0.008f;
    swing = std::clamp(dragStartVal + (e.position.x - dragStartX) * sens, 0.0f, 1.0f);
    repaint();
    if (onChange) onChange(swing);
}
void SwingTimingControl::mouseDoubleClick(const juce::MouseEvent&)
{
    swing = 0.0f;
    repaint();
    if (onChange) onChange(swing);
}

// ============================================================================
// 8b. DensityPatternControl (Global Musical Density / Rests, 10% - 100%)
// ============================================================================
DensityPatternControl::DensityPatternControl(float initialDensity01, uint64_t seedIn, juce::Colour accentCol, std::function<void(float)> onChangeCb)
    : density(std::clamp(initialDensity01, 0.10f, 1.0f)), seed(seedIn), accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip(i18n::tr("Global Density / Rests: drag left to open breathing rests while keeping downbeats anchored (double-click for 100%)",
                        "\xe5\x85\xa8\xe5\xb1\x80\xe5\xaf\x86\xe5\xba\xa6/\xe7\x95\x99\xe7\x99\xbd\xef\xbc\x9a\xe5\x90\x91\xe5\xb7\xa6\xe6\x8b\x96\xe5\x8a\xa8\xe8\x87\xaa\xe5\x8a\xa8\xe5\x9c\xa8\xe4\xb9\x90\xe5\x8f\xa5\xe4\xb8\xad\xe7\x95\x99\xe5\x87\xba\xe4\xbc\x91\xe6\xad\xa2\xe6\x8b\x8d\xef\xbc\x8c\xe4\xbf\x9d\xe7\x95\x99\xe9\x87\x8d\xe6\x8b\x8d\xe5\xbe\x8b\xe5\x8a\xa8\xef\xbc\x88\xe5\x8f\x8c\xe5\x87\xbb\xe9\x87\x8d\xe7\xbd\xae 100%\xef\xbc\x89"));
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
}

void DensityPatternControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto top = b.removeFromTop(16.0f);
    const auto lbl = i18n::tr("Density", "\xe5\xaf\x86\xe5\xba\xa6");
    theme::drawText(g, lbl, top.removeFromLeft(80.0f), theme::secondaryMetaFont(), theme::kTextSecondary, juce::Justification::centredLeft, false);

    const auto valStr = juce::String(static_cast<int>(std::round(density * 100.0f))) + "%";
    theme::drawText(g, valStr, top, theme::numericFont(), theme::kTextPrimary, juce::Justification::centredRight, false);

    auto barArea = b.reduced(0.0f, 2.0f);
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(barArea, tokens::kRadiusStandard);

    auto inner = barArea.reduced(tokens::kSpaceSMf, 5.0f);
    const float cellW = inner.getWidth() / static_cast<float>(kSequenceLength);
    for (int s = 0; s < kSequenceLength; ++s)
    {
        const bool active = shouldPlayStepForDensity(seed, s, density);
        const bool isDownbeat = (s % 4) == 0;
        const float barW = std::max(3.0f, cellW - 3.0f);
        const float barH = active ? (isDownbeat ? inner.getHeight() : inner.getHeight() * 0.72f) : 3.0f;
        const float x = inner.getX() + static_cast<float>(s) * cellW + (cellW - barW) * 0.5f;
        const float y = inner.getBottom() - barH;

        g.setColour(active ? (isDownbeat ? accent : accent.withAlpha(0.68f)) : theme::kHairline);
        g.fillRoundedRectangle(x, y, barW, barH, 1.5f);
    }
}

void DensityPatternControl::mouseDown(const juce::MouseEvent& e)
{
    dragStartVal = density;
    dragStartX = e.position.x;
}

void DensityPatternControl::mouseDrag(const juce::MouseEvent& e)
{
    const float sens = e.mods.isShiftDown() ? 0.002f : 0.005f;
    density = std::clamp(dragStartVal + (e.position.x - dragStartX) * sens, 0.10f, 1.0f);
    repaint();
    if (onChange) onChange(density);
}

void DensityPatternControl::mouseDoubleClick(const juce::MouseEvent&)
{
    density = 1.0f;
    repaint();
    if (onChange) onChange(density);
}

// ============================================================================
// 7. CrossfadeCurveControl (Strict Choke Cut vs Bounded Linear Micro-XFade)
// ============================================================================
CrossfadeCurveControl::CrossfadeCurveControl(TransitionPolicy policyIn, float initialMs, juce::Colour accentCol, std::function<void(float)> onChangeCb)
    : policy(policyIn), fadeMs(std::clamp(initialMs, 3.0f, 10.0f)), accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip("Transition Curve (drag horizontally to adjust Micro-XFade 3-10 ms, double-click for 6 ms)");
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
}

void CrossfadeCurveControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto top = b.removeFromTop(15.0f);
    const auto xfLbl = policy == TransitionPolicy::Choke
        ? i18n::tr("Strict Cut", "\xe7\xa1\xac\xe5\x88\x87")
        : i18n::tr("Crossfade", "\xe6\xb7\xa1\xe5\x8f\x98");
    g.setFont(theme::fontForText(xfLbl, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(xfLbl, top.removeFromLeft(80.0f), juce::Justification::centredLeft);

    g.setFont(theme::numericFont());
    g.setColour(policy == TransitionPolicy::Choke ? theme::kTextMuted : theme::kTextPrimary);
    g.drawText(policy == TransitionPolicy::Choke ? "0.0 ms" : (juce::String(fadeMs, 1) + " ms"), top, juce::Justification::centredRight);

    auto graph = b.reduced(0.0f, 2.0f);
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(graph, 8.0f);

    const auto inner = graph.reduced(8.0f, 6.0f);
    const float cx = inner.getCentreX();

    if (policy == TransitionPolicy::Choke)
    {
        // Strict 0-sample-overlap cut
        juce::Path outEnv, inEnv;
        outEnv.startNewSubPath(inner.getX(), inner.getY());
        outEnv.lineTo(cx, inner.getY());
        outEnv.lineTo(cx, inner.getBottom());

        inEnv.startNewSubPath(cx, inner.getBottom());
        inEnv.lineTo(cx, inner.getY());
        inEnv.lineTo(inner.getRight(), inner.getY());

        g.setColour(theme::kTextSecondary.withAlpha(0.65f));
        g.strokePath(outEnv, juce::PathStrokeType(1.6f));
        g.setColour(accent);
        g.strokePath(inEnv, juce::PathStrokeType(1.8f));
        return;
    }

    // Actual linear crossfade overlap matching VoicePlayer::Voice
    const float normW = ((fadeMs - 3.0f) / 7.0f) * 0.55f + 0.18f;
    const float halfFade = inner.getWidth() * normW * 0.5f;
    const float xL = cx - halfFade;
    const float xR = cx + halfFade;

    g.setColour(accent.withAlpha(0.10f));
    g.fillRect(xL, inner.getY(), xR - xL, inner.getHeight());

    juce::Path outEnv, inEnv;
    outEnv.startNewSubPath(inner.getX(), inner.getY());
    outEnv.lineTo(xL, inner.getY());
    outEnv.lineTo(xR, inner.getBottom());

    inEnv.startNewSubPath(xL, inner.getBottom());
    inEnv.lineTo(xR, inner.getY());
    inEnv.lineTo(inner.getRight(), inner.getY());

    g.setColour(theme::kTextSecondary.withAlpha(0.7f));
    g.strokePath(outEnv, juce::PathStrokeType(1.6f));
    g.setColour(accent);
    g.strokePath(inEnv, juce::PathStrokeType(1.8f));
}

void CrossfadeCurveControl::mouseDown(const juce::MouseEvent& e) { dragStartMs = fadeMs; dragStartX = e.position.x; }
void CrossfadeCurveControl::mouseDrag(const juce::MouseEvent& e)
{
    if (policy == TransitionPolicy::Choke) return;
    const float sens = e.mods.isShiftDown() ? 0.015f : 0.055f;
    fadeMs = std::clamp(dragStartMs + (e.position.x - dragStartX) * sens, 3.0f, 10.0f);
    repaint();
    if (onChange) onChange(fadeMs);
}
void CrossfadeCurveControl::mouseDoubleClick(const juce::MouseEvent&)
{
    if (policy == TransitionPolicy::Choke) return;
    fadeMs = 6.0f;
    repaint();
    if (onChange) onChange(fadeMs);
}

// ============================================================================
// 8. ChaosFieldControl (Interactive Organic Fragment Scatter Field)
// ============================================================================
ChaosFieldControl::ChaosFieldControl(float initialChaos01, juce::Colour accentCol, std::function<void(float)> onChangeCb)
    : chaos(std::clamp(initialChaos01, 0.0f, 1.0f)), accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip("Chaos: slice jump probability (drag horizontally, double-click for 35%)");
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
}

void ChaosFieldControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto top = b.removeFromTop(15.0f);
    const auto chLbl = i18n::tr("Chaos", "\xe6\xb7\xb7\xe6\xb2\x8c");
    g.setFont(theme::fontForText(chLbl, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(chLbl, top.removeFromLeft(48.0f), juce::Justification::centredLeft);

    g.setFont(theme::numericFont());
    g.setColour(theme::kTextPrimary);
    g.drawText(juce::String(static_cast<int>(std::round(chaos * 100.0f))) + "%", top, juce::Justification::centredRight);

    auto field = b.reduced(0.0f, 2.0f);
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(field, 8.0f);

    const auto inner = field.reduced(10.0f, 8.0f);
    constexpr int cols = 7;
    constexpr int rows = 2;
    for (int r = 0; r < rows; ++r)
    {
        for (int c = 0; c < cols; ++c)
        {
            const int id = r * cols + c;
            const float gx = inner.getX() + (static_cast<float>(c) / static_cast<float>(cols - 1)) * inner.getWidth();
            const float gy = inner.getY() + (static_cast<float>(r) / static_cast<float>(rows - 1)) * inner.getHeight();
            const float dx = std::sin(static_cast<float>(id) * 2.7f + 0.5f) * chaos * 11.0f;
            const float dy = std::cos(static_cast<float>(id) * 3.9f + 1.1f) * chaos * 7.0f;
            const float px = std::clamp(gx + dx, inner.getX(), inner.getRight());
            const float py = std::clamp(gy + dy, inner.getY(), inner.getBottom());
            const float rad = 2.4f + (id % 3 == 0 ? chaos * 1.2f : 0.0f);
            g.setColour(accent.withAlpha(0.45f + chaos * 0.5f));
            g.fillEllipse(px - rad, py - rad, rad * 2.0f, rad * 2.0f);
        }
    }
}

void ChaosFieldControl::mouseDown(const juce::MouseEvent& e) { dragStartVal = chaos; dragStartX = e.position.x; }
void ChaosFieldControl::mouseDrag(const juce::MouseEvent& e)
{
    const float sens = e.mods.isShiftDown() ? 0.002f : 0.007f;
    chaos = std::clamp(dragStartVal + (e.position.x - dragStartX) * sens, 0.0f, 1.0f);
    repaint();
    if (onChange) onChange(chaos);
}
void ChaosFieldControl::mouseDoubleClick(const juce::MouseEvent&)
{
    chaos = 0.35f;
    repaint();
    if (onChange) onChange(chaos);
}

// ============================================================================
// 9. ProbabilityRingControl (12-Segment Circular Trigger Probability Ring)
// ============================================================================
ProbabilityRingControl::ProbabilityRingControl(float initialProb01, juce::Colour accentCol, std::function<void(float)> onChangeCb)
    : prob(std::clamp(initialProb01, 0.0f, 1.0f)), accent(accentCol), onChange(std::move(onChangeCb))
{
    setTooltip("Trigger Probability (drag vertically, double-click for 100%)");
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
}

void ProbabilityRingControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const auto prLbl = i18n::tr("Prob", "\xe6\xa6\x82\xe7\x8e\x87");
    g.setFont(theme::fontForText(prLbl, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(prLbl, b.removeFromTop(14.0f), juce::Justification::centred);

    const auto valArea = b.removeFromBottom(15.0f);
    const auto c = b.getCentre();
    const float r = std::max(12.0f, std::min(b.getWidth(), b.getHeight()) * 0.44f);
    constexpr int segs = 12;
    const int litSegs = static_cast<int>(std::round(prob * static_cast<float>(segs)));
    const float stepA = juce::MathConstants<float>::twoPi / static_cast<float>(segs);

    for (int i = 0; i < segs; ++i)
    {
        const float a0 = -juce::MathConstants<float>::halfPi + static_cast<float>(i) * stepA + 0.08f;
        const float a1 = a0 + stepA - 0.16f;
        juce::Path seg;
        seg.addCentredArc(c.x, c.y, r, r, 0.0f, a0, a1, true);
        g.setColour(i < litSegs ? accent : theme::kHairline);
        g.strokePath(seg, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setFont(theme::numericFont());
    g.setColour(theme::kTextPrimary);
    g.drawText(juce::String(static_cast<int>(std::round(prob * 100.0f))) + "%", valArea, juce::Justification::centred);
}

void ProbabilityRingControl::mouseDown(const juce::MouseEvent& e) { dragStartVal = prob; dragStartY = e.position.y; }
void ProbabilityRingControl::mouseDrag(const juce::MouseEvent& e)
{
    const float sens = e.mods.isShiftDown() ? 0.002f : 0.008f;
    prob = std::clamp(dragStartVal + (dragStartY - e.position.y) * sens, 0.0f, 1.0f);
    repaint();
    if (onChange) onChange(prob);
}
void ProbabilityRingControl::mouseDoubleClick(const juce::MouseEvent&)
{
    prob = 1.0f;
    repaint();
    if (onChange) onChange(prob);
}

// ============================================================================
// 10. MusicalDivisionSelector (Visual Density Grid + Base vs Effective LFO Rate)
// ============================================================================
MusicalDivisionSelector::MusicalDivisionSelector(StarlightAudioProcessor& proc, DivisionId baseDiv, std::function<void(DivisionId)> onSelectCb)
    : processor(proc), selected(baseDiv), onSelect(std::move(onSelectCb))
{
    const int d = static_cast<int>(baseDiv);
    if (d <= static_cast<int>(DivisionId::SixtyFourth)) activeTab = 0;
    else if (d <= static_cast<int>(DivisionId::SixtyFourthT)) activeTab = 1;
    else activeTab = 2;
    setTooltip("Musical Relay Rate (accent fill = base rate, rim dot = live LFO-modulated rate)");
}

std::vector<DivisionId> MusicalDivisionSelector::currentTabDivisions() const
{
    if (activeTab == 0)
        return { DivisionId::Bars2, DivisionId::Bar1, DivisionId::Half, DivisionId::Quarter,
                 DivisionId::Eighth, DivisionId::Sixteenth, DivisionId::ThirtySecond, DivisionId::SixtyFourth };
    if (activeTab == 1)
        return { DivisionId::WholeT, DivisionId::HalfT, DivisionId::QuarterT, DivisionId::EighthT,
                 DivisionId::SixteenthT, DivisionId::ThirtySecondT, DivisionId::SixtyFourthT };
    return { DivisionId::WholeD, DivisionId::HalfD, DivisionId::QuarterD, DivisionId::EighthD,
             DivisionId::SixteenthD, DivisionId::ThirtySecondD, DivisionId::SixtyFourthD };
}

void MusicalDivisionSelector::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto tabs = b.removeFromTop(22.0f);
    const juce::String kTabs[3] = {
        i18n::tr("Straight", "\xe7\x9b\xb4\xe6\x8b\x8d"),
        i18n::tr("Triplet", "\xe4\xb8\x89\xe8\xbf\x9e\xe9\x9f\xb3"),
        i18n::tr("Dotted", "\xe9\x99\x84\xe7\x82\xb9")
    };
    const float tw = tabs.getWidth() / 3.0f;
    for (int t = 0; t < 3; ++t)
    {
        auto tr = juce::Rectangle<float>(tabs.getX() + static_cast<float>(t) * tw, tabs.getY(), tw, tabs.getHeight()).reduced(1.5f);
        if (t == activeTab)
        {
            g.setColour(theme::kSurfaceElevated);
            g.fillRoundedRectangle(tr, 6.0f);
        }
        g.setFont(theme::fontForText(kTabs[t], theme::secondaryMetaFont()));
        g.setColour(t == activeTab ? theme::kAccent : theme::kTextSecondary);
        g.drawText(kTabs[t], tr, juce::Justification::centred);
    }

    b.removeFromTop(4.0f);
    const auto divs = currentTabDivisions();
    const auto effDiv = static_cast<DivisionId>(processor.getTelemetry().effectiveDivision.load(std::memory_order_relaxed));
    const int cols = 4;
    const float cw = b.getWidth() / static_cast<float>(cols);
    const float ch = b.getHeight() * 0.5f;

    for (size_t i = 0; i < divs.size(); ++i)
    {
        const int r = static_cast<int>(i) / cols;
        const int c = static_cast<int>(i) % cols;
        auto cell = juce::Rectangle<float>(b.getX() + static_cast<float>(c) * cw,
                                           b.getY() + static_cast<float>(r) * ch, cw, ch).reduced(1.5f);
        const bool isBase = (divs[i] == selected);
        const bool isEffMod = (divs[i] == effDiv && effDiv != selected);

        g.setColour(isBase ? theme::kAccent.withAlpha(0.22f) : theme::kCanvasBg);
        g.fillRoundedRectangle(cell, 6.0f);
        if (isEffMod)
        {
            g.setColour(theme::kLfo2Color);
            g.drawRoundedRectangle(cell.reduced(0.5f), 6.0f, 1.2f);
        }

        // Graphical rhythmic density marks along bottom of cell
        const int densityDots = std::clamp(static_cast<int>(i) + 1, 1, 6);
        const float dotSpan = cell.getWidth() * 0.55f;
        const float dx0 = cell.getCentreX() - dotSpan * 0.5f;
        g.setColour((isBase ? theme::kAccent : theme::kTextMuted).withAlpha(0.55f));
        for (int k = 0; k < densityDots; ++k)
        {
            const float x = densityDots == 1 ? cell.getCentreX()
                                             : (dx0 + (static_cast<float>(k) / static_cast<float>(densityDots - 1)) * dotSpan);
            g.fillEllipse(x - 1.0f, cell.getBottom() - 4.5f, 2.0f, 2.0f);
        }

        g.setFont(theme::numericFont());
        g.setColour(isBase ? theme::kAccent : theme::kTextPrimary);
        g.drawText(divisionLabel(divs[i]).data(), cell.withTrimmedBottom(5.0f), juce::Justification::centred);
    }
}

void MusicalDivisionSelector::mouseDown(const juce::MouseEvent& e)
{
    if (e.position.y < 24.0f)
    {
        activeTab = std::clamp(static_cast<int>((e.position.x / static_cast<float>(getWidth())) * 3.0f), 0, 2);
        repaint();
        return;
    }
    const auto divs = currentTabDivisions();
    const float gridY = e.position.y - 26.0f;
    const float gridH = static_cast<float>(getHeight()) - 26.0f;
    const int r = gridY < (gridH * 0.5f) ? 0 : 1;
    const int c = std::clamp(static_cast<int>((e.position.x / static_cast<float>(getWidth())) * 4.0f), 0, 3);
    const size_t idx = static_cast<size_t>(r * 4 + c);
    if (idx < divs.size())
    {
        selected = divs[idx];
        repaint();
        if (onSelect) onSelect(selected);
    }
}

// ============================================================================
// 11. LFOWaveformControl (Direct Manipulation: Vertical = Depth, Horizontal = Phase)
// ============================================================================
LFOWaveformControl::LFOWaveformControl(StarlightAudioProcessor& proc, int lfoIdIn, LfoWaveform wfIn, float depthIn, float phaseIn,
                                       juce::Colour accentCol, std::function<void(float, float)> onDepthPhaseCb)
    : processor(proc), lfoId(lfoIdIn), wf(wfIn), depth(depthIn), phaseOffset(phaseIn),
      accent(accentCol), onDepthPhase(std::move(onDepthPhaseCb))
{
    setTooltip("Drag vertically for Depth, horizontally for Phase (double-click resets Phase)");
    setMouseCursor(juce::MouseCursor::DraggingHandCursor);
}

void LFOWaveformControl::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(b, 9.0f);

    const auto inner = b.reduced(10.0f, 10.0f);
    const float cy = inner.getCentreY();
    g.setColour(theme::kHairlineSubtle);
    g.drawHorizontalLine(static_cast<int>(cy), inner.getX(), inner.getRight());

    // Actual waveform scaled by Depth and shifted by Phase
    juce::Path path;
    constexpr int steps = 56;
    for (int i = 0; i <= steps; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const float v = LfoEngine::evaluateWaveform(wf, static_cast<double>(t + phaseOffset), static_cast<uint64_t>(t * 4.0f), 104729ULL, lfoId);
        const float x = inner.getX() + t * inner.getWidth();
        const float y = cy - v * depth * (inner.getHeight() * 0.44f);
        if (i == 0) path.startNewSubPath(x, y);
        else path.lineTo(x, y);
    }
    g.setColour(accent);
    g.strokePath(path, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Live phase cursor & output bead
    const auto& tel = processor.getTelemetry();
    const float ph = tel.lfoPhase[static_cast<size_t>(lfoId)].load(std::memory_order_relaxed);
    const float val = tel.lfoValue[static_cast<size_t>(lfoId)].load(std::memory_order_relaxed);
    const float px = inner.getX() + ph * inner.getWidth();
    const float py = cy - val * (inner.getHeight() * 0.44f);
    g.setColour(accent.withAlpha(0.30f));
    g.drawLine(px, inner.getY(), px, inner.getBottom(), 1.2f);
    g.setColour(theme::kTextPrimary);
    g.fillEllipse(px - 3.5f, py - 3.5f, 7.0f, 7.0f);

    // Compact numeric overlays for Depth & Phase
    g.setFont(theme::monoFont(11.0f));
    g.setColour(theme::kTextSecondary);
    g.drawText("Depth " + juce::String(static_cast<int>(std::round(depth * 100.0f))) + "%",
               inner.withHeight(14.0f), juce::Justification::centredLeft);
    g.drawText("Phase " + juce::String(static_cast<int>(std::round(phaseOffset * 360.0f))) + juce::String::fromUTF8("\xc2\xb0"),
               inner.withHeight(14.0f), juce::Justification::centredRight);
}

void LFOWaveformControl::mouseDown(const juce::MouseEvent& e)
{
    dragStartDepth = depth;
    dragStartPhase = phaseOffset;
    dragStartPos = e.position;
}

void LFOWaveformControl::mouseDrag(const juce::MouseEvent& e)
{
    const float sens = e.mods.isShiftDown() ? 0.002f : 0.007f;
    depth = std::clamp(dragStartDepth + (dragStartPos.y - e.position.y) * sens, 0.0f, 1.0f);
    phaseOffset = std::fmod(dragStartPhase + (e.position.x - dragStartPos.x) * sens + 10.0f, 1.0f);
    repaint();
    if (onDepthPhase) onDepthPhase(depth, phaseOffset);
}

void LFOWaveformControl::mouseDoubleClick(const juce::MouseEvent&)
{
    phaseOffset = 0.0f;
    repaint();
    if (onDepthPhase) onDepthPhase(depth, phaseOffset);
}

// ============================================================================
// 12. SourceCountSelector (8 Uniform Organic Sound-Object Symbols, Single Accent Color)
// ============================================================================
SourceCountSelector::SourceCountSelector(int initialCount, std::function<void(int)> onChangeCb)
    : count(std::clamp(initialCount, 1, 8)), onChange(std::move(onChangeCb))
{
    setTooltip(i18n::tr("Select number of sources to load (1-8)", "\xe9\x80\x89\xe6\x8b\xa9\xe8\xa6\x81\xe5\x8a\xa0\xe8\xbd\xbd\xe7\x9a\x84\xe5\xa3\xb0\xe6\xba\x90\xe6\x95\xb0\xe9\x87\x8f (1-8)"));
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void SourceCountSelector::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto top = b.removeFromTop(16.0f);
    const auto srcLbl = i18n::tr("Source Count", "\xe5\xa3\xb0\xe6\xba\x90\xe6\x95\xb0\xe9\x87\x8f");
    g.setFont(theme::fontForText(srcLbl, theme::secondaryMetaFont()));
    g.setColour(theme::kTextSecondary);
    g.drawText(srcLbl, top.removeFromLeft(110.0f), juce::Justification::centredLeft);

    g.setFont(theme::numericFont());
    g.setColour(theme::kAccent);
    g.drawText(juce::String(count) + " / 8", top, juce::Justification::centredRight);

    auto row = b.reduced(0.0f, 2.0f);
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(row, 8.0f);

    const float cellW = (row.getWidth() - 12.0f) / 8.0f;
    const float cy = row.getCentreY();
    for (int i = 0; i < 8; ++i)
    {
        const float cx = row.getX() + 6.0f + (static_cast<float>(i) + 0.5f) * cellW;
        const bool active = (i < count);
        const float r = active ? 7.2f : 5.8f;

        // Subtle organic sound-object contour (single uniform accent color, never 8 lane identity colors!)
        juce::Path orb;
        constexpr int pts = 16;
        for (int k = 0; k < pts; ++k)
        {
            const float a = static_cast<float>(k) * (juce::MathConstants<float>::twoPi / static_cast<float>(pts));
            const float wobble = 1.0f + 0.08f * std::sin(a * 3.0f + static_cast<float>(i) * 0.7f);
            const float px = cx + std::cos(a) * r * wobble;
            const float py = cy + std::sin(a) * r * wobble;
            if (k == 0) orb.startNewSubPath(px, py);
            else orb.lineTo(px, py);
        }
        orb.closeSubPath();

        if (active)
        {
            g.setColour(theme::kAccent.withAlpha(0.22f));
            g.fillEllipse(cx - r - 2.0f, cy - r - 2.0f, (r + 2.0f) * 2.0f, (r + 2.0f) * 2.0f);
            g.setColour(theme::kAccent);
            g.fillPath(orb);
        }
        else
        {
            g.setColour(theme::kTextMuted.withAlpha(0.50f));
            g.strokePath(orb, juce::PathStrokeType(1.15f));
        }
    }
}

void SourceCountSelector::mouseDown(const juce::MouseEvent& e)
{
    const float norm = (e.position.x - 6.0f) / std::max(1.0f, static_cast<float>(getWidth()) - 12.0f);
    count = std::clamp(static_cast<int>(norm * 8.0f) + 1, 1, 8);
    repaint();
    if (onChange) onChange(count);
}

// ============================================================================
// 13. SampleTypeSelector (Compact Segmented Control: Loop / Phrase / One Shot / Any)
// ============================================================================
SampleTypeSelector::SampleTypeSelector(QuickLoadTypeFilter initialFilter, std::function<void(QuickLoadTypeFilter)> onChangeCb)
    : filter(initialFilter), onChange(std::move(onChangeCb))
{
    setTooltip(i18n::tr("Sample Type (refines selected Sound Category)", "\xe9\x87\x87\xe6\xa0\xb7\xe5\xbd\xa2\xe5\xbc\x8f\xef\xbc\x88\xe8\xbf\x9b\xe4\xb8\x80\xe6\xad\xa5\xe7\xad\x9b\xe9\x80\x89\xe5\xa3\xb0\xe9\x9f\xb3\xe5\x88\x86\xe7\xb1\xbb\xef\xbc\x89"));
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void SampleTypeSelector::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(b, tokens::kRadiusStandard);

    const juce::String kLabels[4] = {
        "Loop",
        "Phrase",
        "One-shot",
        i18n::tr("Any", "\xe5\x85\xa8\xe9\x83\xa8")
    };
    const float cw = b.getWidth() / 4.0f;

    for (int i = 0; i < 4; ++i)
    {
        auto cell = juce::Rectangle<float>(b.getX() + static_cast<float>(i) * cw, b.getY(), cw, b.getHeight()).reduced(2.0f);
        const bool sel = (static_cast<int>(filter) == i);
        const bool unavailable = hasCounts && (i < 3) && (typeCounts[static_cast<size_t>(i)] == 0) && !sel;

        if (sel)
        {
            g.setColour(theme::kAccent.withAlpha(0.22f));
            g.fillRoundedRectangle(cell, tokens::kRadiusCompact);
        }
        const auto col = sel ? theme::kTextPrimary
                             : (unavailable ? theme::kTextMuted.withAlpha(0.38f) : theme::kTextSecondary);
        theme::drawText(g, kLabels[i], cell, theme::paramLabelFont(), col, juce::Justification::centred, true, sel);
    }
}

void SampleTypeSelector::mouseDown(const juce::MouseEvent& e)
{
    const int idx = std::clamp(static_cast<int>((e.position.x / static_cast<float>(getWidth())) * 4.0f), 0, 3);
    if (hasCounts && idx < 3 && typeCounts[static_cast<size_t>(idx)] == 0 && static_cast<int>(filter) != idx)
        return;
    filter = static_cast<QuickLoadTypeFilter>(idx);
    repaint();
    if (onChange) onChange(filter);
}

// ============================================================================
// 14. CategoryGlyphSelector (5 Horizontal Category Options with Accent Colors & Live Counts)
// ============================================================================
juce::Colour CategoryGlyphSelector::categoryAccent(int categoryIdx) noexcept
{
    switch (categoryIdx)
    {
        case 1:  return juce::Colour(0xFF91BBA0); // Melodic: Sage Green
        case 2:  return juce::Colour(0xFFD7A47C); // Drums: Warm Amber
        case 3:  return juce::Colour(0xFFA69CD2); // Texture: Soft Violet
        case 4:  return juce::Colour(0xFF83ADC7); // FX: Glacier Blue
        case 0:
        default: return theme::kAccent;           // All: Primary Accent #DCE8D7
    }
}

void CategoryGlyphSelector::drawCategoryGlyph(juce::Graphics& g, int categoryIdx, juce::Rectangle<float> sym, juce::Colour fg)
{
    g.setColour(fg);
    juce::Path p;
    if (categoryIdx == 0)
    {
        g.fillEllipse(sym.getCentreX() - 6.5f, sym.getCentreY() - 1.2f, 4.0f, 4.0f);
        g.fillEllipse(sym.getCentreX() - 1.8f, sym.getCentreY() - 5.0f, 4.0f, 4.0f);
        g.fillEllipse(sym.getCentreX() + 2.6f, sym.getCentreY() - 0.6f, 4.0f, 4.0f);
    }
    else if (categoryIdx == 1)
    {
        for (int k = 0; k <= 16; ++k)
        {
            const float t = static_cast<float>(k) / 16.0f;
            const float x = sym.getX() + t * sym.getWidth();
            const float y = sym.getCentreY() - std::sin(t * juce::MathConstants<float>::twoPi) * (sym.getHeight() * 0.38f);
            if (k == 0) p.startNewSubPath(x, y);
            else p.lineTo(x, y);
        }
        g.strokePath(p, juce::PathStrokeType(1.5f));
    }
    else if (categoryIdx == 2)
    {
        const float xs[4] = { 0.14f, 0.38f, 0.62f, 0.86f };
        const float hs[4] = { 0.88f, 0.44f, 0.78f, 0.34f };
        for (int k = 0; k < 4; ++k)
        {
            const float x = sym.getX() + xs[k] * sym.getWidth();
            const float h = hs[k] * sym.getHeight() * 0.44f;
            g.drawLine(x, sym.getCentreY() - h, x, sym.getCentreY() + h, 1.55f);
        }
    }
    else if (categoryIdx == 3)
    {
        for (int k = 0; k < 7; ++k)
        {
            const float x = sym.getX() + (static_cast<float>(k) / 6.0f) * sym.getWidth();
            const float y = sym.getCentreY() + std::sin(static_cast<float>(k) * 1.9f) * (sym.getHeight() * 0.30f);
            g.fillEllipse(x - 1.5f, y - 1.5f, 3.0f, 3.0f);
        }
    }
    else
    {
        p.startNewSubPath(sym.getX() + 1.0f, sym.getBottom() - 2.0f);
        p.quadraticTo(sym.getCentreX() + 2.0f, sym.getBottom() - 3.0f, sym.getRight() - 3.0f, sym.getY() + 2.5f);
        g.strokePath(p, juce::PathStrokeType(1.5f));
        g.fillEllipse(sym.getRight() - 4.8f, sym.getY() + 0.8f, 3.6f, 3.6f);
    }
}

CategoryGlyphSelector::CategoryGlyphSelector(QuickLoadPool initialPool, std::function<void(QuickLoadPool)> onChangeCb)
    : pool(initialPool), onChange(std::move(onChangeCb))
{
    setTooltip(i18n::tr("Sound Category (counts reflect active Sample Type)", "\xe5\xa3\xb0\xe9\x9f\xb3\xe5\x88\x86\xe7\xb1\xbb\xef\xbc\x88\xe6\x95\xb0\xe9\x87\x8f\xe5\xaf\xb9\xe5\xba\x94\xe5\xbd\x93\xe5\x89\x8d\xe9\x87\x87\xe6\xa0\xb7\xe5\xbd\xa2\xe5\xbc\x8f\xef\xbc\x89"));
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void CategoryGlyphSelector::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(b, tokens::kRadiusStandard);

    const juce::String kLabels[5] = {
        i18n::tr("All", "\xe5\x85\xa8\xe9\x83\xa8"),
        i18n::tr("Melodic", "\xe6\x97\x8b\xe5\xbe\x8b"),
        i18n::tr("Drums", "\xe9\xbc\x93\xe7\xbb\x84"),
        i18n::tr("Texture", "\xe7\xba\xb9\xe7\x90\x86"),
        "FX"
    };
    const float cw = b.getWidth() / 5.0f;

    for (int i = 0; i < 5; ++i)
    {
        auto cell = juce::Rectangle<float>(b.getX() + static_cast<float>(i) * cw, b.getY(), cw, b.getHeight()).reduced(2.0f);
        const bool sel = (static_cast<int>(pool) == i);
        const auto acc = categoryAccent(i);
        const int cnt = hasCounts ? categoryCounts[static_cast<size_t>(i)] : -1;
        const bool empty = hasCounts && (cnt == 0) && (i > 0) && !sel;

        if (sel)
        {
            g.setColour(acc.withAlpha(0.18f));
            g.fillRoundedRectangle(cell, tokens::kRadiusCompact);
            g.setColour(acc.withAlpha(0.55f));
            g.drawRoundedRectangle(cell.reduced(0.5f), tokens::kRadiusCompact, 1.0f);
        }

        const auto iconCol = sel ? acc : (empty ? theme::kTextMuted.withAlpha(0.35f) : theme::kTextSecondary);
        auto iconArea = cell.removeFromTop(24.0f);
        auto sym = juce::Rectangle<float>(iconArea.getCentreX() - 10.0f, iconArea.getCentreY() - 8.0f, 20.0f, 16.0f);
        drawCategoryGlyph(g, i, sym, iconCol);

        auto lblArea = cell.removeFromTop(18.0f);
        theme::drawText(g, kLabels[i], lblArea, theme::categoryFont(),
                        sel ? theme::kTextPrimary : (empty ? theme::kTextMuted.withAlpha(0.40f) : theme::kTextSecondary),
                        juce::Justification::centred, true, true);

        if (hasCounts)
        {
            theme::drawText(g, juce::String(cnt), cell, theme::monoFont(11.0f),
                            sel ? acc : (empty ? theme::kTextMuted.withAlpha(0.35f) : theme::kTextMuted),
                            juce::Justification::centred, false);
        }
    }
}

void CategoryGlyphSelector::mouseDown(const juce::MouseEvent& e)
{
    const int idx = std::clamp(static_cast<int>((e.position.x / static_cast<float>(getWidth())) * 5.0f), 0, 4);
    pool = static_cast<QuickLoadPool>(idx);
    repaint();
    if (onChange) onChange(pool);
}

juce::String formatMatchingSummaryText(const FilterCountsSnapshot& counts, const QuickLoadSettings& settings)
{
    if (counts.totalMatching == 0)
        return i18n::tr("No matching samples", "\xe5\xbd\x93\xe5\x89\x8d\xe6\xb2\xa1\xe6\x9c\x89\xe7\xac\xa6\xe5\x90\x88\xe6\x9d\xa1\xe4\xbb\xb6\xe7\x9a\x84\xe9\x87\x87\xe6\xa0\xb7");

    juce::String catEn, catZh;
    switch (settings.pool)
    {
        case QuickLoadPool::Melodic: catEn = "melodic "; catZh = juce::String::fromUTF8("\xe6\x97\x8b\xe5\xbe\x8b"); break;
        case QuickLoadPool::Drums:   catEn = "drum ";    catZh = juce::String::fromUTF8("\xe9\xbc\x93\xe7\xbb\x84"); break;
        case QuickLoadPool::Texture: catEn = "texture "; catZh = juce::String::fromUTF8("\xe7\xba\xb9\xe7\x90\x86"); break;
        case QuickLoadPool::FX:      catEn = "FX ";      catZh = "FX "; break;
        case QuickLoadPool::All:
        default:                     catEn = "";         catZh = ""; break;
    }

    juce::String typeEn, typeZh;
    switch (settings.typeFilter)
    {
        case QuickLoadTypeFilter::Loops:    typeEn = "loops";     typeZh = " Loop"; break;
        case QuickLoadTypeFilter::Phrases:  typeEn = "phrases";   typeZh = " Phrase"; break;
        case QuickLoadTypeFilter::OneShots: typeEn = "one-shots"; typeZh = " One-shot"; break;
        case QuickLoadTypeFilter::Any:
        default:                            typeEn = "samples";   typeZh = juce::String::fromUTF8("\xe9\x87\x87\xe6\xa0\xb7"); break;
    }

    return i18n::isChinese()
        ? (juce::String::fromUTF8("\xe5\x8c\xb9\xe9\x85\x8d\xe5\x88\xb0 ") + juce::String(counts.totalMatching) + juce::String::fromUTF8(" \xe4\xb8\xaa") + catZh + typeZh)
        : (juce::String(counts.totalMatching) + " matching " + catEn + typeEn);
}

juce::String formatUnusedSecondaryText(const FilterCountsSnapshot& counts, const QuickLoadSettings& settings)
{
    if (counts.analyzingCount > 0)
        return i18n::isChinese()
            ? (juce::String::fromUTF8("\xe5\x88\x86\xe6\x9e\x90\xe4\xb8\xad ") + juce::String(counts.analyzingCount))
            : ("Analyzing " + juce::String(counts.analyzingCount));

    if (settings.avoidRecent && counts.totalMatching > 0 && counts.availableUnused < counts.totalMatching)
        return i18n::isChinese()
            ? (juce::String(counts.availableUnused) + juce::String::fromUTF8(" \xe4\xb8\xaa\xe8\xbf\x91\xe6\x9c\x9f\xe6\x9c\xaa\xe4\xbd\xbf\xe7\x94\xa8"))
            : (juce::String(counts.availableUnused) + " not recently used");

    return {};
}

juce::String formatLoadConfigTooltip(const QuickLoadSettings& settings)
{
    auto typeWord = [](QuickLoadTypeFilter tf, bool plural) -> juce::String {
        if (i18n::isChinese())
        {
            switch (tf)
            {
                case QuickLoadTypeFilter::Loops:    return "Loop";
                case QuickLoadTypeFilter::Phrases:  return "Phrase";
                case QuickLoadTypeFilter::OneShots: return "One-shot";
                case QuickLoadTypeFilter::Any:
                default:                            return juce::String::fromUTF8("\xe9\x87\x87\xe6\xa0\xb7");
            }
        }
        switch (tf)
        {
            case QuickLoadTypeFilter::Loops:    return plural ? "Loops" : "Loop";
            case QuickLoadTypeFilter::Phrases:  return plural ? "Phrases" : "Phrase";
            case QuickLoadTypeFilter::OneShots: return plural ? "One Shots" : "One Shot";
            case QuickLoadTypeFilter::Any:
            default:                            return plural ? "Samples" : "Sample";
        }
    };

    if (settings.mode == LoadMode::QuickLoad)
    {
        juce::String cat;
        switch (settings.pool)
        {
            case QuickLoadPool::Melodic: cat = i18n::tr("Melodic ", "\xe6\x97\x8b\xe5\xbe\x8b"); break;
            case QuickLoadPool::Drums:   cat = i18n::tr("Drum ", "\xe9\xbc\x93\xe7\xbb\x84"); break;
            case QuickLoadPool::Texture: cat = i18n::tr("Texture ", "\xe8\xb4\xa8\xe6\x84\x9f"); break;
            case QuickLoadPool::FX:      cat = i18n::tr("FX ", "\xe9\x9f\xb3\xe6\x95\x88"); break;
            case QuickLoadPool::All:
            default:                     cat = ""; break;
        }
        return juce::String(settings.sourceCount) + (i18n::isChinese() ? juce::String::fromUTF8(" \xe4\xb8\xaa") : " ")
             + cat + typeWord(settings.typeFilter, settings.sourceCount > 1);
    }

    juce::StringArray parts;
    for (int r = 0; r < 4; ++r)
    {
        const auto& row = settings.customMix.categories[static_cast<size_t>(r)];
        if (row.quantity <= 0)
            continue;
        juce::String cat = (r == 0) ? i18n::tr("Melodic", "\xe6\x97\x8b\xe5\xbe\x8b")
                         : (r == 1) ? i18n::tr("Drum", "\xe9\xbc\x93\xe7\xbb\x84")
                         : (r == 2) ? i18n::tr("Texture", "\xe8\xb4\xa8\xe6\x84\x9f")
                                    : i18n::tr("FX", "\xe9\x9f\xb3\xe6\x95\x88");
        if (i18n::isChinese())
            parts.add(juce::String(row.quantity) + juce::String::fromUTF8(" \xe4\xb8\xaa") + cat + typeWord(row.sampleType, row.quantity > 1));
        else
            parts.add(juce::String(row.quantity) + " " + cat + " " + typeWord(row.sampleType, row.quantity > 1));
    }
    return parts.isEmpty() ? i18n::tr("Custom Mix (empty)", "\xe8\x87\xaa\xe7\x94\xb1\xe7\xbb\x84\xe5\x90\x88\xef\xbc\x88\xe6\x9c\xaa\xe5\x88\x86\xe9\x85\x8d\xef\xbc\x89") : parts.joinIntoString("\n");
}

} // namespace starlight
