#include "ui/QuickLoadControl.h"
#include "ui/Localization.h"

namespace starlight
{

namespace
{
juce::String sampleTypeShortLabel(QuickLoadTypeFilter tf)
{
    switch (tf)
    {
        case QuickLoadTypeFilter::Loops:    return "Loop";
        case QuickLoadTypeFilter::Phrases:  return "Phrase";
        case QuickLoadTypeFilter::OneShots: return "One-shot";
        case QuickLoadTypeFilter::Any:
        default:                            return i18n::tr("Any", "\xe5\x85\xa8\xe9\x83\xa8");
    }
}

juce::String mixCategoryLabel(int rowIdx)
{
    switch (rowIdx)
    {
        case 0:  return i18n::tr("Melodic", "\xe6\x97\x8b\xe5\xbe\x8b");
        case 1:  return i18n::tr("Drums", "\xe9\xbc\x93\xe7\xbb\x84");
        case 2:  return i18n::tr("Texture", "\xe7\xba\xb9\xe7\x90\x86");
        default: return "FX";
    }
}
} // namespace

// ============================================================================
// QuickLoadSplitButton
// ============================================================================
QuickLoadSplitButton::QuickLoadSplitButton(StarlightAudioProcessor& proc)
    : processor(proc)
{
    refreshState();
}

void QuickLoadSplitButton::refreshState()
{
    const auto stats = processor.getLibraryStats();
    auto nextStatus = processor.getQuickLoadStatus();
    if (stats.numFiles == 0 && nextStatus != QuickLoadStatus::Preparing)
        nextStatus = QuickLoadStatus::Unavailable;
    else if (stats.numFiles > 0 && nextStatus == QuickLoadStatus::Unavailable)
        nextStatus = QuickLoadStatus::Ready;

    if (nextStatus == QuickLoadStatus::Preparing)
        spinPhase += 0.25f;

    juce::String tip;
    if (nextStatus == QuickLoadStatus::Unavailable)
        tip = i18n::tr("Link a sample folder in Library to enable Load", "\xe8\xaf\xb7\xe5\x85\x88\xe5\x9c\xa8\xe9\x87\x87\xe6\xa0\xb7\xe5\xba\x93\xe4\xb8\xad\xe5\x85\xb3\xe8\x81\x94\xe6\x9c\xac\xe5\x9c\xb0\xe7\x9b\xae\xe5\xbd\x95");
    else if (nextStatus == QuickLoadStatus::Queued)
        tip = i18n::tr("Next combination queued for the next bar boundary", "\xe6\x96\xb0\xe7\xbb\x84\xe5\x90\x88\xe5\xb7\xb2\xe6\x8e\x92\xe9\x98\x9f\xef\xbc\x8c\xe5\xb0\x86\xe5\x9c\xa8\xe4\xb8\x8b\xe4\xb8\x80\xe5\xb0\x8f\xe8\x8a\x82\xe8\xbe\xb9\xe7\x95\x8c\xe6\x97\xa0\xe7\xbc\x9d\xe5\x88\x87\xe6\x8d\xa2");
    else if (nextStatus == QuickLoadStatus::Error)
        tip = processor.getQuickLoadMessage();
    else
        tip = formatLoadConfigTooltip(processor.getQuickLoadSettings());

    if (tip != lastTooltip)
    {
        lastTooltip = tip;
        setTooltip(tip);
    }

    if (nextStatus != status || nextStatus == QuickLoadStatus::Preparing)
    {
        status = nextStatus;
        repaint();
    }
}

void QuickLoadSplitButton::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced(0.5f);
    const float sx = splitX();
    const bool disabled = (status == QuickLoadStatus::Unavailable);

    auto bg = disabled ? theme::kSurface
            : (status == QuickLoadStatus::Error ? theme::kWarning
            : (status == QuickLoadStatus::Queued ? theme::kAccent.darker(0.12f) : theme::kAccent));
    if (!disabled && downPrimary)
        bg = bg.darker(0.14f);
    else if (!disabled && hoverPrimary)
        bg = bg.brighter(0.06f);

    g.setColour(bg);
    g.fillRoundedRectangle(b, tokens::kRadiusStandard);

