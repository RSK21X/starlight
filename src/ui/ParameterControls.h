#pragma once

#include "PluginProcessor.h"
#include "ui/Icons.h"
#include "ui/Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace starlight
{

// 1. GainArcControl: circular arc dB control (-24..+6 dB), vertical drag, Shift fine, double-click 0 dB
class GainArcControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    GainArcControl(float initialDb, juce::Colour accentCol, std::function<void(float)> onChangeCb);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    float valueDb = 0.0f;
    float dragStartDb = 0.0f;
    float dragStartY = 0.0f;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 2. StereoFieldControl: interactive L - C - R horizontal stereo-field position (strictly Pan, no fake width)
class StereoFieldControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    StereoFieldControl(float initialPan, juce::Colour accentCol, std::function<void(float)> onChangeCb);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    void updateFromX(float x);
    float pan = 0.0f;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 3. FilterCurveControl: interactive actual 2-pole TPT Lowpass frequency response graph (80 Hz..20 kHz log)
class FilterCurveControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    FilterCurveControl(float initialCutoffHz, float resonanceQ, juce::Colour accentCol, std::function<void(float)> onChangeCb);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    float freqToNorm(float hz) const noexcept;
    float normToFreq(float norm) const noexcept;
    void updateFromX(float x);

    float cutoffHz = 18000.0f;
    float q = 0.707f;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 4. WaveformRegionControl: interactive real source waveform with slice boundaries & draggable slice start
class WaveformRegionControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    WaveformRegionControl(const std::array<float, 96>& waveformIn,
                          int numSlicesIn,
                          float initialSliceStart,
                          juce::Colour accentCol,
                          std::function<void(float)> onChangeCb);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    void updateFromX(float x);
    std::array<float, 96> waveform;
    int numSlices = 8;
    float sliceStart = 0.0f;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 5. GatePatternControl: interactive rhythmic gate duration bar (1-100% of scheduled interval)
class GatePatternControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    GatePatternControl(float initialGate01, juce::Colour accentCol, std::function<void(float)> onChangeCb);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    float gate = 0.85f;
    float dragStartVal = 0.85f;
    float dragStartX = 0.0f;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 6. SwingTimingControl: interactive musical timing ruler matching actual odd-step swing displacement
class SwingTimingControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    SwingTimingControl(float initialSwing01, bool straightEligible, juce::Colour accentCol, std::function<void(float)> onChangeCb);
    void setEligible(bool e) { eligible = e; repaint(); }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    float swing = 0.0f;
    float dragStartVal = 0.0f;
    float dragStartX = 0.0f;
    bool eligible = true;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 7. CrossfadeCurveControl: interactive dual-envelope transition curve matching Choke vs Micro-XFade (3-10 ms)
class CrossfadeCurveControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    CrossfadeCurveControl(TransitionPolicy policyIn, float initialMs, juce::Colour accentCol, std::function<void(float)> onChangeCb);
    void setPolicy(TransitionPolicy p) { policy = p; repaint(); }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    TransitionPolicy policy = TransitionPolicy::MicroXFade;
    float fadeMs = 6.0f;
    float dragStartMs = 6.0f;
    float dragStartX = 0.0f;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 8. ChaosFieldControl: interactive organic fragment scatter field reflecting Chaos (0-100%)
class ChaosFieldControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChaosFieldControl(float initialChaos01, juce::Colour accentCol, std::function<void(float)> onChangeCb);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    float chaos = 0.35f;
    float dragStartVal = 0.35f;
    float dragStartX = 0.0f;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 8b. DensityPatternControl: interactive 16-step musical density / rest control (10% - 100%)
class DensityPatternControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    DensityPatternControl(float initialDensity01, uint64_t seedIn, juce::Colour accentCol, std::function<void(float)> onChangeCb);
    void setSeed(uint64_t s) { seed = s; repaint(); }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    float density = 1.0f;
    uint64_t seed = 104729ULL;
    float dragStartVal = 1.0f;
    float dragStartX = 0.0f;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 9. ProbabilityRingControl: interactive 12-segment circular trigger probability ring (0-100%)
class ProbabilityRingControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    ProbabilityRingControl(float initialProb01, juce::Colour accentCol, std::function<void(float)> onChangeCb);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    float prob = 1.0f;
    float dragStartVal = 1.0f;
    float dragStartY = 0.0f;
    juce::Colour accent;
    std::function<void(float)> onChange;
};

