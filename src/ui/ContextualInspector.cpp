#include "ui/ContextualInspector.h"
#include "ui/Icons.h"
#include "ui/Localization.h"
#include "ui/ParameterControls.h"

namespace starlight
{

namespace
{
class FlexRow : public juce::Component
{
public:
    explicit FlexRow(int gapPx = 6) : gap(gapPx) {}

    template <typename T>
    T* addChild(T* c)
    {
        owned.add(c);
        addAndMakeVisible(c);
        return c;
    }

    void resized() override
    {
        const int n = owned.size();
        if (n <= 0) return;
        const int totalGap = gap * (n - 1);
        const int w = std::max(10, (getWidth() - totalGap) / n);
        for (int i = 0; i < n; ++i)
            owned[i]->setBounds(i * (w + gap), 0, w, getHeight());
    }

private:
    int gap;
    juce::OwnedArray<juce::Component> owned;
};

class SegmentedControl : public juce::Component
{
public:
    SegmentedControl(const juce::StringArray& items, int selectedIdx, juce::Colour accentCol, std::function<void(int)> onChangeCb)
        : labels(items), selected(selectedIdx), accent(accentCol), onChange(std::move(onChangeCb)) {}

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(theme::kCanvasBg);
        g.fillRoundedRectangle(b, 7.0f);
        const int n = labels.size();
        if (n <= 0) return;
        const float w = b.getWidth() / static_cast<float>(n);
        for (int i = 0; i < n; ++i)
        {
            auto cell = juce::Rectangle<float>(b.getX() + static_cast<float>(i) * w, b.getY(), w, b.getHeight()).reduced(2.0f);
            if (i == selected)
            {
                g.setColour(accent.withAlpha(0.22f));
                g.fillRoundedRectangle(cell, tokens::kRadiusCompact);
            }
            theme::drawText(g, labels[i], cell, theme::paramLabelFont(),
                            i == selected ? theme::kTextPrimary : theme::kTextSecondary,
                            juce::Justification::centred, true);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const int n = labels.size();
        if (n <= 0) return;
        const int idx = std::clamp(static_cast<int>((e.position.x / static_cast<float>(getWidth())) * static_cast<float>(n)), 0, n - 1);
        if (idx != selected)
        {
            selected = idx;
            repaint();
            if (onChange) onChange(selected);
        }
    }

private:
    juce::StringArray labels;
    int selected = 0;
    juce::Colour accent;
    std::function<void(int)> onChange;
};

class WaveformIconBtn : public juce::Button
{
public:
    WaveformIconBtn(LfoWaveform wfIn, juce::Colour accentIn, bool selIn)
        : juce::Button("wf"), wf(wfIn), accent(accentIn), selected(selIn) {}

    void paintButton(juce::Graphics& g, bool hovered, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(selected ? accent.withAlpha(0.22f) : (hovered ? theme::kSurfaceElevated : theme::kCanvasBg));
        g.fillRoundedRectangle(b, 6.0f);
        icons::drawLfoWaveform(g, wf, b.reduced(2.0f), selected ? theme::kTextPrimary : theme::kTextSecondary, 1.5f);
    }

private:
    LfoWaveform wf;
    juce::Colour accent;
    bool selected;
};

// Fixed-layout list row for linked sample folders:
// Full-width ellipsis label on left + compact 28x28 remove button pinned to right edge.
class FolderListRow : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    FolderListRow(const juce::String& nameIn, const juce::String& fullPath, std::function<void()> onRemoveCb)
        : folderName(nameIn), onRemove(std::move(onRemoveCb))
    {
        setTooltip(fullPath);
        rmBtn.setTooltip(i18n::tr("Remove folder from library index (files on disk are kept)",
                                  "\xe4\xbb\x8e\xe7\xb4\xa2\xe5\xbc\x95\xe4\xb8\xad\xe7\xa7\xbb\xe9\x99\xa4\xe6\xad\xa4\xe7\x9b\xae\xe5\xbd\x95\xef\xbc\x88\xe4\xb8\x8d\xe4\xbc\x9a\xe5\x88\xa0\xe9\x99\xa4\xe6\x9c\xac\xe5\x9c\xb0\xe6\x96\x87\xe4\xbb\xb6\xef\xbc\x89"));
        rmBtn.onClick = [this]() { if (onRemove) onRemove(); };
        addAndMakeVisible(rmBtn);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(theme::kCanvasBg);
        g.fillRoundedRectangle(b, tokens::kRadiusStandard);

        auto textRect = juce::Rectangle<float>(b.getX() + tokens::kSpaceMDf, b.getY(),
                                               std::max(24.0f, b.getWidth() - tokens::kSpaceMDf - static_cast<float>(tokens::kHeightCompactBtn) - tokens::kSpaceMDf),
                                               b.getHeight());
        theme::drawText(g, folderName, textRect, theme::sourceNameFont(false), theme::kTextPrimary,
                        juce::Justification::centredLeft, true, true);
    }

    void resized() override
    {
        const int btn = tokens::kHeightCompactBtn;
        rmBtn.setBounds(getWidth() - tokens::kSpaceXS - btn, (getHeight() - btn) / 2, btn, btn);
    }

private:
    juce::String folderName;
    StarlightIconButton rmBtn { icons::Kind::Close };
    std::function<void()> onRemove;
};
} // namespace

ContextualInspector::ContextualInspector(StarlightAudioProcessor& proc)
    : processor(proc)
{
    closeBtn.setTooltip("Close inspector");
    closeBtn.onClick = [this]() {
        if (onDismiss) onDismiss();
    };
    addAndMakeVisible(closeBtn);

    viewport.setViewedComponent(&contentHolder, false);
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);
    setVisible(false);
}

void ContextualInspector::setTarget(InspectorTarget newTarget)
{
    target = newTarget;
    if (target.kind == InspectorTargetKind::None)
    {
        setVisible(false);
        return;
    }
    state = processor.getUiStateCopy();
    rebuildControls();
    setVisible(true);
    resized();
    repaint();
}

int ContextualInspector::getDesiredHeight(int maxAvailableHeight) const noexcept
{
    int contentH = tokens::kSpaceLG;
    for (const auto& item : layoutItems)
        contentH += item.topGap + item.height;
    return std::clamp(tokens::kHeightPanelHeader + contentH + tokens::kSpaceSM, 160, std::max(160, maxAvailableHeight));
}

void ContextualInspector::setUiScale(float)
{
    // Fixed logical-pixel Design System (no panel rescaling that breaks typography ratio)
    uiScale = 1.0f;
}

void ContextualInspector::refreshLanguage()
{
    if (target.kind != InspectorTargetKind::None)
        setTarget(target);
}

void ContextualInspector::refreshFromProcessor()
{
    if (!isVisible())
        return;
    state = processor.getUiStateCopy();
    if (target.kind == InspectorTargetKind::Library)
    {
        const auto stats = processor.getLibraryStats();
        const auto elig = processor.getEligibleSampleCount();
        if (stats.numFiles != lastLibFileCount || stats.isScanning != lastLibScanning
            || elig.totalMatching != lastEligibleCount)
        {
            lastLibFileCount = stats.numFiles;
            lastLibScanning = stats.isScanning;
            lastEligibleCount = elig.totalMatching;
            rebuildControls();
            resized();
        }
    }
    repaint();
}