    if (hoverChevron)
    {
        g.setColour(theme::kCanvasBg.withAlpha(disabled ? 0.18f : 0.10f));
        g.fillRoundedRectangle(juce::Rectangle<float>(sx, b.getY(), b.getRight() - sx, b.getHeight()), tokens::kRadiusStandard);
    }

    const auto fg = disabled ? theme::kTextMuted : theme::kCanvasBg;

    g.setColour(fg.withAlpha(0.22f));
    g.drawLine(sx, b.getY() + 6.0f, sx, b.getBottom() - 6.0f, 1.0f);

    auto iconRect = juce::Rectangle<float>(b.getX() + tokens::kSpaceSMf, b.getCentreY() - tokens::kIconStandard * 0.5f,
                                           tokens::kIconStandard, tokens::kIconStandard);
    if (status == QuickLoadStatus::Preparing)
    {
        juce::Path arc;
        arc.addCentredArc(iconRect.getCentreX(), iconRect.getCentreY(), 5.5f, 5.5f, 0.0f, spinPhase, spinPhase + 3.6f, true);
        g.setColour(fg);
        g.strokePath(arc, juce::PathStrokeType(1.6f));
    }
    else
    {
        icons::drawIcon(g, icons::Kind::Shuffle, iconRect, fg, 1.6f);
    }

    juce::String label = i18n::tr("Load", "\xe9\x9a\x8f\xe6\x9c\xba\xe5\x8a\xa0\xe8\xbd\xbd");
    if (status == QuickLoadStatus::Preparing)      label = i18n::tr("Load...", "\xe5\x8a\xa0\xe8\xbd\xbd\xe4\xb8\xad...");
    else if (status == QuickLoadStatus::Queued)    label = i18n::tr("Queued", "\xe5\xb7\xb2\xe6\x8e\x92\xe9\x98\x9f");
    else if (status == QuickLoadStatus::Completed) label = i18n::tr("Loaded", "\xe5\xb7\xb2\xe6\x9b\xb4\xe6\x96\xb0");
    else if (status == QuickLoadStatus::Error)     label = i18n::tr("Retry", "\xe9\x87\x8d\xe8\xaf\x95");

    const float textX = iconRect.getRight() + tokens::kSpaceXSf + 2.0f;
    theme::drawText(g, label,
                    juce::Rectangle<float>(textX, b.getY(), std::max(10.0f, sx - textX - tokens::kSpaceXSf), b.getHeight()),
                    theme::buttonFont(), fg, juce::Justification::centredLeft, true, true);

    icons::drawIcon(g, icons::Kind::ChevronDown,
                    juce::Rectangle<float>(sx + (b.getRight() - sx - tokens::kIconSmall) * 0.5f,
                                           b.getCentreY() - tokens::kIconSmall * 0.5f,
                                           tokens::kIconSmall, tokens::kIconSmall),
                    disabled ? theme::kTextSecondary : fg, 1.55f);
}

void QuickLoadSplitButton::mouseMove(const juce::MouseEvent& e)
{
    const bool p = e.position.x < splitX();
    if (p != hoverPrimary || (!p) != hoverChevron)
    {
        hoverPrimary = p;
        hoverChevron = !p;
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        repaint();
    }
}

void QuickLoadSplitButton::mouseExit(const juce::MouseEvent&)
{
    hoverPrimary = false;
    hoverChevron = false;
    downPrimary = false;
    repaint();
}

void QuickLoadSplitButton::mouseDown(const juce::MouseEvent& e)
{
    if (e.position.x >= splitX())
    {
        if (onTogglePopover)
            onTogglePopover();
        return;
    }

    if (status == QuickLoadStatus::Unavailable)
    {
        if (onTogglePopover)
            onTogglePopover();
        return;
    }

    downPrimary = true;
    repaint();
    if (onQuickLoadClicked)
        onQuickLoadClicked();
}

void QuickLoadSplitButton::mouseUp(const juce::MouseEvent&)
{
    downPrimary = false;
    repaint();
}