// 10. MusicalDivisionSelector: compact visual subdivision grid distinguishing base vs effective LFO-modulated rate
class MusicalDivisionSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    MusicalDivisionSelector(StarlightAudioProcessor& proc, DivisionId baseDiv, std::function<void(DivisionId)> onSelectCb);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    std::vector<DivisionId> currentTabDivisions() const;
    StarlightAudioProcessor& processor;
    DivisionId selected;
    int activeTab = 0;
    std::function<void(DivisionId)> onSelect;
};

// 11. LFOWaveformControl: dominant interactive LFO waveform (vertical drag = Depth, horizontal drag = Phase)
class LFOWaveformControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    LFOWaveformControl(StarlightAudioProcessor& proc, int lfoIdIn, LfoWaveform wfIn, float depthIn, float phaseIn,
                       juce::Colour accentCol, std::function<void(float, float)> onDepthPhaseCb);
    void setParams(LfoWaveform wfIn, float depthIn, float phaseIn) { wf = wfIn; depth = depthIn; phaseOffset = phaseIn; repaint(); }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    StarlightAudioProcessor& processor;
    int lfoId = 0;
    LfoWaveform wf = LfoWaveform::Sine;
    float depth = 0.5f;
    float phaseOffset = 0.0f;
    float dragStartDepth = 0.5f;
    float dragStartPhase = 0.0f;
    juce::Point<float> dragStartPos;
    juce::Colour accent;
    std::function<void(float, float)> onDepthPhase;
};

// 12. SourceCountSelector: 8 selectable miniature organic sound objects (1-8 source slots)
// 12. SourceCountSelector: 8 uniform organic sound-object symbols (single accent color, filled vs outlined)
class SourceCountSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    SourceCountSelector(int initialCount, std::function<void(int)> onChangeCb);
    void setCount(int c) { count = std::clamp(c, 1, 8); repaint(); }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    int count = 4;
    std::function<void(int)> onChange;
};

// 13. SampleTypeSelector: compact segmented control (Loop, Phrase, One Shot, Any) with live availability counts
class SampleTypeSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    SampleTypeSelector(QuickLoadTypeFilter initialFilter, std::function<void(QuickLoadTypeFilter)> onChangeCb);
    void setTypeFilter(QuickLoadTypeFilter f) { filter = f; repaint(); }
    void setTypeCounts(const std::array<int, 4>& counts) { typeCounts = counts; hasCounts = true; repaint(); }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    QuickLoadTypeFilter filter = QuickLoadTypeFilter::Loops;
    std::array<int, 4> typeCounts { 0, 0, 0, 0 };
    bool hasCounts = false;
    std::function<void(QuickLoadTypeFilter)> onChange;
};

// 14. CategoryGlyphSelector: 5 horizontal category options (All, Melodic, Drums, Texture, FX)
// with category-specific accent colors, vector symbols, labels, and actual dynamic sample counts.
class CategoryGlyphSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    CategoryGlyphSelector(QuickLoadPool initialPool, std::function<void(QuickLoadPool)> onChangeCb);
    void setPool(QuickLoadPool p) { pool = p; repaint(); }
    void setCategoryCounts(const std::array<int, 5>& counts) { categoryCounts = counts; hasCounts = true; repaint(); }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

    static juce::Colour categoryAccent(int categoryIdx) noexcept;
    static void drawCategoryGlyph(juce::Graphics& g, int categoryIdx, juce::Rectangle<float> sym, juce::Colour fg);

private:
    QuickLoadPool pool = QuickLoadPool::All;
    std::array<int, 5> categoryCounts { 0, 0, 0, 0, 0 };
    bool hasCounts = false;
    std::function<void(QuickLoadPool)> onChange;
};

// Shared natural-language formatters for matching sample summaries & tooltips (no "Fresh"/"新鲜")
juce::String formatMatchingSummaryText(const FilterCountsSnapshot& counts, const QuickLoadSettings& settings);
juce::String formatUnusedSecondaryText(const FilterCountsSnapshot& counts, const QuickLoadSettings& settings);
juce::String formatLoadConfigTooltip(const QuickLoadSettings& settings);

} // namespace starlight