void ContextualInspector::addGroupHeading(const juce::String& title, int topGap)
{
    auto* l = addItem(new juce::Label({}, title), 16, topGap);
    l->setFont(theme::groupLabelFont());
    l->setColour(juce::Label::textColourId, theme::kTextMuted);
}

void ContextualInspector::styleCombo(juce::ComboBox& c)
{
    c.setColour(juce::ComboBox::backgroundColourId, theme::kCanvasBg);
    c.setColour(juce::ComboBox::outlineColourId, theme::kHairlineSubtle);
    c.setColour(juce::ComboBox::textColourId, theme::kTextPrimary);
    c.setColour(juce::ComboBox::arrowColourId, theme::kTextSecondary);
}

void ContextualInspector::styleButton(juce::TextButton& b, bool accent)
{
    b.setColour(juce::TextButton::buttonColourId, accent ? theme::kAccent : theme::kCanvasBg);
    b.setColour(juce::TextButton::textColourOffId, accent ? theme::kCanvasBg : theme::kTextPrimary);
}

void ContextualInspector::rebuildControls()
{
    for (auto* c : dynamicControls)
        contentHolder.removeChildComponent(c);
    dynamicControls.clear();
    layoutItems.clear();

    if (target.kind == InspectorTargetKind::CollisionRelay)
    {
        // Group 1: Rhythm (Visual Subdivision Grid + Gate Pattern + Swing Ruler)
        addGroupHeading(i18n::tr("Rhythm", "\xe8\x8a\x82\xe5\xa5\x8f"), 2);
        auto* swingCtrl = new SwingTimingControl(state.relay.swing, isSwingEligible(state.relay.relayRate), theme::kAccent,
            [this](float v) { processor.setSwing(v); });

        addItem(new MusicalDivisionSelector(processor, state.relay.relayRate, [this, swingCtrl](DivisionId d) {
            processor.setRelayRate(d);
            swingCtrl->setEligible(isSwingEligible(d));
        }), 78, 4);

        auto* timingRow = addItem(new FlexRow(tokens::kSpaceSM), 44, tokens::kSpaceSM);
        timingRow->addChild(new GatePatternControl(state.relay.gateLength, theme::kAccent,
            [this](float v) { processor.setGateLength(v); }));
        timingRow->addChild(swingCtrl);

        addItem(new DensityPatternControl(state.relay.density, state.globalSeed, theme::kAccent,
            [this](float v) { processor.setDensity(v); }), 44, tokens::kSpaceSM);

        // Group 2: Routing
        addGroupHeading(i18n::tr("Routing", "\xe8\xb7\xaf\xe7\x94\xb1"), 8);
        auto* relayToggle = addItem(new juce::ToggleButton(i18n::tr("Relay", "\xe6\x8e\xa5\xe5\x8a\x9b\xe6\xa8\xa1\xe5\xbc\x8f")), 24, 2);
        relayToggle->setTooltip(i18n::tr("Exclusive single-lane relay playback", "\xe6\x8e\x92\xe4\xbb\x96\xe5\x8d\x95\xe9\x80\x9a\xe9\x81\x93\xe6\x8e\xa5\xe5\x8a\x9b\xe5\x9b\x9e\xe6\x94\xbe"));
        relayToggle->setToggleState(state.relay.relayEnabled, juce::dontSendNotification);
        relayToggle->onClick = [this, relayToggle]() { processor.setRelayEnabled(relayToggle->getToggleState()); };

        addItem(new SegmentedControl(
            { i18n::tr("R-Robin", "\xe8\xbd\xae\xe8\xaf\xa2"), i18n::tr("Random", "\xe9\x9a\x8f\xe6\x9c\xba"), i18n::tr("Gravity", "\xe5\xbc\x95\xe5\x8a\x9b") },
            static_cast<int>(state.relay.routingMode), theme::kAccent,
            [this](int idx) { processor.setRoutingMode(static_cast<RoutingMode>(idx)); }), 26, 4);

        auto* antiRep = addItem(new juce::ToggleButton(i18n::tr("Anti-Repeat", "\xe9\x98\xb2\xe8\xbf\x9e\xe7\xbb\xad\xe9\x87\x8d\xe5\xa4\x8d")), 24, 4);
        antiRep->setToggleState(state.relay.antiRepeat, juce::dontSendNotification);
        antiRep->onClick = [this, antiRep]() { processor.setAntiRepeat(antiRep->getToggleState()); };

        // Group 3: Transition (Choke / Micro-XFade + Live Dual Transition Curve)
        addGroupHeading(i18n::tr("Transition", "\xe8\xbf\x87\xe6\xb8\xa1"), 8);
        auto* xfadeCurve = new CrossfadeCurveControl(state.relay.transitionPolicy, state.relay.crossfadeMs, theme::kAccent,
            [this](float ms) { processor.setCrossfadeMs(ms); });

        addItem(new SegmentedControl(
            { i18n::tr("Choke", "\xe7\xa1\xac\xe5\x88\x87"), i18n::tr("Micro-XFade", "\xe5\xbe\xae\xe6\xb7\xa1\xe5\x8f\x98") },
            static_cast<int>(state.relay.transitionPolicy), theme::kAccent,
            [this, xfadeCurve](int idx) {
                const auto pol = static_cast<TransitionPolicy>(idx);
                processor.setTransitionPolicy(pol);
                xfadeCurve->setPolicy(pol);
            }), 26, 4);
        addItem(xfadeCurve, 52, 5);

        // Group 4: Randomization (Organic Chaos Field + Seed Lock)
        addGroupHeading(i18n::tr("Randomization", "\xe9\x9a\x8f\xe6\x9c\xba\xe5\x8c\x96"), 8);
        addItem(new ChaosFieldControl(state.relay.chaos, theme::kAccent,
            [this](float v) { processor.setChaos(v); }), 52, 4);

        auto* seedLock = addItem(new juce::ToggleButton(i18n::tr("Freeze Seed  #", "\xe9\x94\x81\xe5\xae\x9a\xe7\xa7\x8d\xe5\xad\x90  #") + juce::String(state.globalSeed)), 24, 6);
        seedLock->setToggleState(state.seedLocked, juce::dontSendNotification);
        seedLock->onClick = [this, seedLock]() { processor.setSeedLocked(seedLock->getToggleState()); };

        auto* advBtn = addItem(new juce::TextButton(advancedExpanded ? i18n::tr("Advanced  -", "\xe9\xab\x98\xe7\xba\xa7  -") : i18n::tr("Advanced  +", "\xe9\xab\x98\xe7\xba\xa7  +")), 24, 6);
        styleButton(*advBtn, false);
        advBtn->onClick = [this]() {
            advancedExpanded = !advancedExpanded;
            setTarget(target);
        };
        if (advancedExpanded)
        {
            auto* pitchOpt = addItem(new juce::ToggleButton(i18n::tr("Chromatic Pitch Mod", "\xe5\x8d\x8a\xe9\x9f\xb3\xe9\x9f\xb3\xe9\xab\x98\xe8\xb0\x83\xe5\x88\xb6")), 24, 4);
            pitchOpt->setTooltip(i18n::tr("Opt-in chromatic LFO pitch modulation (blocked for Drum pool)", "\xe5\x8f\xaf\xe9\x80\x89\xe5\x8d\x8a\xe9\x9f\xb3 LFO \xe8\xb0\x83\xe5\x88\xb6\xef\xbc\x88\xe9\xbc\x93\xe7\xbb\x84\xe4\xb8\x8d\xe5\x8f\x97\xe5\xbd\xb1\xe5\x93\x8d\xef\xbc\x89"));
            pitchOpt->setToggleState(state.relay.allowChromaticPitchMod, juce::dontSendNotification);
            pitchOpt->onClick = [this, pitchOpt]() { processor.setAllowChromaticPitchMod(pitchOpt->getToggleState()); };
        }
    }
    else if (target.kind == InspectorTargetKind::Lane && target.index >= 0 && target.index < kMaxLanes)
    {
        const int laneIdx = target.index;
        const auto& lane = state.lanes[static_cast<size_t>(laneIdx)];
        const auto col = theme::sourceColor(laneIdx);

        // 1. Source Region: Interactive Real Waveform (dominant visual element)
        auto* wfCtrl = addItem(new WaveformRegionControl(
            lane.waveformPreview, static_cast<int>(lane.slices.size()), lane.sliceStartNorm, col,
            [this, laneIdx](float s) { processor.setLaneSliceStart(laneIdx, s); }), 58, 2);
        wfCtrl->setTooltip(lane.displayName + " (drag waveform to set Slice Start)");

        // 2. Source Identity: Category + Split Source Key (Root C-B + Maj/Min) & Slice Mode
        addItem(new SegmentedControl(
            { i18n::tr("Melodic", "\xe6\x97\x8b\xe5\xbe\x8b"), i18n::tr("Drum", "\xe9\xbc\x93\xe7\xbb\x84"), i18n::tr("Texture", "\xe8\xb4\xa8\xe6\x84\x9f") },
            static_cast<int>(lane.category), col,
            [this, laneIdx](int idx) {
                processor.setLaneCategory(laneIdx, static_cast<PoolCategory>(idx));
                setTarget(target);
            }), 26, 6);

        auto* metaRow = addItem(new FlexRow(5), 26, 5);
        auto* srcKeyBox = metaRow->addChild(new juce::ComboBox());
        styleCombo(*srcKeyBox);
        juce::String autoTxt;
        if (lane.category == PoolCategory::Drum)
            autoTxt = i18n::tr("No Key", "\xe6\x97\xa0\xe8\xb0\x83");
        else if (lane.category == PoolCategory::Texture && !lane.isTonal && lane.overrideKey < 0)
            autoTxt = i18n::tr("Untonal", "\xe6\x97\xa0\xe8\xb0\x83");
        else
            autoTxt = (lane.detectedKey >= 0 ? juce::String(musicalKeyName(lane.detectedKey).data()) : i18n::tr("Auto", "\xe8\x87\xaa\xe5\x8a\xa8"));
        srcKeyBox->addItem(autoTxt, 1);
        for (int k = 0; k < 12; ++k)
            srcKeyBox->addItem(musicalKeyName(k).data(), k + 2);
        srcKeyBox->setSelectedId(lane.overrideKey >= 0 ? (lane.overrideKey + 2) : 1, juce::dontSendNotification);
        srcKeyBox->onChange = [this, laneIdx, srcKeyBox, lane]() {
            const int id = srcKeyBox->getSelectedId();
            processor.setLaneKeyOverride(laneIdx, id <= 1 ? -1 : (id - 2), lane.overrideKeyMode);
            setTarget(target);
        };

        const KeyMode effMode = (lane.overrideKeyMode == 1) ? KeyMode::Minor
                              : (lane.overrideKeyMode == 0 ? KeyMode::Major : lane.detectedKeyMode);
        auto* srcModeBtn = metaRow->addChild(new juce::TextButton(
            effMode == KeyMode::Minor ? i18n::tr("Min", "\xe5\xb0\x8f\xe8\xb0\x83") : i18n::tr("Maj", "\xe5\xa4\xa7\xe8\xb0\x83")));
        styleButton(*srcModeBtn, false);
        srcModeBtn->setEnabled(lane.category != PoolCategory::Drum);
        srcModeBtn->onClick = [this, laneIdx, lane, effMode]() {
            const int nextM = (effMode == KeyMode::Major) ? 1 : 0;
            processor.setLaneKeyOverride(laneIdx, lane.overrideKey, nextM);
            setTarget(target);
        };

        auto* slBox = metaRow->addChild(new juce::ComboBox());
        styleCombo(*slBox);
        slBox->addItem(i18n::tr("Grid", "\xe7\xbd\x91\xe6\xa0\xbc"), 1);
        slBox->addItem(i18n::tr("Transient", "\xe7\x9e\xac\xe6\x80\x81"), 2);
        slBox->addItem(i18n::tr("Phrase", "\xe4\xb9\x90\xe5\x8f\xa5"), 3);
        slBox->addItem(i18n::tr("Texture", "\xe8\xb4\xa8\xe6\x84\x9f"), 4);
        slBox->setSelectedId(static_cast<int>(lane.sliceMode) + 1, juce::dontSendNotification);
        slBox->onChange = [this, laneIdx, slBox]() {
            processor.setLaneSliceMode(laneIdx, static_cast<SliceMode>(slBox->getSelectedId() - 1));
        };

        // Anchor Pool Key button: align entire pool's Target Key to this sample's key!
        const int effKey = (lane.overrideKey >= 0) ? lane.overrideKey : lane.detectedKey;
        if (lane.category != PoolCategory::Drum)
        {
            const bool hasKey = (effKey >= 0);
            juce::String alignLbl;
            if (!hasKey)
            {
                alignLbl = i18n::tr("Set Key above to align pool", "\xe8\xaf\xb7\xe5\x85\x88\xe5\x9c\xa8\xe4\xb8\x8a\xe6\x96\xb9\xe8\xae\xbe\xe7\xbd\xae\xe6\xad\xa4\xe9\x87\x87\xe6\xa0\xb7\xe8\xb0\x83\xe5\xbc\x8f");
            }
            else
            {
                const juce::String keyName = juce::String(musicalKeyName(effKey).data())
                    + (effMode == KeyMode::Minor ? i18n::tr(" Min", " \xe5\xb0\x8f\xe8\xb0\x83") : i18n::tr(" Maj", " \xe5\xa4\xa7\xe8\xb0\x83"));
                const juce::String shiftInfo = (lane.appliedTransposeSemitones == 0)
                    ? i18n::tr(" (0 st)", " (0 \xe5\x8d\x8a\xe9\x9f\xb3)")
                    : (" (" + juce::String(lane.appliedTransposeSemitones > 0 ? "+" : "") + juce::String(lane.appliedTransposeSemitones) + " st)");
                alignLbl = i18n::tr("Align Pool to ", "\xe4\xbb\xa5\xe6\xad\xa4\xe5\xaf\xb9\xe9\xbd\x90\xe5\x85\xa8\xe5\xb1\x80\xe8\xb0\x83: ") + keyName + shiftInfo;
            }
            auto* alignBtn = addItem(new juce::TextButton(alignLbl), 24, 4);
            styleButton(*alignBtn, false);
            alignBtn->setEnabled(hasKey);
            alignBtn->setTooltip(i18n::tr(
                "Set global Target Key to this sample's key and transpose all other Melodic/tonal loops to match it",
                "\xe5\xb0\x86\xe5\x85\xa8\xe5\xb1\x80\xe7\x9b\xae\xe6\xa0\x87\xe8\xb0\x83\xe5\xbc\x8f\xe8\xae\xbe\xe4\xb8\xba\xe6\xad\xa4\xe9\x87\x87\xe6\xa0\xb7\xe7\x9a\x84\xe8\xb0\x83\xef\xbc\x8c\xe5\xb9\xb6\xe8\x87\xaa\xe5\x8a\xa8\xe5\xaf\xb9\xe9\xbd\x90\xe6\x95\xb4\xe4\xb8\xaa\xe9\x87\x87\xe6\xa0\xb7\xe6\xb1\xa0"));
            alignBtn->onClick = [this, laneIdx]() {
                processor.alignPoolToLaneKey(laneIdx);
                setTarget(target);
            };

            // Quick Octave Shift (-1 Oct | 0 | +1 Oct) for Melodic/Texture frequency layering
            addItem(new SegmentedControl(
                { "-1 Oct", "0", "+1 Oct" },
                std::clamp(lane.octaveShift + 1, 0, 2), col,
                [this, laneIdx](int idx) {
                    processor.setLaneOctaveShift(laneIdx, idx - 1);
                    setTarget(target);
                }), 24, 4);
        }

        // 3. Sound Controls (Form Follows Sound: Filter Curve, Stereo Pan Field, Gain Arc + Prob Ring)
        addGroupHeading(i18n::tr("Sound", "\xe5\xa3\xb0\xe9\x9f\xb3\xe5\xa1\x91\xe5\xbd\xa2"), 8);
        addItem(new FilterCurveControl(lane.filterCutoffHz, lane.filterResonance, col,
            [this, laneIdx](float hz) { processor.setLaneFilterCutoff(laneIdx, hz); }), 66, 4);

        addItem(new StereoFieldControl(lane.pan, col,
            [this, laneIdx](float p) { processor.setLanePan(laneIdx, p); }), 42, 6);

        auto* arcRow = addItem(new FlexRow(8), 76, 6);
        arcRow->addChild(new GainArcControl(lane.gainDb, col,
            [this, laneIdx](float db) { processor.setLaneGainDb(laneIdx, db); }));
        arcRow->addChild(new ProbabilityRingControl(lane.triggerProbability, col,
            [this, laneIdx](float pr) { processor.setLaneTriggerProb(laneIdx, pr); }));

        // 4. Source Actions (icon-first bar)
        auto* actRow = addItem(new FlexRow(5), 30, 8);
        auto* freezeBtn = actRow->addChild(new StarlightIconButton(lane.locked ? icons::Kind::Lock : icons::Kind::Unlock, {}, true));
        freezeBtn->setToggleState(lane.locked, juce::dontSendNotification);
        freezeBtn->setAccent(col);
        freezeBtn->setTooltip("Freeze source");
        freezeBtn->onClick = [this, laneIdx, freezeBtn]() {
            processor.setLaneLock(laneIdx, freezeBtn->getToggleState());
            setTarget(target);
        };

        auto* muteBtn = actRow->addChild(new StarlightIconButton(icons::Kind::Mute, {}, true));
        muteBtn->setToggleState(lane.mute, juce::dontSendNotification);
        muteBtn->setAccent(theme::kWarning);
        muteBtn->setTooltip("Mute");
        muteBtn->onClick = [this, laneIdx, muteBtn]() { processor.setLaneMute(laneIdx, muteBtn->getToggleState()); };

        auto* soloBtn = actRow->addChild(new StarlightIconButton(icons::Kind::Solo, {}, true));
        soloBtn->setToggleState(lane.solo, juce::dontSendNotification);
        soloBtn->setAccent(col);
        soloBtn->setTooltip("Solo");
        soloBtn->onClick = [this, laneIdx, soloBtn]() { processor.setLaneSolo(laneIdx, soloBtn->getToggleState()); };

        auto* rerollBtn = actRow->addChild(new StarlightIconButton(icons::Kind::Collide));
        rerollBtn->setAccent(col);
        rerollBtn->setTooltip("Reroll source slices");
        rerollBtn->onClick = [this, laneIdx]() { processor.triggerLaneCollision(laneIdx); };

        auto* removeBtn = actRow->addChild(new StarlightIconButton(icons::Kind::Trash));
        removeBtn->setTooltip("Remove source");
        removeBtn->onClick = [this, laneIdx]() {
            processor.removeLane(laneIdx);
            if (onDismiss) onDismiss();
        };

        // 5. Compact Classification Diagnostics & Manual Override
        addGroupHeading(i18n::tr("Classification", "\xe9\x87\x87\xe6\xa0\xb7\xe5\x88\x86\xe7\xb1\xbb"), 10);
        const int typeConfPct = static_cast<int>(std::round(lane.sampleTypeConfidence * 100.0f));
        const int catConfPct  = static_cast<int>(std::round(lane.categoryConfidence * 100.0f));
        juce::String summary = juce::String(sampleTypeLabel(lane.sampleType).data())
                             + " (" + juce::String(typeConfPct) + "%)"
                             + theme::middleDot()
                             + juce::String(soundCategoryLabel(lane.soundCategory).data())
                             + " (" + juce::String(catConfPct) + "%)";
        if (lane.detectedBpm > 1.0)
            summary += theme::middleDot() + juce::String(static_cast<int>(std::round(lane.detectedBpm))) + " BPM";

        auto* sumLbl = addItem(new juce::Label({}, summary), 18, 2);
        sumLbl->setFont(theme::fontForText(summary, theme::secondaryMetaFont()));
        sumLbl->setColour(juce::Label::textColourId, theme::kTextSecondary);

        auto* ovRow = addItem(new FlexRow(5), 26, 4);
        auto* typeOv = ovRow->addChild(new juce::ComboBox());
        styleCombo(*typeOv);
        typeOv->addItem(i18n::tr("Type: Auto", "\xe7\xb1\xbb\xe5\x9e\x8b: \xe8\x87\xaa\xe5\x8a\xa8"), 1);
        typeOv->addItem(i18n::tr("Loop", "\xe5\xbe\xaa\xe7\x8e\xaf"), 2);
        typeOv->addItem(i18n::tr("One Shot", "\xe5\x8d\x95\xe9\x9f\xb3"), 3);
        typeOv->addItem(i18n::tr("Phrase", "\xe4\xb9\x90\xe5\x8f\xa5"), 4);
        typeOv->setSelectedId(lane.manualTypeOverride > 0 ? (lane.manualTypeOverride + 1) : 1, juce::dontSendNotification);
        typeOv->onChange = [this, laneIdx, typeOv, lane]() {
            const int id = typeOv->getSelectedId();
            const int newType = (id <= 1) ? -1 : (id - 1);
            processor.setLaneClassificationOverride(laneIdx, newType, lane.manualCategoryOverride);
            setTarget(target);
        };

        auto* catOv = ovRow->addChild(new juce::ComboBox());
        styleCombo(*catOv);
        catOv->addItem(i18n::tr("Cat: Auto", "\xe5\x88\x86\xe7\xb1\xbb: \xe8\x87\xaa\xe5\x8a\xa8"), 1);
        catOv->addItem(i18n::tr("Melodic", "\xe6\x97\x8b\xe5\xbe\x8b"), 2);
        catOv->addItem(i18n::tr("Drums", "\xe9\xbc\x93\xe7\xbb\x84"), 3);
        catOv->addItem(i18n::tr("Texture", "\xe8\xb4\xa8\xe6\x84\x9f"), 4);
        catOv->addItem(i18n::tr("FX", "\xe9\x9f\xb3\xe6\x95\x88"), 5);
        catOv->setSelectedId(lane.manualCategoryOverride > 0 ? (lane.manualCategoryOverride + 1) : 1, juce::dontSendNotification);
        catOv->onChange = [this, laneIdx, catOv, lane]() {
            const int id = catOv->getSelectedId();
            const int newCat = (id <= 1) ? -1 : (id - 1);
            processor.setLaneClassificationOverride(laneIdx, lane.manualTypeOverride, newCat);
            setTarget(target);
        };

        auto* diagRow = addItem(new FlexRow(6), 24, 5);
        auto* reanBtn = diagRow->addChild(new juce::TextButton(i18n::tr("Reanalyze", "\xe9\x87\x8d\xe6\x96\xb0\xe5\x88\x86\xe6\x9e\x90")));
        styleButton(*reanBtn, false);
        reanBtn->onClick = [this, laneIdx]() {
            processor.reanalyzeLaneSample(laneIdx);
            setTarget(target);
        };

        auto* diagBtn = diagRow->addChild(new juce::TextButton(
            diagExpanded ? i18n::tr("Diagnostics -", "\xe8\xaf\x8a\xe6\x96\xad -") : i18n::tr("Diagnostics +", "\xe8\xaf\x8a\xe6\x96\xad +")));
        styleButton(*diagBtn, false);
        diagBtn->onClick = [this]() {
            diagExpanded = !diagExpanded;
            setTarget(target);
        };

        if (diagExpanded)
        {
            const auto ev = lane.classificationEvidence.isNotEmpty()
                ? lane.classificationEvidence
                : i18n::tr("No evidence recorded", "\xe6\x9a\x82\xe6\x97\xa0\xe5\x88\x86\xe6\x9e\x90\xe4\xbe\x9d\xe6\x8d\xae");
            auto* evLbl = addItem(new juce::Label({}, ev), 34, 4);
            evLbl->setFont(theme::monoFont(11.0f));
            evLbl->setColour(juce::Label::textColourId, theme::kTextMuted);
            evLbl->setTooltip(lane.filePath);
        }
    }
    else if (target.kind == InspectorTargetKind::Lfo && target.index >= 0 && target.index < kNumLfos)
    {
        const int lfoIdx = target.index;
        const auto cfg = state.lfos[static_cast<size_t>(lfoIdx)];
        const auto lfoCol = (lfoIdx == 0) ? theme::kLfo1Color : theme::kLfo2Color;

        // Dominant Interactive LFO Waveform (vertical drag = Depth, horizontal drag = Phase)
        addItem(new LFOWaveformControl(processor, lfoIdx, cfg.waveform, cfg.depth, cfg.phaseOffset, lfoCol,
            [this, lfoIdx](float newDepth, float newPhase) {
                auto c = processor.getUiStateCopy().lfos[static_cast<size_t>(lfoIdx)];
                c.depth = newDepth;
                c.phaseOffset = newPhase;
                processor.updateLfoConfig(lfoIdx, c);
            }), 86, 2);

        // Graphical waveform picker strip
        auto* wfRow = addItem(new FlexRow(4), 28, 6);
        for (int w = 0; w < static_cast<int>(LfoWaveform::Count); ++w)
        {
            auto* wb = wfRow->addChild(new WaveformIconBtn(static_cast<LfoWaveform>(w), lfoCol, static_cast<int>(cfg.waveform) == w));
            wb->onClick = [this, lfoIdx, w]() {
                auto c = processor.getUiStateCopy().lfos[static_cast<size_t>(lfoIdx)];
                c.waveform = static_cast<LfoWaveform>(w);
                processor.updateLfoConfig(lfoIdx, c);
                setTarget(target);
            };
        }

        auto* modeRow = addItem(new FlexRow(6), 24, 6);
        auto* enBtn = modeRow->addChild(new juce::ToggleButton(i18n::tr("Active", "\xe5\x90\xaf\xe7\x94\xa8")));
        enBtn->setToggleState(cfg.enabled, juce::dontSendNotification);
        enBtn->onClick = [this, lfoIdx, enBtn]() {
            auto c = processor.getUiStateCopy().lfos[static_cast<size_t>(lfoIdx)];
            c.enabled = enBtn->getToggleState();
            processor.updateLfoConfig(lfoIdx, c);
        };
        auto* bipBtn = modeRow->addChild(new juce::ToggleButton(i18n::tr("Bipolar", "\xe5\x8f\x8c\xe6\x9e\x81")));
        bipBtn->setToggleState(cfg.bipolar, juce::dontSendNotification);
        bipBtn->onClick = [this, lfoIdx, bipBtn]() {
            auto c = processor.getUiStateCopy().lfos[static_cast<size_t>(lfoIdx)];
            c.bipolar = bipBtn->getToggleState();
            processor.updateLfoConfig(lfoIdx, c);
        };

        addItem(new SegmentedControl(
            { i18n::tr("Tempo Sync", "\xe9\x80\x9f\xe5\xba\xa6\xe5\x90\x8c\xe6\xad\xa5"), i18n::tr("Free Hz", "\xe8\x87\xaa\xe7\x94\xb1\xe9\xa2\x91\xe7\x8e\x87") }, cfg.tempoSync ? 0 : 1, lfoCol,
            [this, lfoIdx](int idx) {
                auto c = processor.getUiStateCopy().lfos[static_cast<size_t>(lfoIdx)];
                c.tempoSync = (idx == 0);
                c.phaseMode = c.tempoSync ? LfoPhaseMode::HostSync : LfoPhaseMode::FreeRunning;
                processor.updateLfoConfig(lfoIdx, c);
                setTarget(target);
            }), 26, 6);

        if (cfg.tempoSync)
        {
            auto* rateBox = addItem(new juce::ComboBox(), 26, 5);
            styleCombo(*rateBox);
            for (int d = 0; d < kNumLfoDivisions; ++d)
                rateBox->addItem(i18n::tr("Rate: ", "\xe9\x80\x9f\xe7\x8e\x87: ") + juce::String(lfoDivisionLabel(static_cast<LfoDivisionId>(d)).data()), d + 1);
            rateBox->setSelectedId(static_cast<int>(cfg.syncRate) + 1, juce::dontSendNotification);
            rateBox->onChange = [this, lfoIdx, rateBox]() {
                auto c = processor.getUiStateCopy().lfos[static_cast<size_t>(lfoIdx)];
                c.syncRate = static_cast<LfoDivisionId>(rateBox->getSelectedId() - 1);
                processor.updateLfoConfig(lfoIdx, c);
            };
        }
        else
        {
            auto* hzK = addItem(new StarlightRotaryKnob(i18n::tr("Rate", "\xe9\x80\x9f\xe7\x8e\x87"), lfoCol), 72, 5);
            hzK->getSlider().setRange(0.01, 20.0, 0.01);
            hzK->getSlider().setSkewFactorFromMidPoint(1.0);
            hzK->getSlider().setValue(cfg.freeRateHz, juce::dontSendNotification);
            hzK->setValueFormatter([](double v) { return juce::String(v, 2) + " Hz"; });
            hzK->onValueChange = [this, lfoIdx](double v) {
                auto c = processor.getUiStateCopy().lfos[static_cast<size_t>(lfoIdx)];
                c.freeRateHz = static_cast<float>(v);
                processor.updateLfoConfig(lfoIdx, c);
            };
        }

        addGroupHeading(i18n::tr("Destinations", "\xe8\xb0\x83\xe5\x88\xb6\xe7\x9b\xae\xe6\xa0\x87"), 8);
        auto* addDest = addItem(new juce::ComboBox(), 26, 4);
        styleCombo(*addDest);
        addDest->setTextWhenNothingSelected(i18n::tr("+ Assign destination...", "+ \xe6\xb7\xbb\xe5\x8a\xa0\xe8\xb0\x83\xe5\x88\xb6\xe7\x9b\xae\xe6\xa0\x87..."));
        for (int d = 1; d < static_cast<int>(ModDestId::Count); ++d)
            addDest->addItem(modDestLabel(static_cast<ModDestId>(d)).data(), d);
        addDest->onChange = [this, lfoIdx, addDest]() {
            const int id = addDest->getSelectedId();
            if (id > 0)
            {
                processor.addOrUpdateModRoute(lfoIdx, static_cast<ModDestId>(id), -1, 0.5f, true);
                setTarget(target);
            }
        };

        for (int rIdx = 0; rIdx < kMaxTotalModRoutes; ++rIdx)
        {
            const auto& r = state.modMatrix.routes[static_cast<size_t>(rIdx)];
            if (!r.enabled || r.modulatorId != lfoIdx || r.destination == ModDestId::None)
                continue;

            juce::String title = modDestLabel(r.destination).data();
            if (r.laneIndex >= 0)
                title += " S" + juce::String(r.laneIndex + 1);

            auto* row = addItem(new FlexRow(4), 24, 4);
            auto* lbl = row->addChild(new juce::Label({}, title));
            lbl->setFont(theme::paramLabelFont());
            lbl->setColour(juce::Label::textColourId, theme::kTextPrimary);

            auto* amt = row->addChild(new juce::Slider());
            amt->setSliderStyle(juce::Slider::LinearHorizontal);
            amt->setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            amt->setRange(-100.0, 100.0, 1.0);
            amt->setValue(r.amount * 100.0, juce::dontSendNotification);
            amt->setColour(juce::Slider::trackColourId, lfoCol);
            amt->onValueChange = [this, lfoIdx, dest = r.destination, lane = r.laneIndex, amt]() {
                processor.addOrUpdateModRoute(lfoIdx, dest, lane, static_cast<float>(amt->getValue() * 0.01), true);
            };

            auto* del = row->addChild(new StarlightIconButton(icons::Kind::Close));
            del->setTooltip("Remove route");
            del->onClick = [this, rIdx]() {
                processor.removeModRoute(rIdx);
                setTarget(target);
            };
        }
    }
    else if (target.kind == InspectorTargetKind::Library)
    {
        const auto stats = processor.getLibraryStats();
        const auto counts = processor.getFilterCountsSnapshot();
        lastLibFileCount = stats.numFiles;
        lastLibScanning = stats.isScanning;
        lastEligibleCount = counts.totalMatching;

        // 1. Library Summary & Classification Status (focused strictly on library management)
        const juce::String statusTxt = stats.isScanning
            ? i18n::tr("Scanning folders...", "\xe6\xad\xa3\xe5\x9c\xa8\xe6\x89\xab\xe6\x8f\x8f\xe7\x9b\xae\xe5\xbd\x95...")
            : (stats.isAnalyzing
                ? (i18n::tr("Analyzing samples (", "\xe6\xad\xa3\xe5\x9c\xa8\xe5\x88\x86\xe6\x9e\x90\xe9\x87\x87\xe6\xa0\xb7 (") + juce::String(counts.analyzingCount) + ")...")
                : (stats.numFiles > 0
                    ? (juce::String(stats.numFiles) + i18n::tr(" indexed", " \xe4\xb8\xaa\xe5\xb7\xb2\xe7\xb4\xa2\xe5\xbc\x95")
                       + theme::middleDot() + juce::String(stats.numFolders) + i18n::tr(" folder(s)", " \xe4\xb8\xaa\xe7\x9b\xae\xe5\xbd\x95"))
                    : i18n::tr("No sample folders linked", "\xe5\xb0\x9a\xe6\x9c\xaa\xe5\x85\xb3\xe8\x81\x94\xe6\x9c\xac\xe5\x9c\xb0\xe9\x87\x87\xe6\xa0\xb7\xe7\x9b\xae\xe5\xbd\x95")));

        auto* stLbl = addItem(new juce::Label({}, statusTxt), 24, tokens::kSpaceXS);
        stLbl->setFont(theme::fontForText(statusTxt, theme::statusMessageFont()));
        stLbl->setColour(juce::Label::textColourId, stats.numFiles > 0 ? theme::kAccent : theme::kTextSecondary);

        // 2. Primary Library Actions: Add Folder + Import Files (unified 32px height, 8px gap)
        auto* importRow = addItem(new FlexRow(tokens::kSpaceSM), tokens::kHeightControl, tokens::kSpaceSM);
        auto* addDirBtn = importRow->addChild(new StarlightIconButton(icons::Kind::FolderPlus, i18n::tr("Add Folder", "\xe6\xb7\xbb\xe5\x8a\xa0\xe7\x9b\xae\xe5\xbd\x95")));
        addDirBtn->setSurfaceStyle(true);
        addDirBtn->setTooltip(i18n::tr("Link a local sample folder for recursive scanning", "\xe5\x85\xb3\xe8\x81\x94\xe6\x9c\xac\xe5\x9c\xb0\xe9\x87\x87\xe6\xa0\xb7\xe7\x9b\xae\xe5\xbd\x95\xe5\xb9\xb6\xe8\x87\xaa\xe5\x8a\xa8\xe6\x89\xab\xe6\x8f\x8f"));
        addDirBtn->onClick = [this]() {
            fileChooser = std::make_unique<juce::FileChooser>(
                i18n::tr("Select Sample Folder", "\xe9\x80\x89\xe6\x8b\xa9\xe9\x87\x87\xe6\xa0\xb7\xe7\x9b\xae\xe5\xbd\x95"),
                juce::File::getSpecialLocation(juce::File::userMusicDirectory));
            fileChooser->launchAsync(
                juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                [this](const juce::FileChooser& fc) {
                    const auto dir = fc.getResult();
                    if (dir.isDirectory())
                    {
                        processor.addLibraryFolder(dir, true);
                        refreshFromProcessor();
                    }
                });
        };

        auto* filesBtn = importRow->addChild(new StarlightIconButton(icons::Kind::Plus, i18n::tr("Import Files", "\xe5\xaf\xbc\xe5\x85\xa5\xe6\x96\x87\xe4\xbb\xb6")));
        filesBtn->setSurfaceStyle(true);
        filesBtn->setTooltip(i18n::tr("Import individual WAV, AIFF, or FLAC files", "\xe5\xaf\xbc\xe5\x85\xa5\xe5\x8d\x95\xe4\xb8\xaa WAV/AIFF/FLAC \xe6\x96\x87\xe4\xbb\xb6"));
        filesBtn->onClick = [this]() {
            fileChooser = std::make_unique<juce::FileChooser>(
                i18n::tr("Import Audio Files (WAV, AIFF, FLAC)", "\xe5\xaf\xbc\xe5\x85\xa5\xe9\x9f\xb3\xe9\xa2\x91\xe6\x96\x87\xe4\xbb\xb6"),
                juce::File::getSpecialLocation(juce::File::userMusicDirectory),
                "*.wav;*.aif;*.aiff;*.flac");
            fileChooser->launchAsync(
                juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                    | juce::FileBrowserComponent::canSelectMultipleItems,
                [this](const juce::FileChooser& fc) {
                    juce::StringArray paths;
                    for (const auto& f : fc.getResults())
                        paths.add(f.getFullPathName());
                    if (!paths.isEmpty())
                        processor.importAudioFiles(paths);
                });
        };

        // 3. Linked Folders List (unified 40px list rows, ellipsis on long names, right-pinned remove icon)
        if (stats.numFolders > 0)
        {
            addGroupHeading(i18n::tr("Linked Folders", "\xe5\xb7\xb2\xe5\x85\xb3\xe8\x81\x94\xe7\x9b\xae\xe5\xbd\x95"), tokens::kSpaceMD);
            const int showMax = std::min(stats.numFolders, 6);
            for (int fIdx = 0; fIdx < showMax; ++fIdx)
            {
                addItem(new FolderListRow(stats.folderNames[fIdx], stats.folderPaths[fIdx], [this, fIdx]() {
                    processor.removeLibraryFolder(fIdx);
                    setTarget(target);
                }), tokens::kHeightListRow, tokens::kSpaceXS);
            }
        }

        // 4. Shortcut to Creative Load Configuration + Secondary Management Menu (unified 32px height)
        auto* footRow = addItem(new FlexRow(tokens::kSpaceSM), tokens::kHeightControl, tokens::kSpaceMD);
        auto* loadCfgBtn = footRow->addChild(new StarlightIconButton(icons::Kind::Shuffle, i18n::tr("Load Config", "\xe5\x8a\xa0\xe8\xbd\xbd\xe9\x85\x8d\xe7\xbd\xae")));
        loadCfgBtn->setSurfaceStyle(true);
        loadCfgBtn->setAccent(theme::kAccent);
        loadCfgBtn->setTooltip(i18n::tr("Open Quick Explore & Custom Mix configuration", "\xe6\x89\x93\xe5\xbc\x80\xe5\xbf\xab\xe9\x80\x9f\xe6\x8e\xa2\xe7\xb4\xa2\xe4\xb8\x8e\xe8\x87\xaa\xe5\xae\x9a\xe4\xb9\x89\xe7\xbb\x84\xe5\x90\x88\xe9\x85\x8d\xe7\xbd\xae"));
        loadCfgBtn->onClick = [this]() {
            if (onOpenLoadConfig) onOpenLoadConfig();
        };

        auto* manageBtn = footRow->addChild(new StarlightIconButton(icons::Kind::Settings, i18n::tr("Manage", "\xe7\xae\xa1\xe7\x90\x86")));
        manageBtn->setSurfaceStyle(true);
        manageBtn->setTooltip(i18n::tr("Reanalyze samples or clear library index", "\xe9\x87\x8d\xe6\x96\xb0\xe5\x88\x86\xe6\x9e\x90\xe9\x87\x87\xe6\xa0\xb7\xe6\x88\x96\xe6\xb8\x85\xe7\xa9\xba\xe7\xb4\xa2\xe5\xbc\x95"));
        manageBtn->onClick = [this, manageBtn, stats]() {
            juce::PopupMenu menu;
            menu.addItem(1, i18n::tr("Reanalyze All Samples", "\xe9\x87\x8d\xe6\x96\xb0\xe5\x88\x86\xe6\x9e\x90\xe5\x85\xa8\xe9\x83\xa8\xe9\x87\x87\xe6\xa0\xb7"), stats.numFiles > 0);
            menu.addSeparator();
            menu.addItem(2, i18n::tr("Clear Library Index...", "\xe6\xb8\x85\xe7\xa9\xba\xe9\x87\x87\xe6\xa0\xb7\xe5\xba\x93\xe7\xb4\xa2\xe5\xbc\x95..."), stats.numFolders > 0);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(manageBtn),
                [this](int chosen) {
                    if (chosen == 1)
                    {
                        processor.reanalyzeLibrary();
                        refreshFromProcessor();
                    }
                    else if (chosen == 2)
                    {
                        // Explicit confirmation before clearing index (never deletes original audio files)
                        juce::AlertWindow::showOkCancelBox(
                            juce::MessageBoxIconType::WarningIcon,
                            i18n::tr("Clear Library Index", "\xe6\xb8\x85\xe7\xa9\xba\xe9\x87\x87\xe6\xa0\xb7\xe5\xba\x93\xe7\xb4\xa2\xe5\xbc\x95"),
                            i18n::tr("Unlink all folders from starlight? Your original audio files on disk will NOT be deleted.",
                                     "\xe7\xa1\xae\xe5\xae\x9a\xe8\xa6\x81\xe5\x8f\x96\xe6\xb6\x88\xe5\x85\xb3\xe8\x81\x94\xe6\x89\x80\xe6\x9c\x89\xe9\x87\x87\xe6\xa0\xb7\xe7\x9b\xae\xe5\xbd\x95\xe5\x90\x97\xef\xbc\x9f\xe6\x9c\xac\xe5\x9c\xb0\xe7\xa3\x81\xe7\x9b\x98\xe4\xb8\x8a\xe7\x9a\x84\xe5\x8e\x9f\xe5\xa7\x8b\xe9\x9f\xb3\xe9\xa2\x91\xe6\x96\x87\xe4\xbb\xb6\xe4\xb8\x8d\xe4\xbc\x9a\xe8\xa2\xab\xe5\x88\xa0\xe9\x99\xa4\xe3\x80\x82"),
                            i18n::tr("Clear Index", "\xe7\xa1\xae\xe8\xae\xa4\xe6\xb8\x85\xe7\xa9\xba"),
                            i18n::tr("Cancel", "\xe5\x8f\x96\xe6\xb6\x88"),
                            this,
                            juce::ModalCallbackFunction::create([this](int result) {
                                if (result == 1)
                                {
                                    processor.clearLibraryFolders();
                                    setTarget(target);
                                }
                            }));
                    }
                });
        };
    }
    else if (target.kind == InspectorTargetKind::Export)
    {
        addGroupHeading(i18n::tr("Offline Render", "\xe7\xa6\xbb\xe7\xba\xbf\xe6\xb8\xb2\xe6\x9f\x93"), 2);
        auto* wav2 = addItem(new juce::TextButton(i18n::tr("Export 2-Bar WAV (24-bit)", "\xe5\xaf\xbc\xe5\x87\xba 2 \xe5\xb0\x8f\xe8\x8a\x82 WAV (24-bit)")), 30, 6);
        styleButton(*wav2, true);
        wav2->onClick = [this]() {
            fileChooser = std::make_unique<juce::FileChooser>("Export starlight Collage WAV",
                juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile("starlight_collage.wav"), "*.wav");
            fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& fc) {
                    const auto f = fc.getResult();
                    if (f != juce::File{}) processor.exportCollageWavAsync(f, 2, nullptr);
                });
        };

        auto* midi2 = addItem(new juce::TextButton(i18n::tr("Export 2-Bar MIDI Events", "\xe5\xaf\xbc\xe5\x87\xba 2 \xe5\xb0\x8f\xe8\x8a\x82 MIDI \xe5\x88\x87\xe7\x89\x87\xe4\xba\x8b\xe4\xbb\xb6")), 28, 6);
        styleButton(*midi2, false);
        midi2->onClick = [this]() {
            fileChooser = std::make_unique<juce::FileChooser>("Export starlight Slice MIDI",
                juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile("starlight_slices.mid"), "*.mid");
            fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& fc) {
                    const auto f = fc.getResult();
                    if (f != juce::File{}) processor.exportCollageMidiAsync(f, 2, nullptr);
                });
        };

        auto* noteLbl = addItem(new juce::Label({}, "MIDI: Note = 36 + Lane*8 + (Slice%8). Slice events only."), 28, 6);
        noteLbl->setFont(theme::secondaryMetaFont());
        noteLbl->setColour(juce::Label::textColourId, theme::kTextMuted);
    }
}