// ============================================================================
// QuickLoadPopover (Mode A: Quick Load | Mode B: Custom Mix | Gear: Preferences)
// ============================================================================
QuickLoadPopover::QuickLoadPopover(StarlightAudioProcessor& proc)
    : processor(proc),
      poolSelector(QuickLoadPool::All, [this](QuickLoadPool p) {
          settings.pool = p;
          applySettings(settings);
      }),
      typeSelector(QuickLoadTypeFilter::Loops, [this](QuickLoadTypeFilter tf) {
          settings.typeFilter = tf;
          applySettings(settings);
      }),
      countSelector(4, [this](int c) {
          settings.sourceCount = c;
          applySettings(settings);
      })
{
    addAndMakeVisible(poolSelector);
    addAndMakeVisible(typeSelector);
    addAndMakeVisible(countSelector);

    gearBtn.setTooltip(i18n::tr("Loading Preferences", "\xe5\x8a\xa0\xe8\xbd\xbd\xe5\x81\x8f\xe5\xa5\xbd\xe8\xae\xbe\xe7\xbd\xae"));
    gearBtn.onClick = [this]() {
        prefsOpen = gearBtn.getToggleState();
        syncFromProcessor();
        if (onLayoutNeedsUpdate) onLayoutNeedsUpdate();
        repaint();
    };
    addAndMakeVisible(gearBtn);

    preserveFrozenToggle.onClick = [this]() {
        settings.preserveFrozen = preserveFrozenToggle.getToggleState();
        applySettings(settings);
    };
    addAndMakeVisible(preserveFrozenToggle);

    avoidRecentToggle.onClick = [this]() {
        settings.avoidRecent = avoidRecentToggle.getToggleState();
        applySettings(settings);
    };
    addAndMakeVisible(avoidRecentToggle);

    syncFromProcessor();
    setVisible(false);
}

void QuickLoadPopover::applySettings(const QuickLoadSettings& next)
{
    settings = next;
    processor.setQuickLoadSettings(settings);
    counts = processor.getFilterCountsSnapshot();
    validation = processor.validateLoadConfig(settings);
    poolSelector.setCategoryCounts(counts.categoryCounts);
    typeSelector.setTypeCounts(counts.typeCounts);
    if (onSettingsChanged) onSettingsChanged();
    repaint();
}

void QuickLoadPopover::syncFromProcessor()
{
    settings = processor.getQuickLoadSettings();
    counts = processor.getFilterCountsSnapshot();
    validation = processor.validateLoadConfig(settings);

    poolSelector.setPool(settings.pool);
    poolSelector.setCategoryCounts(counts.categoryCounts);
    typeSelector.setTypeFilter(settings.typeFilter);
    typeSelector.setTypeCounts(counts.typeCounts);
    countSelector.setCount(settings.sourceCount);

    gearBtn.setToggleState(prefsOpen, juce::dontSendNotification);
    preserveFrozenToggle.setButtonText(i18n::tr("Preserve Frozen Sources", "\xe4\xbf\x9d\xe7\x95\x99\xe9\x94\x81\xe5\xae\x9a\xe5\xa3\xb0\xe6\xba\x90"));
    avoidRecentToggle.setButtonText(i18n::tr("Avoid Recent Samples", "\xe4\xbc\x98\xe5\x85\x88\xe4\xbd\xbf\xe7\x94\xa8\xe8\xbf\x91\xe6\x9c\x9f\xe6\x9c\xaa\xe5\x8a\xa0\xe8\xbd\xbd\xe7\x9a\x84\xe9\x87\x87\xe6\xa0\xb7"));
    preserveFrozenToggle.setToggleState(settings.preserveFrozen, juce::dontSendNotification);
    avoidRecentToggle.setToggleState(settings.avoidRecent, juce::dontSendNotification);

    const bool showQuick = !prefsOpen && (settings.mode == LoadMode::QuickLoad);
    poolSelector.setVisible(showQuick);
    typeSelector.setVisible(showQuick);
    countSelector.setVisible(showQuick);
    preserveFrozenToggle.setVisible(prefsOpen);
    avoidRecentToggle.setVisible(prefsOpen);

    resized();
    repaint();
}

void QuickLoadPopover::setUiScale(float)
{
    // Fixed logical-pixel Design System (no arbitrary panel rescaling that breaks typography ratio)
    uiScale = 1.0f;
}

int QuickLoadPopover::getDesiredWidth() const noexcept
{
    return 384;
}

int QuickLoadPopover::getDesiredHeight() const noexcept
{
    if (prefsOpen)
        return 172;
    if (settings.mode == LoadMode::CustomMix)
        return 384;
    return 364;
}

