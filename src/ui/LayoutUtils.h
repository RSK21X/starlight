#pragma once

#include "ui/DesignTokens.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace starlight::layout
{

// Center a control of height `h` vertically within `container` (integer pixel snapped)
inline juce::Rectangle<int> centerVertically(juce::Rectangle<int> container, int x, int w, int h) noexcept
{
    const int y = container.getY() + (container.getHeight() - h) / 2;
    return { x, y, w, h };
}

inline juce::Rectangle<float> centerVerticallyF(juce::Rectangle<float> container, float x, float w, float h) noexcept
{
    const float y = container.getY() + (container.getHeight() - h) * 0.5f;
    return { x, y, w, h };
}

// Single-row layout cursor that guarantees a shared horizontal centerline for every item
class HorizontalRow
{
public:
    explicit HorizontalRow(juce::Rectangle<int> rowBounds) noexcept
        : bounds(rowBounds), leftCursor(rowBounds.getX()), rightCursor(rowBounds.getRight()) {}

    juce::Rectangle<int> takeLeft(int width, int height = tokens::kHeightControl) noexcept
    {
        auto r = centerVertically(bounds, leftCursor, width, height);
        leftCursor += width;
        return r;
    }

    void gapLeft(int px) noexcept { leftCursor += px; }

    juce::Rectangle<int> takeRight(int width, int height = tokens::kHeightControl) noexcept
    {
        rightCursor -= width;
        return centerVertically(bounds, rightCursor, width, height);
    }

    void gapRight(int px) noexcept { rightCursor -= px; }

    int remainingWidth() const noexcept { return std::max(0, rightCursor - leftCursor); }
    int getLeftX() const noexcept { return leftCursor; }
    int getRightX() const noexcept { return rightCursor; }
    int getCentreY() const noexcept { return bounds.getCentreY(); }
    juce::Rectangle<int> getBounds() const noexcept { return bounds; }

private:
    juce::Rectangle<int> bounds;
    int leftCursor = 0;
    int rightCursor = 0;
};

// Fixed column structure for Custom Mix rows:
// Category Icon | Category Name | Sample Type | Minus | Count | Plus
struct CustomMixColumns
{
    juce::Rectangle<float> row;
    juce::Rectangle<float> icon;
    juce::Rectangle<float> name;
    juce::Rectangle<float> sampleType;
    juce::Rectangle<float> minusBtn;
    juce::Rectangle<float> count;
    juce::Rectangle<float> plusBtn;

    static CustomMixColumns compute(juce::Rectangle<float> rowBounds) noexcept
    {
        CustomMixColumns c;
        c.row = rowBounds;

        constexpr float padL = tokens::kSpaceMDf; // 12
        constexpr float padR = tokens::kSpaceSMf; // 8
        constexpr float iconW = tokens::kIconStandard; // 16
        constexpr float nameW = 56.0f;
        constexpr float btnW  = static_cast<float>(tokens::kHeightCompactBtn); // 28
        constexpr float cntW  = 28.0f;

        // Right-aligned fixed stepper group: [Minus 28] [Count 28] [Plus 28]
        const float plusX  = rowBounds.getRight() - padR - btnW;
        const float cntX   = plusX - cntW;
        const float minusX = cntX - btnW;

        c.minusBtn = centerVerticallyF(rowBounds, minusX, btnW, btnW);
        c.count    = centerVerticallyF(rowBounds, cntX, cntW, btnW);
        c.plusBtn  = centerVerticallyF(rowBounds, plusX, btnW, btnW);

        // Left-aligned fixed icon + name columns
        const float iconX = rowBounds.getX() + padL;
        const float nameX = iconX + iconW + tokens::kSpaceSMf;
        c.icon = centerVerticallyF(rowBounds, iconX, iconW, iconW);
        c.name = { nameX, rowBounds.getY(), nameW, rowBounds.getHeight() };

        // Middle fixed Sample Type column (consistent across all 4 rows)
        const float typeX = nameX + nameW + tokens::kSpaceSMf;
        const float typeW = std::max(84.0f, minusX - tokens::kSpaceMDf - typeX);
        c.sampleType = centerVerticallyF(rowBounds, typeX, typeW, static_cast<float>(tokens::kHeightCompactBtn));
        return c;
    }
};

} // namespace starlight::layout
