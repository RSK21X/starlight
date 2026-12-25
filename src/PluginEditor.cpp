#include "PluginEditor.h"
#include "ui/Icons.h"
#include "ui/Localization.h"
#include "ui/Theme.h"
#include "ui/UserPreferences.h"

namespace starlight
{

StarlightAudioProcessorEditor::StarlightAudioProcessorEditor(StarlightAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processor(p),
      quickLoadBtn(p),
      quickLoadPopover(p),
      organismCanvas(p),
      precisionMode(p),
      collageFlow(p),
      inspector(p)
{
    // Restore persisted Language (EN/ZH) and Theme (Dark/Light) on every startup
    prefs::loadAndApplyIfNeeded();
    lookAndFeel.refreshThemeColours();
    setLookAndFeel(&lookAndFeel);

    // Landscape window: default 1120 x 720, resizable, min 840 x 540
    setSize(1120, 720);
    setResizable(true, true);
    setResizeLimits(840, 540, 1920, 1200);
    setWantsKeyboardFocus(true);

    // Left: Library icon button + Quick Load split-button
    libraryBtn.setLabel(i18n::tr("Library", "\xe9\x87\x87\xe6\xa0\xb7\xe5\xba\x93"));
    libraryBtn.setTooltip(i18n::tr("Sample Library: add folders, auto-scan loops, batch load 1-8 sources", "\xe9\x87\x87\xe6\xa0\xb7\xe5\xba\x93\xef\xbc\x9a\xe6\xb7\xbb\xe5\x8a\xa0\xe7\x9b\xae\xe5\xbd\x95\xe3\x80\x81\xe8\x87\xaa\xe5\x8a\xa8\xe6\x89\xab\xe6\x8f\x8f Loop \xe5\xb9\xb6\xe6\x89\xb9\xe9\x87\x8f\xe5\x8a\xa0\xe8\xbd\xbd"));
    libraryBtn.onClick = [this]() {
        quickLoadPopover.setVisible(false);
        openInspectorForSnapshot({ InspectorTargetKind::Library, 0 });
    };
    addAndMakeVisible(libraryBtn);

    quickLoadBtn.onQuickLoadClicked = [this]() {
        quickLoadPopover.setVisible(false);
        processor.triggerQuickLoad();
        quickLoadBtn.refreshState();
    };
    quickLoadBtn.onTogglePopover = [this]() {
        const bool next = !quickLoadPopover.isVisible();
        if (next)
            quickLoadPopover.syncFromProcessor();
        quickLoadPopover.setVisible(next);
        if (next)
            quickLoadPopover.toFront(true);
    };
    addAndMakeVisible(quickLoadBtn);

    quickLoadPopover.onSettingsChanged = [this]() {
        quickLoadBtn.refreshState();
        if (inspector.isVisible() && inspector.getTarget().kind == InspectorTargetKind::Library)
            inspector.setTarget({ InspectorTargetKind::Library, 0 });
    };
    quickLoadPopover.onLayoutNeedsUpdate = [this]() { resized(); };
    quickLoadPopover.onDismissRequested = [this]() {
        quickLoadPopover.setVisible(false);
        repaint();
    };

    // Center: BPM draggable readout, Target Key, Transport Play/Stop, Relay Status Pill
    bpmSlider.setSliderStyle(juce::Slider::LinearBar);
    bpmSlider.setRange(40.0, 220.0, 0.5);
    bpmSlider.setValue(processor.getPreviewBpm(), juce::dontSendNotification);
    bpmSlider.setTextValueSuffix(" BPM");
    bpmSlider.setColour(juce::Slider::textBoxTextColourId, theme::kTextPrimary);
    bpmSlider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    bpmSlider.setTooltip("Tempo (drag horizontally to adjust preview BPM)");
    bpmSlider.onValueChange = [this]() { processor.setPreviewBpm(bpmSlider.getValue()); };
    addAndMakeVisible(bpmSlider);

    // Two separate Key controls: Root (C..B) + Mode (Maj / Min)
    for (int k = 0; k < 12; ++k)
        keySelector.addItem(musicalKeyName(k).data(), k + 1);
    keySelector.getProperties().set("technical", true);
    {
        const auto st = processor.getUiStateCopy();
        keySelector.setSelectedId(st.targetKey + 1, juce::dontSendNotification);
        keyModeBtn.setButtonText(st.targetKeyMode == KeyMode::Minor ? "Minor" : "Major");
    }
    keySelector.setTooltip(i18n::tr("Target Key Root (C-B)", "\xe7\x9b\xae\xe6\xa0\x87\xe8\xb0\x83\xe4\xb8\xbb\xe9\x9f\xb3 (C-B)"));
    keySelector.onChange = [this]() {
        const auto st = processor.getUiStateCopy();
        processor.setTargetKeyAndMode(keySelector.getSelectedId() - 1, st.targetKeyMode);
    };
    addAndMakeVisible(keySelector);

    keyModeBtn.getProperties().set("mono", false);
    keyModeBtn.setColour(juce::TextButton::buttonColourId, theme::kSurface);
    keyModeBtn.setColour(juce::TextButton::textColourOffId, theme::kTextPrimary);
    keyModeBtn.setTooltip(i18n::tr("Toggle Major / Minor (applies to Melodic & tonal Texture only)", "\xe5\x88\x87\xe6\x8d\xa2 Major / Minor\xef\xbc\x88\xe4\xbb\x85\xe4\xbd\x9c\xe7\x94\xa8\xe4\xba\x8e\xe6\x97\x8b\xe5\xbe\x8b\xe4\xb8\x8e\xe6\x9c\x89\xe8\xb0\x83\xe5\xbc\x8f\xe7\xba\xb9\xe7\x90\x86\xe9\x87\x87\xe6\xa0\xb7\xef\xbc\x89"));
    keyModeBtn.onClick = [this]() {
        const auto st = processor.getUiStateCopy();
        const auto nextMode = (st.targetKeyMode == KeyMode::Major) ? KeyMode::Minor : KeyMode::Major;
        processor.setTargetKeyAndMode(st.targetKey, nextMode);
        keyModeBtn.setButtonText(nextMode == KeyMode::Minor ? "Minor" : "Major");
    };
    addAndMakeVisible(keyModeBtn);

    playBtn.setTooltip("Play / Stop preview transport (Space)");
    playBtn.onClick = [this]() {
        const bool next = !processor.isPreviewPlaying();
        processor.setPreviewPlaying(next);
        playBtn.setToggleState(next, juce::dontSendNotification);
        playBtn.setIcon(next ? icons::Kind::Stop : icons::Kind::Play);
    };
    addAndMakeVisible(playBtn);

    relayStatusBtn.setButtonText("RELAY" + theme::middleDot() + "1/8");
    relayStatusBtn.getProperties().set("mono", true);
    relayStatusBtn.setColour(juce::TextButton::buttonColourId, theme::kSurface);
    relayStatusBtn.setColour(juce::TextButton::textColourOffId, theme::kAccent);
    relayStatusBtn.setTooltip("Open Relay & Collision Settings");
    relayStatusBtn.onClick = [this]() {
        quickLoadPopover.setVisible(false);
        openInspectorForSnapshot({ InspectorTargetKind::CollisionRelay, 0 });
    };
    addAndMakeVisible(relayStatusBtn);

    // Right: Icon-first Undo, Redo, Precision Mode, Reduced Motion
    undoBtn.setTooltip("Undo (Cmd+Z)");
    undoBtn.onClick = [this]() { processor.undo(); };
    addAndMakeVisible(undoBtn);

    redoBtn.setTooltip("Redo (Cmd+Shift+Z)");
    redoBtn.onClick = [this]() { processor.redo(); };
    addAndMakeVisible(redoBtn);

    precisionBtn.setTooltip("Toggle Precision Timeline Mode");
    precisionBtn.onClick = [this]() {
        setPrecisionModeForSnapshot(precisionBtn.getToggleState());
    };
    addAndMakeVisible(precisionBtn);

    motionBtn.setTooltip("Toggle Reduced Motion");
    motionBtn.onClick = [this]() {
        reducedMotion = motionBtn.getToggleState();
    };
    addAndMakeVisible(motionBtn);

    // Dark / Light theme toggle (persisted to disk)
    themeBtn.setIcon(theme::isLight() ? icons::Kind::Moon : icons::Kind::Sun);
    themeBtn.setTooltip(i18n::tr("Switch Dark / Light Theme", "\xe5\x88\x87\xe6\x8d\xa2\xe6\xb7\xb1\xe8\x89\xb2 / \xe6\xb5\x85\xe8\x89\xb2\xe4\xb8\xbb\xe9\xa2\x98"));
    themeBtn.onClick = [this]() {
        const auto next = theme::isLight() ? theme::Mode::Dark : theme::Mode::Light;
        theme::setMode(next);
        prefs::saveCurrentPreferences();
        applyThemeAndLanguage();
    };
    addAndMakeVisible(themeBtn);

    // EN / 中文 language toggle (persisted to disk)
    langBtn.setButtonText(i18n::isChinese() ? "EN" : juce::String::fromUTF8("\xe4\xb8\xad"));
    langBtn.setColour(juce::TextButton::buttonColourId, theme::kSurface);
    langBtn.setColour(juce::TextButton::textColourOffId, theme::kTextSecondary);
    langBtn.setTooltip("Switch UI Language (English / 中文)");
    langBtn.onClick = [this]() {
        const auto next = i18n::isChinese() ? i18n::Language::En : i18n::Language::Zh;
        i18n::setLanguage(next);
        prefs::saveCurrentPreferences();
        applyThemeAndLanguage();
    };
    addAndMakeVisible(langBtn);

    // Layers B, Precision, C, D
    addAndMakeVisible(organismCanvas);
    addChildComponent(precisionMode);
    addAndMakeVisible(collageFlow);
    addChildComponent(inspector);
    addChildComponent(quickLoadPopover);
#if defined(STARLIGHT_ENABLE_LAYOUT_DEBUG)
    addChildComponent(debugOverlay);
#endif

    organismCanvas.onTargetSelected = [this](InspectorTarget t) {
        quickLoadPopover.setVisible(false);
        inspector.setTarget(t);
        resized();
    };
    organismCanvas.onImportRequested = [this]() {
        openInspectorForSnapshot({ InspectorTargetKind::Library, 0 });
    };

    collageFlow.onExportClicked = [this]() {
        quickLoadPopover.setVisible(false);
        openInspectorForSnapshot({ InspectorTargetKind::Export, 0 });
    };
    collageFlow.onStepSelected = [this](int) {
        quickLoadPopover.setVisible(false);
    };

    inspector.onDismiss = [this]() {
        openInspectorForSnapshot({ InspectorTargetKind::None, -1 });
    };
    inspector.onOpenLoadConfig = [this]() {
        openInspectorForSnapshot({ InspectorTargetKind::None, -1 });
        setQuickLoadPopoverVisibleForSnapshot(true);
    };

    startTimerHz(30);
}

StarlightAudioProcessorEditor::~StarlightAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void StarlightAudioProcessorEditor::openInspectorForSnapshot(InspectorTarget target)
{
    inspector.setTarget(target);
    organismCanvas.setSelectedTarget(target);
    resized();
    repaint();
}

void StarlightAudioProcessorEditor::setPrecisionModeForSnapshot(bool enabled)
{
    inPrecisionMode = enabled;
    precisionBtn.setToggleState(enabled, juce::dontSendNotification);
    organismCanvas.setVisible(!inPrecisionMode);
    precisionMode.setVisible(inPrecisionMode);
    if (inPrecisionMode)
        inspector.setTarget({ InspectorTargetKind::None, -1 });
    resized();
    repaint();
}

void StarlightAudioProcessorEditor::setQuickLoadPopoverVisibleForSnapshot(bool visible)
{
    libraryBtn.setLabel(i18n::tr("Library", "\xe9\x87\x87\xe6\xa0\xb7\xe5\xba\x93"));
    langBtn.setButtonText(i18n::isChinese() ? "EN" : juce::String::fromUTF8("\xe4\xb8\xad"));
    const auto st = processor.getUiStateCopy();
    keyModeBtn.setButtonText(st.targetKeyMode == KeyMode::Minor ? "Minor" : "Major");
    relayStatusBtn.setButtonText((st.relay.relayEnabled ? i18n::tr("Relay", "\xe6\x8e\xa5\xe5\x8a\x9b") : i18n::tr("Poly", "\xe5\xa4\x8d\xe9\x9f\xb3"))
                                 + theme::middleDot() + juce::String(divisionLabel(st.relay.relayRate).data()));
    quickLoadBtn.refreshState();
    quickLoadPopover.syncFromProcessor();
    quickLoadPopover.setVisible(visible);
    if (visible)
        quickLoadPopover.toFront(true);
    resized();
    repaint();
}

void StarlightAudioProcessorEditor::setQuickLoadModeForSnapshot(LoadMode mode)
{
    quickLoadPopover.setModeForSnapshot(mode);
    setQuickLoadPopoverVisibleForSnapshot(true);
}

void StarlightAudioProcessorEditor::setQuickLoadPrefsForSnapshot(bool open)
{
    quickLoadPopover.setPreferencesOpenForSnapshot(open);
    setQuickLoadPopoverVisibleForSnapshot(true);
}

void StarlightAudioProcessorEditor::setThemeModeForSnapshot(theme::Mode mode)
{
    theme::setMode(mode);
    applyThemeAndLanguage();
}

void StarlightAudioProcessorEditor::applyThemeAndLanguage()
{
    lookAndFeel.refreshThemeColours();
    sendLookAndFeelChange();

    bpmSlider.setColour(juce::Slider::textBoxTextColourId, theme::kTextPrimary);
    keyModeBtn.setColour(juce::TextButton::buttonColourId, theme::kSurface);
    keyModeBtn.setColour(juce::TextButton::textColourOffId, theme::kTextPrimary);
    relayStatusBtn.setColour(juce::TextButton::buttonColourId, theme::kSurface);
    relayStatusBtn.setColour(juce::TextButton::textColourOffId, theme::kAccent);
    langBtn.setColour(juce::TextButton::buttonColourId, theme::kSurface);
    langBtn.setColour(juce::TextButton::textColourOffId, theme::kTextSecondary);

    themeBtn.setIcon(theme::isLight() ? icons::Kind::Moon : icons::Kind::Sun);
    themeBtn.setTooltip(i18n::tr("Switch Dark / Light Theme", "\xe5\x88\x87\xe6\x8d\xa2\xe6\xb7\xb1\xe8\x89\xb2 / \xe6\xb5\x85\xe8\x89\xb2\xe4\xb8\xbb\xe9\xa2\x98"));
    langBtn.setButtonText(i18n::isChinese() ? "EN" : juce::String::fromUTF8("\xe4\xb8\xad"));
    libraryBtn.setLabel(i18n::tr("Library", "\xe9\x87\x87\xe6\xa0\xb7\xe5\xba\x93"));
    const auto st = processor.getUiStateCopy();
    keyModeBtn.setButtonText(st.targetKeyMode == KeyMode::Minor ? "Minor" : "Major");
    relayStatusBtn.setButtonText((st.relay.relayEnabled ? i18n::tr("Relay", "\xe6\x8e\xa5\xe5\x8a\x9b") : i18n::tr("Poly", "\xe5\xa4\x8d\xe9\x9f\xb3"))
                                 + theme::middleDot() + juce::String(divisionLabel(st.relay.relayRate).data()));

    quickLoadBtn.refreshState();
    quickLoadBtn.repaint();
    quickLoadPopover.syncFromProcessor();
    inspector.refreshLanguage();
    collageFlow.repaint();
    organismCanvas.repaint();
    precisionMode.repaint();
    resized();
    repaint();
}

#if defined(STARLIGHT_ENABLE_LAYOUT_DEBUG)
void StarlightAudioProcessorEditor::setLayoutDebugOverlayForSnapshot(bool enabled)
{
    debugOverlay.setEnabledOverlay(enabled);
    if (enabled)
    {
        refreshLayoutDebugGuides();
        debugOverlay.toFront(false);
    }
    repaint();
}

void StarlightAudioProcessorEditor::refreshLayoutDebugGuides()
{
    std::vector<float> centers;
    centers.push_back(static_cast<float>(tokens::kHeightToolbar) * 0.5f); // Top Toolbar centerline
    centers.push_back(static_cast<float>(collageFlow.getY()) + tokens::kSpaceSMf + 12.0f); // Slice Sequence header

    std::vector<LayoutDebugOverlay::ColumnGuide> guides;
    if (quickLoadPopover.isVisible())
    {
        const auto origin = quickLoadPopover.getPosition().toFloat();
        centers.push_back(origin.y + tokens::kSpaceLGf + static_cast<float>(tokens::kHeightControl) * 0.5f);
        auto popGuides = quickLoadPopover.getCustomMixColumnGuides();
        for (auto& g : popGuides)
        {
            g.x += origin.x;
            g.yTop += origin.y;
            g.yBottom += origin.y;
            guides.push_back(g);
        }
    }
    if (inspector.isVisible())
    {
        const auto origin = inspector.getPosition().toFloat();
        centers.push_back(origin.y + static_cast<float>(tokens::kHeightPanelHeader) * 0.5f);
    }

    debugOverlay.setCenterLines(std::move(centers));
    debugOverlay.setColumnGuides(std::move(guides));
}
#endif

void StarlightAudioProcessorEditor::timerCallback()
{
    if (!isShowing())
        return;

    const auto stateCopy = processor.getUiStateCopy();
    const auto& tel = processor.getTelemetry();

    const int curActiveLanes = processor.getActiveLaneCount();
    if (curActiveLanes != lastActiveLaneCount)
    {
        lastActiveLaneCount = curActiveLanes;
        repaint(0, 0, getWidth(), 48); // Keep toolbar N/8 badge 100% synced
    }

    const double curBpm = processor.getPreviewBpm();
    if (!bpmSlider.isMouseButtonDown() && std::abs(bpmSlider.getValue() - curBpm) > 0.1)
        bpmSlider.setValue(curBpm, juce::dontSendNotification);

    if (keySelector.getSelectedId() != stateCopy.targetKey + 1)
        keySelector.setSelectedId(stateCopy.targetKey + 1, juce::dontSendNotification);
    const auto modeLabel = stateCopy.targetKeyMode == KeyMode::Minor ? juce::String("Minor") : juce::String("Major");
    if (keyModeBtn.getButtonText() != modeLabel)
        keyModeBtn.setButtonText(modeLabel);

    const bool playing = tel.isPlaying.load(std::memory_order_relaxed);
    playBtn.setToggleState(playing, juce::dontSendNotification);
    playBtn.setIcon(playing ? icons::Kind::Stop : icons::Kind::Play);

    const auto effDiv = static_cast<DivisionId>(tel.effectiveDivision.load(std::memory_order_relaxed));
    juce::String relayTxt = (stateCopy.relay.relayEnabled ? i18n::tr("Relay", "\xe6\x8e\xa5\xe5\x8a\x9b") : i18n::tr("Poly", "\xe5\xa4\x8d\xe9\x9f\xb3"))
                          + theme::middleDot()
                          + juce::String(divisionLabel(effDiv).data());
    relayStatusBtn.setButtonText(relayTxt);

    undoBtn.setEnabled(processor.canUndo());
    redoBtn.setEnabled(processor.canRedo());
    quickLoadBtn.refreshState();

    if (inPrecisionMode)
    {
        precisionMode.updateSnapshot(stateCopy);
        precisionMode.repaint();
    }
    else
    {
        organismCanvas.updateSnapshot(stateCopy, 1.0f / 30.0f, reducedMotion);
        organismCanvas.repaint();
    }

    collageFlow.updateSnapshot(stateCopy);
    collageFlow.repaint();

    if (inspector.isVisible())
    {
        if (inspector.getTarget().kind == InspectorTargetKind::Library
            || inspector.getTarget().kind == InspectorTargetKind::Lfo)
            inspector.refreshFromProcessor();
    }
    if (quickLoadPopover.isVisible())
        quickLoadPopover.repaint();
}

bool StarlightAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::spaceKey)
    {
        processor.setPreviewPlaying(!processor.isPreviewPlaying());
        return true;
    }
    if (key.getTextCharacter() == 'c' || key.getTextCharacter() == 'C')
    {
        processor.triggerGlobalCollision();
        return true;
    }
    if (key.getModifiers().isCommandDown() && (key.getTextCharacter() == 'z' || key.getTextCharacter() == 'Z'))
    {
        if (key.getModifiers().isShiftDown())
            processor.redo();
        else
            processor.undo();
        return true;
    }
    return false;
}

void StarlightAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(theme::kCanvasBg);

    // Layer A — Lightweight Borderless Global Toolbar (48px, 32px controls centered on y=24)
    const float topH = static_cast<float>(tokens::kHeightToolbar);
    g.setColour(theme::kCanvasBg);
    g.fillRect(0.0f, 0.0f, static_cast<float>(getWidth()), topH);
    g.setColour(theme::kHairlineSubtle);
    g.drawHorizontalLine(tokens::kHeightToolbar, tokens::kSpaceLGf, static_cast<float>(getWidth()) - tokens::kSpaceLGf);

    // Lowercase starlight wordmark (Inter Bold 22, optically centered on toolbar centerline)
    theme::drawText(g, "starlight", wordmarkBounds.toFloat().translated(0.0f, -1.0f),
                    theme::wordmarkFont(), theme::kTextPrimary, juce::Justification::centredLeft, false);

    // Active source count badge beside Library button (Inter Tabular 14)
    const int nActive = processor.getActiveLaneCount();
    theme::drawText(g, juce::String(nActive) + "/8", countBadgeBounds.toFloat(),
                    theme::numericFont(), nActive > 0 ? theme::kAccent : theme::kTextMuted,
                    juce::Justification::centred, false);
}

void StarlightAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
    auto topBarRect = area.removeFromTop(tokens::kHeightToolbar).reduced(tokens::kSpaceLG, 0);
    layout::HorizontalRow row(topBarRect);

    // Left group: starlight | Library | N/8 | Random Load (unified 32px height, shared centerline)
    const bool compact = (getWidth() < 980);
    wordmarkBounds = row.takeLeft(compact ? 84 : 96, tokens::kHeightControl);
    row.gapLeft(compact ? tokens::kSpaceSM : tokens::kSpaceMD);

    const int libW = compact ? 70 : 88;
    libraryBtn.setBounds(row.takeLeft(libW, tokens::kHeightControl));
    row.gapLeft(tokens::kSpaceXS);

    countBadgeBounds = row.takeLeft(compact ? 30 : 36, tokens::kHeightControl);
    row.gapLeft(compact ? tokens::kSpaceXS : tokens::kSpaceSM);

    const int loadW = compact ? (i18n::isChinese() ? 98 : 92) : (i18n::isChinese() ? 116 : 104);
    quickLoadBtn.setBounds(row.takeLeft(loadW, tokens::kHeightControl));

    // Right group: Undo | Redo | Precision | Motion | Theme | Language (unified 32px height)
    const int iconBtnW = compact ? 26 : 32;
    langBtn.setBounds(row.takeRight(compact ? 30 : 36, tokens::kHeightControl));
    row.gapRight(tokens::kSpaceXS);
    themeBtn.setBounds(row.takeRight(iconBtnW, tokens::kHeightControl));
    row.gapRight(compact ? tokens::kSpaceXS : tokens::kSpaceSM);
    motionBtn.setBounds(row.takeRight(iconBtnW, tokens::kHeightControl));
    row.gapRight(tokens::kSpaceXS);
    precisionBtn.setBounds(row.takeRight(iconBtnW, tokens::kHeightControl));
    row.gapRight(compact ? tokens::kSpaceXS : tokens::kSpaceMD);
    redoBtn.setBounds(row.takeRight(iconBtnW, tokens::kHeightControl));
    row.gapRight(tokens::kSpaceXS);
    undoBtn.setBounds(row.takeRight(iconBtnW, tokens::kHeightControl));

    // Center technical cluster: BPM | Key | Scale | Play | Playback Mode (unified 32px height)
    const int bpmW   = compact ? 76 : 96;
    const int keyW   = compact ? 48 : 56;
    const int modeW  = compact ? 54 : 64;
    const int playW  = compact ? 28 : 32;
    const int relayW = compact ? 84 : 112;
    const int gSmall = tokens::kSpaceXS;
    const int gMed   = compact ? tokens::kSpaceXS : tokens::kSpaceSM;
    const int gGrp   = compact ? tokens::kSpaceSM : tokens::kSpaceMD;
    const int clusterW = bpmW + gMed + keyW + gSmall + modeW + gGrp + playW + gMed + relayW;

    const int leftMin  = row.getLeftX() + gMed;
    const int rightMax = row.getRightX() - gMed;
    const int cx = std::clamp(leftMin + std::max(0, (rightMax - leftMin - clusterW) / 2),
                              leftMin, std::max(leftMin, rightMax - clusterW));

    int x = cx;
    bpmSlider.setBounds(layout::centerVertically(topBarRect, x, bpmW, tokens::kHeightControl));
    x += bpmW + gMed;
    keySelector.setBounds(layout::centerVertically(topBarRect, x, keyW, tokens::kHeightControl));
    x += keyW + gSmall;
    keyModeBtn.setBounds(layout::centerVertically(topBarRect, x, modeW, tokens::kHeightControl));
    x += modeW + gGrp;
    playBtn.setBounds(layout::centerVertically(topBarRect, x, playW, tokens::kHeightControl));
    x += playW + gMed;
    relayStatusBtn.setBounds(layout::centerVertically(topBarRect, x, relayW, tokens::kHeightControl));

    // Fixed logical-pixel Load Configuration Popover (clamped only if window is very small)
    const int popW = std::min(quickLoadPopover.getDesiredWidth(), getWidth() - tokens::kSpaceLG * 2);
    const int popH = std::min(quickLoadPopover.getDesiredHeight(), getHeight() - tokens::kHeightToolbar - tokens::kSpaceLG * 2);
    const int popX = std::clamp(quickLoadBtn.getX(), tokens::kSpaceLG, std::max(tokens::kSpaceLG, getWidth() - popW - tokens::kSpaceLG));
    quickLoadPopover.setBounds(popX, tokens::kHeightToolbar + tokens::kSpaceXS, popW, popH);

    // Layer C — Continuous Slice Sequence & Variations at bottom
    const int flowH = std::clamp(area.getHeight() / 5, 112, 136);
    collageFlow.setBounds(area.removeFromBottom(flowH));

    // Layer B — Sonic Organism Canvas or Precision Mode
    organismCanvas.setBounds(area);
    precisionMode.setBounds(area);

    // Layer D — Content-driven Floating Contextual Inspector (fixed logical width, no font-distorting uiScale)
    const int inspW = std::min(304, std::max(264, area.getWidth() / 3));
    const int inspH = inspector.getDesiredHeight(area.getHeight() - tokens::kSpaceLG * 2);
    inspector.setBounds(area.getRight() - inspW - tokens::kSpaceLG, area.getY() + tokens::kSpaceMD, inspW, inspH);
    const float gentleShift = inspector.isVisible() ? std::min(112.0f, static_cast<float>(inspW) * 0.36f) : 0.0f;
    organismCanvas.setInspectorRightInset(gentleShift);

#if defined(STARLIGHT_ENABLE_LAYOUT_DEBUG)
    debugOverlay.setBounds(getLocalBounds());
    if (debugOverlay.isVisible())
        refreshLayoutDebugGuides();
#endif
}

} // namespace starlight