void QuickLoadPopover::setModeForSnapshot(LoadMode mode)
{
    prefsOpen = false;
    settings.mode = mode;
    processor.setQuickLoadSettings(settings);
    syncFromProcessor();
    if (onLayoutNeedsUpdate) onLayoutNeedsUpdate();
}

void QuickLoadPopover::setPreferencesOpenForSnapshot(bool open)
{
    prefsOpen = open;
    syncFromProcessor();
    if (onLayoutNeedsUpdate) onLayoutNeedsUpdate();
}

std::vector<LayoutDebugOverlay::ColumnGuide> QuickLoadPopover::getCustomMixColumnGuides() const
{
    std::vector<LayoutDebugOverlay::ColumnGuide> guides;
    if (prefsOpen || settings.mode != LoadMode::CustomMix)
        return guides;

    const auto r0 = mixRowRect(0);
    const auto r3 = mixRowRect(3);
    const auto cols = layout::CustomMixColumns::compute(r0);
    const float yTop = r0.getY();
    const float yBot = r3.getBottom();

    guides.push_back({ cols.icon.getX(), yTop, yBot });
    guides.push_back({ cols.name.getX(), yTop, yBot });
    guides.push_back({ cols.sampleType.getX(), yTop, yBot });
    guides.push_back({ cols.minusBtn.getX(), yTop, yBot });
    guides.push_back({ cols.count.getX(), yTop, yBot });
    guides.push_back({ cols.plusBtn.getX(), yTop, yBot });
    return guides;
}

juce::Rectangle<float> QuickLoadPopover::modeTabRect() const
{
    const float pad = tokens::kSpaceLGf;
    const float gearW = static_cast<float>(tokens::kHeightControl);
    return { pad, pad, static_cast<float>(getWidth()) - pad * 2.0f - gearW - tokens::kSpaceSMf,
             static_cast<float>(tokens::kHeightControl) };
}

juce::Rectangle<float> QuickLoadPopover::primaryLoadRect() const
{
    const float pad = tokens::kSpaceLGf;
    const float h = static_cast<float>(tokens::kHeightPrimaryAction);
    return { pad, static_cast<float>(getHeight()) - pad - h, static_cast<float>(getWidth()) - pad * 2.0f, h };
}

juce::Rectangle<float> QuickLoadPopover::mixRowRect(int rowIdx) const
{
    const float pad = tokens::kSpaceLGf;
    const float startY = 120.0f;
    const float rowH = static_cast<float>(tokens::kHeightListRow);
    const float gap = tokens::kSpaceSMf;
    return { pad, startY + static_cast<float>(rowIdx) * (rowH + gap),
             static_cast<float>(getWidth()) - pad * 2.0f, rowH };
}

juce::Rectangle<float> QuickLoadPopover::mixTypePillRect(int rowIdx) const
{
    return layout::CustomMixColumns::compute(mixRowRect(rowIdx)).sampleType;
}

juce::Rectangle<float> QuickLoadPopover::mixMinusRect(int rowIdx) const
{
    return layout::CustomMixColumns::compute(mixRowRect(rowIdx)).minusBtn;
}

juce::Rectangle<float> QuickLoadPopover::mixPlusRect(int rowIdx) const
{
    return layout::CustomMixColumns::compute(mixRowRect(rowIdx)).plusBtn;
}

void QuickLoadPopover::paintPrimaryLoadButton(juce::Graphics& g, juce::Rectangle<float> r)
{
    const int reqTotal = settings.requestedTotalCount();
    const bool enabled = validation.canLoad && reqTotal > 0;
    auto bg = enabled ? (hoverLoadBtn ? theme::kAccent.brighter(0.06f) : theme::kAccent)
                      : theme::kSurfaceElevated;
    g.setColour(bg);
    g.fillRoundedRectangle(r, tokens::kRadiusStandard);

    const auto fg = enabled ? theme::kCanvasBg : theme::kTextMuted;
    const juce::String lbl = i18n::isChinese()
        ? (juce::String::fromUTF8("\xe9\x9a\x8f\xe6\x9c\xba\xe5\x8a\xa0\xe8\xbd\xbd ") + juce::String(reqTotal) + juce::String::fromUTF8(" \xe4\xb8\xaa"))
        : ("Load " + juce::String(reqTotal) + (reqTotal == 1 ? " Sample" : " Samples"));

    const float textW = typography::Fonts::instance().measureTextWidth(lbl, theme::buttonFont(), true);
    const float iconSize = tokens::kIconStandard;
    const float gap = tokens::kSpaceSMf;
    const float totalW = iconSize + gap + textW;
    const float startX = r.getCentreX() - totalW * 0.5f;

    icons::drawIcon(g, icons::Kind::Shuffle,
                    juce::Rectangle<float>(startX, r.getCentreY() - iconSize * 0.5f, iconSize, iconSize),
                    fg, 1.65f);
    theme::drawText(g, lbl,
                    juce::Rectangle<float>(startX + iconSize + gap, r.getY(), textW + 8.0f, r.getHeight()),
                    theme::buttonFont(), fg, juce::Justification::centredLeft, false, true);
}

