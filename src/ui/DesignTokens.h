#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace starlight::tokens
{

// ============================================================================
// 2.1 Spacing Scale (4px logical grid)
// ============================================================================
inline constexpr int   kSpaceXS  = 4;
inline constexpr int   kSpaceSM  = 8;
inline constexpr int   kSpaceMD  = 12;
inline constexpr int   kSpaceLG  = 16;
inline constexpr int   kSpaceXL  = 24;
inline constexpr int   kSpaceXXL = 32;

inline constexpr float kSpaceXSf  = 4.0f;
inline constexpr float kSpaceSMf  = 8.0f;
inline constexpr float kSpaceMDf  = 12.0f;
inline constexpr float kSpaceLGf  = 16.0f;
inline constexpr float kSpaceXLf  = 24.0f;
inline constexpr float kSpaceXXLf = 32.0f;

// ============================================================================
// 2.2 Unified Control Heights (logical px)
// ============================================================================
inline constexpr int kHeightCompactBtn    = 28;
inline constexpr int kHeightControl       = 32; // Standard Button, Dropdown, Segmented, Stepper, Toolbar
inline constexpr int kHeightPrimaryAction = 40;
inline constexpr int kHeightListRow       = 40;
inline constexpr int kHeightPanelHeader   = 40;
inline constexpr int kHeightToolbar       = 48; // 32px controls + 8px top/bottom padding

// ============================================================================
// 2.3 Unified Icon Sizes (logical px)
// ============================================================================
inline constexpr float kIconSmall    = 12.0f;
inline constexpr float kIconStandard = 16.0f;
inline constexpr float kIconLarge    = 20.0f;

// ============================================================================
// 2.4 Border Radius (logical px)
// ============================================================================
inline constexpr float kRadiusCompact  = 6.0f;
inline constexpr float kRadiusStandard = 8.0f;
inline constexpr float kRadiusPanel    = 12.0f;

// ============================================================================
// 3.2 Typography Token Sizes (logical px, never < 11)
// ============================================================================
inline constexpr float kFontBrand          = 22.0f; // Bold
inline constexpr float kFontPanelTitle     = 15.0f; // SemiBold
inline constexpr float kFontParameterValue = 14.0f; // Medium (tabular figures)
inline constexpr float kFontButtonLabel    = 13.0f; // Medium
inline constexpr float kFontCategoryLabel  = 13.0f; // Medium
inline constexpr float kFontSampleName     = 13.0f; // Medium
inline constexpr float kFontParamLabel     = 12.0f; // Regular
inline constexpr float kFontStatusMessage  = 12.0f; // Regular
inline constexpr float kFontSecondaryLabel = 11.0f; // Regular (minimum)

// Optical calibration for Source Han Sans SC (Noto Sans SC) relative to Inter
inline constexpr float kCjkOpticalScale    = 0.96f;
inline constexpr float kCjkBaselineShiftY  = -0.5f;

} // namespace starlight::tokens
