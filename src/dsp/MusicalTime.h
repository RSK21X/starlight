#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace starlight
{

struct Rational
{
    int64_t num = 1;
    int64_t den = 1;

    constexpr double toDouble() const noexcept
    {
        return den != 0 ? static_cast<double>(num) / static_cast<double>(den) : 1.0;
    }
};

// Extended Musical Subdivision System (V1 Scope Section 3)
enum class DivisionId : int
{
    // Straight Divisions
    Bars2 = 0,
    Bar1,
    Half,
    Quarter,
    Eighth,
    Sixteenth,
    ThirtySecond,
    SixtyFourth,

    // Triplet Divisions
    WholeT,
    HalfT,
    QuarterT,
    EighthT,
    SixteenthT,
    ThirtySecondT,
    SixtyFourthT,

    // Dotted Divisions
    WholeD,
    HalfD,
    QuarterD,
    EighthD,
    SixteenthD,
    ThirtySecondD,
    SixtyFourthD,

    Count
};

// Extended Tempo-Synchronized LFO Rates (V1 Scope Section 5)
enum class LfoDivisionId : int
{
    Bars16 = 0,
    Bars8,
    Bars4,
    Bars2,
    Bar1,
    Half,
    Quarter,
    Eighth,
    Sixteenth,
    ThirtySecond,

    // Triplet variations
    WholeT,
    HalfT,
    QuarterT,
    EighthT,
    SixteenthT,
    ThirtySecondT,

    // Dotted variations
    WholeD,
    HalfD,
    QuarterD,
    EighthD,
    SixteenthD,
    ThirtySecondD,

    Count
};

inline constexpr int kNumDivisions = static_cast<int>(DivisionId::Count);
inline constexpr int kNumLfoDivisions = static_cast<int>(LfoDivisionId::Count);

inline constexpr double quarterNotesPerBar(int timeSigNum, int timeSigDen) noexcept
{
    const int num = timeSigNum > 0 ? timeSigNum : 4;
    const int den = timeSigDen > 0 ? timeSigDen : 4;
    return 4.0 * static_cast<double>(num) / static_cast<double>(den);
}

// Returns exact duration in quarter notes (PPQ beats).
// Bar-based durations derive from host time signature.
inline constexpr double divisionToQuarterNotes(DivisionId div, int timeSigNum = 4, int timeSigDen = 4) noexcept
{
    const double barQ = quarterNotesPerBar(timeSigNum, timeSigDen);
    switch (div)
    {
        // Straight
        case DivisionId::Bars2:        return barQ * 2.0;
        case DivisionId::Bar1:         return barQ;
        case DivisionId::Half:         return Rational{2, 1}.toDouble();
        case DivisionId::Quarter:      return Rational{1, 1}.toDouble();
        case DivisionId::Eighth:       return Rational{1, 2}.toDouble();
        case DivisionId::Sixteenth:    return Rational{1, 4}.toDouble();
        case DivisionId::ThirtySecond: return Rational{1, 8}.toDouble();
        case DivisionId::SixtyFourth:  return Rational{1, 16}.toDouble();

        // Triplet (2/3 of the straight value)
        case DivisionId::WholeT:       return Rational{8, 3}.toDouble();
        case DivisionId::HalfT:        return Rational{4, 3}.toDouble();
        case DivisionId::QuarterT:     return Rational{2, 3}.toDouble();
        case DivisionId::EighthT:      return Rational{1, 3}.toDouble();
        case DivisionId::SixteenthT:   return Rational{1, 6}.toDouble();
        case DivisionId::ThirtySecondT:return Rational{1, 12}.toDouble();
        case DivisionId::SixtyFourthT: return Rational{1, 24}.toDouble();

        // Dotted (3/2 of the straight value)
        case DivisionId::WholeD:       return Rational{6, 1}.toDouble();
        case DivisionId::HalfD:        return Rational{3, 1}.toDouble();
        case DivisionId::QuarterD:     return Rational{3, 2}.toDouble();
        case DivisionId::EighthD:      return Rational{3, 4}.toDouble();
        case DivisionId::SixteenthD:   return Rational{3, 8}.toDouble();
        case DivisionId::ThirtySecondD:return Rational{3, 16}.toDouble();
        case DivisionId::SixtyFourthD: return Rational{3, 32}.toDouble();

        default:                       return 0.5;
    }
}

inline constexpr double lfoDivisionToQuarterNotes(LfoDivisionId div, int timeSigNum = 4, int timeSigDen = 4) noexcept
{
    const double barQ = quarterNotesPerBar(timeSigNum, timeSigDen);
    switch (div)
    {
        case LfoDivisionId::Bars16:        return barQ * 16.0;
        case LfoDivisionId::Bars8:         return barQ * 8.0;
        case LfoDivisionId::Bars4:         return barQ * 4.0;
        case LfoDivisionId::Bars2:         return barQ * 2.0;
        case LfoDivisionId::Bar1:          return barQ;
        case LfoDivisionId::Half:          return Rational{2, 1}.toDouble();
        case LfoDivisionId::Quarter:       return Rational{1, 1}.toDouble();
        case LfoDivisionId::Eighth:        return Rational{1, 2}.toDouble();
        case LfoDivisionId::Sixteenth:     return Rational{1, 4}.toDouble();
        case LfoDivisionId::ThirtySecond:  return Rational{1, 8}.toDouble();

        case LfoDivisionId::WholeT:        return Rational{8, 3}.toDouble();
        case LfoDivisionId::HalfT:         return Rational{4, 3}.toDouble();
        case LfoDivisionId::QuarterT:      return Rational{2, 3}.toDouble();
        case LfoDivisionId::EighthT:       return Rational{1, 3}.toDouble();
        case LfoDivisionId::SixteenthT:    return Rational{1, 6}.toDouble();
        case LfoDivisionId::ThirtySecondT: return Rational{1, 12}.toDouble();

        case LfoDivisionId::WholeD:        return Rational{6, 1}.toDouble();
        case LfoDivisionId::HalfD:         return Rational{3, 1}.toDouble();
        case LfoDivisionId::QuarterD:      return Rational{3, 2}.toDouble();
        case LfoDivisionId::EighthD:       return Rational{3, 4}.toDouble();
        case LfoDivisionId::SixteenthD:    return Rational{3, 8}.toDouble();
        case LfoDivisionId::ThirtySecondD: return Rational{3, 16}.toDouble();

        default:                           return barQ;
    }
}

// Swing applies ONLY to straight subdivisions (Half down to SixtyFourth).
// Triplet and dotted divisions are intentionally unaffected.
inline constexpr bool isSwingEligible(DivisionId div) noexcept
{
    switch (div)
    {
        case DivisionId::Half:
        case DivisionId::Quarter:
        case DivisionId::Eighth:
        case DivisionId::Sixteenth:
        case DivisionId::ThirtySecond:
        case DivisionId::SixtyFourth:
            return true;
        default:
            return false;
    }
}

// Computes swing offset in quarter notes for a given step index.
// swingAmount01 in [0.0, 1.0]: 0.0 = straight (50/50), 1.0 = max swing (~66.7/33.3).
inline constexpr double swingOffsetQuarterNotes(int64_t stepIndex, DivisionId div, double stepQuarterNotes, double swingAmount01) noexcept
{
    if (!isSwingEligible(div) || swingAmount01 <= 0.0)
        return 0.0;
    const bool isOddStep = (stepIndex & 1LL) != 0;
    if (!isOddStep)
        return 0.0;
    const double clamped = swingAmount01 > 1.0 ? 1.0 : swingAmount01;
    // Delay odd steps by up to 1/3 of a step (classic 66.7% triplet feel at max)
    return stepQuarterNotes * (clamped * (1.0 / 3.0));
}

inline constexpr std::string_view divisionLabel(DivisionId div) noexcept
{
    switch (div)
    {
        case DivisionId::Bars2:         return "2 Bars";
        case DivisionId::Bar1:          return "1 Bar";
        case DivisionId::Half:          return "1/2";
        case DivisionId::Quarter:       return "1/4";
        case DivisionId::Eighth:        return "1/8";
        case DivisionId::Sixteenth:     return "1/16";
        case DivisionId::ThirtySecond:  return "1/32";
        case DivisionId::SixtyFourth:   return "1/64";
        case DivisionId::WholeT:        return "1/1T";
        case DivisionId::HalfT:         return "1/2T";
        case DivisionId::QuarterT:      return "1/4T";
        case DivisionId::EighthT:       return "1/8T";
        case DivisionId::SixteenthT:    return "1/16T";
        case DivisionId::ThirtySecondT: return "1/32T";
        case DivisionId::SixtyFourthT:  return "1/64T";
        case DivisionId::WholeD:        return "1/1D";
        case DivisionId::HalfD:         return "1/2D";
        case DivisionId::QuarterD:      return "1/4D";
        case DivisionId::EighthD:       return "1/8D";
        case DivisionId::SixteenthD:    return "1/16D";
        case DivisionId::ThirtySecondD: return "1/32D";
        case DivisionId::SixtyFourthD:  return "1/64D";
        default:                        return "1/8";
    }
}

inline constexpr std::string_view lfoDivisionLabel(LfoDivisionId div) noexcept
{
    switch (div)
    {
        case LfoDivisionId::Bars16:        return "16 Bars";
        case LfoDivisionId::Bars8:         return "8 Bars";
        case LfoDivisionId::Bars4:         return "4 Bars";
        case LfoDivisionId::Bars2:         return "2 Bars";
        case LfoDivisionId::Bar1:          return "1 Bar";
        case LfoDivisionId::Half:          return "1/2";
        case LfoDivisionId::Quarter:       return "1/4";
        case LfoDivisionId::Eighth:        return "1/8";
        case LfoDivisionId::Sixteenth:     return "1/16";
        case LfoDivisionId::ThirtySecond:  return "1/32";
        case LfoDivisionId::WholeT:        return "1/1T";
        case LfoDivisionId::HalfT:         return "1/2T";
        case LfoDivisionId::QuarterT:      return "1/4T";
        case LfoDivisionId::EighthT:       return "1/8T";
        case LfoDivisionId::SixteenthT:    return "1/16T";
        case LfoDivisionId::ThirtySecondT: return "1/32T";
        case LfoDivisionId::WholeD:        return "1/1D";
        case LfoDivisionId::HalfD:         return "1/2D";
        case LfoDivisionId::QuarterD:      return "1/4D";
        case LfoDivisionId::EighthD:       return "1/8D";
        case LfoDivisionId::SixteenthD:    return "1/16D";
        case LfoDivisionId::ThirtySecondD: return "1/32D";
        default:                           return "1 Bar";
    }
}

} // namespace starlight