void QuickLoadPopover::paintQuickLoad(juce::Graphics& g, float pad, float w)
{
    // Section label above Sound Category
    const auto catTitle = i18n::tr("Sound Category", "\xe5\xa3\xb0\xe9\x9f\xb3\xe5\x88\x86\xe7\xb1\xbb");
    theme::drawText(g, catTitle, juce::Rectangle<float>(pad, 60.0f, w, 16.0f),
                    theme::secondaryMetaFont(), theme::kTextSecondary, juce::Justification::centredLeft, false);

    // Matching Summary right below Sample Type
    const float sumY = static_cast<float>(typeSelector.getBottom()) + tokens::kSpaceSMf;
    const auto summary = formatMatchingSummaryText(counts, settings);
    const auto unusedNote = formatUnusedSecondaryText(counts, settings);

    theme::drawText(g, summary, juce::Rectangle<float>(pad, sumY, w * 0.68f, 20.0f),
                    theme::statusMessageFont(), counts.totalMatching > 0 ? theme::kTextPrimary : theme::kWarning,
                    juce::Justification::centredLeft, true);

    if (unusedNote.isNotEmpty())
    {
        theme::drawText(g, unusedNote, juce::Rectangle<float>(pad + w * 0.55f, sumY, w * 0.45f, 20.0f),
                        theme::secondaryMetaFont(), theme::kTextMuted, juce::Justification::centredRight, true);
    }

    // Inline warning (frozen conflict or insufficient samples) above primary Load button
    if (validation.hasWarning && validation.warningMessage.isNotEmpty())
    {
        const float warnY = primaryLoadRect().getY() - 24.0f;
        theme::drawText(g, validation.warningMessage, juce::Rectangle<float>(pad, warnY, w, 16.0f),
                        theme::statusMessageFont(), validation.canLoad ? theme::kTextSecondary : theme::kWarning,
                        juce::Justification::centredLeft, true);
    }

    paintPrimaryLoadButton(g, primaryLoadRect());
}

