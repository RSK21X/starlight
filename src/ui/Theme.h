#pragma once

#include "ui/DesignTokens.h"
#include "ui/Typography.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace starlight::theme
{

enum class Mode : int
{
    Dark = 0,
    Light = 1
};

inline Mode& currentModeStorage() noexcept
{
    static Mode mode = Mode::Dark;
    return mode;
}

inline Mode getMode() noexcept { return currentModeStorage(); }
inline bool isLight() noexcept { return currentModeStorage() == Mode::Light; }

// Dynamic Organic Material Foundation (supports Dark & Light studio themes)
inline juce::Colour kCanvasBg        { 0xFF111313 };
inline juce::Colour kCanvasCenterBg  { 0xFF161B1A };
inline juce::Colour kSurface         { 0xFF1B2120 };
inline juce::Colour kSurfaceElevated { 0xFF242D2A };
inline juce::Colour kSurfaceGlass    { 0xEB181E1D };
inline juce::Colour kHairline        { 0xFF2D3734 };
inline juce::Colour kHairlineSubtle  { 0xFF222A28 };
inline juce::Colour kTextPrimary     { 0xFFF0F0EB };
inline juce::Colour kTextSecondary   { 0xFFA1ADA7 };
inline juce::Colour kTextMuted       { 0xFF6B7772 };
inline juce::Colour kAccent          { 0xFFDCE8D7 };
inline juce::Colour kWarning         { 0xFFE0A46C };
inline juce::Colour kLfo1Color       { 0xFF8FD1D6 };
inline juce::Colour kLfo2Color       { 0xFFD2B5EE };

// Safe UTF-8 middle-dot separator (prevents Latin-1 Â· encoding bug in JUCE)
inline juce::String middleDot() { return juce::String::fromUTF8(" \xc2\xb7 "); }

// Derived Source Color Material Palette (base, highlight, shadow, active, muted)
struct SourcePalette
{
    juce::Colour base;
    juce::Colour highlight;
    juce::Colour shadow;
    juce::Colour active;
    juce::Colour muted;
};

inline std::array<juce::Colour, 8> kSourceColors {
    juce::Colour{ 0xFFE0A878 }, // 0: Warm amber
    juce::Colour{ 0xFF8CC4A3 }, // 1: Sage green
    juce::Colour{ 0xFFAE9EE0 }, // 2: Soft violet
    juce::Colour{ 0xFFE393AA }, // 3: Muted coral
    juce::Colour{ 0xFF7FB5D4 }, // 4: Glacier blue
    juce::Colour{ 0xFFDEC97A }, // 5: Soft yellow
    juce::Colour{ 0xFFCC8468 }, // 6: Terracotta
    juce::Colour{ 0xFFA9C27E }  // 7: Moss green
};

inline void setMode(Mode m) noexcept
{
    currentModeStorage() = m;
    if (m == Mode::Light)
    {
        // Warm Mineral Ceramic Studio Light Theme
        kCanvasBg        = juce::Colour{ 0xFFECEEEB };
        kCanvasCenterBg  = juce::Colour{ 0xFFE2E6E1 };
        kSurface         = juce::Colour{ 0xFFF7F8F6 };
        kSurfaceElevated = juce::Colour{ 0xFFE3E7E2 };
        kSurfaceGlass    = juce::Colour{ 0xF5F7F8F6 };
        kHairline        = juce::Colour{ 0xFFC5CEC8 };
        kHairlineSubtle  = juce::Colour{ 0xFFD7DFDA };
        kTextPrimary     = juce::Colour{ 0xFF171D1B };
        kTextSecondary   = juce::Colour{ 0xFF4B5752 };
        kTextMuted       = juce::Colour{ 0xFF74827C };
        kAccent          = juce::Colour{ 0xFF28523F };
        kWarning         = juce::Colour{ 0xFFC46824 };
        kLfo1Color       = juce::Colour{ 0xFF267C85 };
        kLfo2Color       = juce::Colour{ 0xFF7955AE };
        kSourceColors = {
            juce::Colour{ 0xFFC77B3E }, // 0: Warm amber
            juce::Colour{ 0xFF4B916B }, // 1: Sage green
            juce::Colour{ 0xFF7862B8 }, // 2: Soft violet
            juce::Colour{ 0xFFC45B7A }, // 3: Muted coral
            juce::Colour{ 0xFF4280A6 }, // 4: Glacier blue
            juce::Colour{ 0xFFAD912E }, // 5: Soft yellow
            juce::Colour{ 0xFFB25B3F }, // 6: Terracotta
            juce::Colour{ 0xFF6B8A3F }  // 7: Moss green
        };
    }
    else
    {
        // Deep Organic Dark Theme
        kCanvasBg        = juce::Colour{ 0xFF111313 };
        kCanvasCenterBg  = juce::Colour{ 0xFF161B1A };
        kSurface         = juce::Colour{ 0xFF1B2120 };
        kSurfaceElevated = juce::Colour{ 0xFF242D2A };
        kSurfaceGlass    = juce::Colour{ 0xEB181E1D };
        kHairline        = juce::Colour{ 0xFF2D3734 };
        kHairlineSubtle  = juce::Colour{ 0xFF222A28 };
        kTextPrimary     = juce::Colour{ 0xFFF0F0EB };
        kTextSecondary   = juce::Colour{ 0xFFA1ADA7 };
        kTextMuted       = juce::Colour{ 0xFF6B7772 };
        kAccent          = juce::Colour{ 0xFFDCE8D7 };
        kWarning         = juce::Colour{ 0xFFE0A46C };
        kLfo1Color       = juce::Colour{ 0xFF8FD1D6 };
        kLfo2Color       = juce::Colour{ 0xFFD2B5EE };
        kSourceColors = {
            juce::Colour{ 0xFFE0A878 },
            juce::Colour{ 0xFF8CC4A3 },
            juce::Colour{ 0xFFAE9EE0 },
            juce::Colour{ 0xFFE393AA },
            juce::Colour{ 0xFF7FB5D4 },
            juce::Colour{ 0xFFDEC97A },
            juce::Colour{ 0xFFCC8468 },
            juce::Colour{ 0xFFA9C27E }
        };
    }
}

inline juce::Colour sourceColor(int laneIndex) noexcept
{
    if (laneIndex < 0 || laneIndex >= 8)
        return kTextSecondary;
    return kSourceColors[static_cast<size_t>(laneIndex)];
}

inline SourcePalette sourcePalette(int laneIndex) noexcept
{
    const auto base = sourceColor(laneIndex);
    if (isLight())
    {
        return {
            base,
            base.brighter(0.28f),
            base.darker(0.32f),
            base.withMultipliedSaturation(1.18f).darker(0.10f),
            base.withMultipliedSaturation(0.35f).brighter(0.30f)
        };
    }
    return {
        base,
        base.brighter(0.38f),
        base.darker(0.65f),
        base.withMultipliedSaturation(1.22f).brighter(0.24f),
        base.withMultipliedSaturation(0.32f).darker(0.45f)
    };
}

// Clean short display label for sound objects using measured text width (no arbitrary character slicing)
inline juce::String shortSourceName(const juce::String& rawName, float maxWidthPx = 128.0f)
{
    const auto clean = rawName.replaceCharacters("_-", "  ").trim();
    const auto f = typography::Fonts::instance().forText(clean, typography::Fonts::instance().sourceName(), true);
    return typography::Fonts::instance().truncateToWidth(clean, f, maxWidthPx);
}

// Typography Roles backed by bundled Inter (tabular figures) & Source Han Sans SC (never < 11 logical px)
inline juce::Font wordmarkFont()           { return typography::Fonts::instance().wordmark(); }
inline juce::Font sectionTitleFont()       { return typography::Fonts::instance().panelTitle(); }
inline juce::Font buttonFont()             { return typography::Fonts::instance().primaryButton(); }
inline juce::Font categoryFont()           { return typography::Fonts::instance().categorySelector(); }
inline juce::Font groupLabelFont()         { return typography::Fonts::instance().groupHeading(); }
inline juce::Font paramLabelFont()         { return typography::Fonts::instance().paramLabel(); }
inline juce::Font statusMessageFont()      { return typography::Fonts::instance().statusMessage(); }
inline juce::Font sourceNameFont(bool)     { return typography::Fonts::instance().sourceName(); }
inline juce::Font technicalFont()          { return typography::Fonts::instance().technicalDisplay(); }
inline juce::Font numericFont()            { return typography::Fonts::instance().paramValue(); }
inline juce::Font secondaryMetaFont()      { return typography::Fonts::instance().secondaryMeta(); }
inline juce::Font uiFont(float h, bool bold = false)
{
    return typography::Fonts::instance().ui(std::max(11.0f, h), bold);
}
inline juce::Font monoFont(float h)
{
    return typography::Fonts::instance().tabular(std::max(11.0f, h), false);
}
inline juce::Font fontForText(const juce::String& text, const juce::Font& preferred, bool preferMedium = false)
{
    return typography::Fonts::instance().forText(text, preferred, preferMedium);
}
inline void drawText(juce::Graphics& g,
                     const juce::String& text,
                     juce::Rectangle<float> bounds,
                     const juce::Font& preferredLatinFont,
                     juce::Colour colour,
                     juce::Justification justification,
                     bool useEllipsis = true,
                     bool preferMediumCjk = false)
{
    typography::Fonts::instance().drawText(g, text, bounds, preferredLatinFont, colour, justification, useEllipsis, preferMediumCjk);
}

} // namespace starlight::theme
