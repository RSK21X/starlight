#include "ui/Typography.h"
#include "StarlightFonts.h"
#include <algorithm>
#include <cmath>

namespace starlight::typography
{

Fonts::Fonts()
{
    inRegular  = juce::Typeface::createSystemTypefaceFor(starlight_fonts::InterRegular_ttf,       starlight_fonts::InterRegular_ttfSize);
    inMedium   = juce::Typeface::createSystemTypefaceFor(starlight_fonts::InterMedium_ttf,        starlight_fonts::InterMedium_ttfSize);
    inSemiBold = juce::Typeface::createSystemTypefaceFor(starlight_fonts::InterSemiBold_ttf,      starlight_fonts::InterSemiBold_ttfSize);
    inBold     = juce::Typeface::createSystemTypefaceFor(starlight_fonts::InterBold_ttf,          starlight_fonts::InterBold_ttfSize);
    scRegular  = juce::Typeface::createSystemTypefaceFor(starlight_fonts::NotoSansSCRegular_otf,  starlight_fonts::NotoSansSCRegular_otfSize);
    scMedium   = juce::Typeface::createSystemTypefaceFor(starlight_fonts::NotoSansSCMedium_otf,   starlight_fonts::NotoSansSCMedium_otfSize);
    scSemiBold = juce::Typeface::createSystemTypefaceFor(starlight_fonts::NotoSansSCSemiBold_otf, starlight_fonts::NotoSansSCSemiBold_otfSize);
}

Fonts& Fonts::instance()
{
    static Fonts inst;
    return inst;
}

juce::Font Fonts::makeInter(Weight w, float height, bool tabular) const
{
    const float clamped = std::max(11.0f, height);
    juce::Typeface::Ptr tf = inRegular;
    switch (w)
    {
        case Weight::Regular:  tf = inRegular;  break;
        case Weight::Medium:   tf = inMedium;   break;
        case Weight::SemiBold: tf = inSemiBold; break;
        case Weight::Bold:     tf = inBold;     break;
    }
    if (tf != nullptr)
    {
        auto opts = juce::FontOptions(tf).withHeight(clamped);
        if (tabular)
            opts = opts.withFeatureEnabled("tnum");
        return juce::Font(opts);
    }
    return juce::Font(juce::FontOptions(clamped));
}

juce::Font Fonts::makeCjk(Weight w, float latinHeight) const
{
    const float calibrated = std::max(11.0f, std::round(latinHeight * tokens::kCjkOpticalScale * 2.0f) * 0.5f);
    juce::Typeface::Ptr tf = scRegular;
    switch (w)
    {
        case Weight::Regular:  tf = scRegular;  break;
        case Weight::Medium:   tf = scMedium;   break;
        case Weight::SemiBold:
        case Weight::Bold:     tf = scSemiBold; break;
    }
    if (tf != nullptr)
        return juce::Font(juce::FontOptions(tf).withHeight(calibrated));
    return juce::Font(juce::FontOptions(calibrated));
}

Weight Fonts::inferWeight(const juce::Font& f, bool preferMedium) const noexcept
{
    if (f.isBold())
        return Weight::SemiBold;
    const auto style = f.getTypefaceStyle();
    if (style.containsIgnoreCase("Bold") && !style.containsIgnoreCase("Semi"))
        return Weight::Bold;
    if (style.containsIgnoreCase("Semi"))
        return Weight::SemiBold;
    if (style.containsIgnoreCase("Medium") || preferMedium)
        return Weight::Medium;
    return Weight::Regular;
}

bool Fonts::isCjkChar(juce::juce_wchar ch) noexcept
{
    return (ch >= 0x3000 && ch <= 0x303F)
        || (ch >= 0x4E00 && ch <= 0x9FFF)
        || (ch >= 0x3400 && ch <= 0x4DBF)
        || (ch >= 0xFF00 && ch <= 0xFFEF);
}

bool Fonts::isLatinOrCommon(juce::juce_wchar ch) noexcept
{
    return (ch <= 0x024F)
        || (ch >= 0x2000 && ch <= 0x206F)
        || (ch == 0x00B0)
        || (ch == 0x00B7)
        || (ch == 0x2026)
        || (ch == 0x2212);
}

juce::Font Fonts::forText(const juce::String& text, const juce::Font& preferred, bool preferMedium) const
{
    bool hasCjk = false;
    bool hasOtherUnsupported = false;

    auto ptr = text.getCharPointer();
    while (!ptr.isEmpty())
    {
        const auto ch = ptr.getAndAdvance();
        if (isLatinOrCommon(ch))
            continue;
        if (isCjkChar(ch))
            hasCjk = true;
        else
            hasOtherUnsupported = true;
    }

    if (hasOtherUnsupported)
        return juce::Font(juce::FontOptions(std::max(11.0f, preferred.getHeight())));

    if (hasCjk)
        return makeCjk(inferWeight(preferred, preferMedium), preferred.getHeight());

    return preferred;
}

float Fonts::measureTextWidth(const juce::String& text, const juce::Font& preferredLatinFont, bool preferMediumCjk) const
{
    if (text.isEmpty())
        return 0.0f;

    bool hasCjk = false;
    bool hasLatin = false;
    for (auto ptr = text.getCharPointer(); !ptr.isEmpty();)
    {
        const auto ch = ptr.getAndAdvance();
        if (isCjkChar(ch)) hasCjk = true;
        else if (ch > 32)  hasLatin = true;
    }

    if (!hasCjk || !hasLatin)
    {
        const auto f = forText(text, preferredLatinFont, preferMediumCjk);
        juce::GlyphArrangement ga;
        ga.addLineOfText(f, text, 0.0f, 0.0f);
        return ga.getBoundingBox(0, -1, true).getWidth();
    }

    const auto cjkFont = makeCjk(inferWeight(preferredLatinFont, preferMediumCjk), preferredLatinFont.getHeight());
    juce::AttributedString as;
    juce::String run;
    bool runIsCjk = false;

    auto flushRun = [&]() {
        if (run.isNotEmpty())
            as.append(run, runIsCjk ? cjkFont : preferredLatinFont);
        run.clear();
    };

    for (auto ptr = text.getCharPointer(); !ptr.isEmpty();)
    {
        const auto ch = ptr.getAndAdvance();
        const bool chCjk = isCjkChar(ch);
        if (run.isNotEmpty() && chCjk != runIsCjk && ch != ' ')
            flushRun();
        if (run.isEmpty())
            runIsCjk = chCjk;
        run += juce::String::charToString(ch);
    }
    flushRun();

    juce::TextLayout tl;
    tl.createLayout(as, 4096.0f);
    return tl.getWidth();
}

juce::String Fonts::truncateToWidth(const juce::String& text, const juce::Font& font, float maxWidthPx) const
{
    if (text.isEmpty() || maxWidthPx <= 8.0f)
        return text;

    if (measureTextWidth(text, font) <= maxWidthPx)
        return text;

    const auto ellipsis = juce::String::fromUTF8("\xe2\x80\xa6");
    int lo = 1;
    int hi = text.length();
    int best = 1;
    while (lo <= hi)
    {
        const int mid = (lo + hi) / 2;
        const auto cand = text.substring(0, mid).trimEnd() + ellipsis;
        if (measureTextWidth(cand, font) <= maxWidthPx)
        {
            best = mid;
            lo = mid + 1;
        }
        else
        {
            hi = mid - 1;
        }
    }
    return text.substring(0, best).trimEnd() + ellipsis;
}

void Fonts::drawText(juce::Graphics& g,
                     const juce::String& text,
                     juce::Rectangle<float> bounds,
                     const juce::Font& preferredLatinFont,
                     juce::Colour colour,
                     juce::Justification justification,
                     bool useEllipsis,
                     bool preferMediumCjk) const
{
    if (text.isEmpty() || bounds.getWidth() <= 1.0f || bounds.getHeight() <= 1.0f)
        return;

    const juce::String finalText = useEllipsis
        ? truncateToWidth(text, preferredLatinFont, bounds.getWidth())
        : text;

    bool hasCjk = false;
    bool hasLatin = false;
    bool hasOther = false;
    for (auto ptr = finalText.getCharPointer(); !ptr.isEmpty();)
    {
        const auto ch = ptr.getAndAdvance();
        if (isCjkChar(ch)) hasCjk = true;
        else if (isLatinOrCommon(ch)) { if (ch > 32) hasLatin = true; }
        else hasOther = true;
    }

    // Fast path for single-script text (no horizontal squishing, exact fixed font size!)
    if (hasOther || !hasCjk || !hasLatin)
    {
        const auto font = forText(finalText, preferredLatinFont, preferMediumCjk);
        g.setFont(font);
        g.setColour(colour);
        auto drawBounds = hasCjk ? bounds.translated(0.0f, tokens::kCjkBaselineShiftY) : bounds;
        g.drawText(finalText, drawBounds, justification, false);
        return;
    }

    // Mixed-script path: Inter for Latin/Numbers + Source Han Sans SC for CJK on a unified baseline!
    const auto cjkFont = makeCjk(inferWeight(preferredLatinFont, preferMediumCjk), preferredLatinFont.getHeight());
    juce::AttributedString as;
    as.setJustification(justification);

    juce::String run;
    bool runIsCjk = false;
    auto flushRun = [&]() {
        if (run.isNotEmpty())
            as.append(run, runIsCjk ? cjkFont : preferredLatinFont, colour);
        run.clear();
    };

    for (auto ptr = finalText.getCharPointer(); !ptr.isEmpty();)
    {
        const auto ch = ptr.getAndAdvance();
        const bool chCjk = isCjkChar(ch);
        if (run.isNotEmpty() && chCjk != runIsCjk && ch != ' ')
            flushRun();
        if (run.isEmpty())
            runIsCjk = chCjk;
        run += juce::String::charToString(ch);
    }
    flushRun();

    juce::TextLayout tl;
    tl.createLayout(as, std::max(bounds.getWidth(), 1.0f));

    // Vertically align TextLayout cleanly within bounds (shared centerline with single-script text)
    float drawY = bounds.getY();
    if (justification.testFlags(juce::Justification::verticallyCentred))
        drawY = bounds.getCentreY() - tl.getHeight() * 0.5f + tokens::kCjkBaselineShiftY;
    else if (justification.testFlags(juce::Justification::bottom))
        drawY = bounds.getBottom() - tl.getHeight();

    tl.draw(g, juce::Rectangle<float>(bounds.getX(), drawY, bounds.getWidth(), tl.getHeight() + 2.0f));
}

} // namespace starlight::typography