void QuickLoadPopover::paintCustomMix(juce::Graphics& g, float pad, float w)
{
    const int total = settings.customMix.totalQuantity();

    // 1. Visual Composition Preview (up to 8 miniature organic sound objects in category colors)
    const float prevY = 56.0f;
    const auto totalStr = i18n::isChinese()
        ? (juce::String::fromUTF8("\xe5\xb7\xb2\xe5\x88\x86\xe9\x85\x8d ") + juce::String(total) + juce::String::fromUTF8(" / 8 \xe4\xb8\xaa\xe5\xa3\xb0\xe6\xba\x90"))
        : (juce::String(total) + " / 8 Sources");
    theme::drawText(g, totalStr, juce::Rectangle<float>(pad, prevY, w, 16.0f),
                    theme::secondaryMetaFont(), total > 0 ? theme::kTextSecondary : theme::kWarning,
                    juce::Justification::centredLeft, false);

    auto prevBar = juce::Rectangle<float>(pad, prevY + 20.0f, w, static_cast<float>(tokens::kHeightControl));
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(prevBar, tokens::kRadiusStandard);

    std::array<int, 8> slotCat { -1, -1, -1, -1, -1, -1, -1, -1 };
    int idx = 0;
    for (int r = 0; r < 4; ++r)
    {
        const int q = settings.customMix.categories[static_cast<size_t>(r)].quantity;
        for (int k = 0; k < q && idx < 8; ++k)
            slotCat[static_cast<size_t>(idx++)] = r + 1;
    }

    const float cellW = (prevBar.getWidth() - tokens::kSpaceMDf) / 8.0f;
    const float cy = prevBar.getCentreY();
    for (int i = 0; i < 8; ++i)
    {
        const float cx = prevBar.getX() + 6.0f + (static_cast<float>(i) + 0.5f) * cellW;
        const int catIdx = slotCat[static_cast<size_t>(i)];
        const float r = (catIdx > 0) ? 7.5f : 5.5f;

        juce::Path orb;
        constexpr int pts = 16;
        for (int k = 0; k < pts; ++k)
        {
            const float a = static_cast<float>(k) * (juce::MathConstants<float>::twoPi / static_cast<float>(pts));
            const float wobble = 1.0f + 0.09f * std::sin(a * 3.0f + static_cast<float>(i) * 0.9f);
            const float px = cx + std::cos(a) * r * wobble;
            const float py = cy + std::sin(a) * r * wobble;
            if (k == 0) orb.startNewSubPath(px, py);
            else orb.lineTo(px, py);
        }
        orb.closeSubPath();

        if (catIdx > 0)
        {
            const auto col = CategoryGlyphSelector::categoryAccent(catIdx);
            g.setColour(col.withAlpha(0.24f));
            g.fillEllipse(cx - r - 2.0f, cy - r - 2.0f, (r + 2.0f) * 2.0f, (r + 2.0f) * 2.0f);
            g.setColour(col);
            g.fillPath(orb);
        }
        else
        {
            g.setColour(theme::kHairline);
            g.strokePath(orb, juce::PathStrokeType(1.0f));
        }
    }

    // 2. Four Compact Category Rows with Strict Fixed Column Grid:
    // Category Icon | Category Name | Sample Type | Minus | Count | Plus
    for (int r = 0; r < 4; ++r)
    {
        const auto& row = settings.customMix.categories[static_cast<size_t>(r)];
        const bool active = row.quantity > 0;
        const auto col = CategoryGlyphSelector::categoryAccent(r + 1);
        const int avail = counts.customMixAvailable[static_cast<size_t>(r)];
        const bool insufficient = active && (avail < row.quantity);

        const auto cols = layout::CustomMixColumns::compute(mixRowRect(r));
        g.setColour(active ? theme::kCanvasBg : theme::kCanvasBg.withAlpha(0.55f));
        g.fillRoundedRectangle(cols.row, tokens::kRadiusStandard);

        // Col 1: Category Icon (16px)
        CategoryGlyphSelector::drawCategoryGlyph(g, r + 1, cols.icon, active ? col : theme::kTextMuted.withAlpha(0.55f));

        // Col 2: Category Name (left-aligned, 13px Medium)
        theme::drawText(g, mixCategoryLabel(r), cols.name, theme::categoryFont(),
                        active ? theme::kTextPrimary : theme::kTextMuted,
                        juce::Justification::centredLeft, true, true);

        // Col 3: Sample Type pill (fixed width across all rows, 28px height, 6px radius)
        g.setColour(active ? theme::kSurfaceElevated : theme::kSurface.withAlpha(0.55f));
        g.fillRoundedRectangle(cols.sampleType, tokens::kRadiusCompact);
        const juce::String tpStr = sampleTypeShortLabel(row.sampleType) + "  " + juce::String(avail);
        theme::drawText(g, tpStr, cols.sampleType.reduced(tokens::kSpaceSMf, 0.0f),
                        theme::paramLabelFont(),
                        insufficient ? theme::kWarning : (active ? theme::kTextSecondary : theme::kTextMuted),
                        juce::Justification::centred, true);

        // Col 4: Minus button (28 x 28, 6px radius)
        const bool canDec = row.quantity > 0;
        g.setColour(canDec ? theme::kSurfaceElevated : theme::kSurface.withAlpha(0.35f));
        g.fillRoundedRectangle(cols.minusBtn, tokens::kRadiusCompact);
        g.setColour(canDec ? theme::kTextPrimary : theme::kTextMuted.withAlpha(0.35f));
        g.drawLine(cols.minusBtn.getCentreX() - 4.5f, cols.minusBtn.getCentreY(),
                   cols.minusBtn.getCentreX() + 4.5f, cols.minusBtn.getCentreY(), 1.5f);

        // Col 5: Quantity readout (Inter Tabular 14px Medium, centered)
        theme::drawText(g, juce::String(row.quantity), cols.count, theme::numericFont(),
                        insufficient ? theme::kWarning : (active ? col : theme::kTextMuted),
                        juce::Justification::centred, false);

        // Col 6: Plus button (28 x 28, 6px radius)
        const bool canInc = (total < kMaxLanes);
        g.setColour(canInc ? theme::kSurfaceElevated : theme::kSurface.withAlpha(0.35f));
        g.fillRoundedRectangle(cols.plusBtn, tokens::kRadiusCompact);
        g.setColour(canInc ? theme::kTextPrimary : theme::kTextMuted.withAlpha(0.35f));
        g.drawLine(cols.plusBtn.getCentreX() - 4.5f, cols.plusBtn.getCentreY(),
                   cols.plusBtn.getCentreX() + 4.5f, cols.plusBtn.getCentreY(), 1.5f);
        g.drawLine(cols.plusBtn.getCentreX(), cols.plusBtn.getCentreY() - 4.5f,
                   cols.plusBtn.getCentreX(), cols.plusBtn.getCentreY() + 4.5f, 1.5f);
    }

    // 3. Inline Warning if insufficient samples or frozen conflict
    if (validation.hasWarning && validation.warningMessage.isNotEmpty())
    {
        const float warnY = primaryLoadRect().getY() - 24.0f;
        theme::drawText(g, validation.warningMessage, juce::Rectangle<float>(pad, warnY, w, 16.0f),
                        theme::statusMessageFont(), theme::kWarning, juce::Justification::centredLeft, true);
    }

    paintPrimaryLoadButton(g, primaryLoadRect());
}

