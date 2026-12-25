#pragma once

#include "ui/DesignTokens.h"
#include <juce_graphics/juce_graphics.h>

namespace starlight::typography
{

enum class Weight
{
    Regular,
    Medium,
    SemiBold,
    Bold
};

struct TextStyle
{
    float height = tokens::kFontParamLabel;
    Weight weight = Weight::Regular;
    bool tabularDigits = false;
};

// Centralized typography backed by two bundled open-source font families (SIL OFL 1.1):
// - Inter:              English UI, brand wordmark, and tabular numeric values
// - Source Han Sans SC: Simplified Chinese UI (bundled Noto Sans SC OTF, Regular/Medium/SemiBold)
class Fonts
{
public:
    static Fonts& instance();

    juce::Typeface::Ptr interRegular()  const noexcept { return inRegular; }
    juce::Typeface::Ptr interMedium()   const noexcept { return inMedium; }
    juce::Typeface::Ptr interSemiBold() const noexcept { return inSemiBold; }
    juce::Typeface::Ptr interBold()     const noexcept { return inBold; }
    juce::Typeface::Ptr cjkRegular()    const noexcept { return scRegular; }
    juce::Typeface::Ptr cjkMedium()     const noexcept { return scMedium; }
    juce::Typeface::Ptr cjkSemiBold()   const noexcept { return scSemiBold; }

    // 3.2 Exact Typography Tokens (logical pixels, never < 11)
    juce::Font wordmark()          const { return makeInter(Weight::Bold,     tokens::kFontBrand, false); }
    juce::Font panelTitle()        const { return makeInter(Weight::SemiBold, tokens::kFontPanelTitle, false); }
    juce::Font primaryButton()     const { return makeInter(Weight::Medium,   tokens::kFontButtonLabel, false); }
    juce::Font categorySelector()  const { return makeInter(Weight::Medium,   tokens::kFontCategoryLabel, false); }
    juce::Font sourceName()        const { return makeInter(Weight::Medium,   tokens::kFontSampleName, false); }
    juce::Font paramLabel()        const { return makeInter(Weight::Regular,  tokens::kFontParamLabel, false); }
    juce::Font statusMessage()     const { return makeInter(Weight::Regular,  tokens::kFontStatusMessage, false); }
    juce::Font paramValue()        const { return makeInter(Weight::Medium,   tokens::kFontParameterValue, true); }
    juce::Font technicalDisplay()  const { return makeInter(Weight::Medium,   tokens::kFontParameterValue, true); }
    juce::Font secondaryMeta()     const { return makeInter(Weight::Regular,  tokens::kFontSecondaryLabel, false); }
    juce::Font groupHeading()      const { return makeInter(Weight::SemiBold, tokens::kFontSecondaryLabel, false); }

    juce::Font ui(float size, bool bold = false) const
    {
        return makeInter(bold ? Weight::SemiBold : Weight::Regular, std::max(11.0f, size), false);
    }

    juce::Font tabular(float size, bool bold = false) const
    {
        return makeInter(bold ? Weight::SemiBold : Weight::Medium, std::max(11.0f, size), true);
    }

    // Legacy compatibility aliases
    juce::Font grotesk(float size, bool bold = false) const { return ui(size, bold); }
    juce::Font mono(float size, bool bold = false) const { return tabular(size, bold); }

    // Explicit script-aware font selection for JUCE native components
    juce::Font forText(const juce::String& text, const juce::Font& preferred, bool preferMedium = false) const;

    // Mixed-script (Chinese + English + Tabular Numbers) text drawing with unified baseline,
    // optical CJK calibration, NO horizontal squishing, NO auto-shrinking, and measured-width ellipsis.
    void drawText(juce::Graphics& g,
                  const juce::String& text,
                  juce::Rectangle<float> bounds,
                  const juce::Font& preferredLatinFont,
                  juce::Colour colour,
                  juce::Justification justification,
                  bool useEllipsis = true,
                  bool preferMediumCjk = false) const;

    // Measured width of a mixed-script string
    float measureTextWidth(const juce::String& text, const juce::Font& preferredLatinFont, bool preferMediumCjk = false) const;

    // Measured width truncation (never uses arbitrary character counts)
    juce::String truncateToWidth(const juce::String& text, const juce::Font& font, float maxWidthPx) const;

private:
    Fonts();
    juce::Font makeInter(Weight w, float height, bool tabular) const;
    juce::Font makeCjk(Weight w, float latinHeight) const;
    Weight inferWeight(const juce::Font& f, bool preferMedium) const noexcept;
    static bool isCjkChar(juce::juce_wchar ch) noexcept;
    static bool isLatinOrCommon(juce::juce_wchar ch) noexcept;

    juce::Typeface::Ptr inRegular;
    juce::Typeface::Ptr inMedium;
    juce::Typeface::Ptr inSemiBold;
    juce::Typeface::Ptr inBold;
    juce::Typeface::Ptr scRegular;
    juce::Typeface::Ptr scMedium;
    juce::Typeface::Ptr scSemiBold;
};

} // namespace starlight::typography