void ContextualInspector::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour(theme::kSurfaceGlass);
    g.fillRoundedRectangle(b, tokens::kRadiusPanel);
    g.setColour(theme::kHairline);
    g.drawRoundedRectangle(b.reduced(0.5f), tokens::kRadiusPanel, 1.0f);

    juce::String heading;
    juce::Colour accent = theme::kAccent;
    switch (target.kind)
    {
        case InspectorTargetKind::CollisionRelay: heading = i18n::tr("Collision & Relay", "\xe7\xa2\xb0\xe6\x92\x9e\xe4\xb8\x8e\xe6\x8e\xa5\xe5\x8a\x9b"); break;
        case InspectorTargetKind::Lane:
            if (target.index >= 0 && target.index < kMaxLanes)
            {
                heading = theme::shortSourceName(state.lanes[static_cast<size_t>(target.index)].displayName, 200.0f);
                accent = theme::sourceColor(target.index);
            }
            break;
        case InspectorTargetKind::Lfo:
            heading = i18n::tr("Orbital LFO ", "\xe8\xbd\xa8\xe9\x81\x93 LFO ") + juce::String(target.index + 1);
            accent = (target.index == 0) ? theme::kLfo1Color : theme::kLfo2Color;
            break;
        case InspectorTargetKind::Library: heading = i18n::tr("Sample Library", "\xe9\x87\x87\xe6\xa0\xb7\xe5\xba\x93"); break;
        case InspectorTargetKind::Export:  heading = i18n::tr("Export Collage", "\xe5\xaf\xbc\xe5\x87\xba\xe5\x88\x87\xe7\x89\x87\xe5\xba\x8f\xe5\x88\x97"); break;
        case InspectorTargetKind::None:    break;
    }

    // Unified 40px Panel Header: accent bar, title, and close button all share centerline y = 20px
    const float headerH = static_cast<float>(tokens::kHeightPanelHeader);
    const float headerCy = headerH * 0.5f;
    g.setColour(accent);
    g.fillRoundedRectangle(tokens::kSpaceLGf, headerCy - 7.0f, 3.0f, 14.0f, 1.5f);

    const float titleX = tokens::kSpaceLGf + 3.0f + tokens::kSpaceSMf;
    const float titleW = b.getWidth() - titleX - static_cast<float>(tokens::kHeightCompactBtn) - tokens::kSpaceLGf - tokens::kSpaceSMf;
    theme::drawText(g, heading, juce::Rectangle<float>(titleX, 0.0f, std::max(24.0f, titleW), headerH),
                    theme::sectionTitleFont(), theme::kTextPrimary, juce::Justification::centredLeft, true, true);

    g.setColour(theme::kHairlineSubtle);
    g.drawHorizontalLine(tokens::kHeightPanelHeader, tokens::kSpaceLGf, b.getWidth() - tokens::kSpaceLGf);
}

void ContextualInspector::resized()
{
    const int headerH = tokens::kHeightPanelHeader; // 40px
    const int padX = tokens::kSpaceLG;              // 16px
    const int closeSz = tokens::kHeightCompactBtn;  // 28px
    closeBtn.setBounds(getWidth() - padX - closeSz, (headerH - closeSz) / 2, closeSz, closeSz);
    viewport.setBounds(0, headerH + tokens::kSpaceXS, getWidth(), std::max(40, getHeight() - headerH - tokens::kSpaceSM));

    int y = tokens::kSpaceXS;
    const int w = getWidth() - padX * 2;
    for (const auto& item : layoutItems)
    {
        y += item.topGap;
        item.comp->setBounds(padX, y, w, item.height);
        y += item.height;
    }
    contentHolder.setSize(getWidth(), std::max(y + tokens::kSpaceMD, viewport.getHeight()));
}

} // namespace starlight