void QuickLoadPopover::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour(theme::kSurfaceGlass);
    g.fillRoundedRectangle(b, tokens::kRadiusPanel);
    g.setColour(theme::kHairline);
    g.drawRoundedRectangle(b.reduced(0.5f), tokens::kRadiusPanel, 1.0f);

    const float pad = tokens::kSpaceLGf;
    const float w = b.getWidth() - pad * 2.0f;

    // Header: Mode Switcher (Quick Explore | Custom Mix) + Gear Preferences button (unified 32px height)
    auto tab = modeTabRect();
    g.setColour(theme::kCanvasBg);
    g.fillRoundedRectangle(tab, tokens::kRadiusStandard);
    const float halfW = tab.getWidth() * 0.5f;
    const juce::String modeLabels[2] = {
        i18n::tr("Quick Explore", "\xe5\xbf\xab\xe9\x80\x9f\xe6\x8e\xa2\xe7\xb4\xa2"),
        i18n::tr("Custom Mix", "\xe8\x87\xaa\xe5\xae\x9a\xe4\xb9\x89\xe7\xbb\x84\xe5\x90\x88")
    };
    for (int m = 0; m < 2; ++m)
    {
        auto cell = juce::Rectangle<float>(tab.getX() + static_cast<float>(m) * halfW, tab.getY(), halfW, tab.getHeight()).reduced(2.0f);
        const bool sel = !prefsOpen && (static_cast<int>(settings.mode) == m);
        if (sel)
        {
            g.setColour(theme::kSurfaceElevated);
            g.fillRoundedRectangle(cell, tokens::kRadiusCompact);
        }
        theme::drawText(g, modeLabels[m], cell, theme::buttonFont(),
                        sel ? theme::kTextPrimary : theme::kTextSecondary,
                        juce::Justification::centred, true, true);
    }

    if (prefsOpen)
    {
        const auto pTitle = i18n::tr("Loading Preferences", "\xe5\x8a\xa0\xe8\xbd\xbd\xe5\x81\x8f\xe5\xa5\xbd");
        theme::drawText(g, pTitle, juce::Rectangle<float>(pad, 60.0f, w, 24.0f),
                        theme::sectionTitleFont(), theme::kTextPrimary, juce::Justification::centredLeft, false, true);
        return;
    }

    if (settings.mode == LoadMode::QuickLoad)
        paintQuickLoad(g, pad, w);
    else
        paintCustomMix(g, pad, w);
}

void QuickLoadPopover::resized()
{
    const int pad = tokens::kSpaceLG;
    const int w = getWidth() - pad * 2;
    const int gearSize = tokens::kHeightControl; // 32x32 aligned with 32px segmented control
    gearBtn.setBounds(getWidth() - pad - gearSize, pad, gearSize, gearSize);

    if (prefsOpen)
    {
        const int y0 = 92;
        const int hTog = tokens::kHeightControl;
        preserveFrozenToggle.setBounds(pad, y0, w, hTog);
        avoidRecentToggle.setBounds(pad, y0 + hTog + tokens::kSpaceSM, w, hTog);
        return;
    }

    if (settings.mode == LoadMode::QuickLoad)
    {
        // Order: Sound Category -> Sample Type -> Matching Summary -> Source Count -> Load (all 4px-grid aligned)
        const int yCat  = 80;
        const int hCat  = 64;
        const int hType = tokens::kHeightControl; // 32
        const int hSum  = 24;
        const int hCnt  = 48;

        poolSelector.setBounds(pad, yCat, w, hCat);
        typeSelector.setBounds(pad, yCat + hCat + tokens::kSpaceSM, w, hType);
        countSelector.setBounds(pad, yCat + hCat + tokens::kSpaceSM + hType + tokens::kSpaceSM + hSum + tokens::kSpaceSM, w, hCnt);
    }
}

void QuickLoadPopover::mouseMove(const juce::MouseEvent& e)
{
    const bool overLoad = !prefsOpen && primaryLoadRect().contains(e.position);
    if (overLoad != hoverLoadBtn)
    {
        hoverLoadBtn = overLoad;
        repaint();
    }
    const bool clickable = modeTabRect().contains(e.position) || overLoad;
    setMouseCursor(clickable ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void QuickLoadPopover::mouseExit(const juce::MouseEvent&)
{
    if (hoverLoadBtn)
    {
        hoverLoadBtn = false;
        repaint();
    }
}

void QuickLoadPopover::mouseDown(const juce::MouseEvent& e)
{
    // 1. Mode Switcher (Quick Load | Custom Mix)
    auto tab = modeTabRect();
    if (tab.contains(e.position))
    {
        const int idx = (e.position.x < tab.getCentreX()) ? 0 : 1;
        prefsOpen = false;
        gearBtn.setToggleState(false, juce::dontSendNotification);
        settings.mode = static_cast<LoadMode>(idx);
        processor.setQuickLoadSettings(settings);
        syncFromProcessor();
        if (onLayoutNeedsUpdate) onLayoutNeedsUpdate();
        if (onSettingsChanged) onSettingsChanged();
        return;
    }

    if (prefsOpen)
        return;

    // 2. Primary Load button — triggers load AND auto-dismisses popover so user immediately sees new organisms!
    if (primaryLoadRect().contains(e.position))
    {
        if (validation.canLoad && settings.requestedTotalCount() > 0)
        {
            processor.triggerQuickLoad();
            if (onDismissRequested) onDismissRequested();
        }
        return;
    }

    // 3. Custom Mix interactive rows
    if (settings.mode == LoadMode::CustomMix)
    {
        const int total = settings.customMix.totalQuantity();
        for (int r = 0; r < 4; ++r)
        {
            if (mixMinusRect(r).contains(e.position))
            {
                auto& q = settings.customMix.categories[static_cast<size_t>(r)].quantity;
                if (q > 0)
                {
                    --q;
                    applySettings(settings);
                }
                return;
            }
            if (mixPlusRect(r).contains(e.position))
            {
                auto& q = settings.customMix.categories[static_cast<size_t>(r)].quantity;
                if (total < kMaxLanes)
                {
                    ++q;
                    applySettings(settings);
                }
                return;
            }
            if (mixTypePillRect(r).contains(e.position))
            {
                juce::PopupMenu menu;
                menu.addItem(1, sampleTypeShortLabel(QuickLoadTypeFilter::Loops));
                menu.addItem(2, sampleTypeShortLabel(QuickLoadTypeFilter::Phrases));
                menu.addItem(3, sampleTypeShortLabel(QuickLoadTypeFilter::OneShots));
                menu.addItem(4, sampleTypeShortLabel(QuickLoadTypeFilter::Any));
                menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                    [this, r](int chosen) {
                        if (chosen >= 1 && chosen <= 4)
                        {
                            settings.customMix.categories[static_cast<size_t>(r)].sampleType
                                = static_cast<QuickLoadTypeFilter>(chosen - 1);
                            applySettings(settings);
                        }
                    });
                return;
            }
        }
    }
}

} // namespace starlight
