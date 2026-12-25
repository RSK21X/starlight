#pragma once

#include "ui/DesignTokens.h"
#include "ui/LayoutUtils.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace starlight
{

// Development-only Layout Debug Overlay (Section 8).
// Shows 4px spacing grid, component bounds, content bounds, padding,
// horizontal center lines, text baselines, and column guides.
// Never enabled in release VST3/Standalone builds.
class LayoutDebugOverlay : public juce::Component
{
public:
    struct ColumnGuide
    {
        float x = 0.0f;
        float yTop = 0.0f;
        float yBottom = 0.0f;
    };

    LayoutDebugOverlay()
    {
        setInterceptsMouseClicks(false, false);
        setAlwaysOnTop(true);
    }

    void setEnabledOverlay(bool on)
    {
        setVisible(on);
        repaint();
    }

    void setColumnGuides(std::vector<ColumnGuide> guides)
    {
        columnGuides = std::move(guides);
        repaint();
    }

    void setCenterLines(std::vector<float> ys)
    {
        centerLinesY = std::move(ys);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto* parent = getParentComponent();
        if (parent == nullptr)
            return;

        const int w = getWidth();
        const int h = getHeight();

        // 1. 4px Spacing Grid (subtle cyan)
        g.setColour(juce::Colour(0x1400E5FF));
        for (int x = 0; x < w; x += tokens::kSpaceXS)
            g.drawVerticalLine(x, 0.0f, static_cast<float>(h));
        for (int y = 0; y < h; y += tokens::kSpaceXS)
            g.drawHorizontalLine(y, 0.0f, static_cast<float>(w));

        // 16px major grid lines
        g.setColour(juce::Colour(0x1E00E5FF));
        for (int x = 0; x < w; x += tokens::kSpaceLG)
            g.drawVerticalLine(x, 0.0f, static_cast<float>(h));
        for (int y = 0; y < h; y += tokens::kSpaceLG)
            g.drawHorizontalLine(y, 0.0f, static_cast<float>(w));

        // 2. Recursive Component Bounds (magenta) & Padding/Content Bounds (amber) & Text Baselines (sky blue)
        drawComponentTree(g, parent, juce::Point<int>(0, 0), 0);

        // 3. Horizontal Center Lines (lime green)
        g.setColour(juce::Colour(0xCC76FF03));
        for (float cy : centerLinesY)
        {
            const float dashes[2] = { 6.0f, 4.0f };
            g.drawDashedLine(juce::Line<float>(0.0f, cy, static_cast<float>(w), cy), dashes, 2, 1.0f);
        }

        // 4. Column Guides (violet)
        g.setColour(juce::Colour(0xDDE040FB));
        for (const auto& cg : columnGuides)
        {
            const float dashes[2] = { 4.0f, 3.0f };
            g.drawDashedLine(juce::Line<float>(cg.x, cg.yTop, cg.x, cg.yBottom), dashes, 2, 1.0f);
        }

        // 5. Compact Legend Badge (bottom-left)
        auto leg = juce::Rectangle<float>(8.0f, static_cast<float>(h) - 24.0f, 396.0f, 18.0f);
        g.setColour(juce::Colour(0xDD101414));
        g.fillRoundedRectangle(leg, 4.0f);
        g.setFont(juce::Font(juce::FontOptions(10.0f)));
        g.setColour(juce::Colour(0xFFFF4081));
        g.drawText("Bounds", leg.withX(leg.getX() + 6.0f).withWidth(46.0f), juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xFFFFB300));
        g.drawText("Padding", leg.withX(leg.getX() + 56.0f).withWidth(50.0f), juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xFF76FF03));
        g.drawText("CenterLine", leg.withX(leg.getX() + 112.0f).withWidth(64.0f), juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xFF40C4FF));
        g.drawText("Baseline", leg.withX(leg.getX() + 182.0f).withWidth(54.0f), juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xFFE040FB));
        g.drawText("Columns", leg.withX(leg.getX() + 242.0f).withWidth(54.0f), juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xFF00E5FF));
        g.drawText("4px Grid", leg.withX(leg.getX() + 304.0f).withWidth(54.0f), juce::Justification::centredLeft);
    }

private:
    void drawComponentTree(juce::Graphics& g, juce::Component* comp, juce::Point<int> origin, int depth)
    {
        if (comp == nullptr || !comp->isVisible() || comp == this || depth > 5)
            return;

        for (int i = 0; i < comp->getNumChildComponents(); ++i)
        {
            auto* child = comp->getChildComponent(i);
            if (child == nullptr || !child->isVisible() || child == this)
                continue;

            const auto b = child->getBounds().translated(origin.x, origin.y).toFloat();
            if (b.getWidth() < 4.0f || b.getHeight() < 4.0f)
                continue;

            // Component Bounds (magenta)
            g.setColour(juce::Colour(depth == 0 ? 0x99FF4081 : 0x66FF4081));
            g.drawRect(b, 1.0f);

            // Content / Padding inset preview for panel-like containers (amber)
            if (b.getWidth() >= 220.0f && b.getHeight() >= 120.0f && depth <= 1)
            {
                g.setColour(juce::Colour(0x55FFB300));
                g.drawRect(b.reduced(tokens::kSpaceLGf), 1.0f);
            }

            // Text Baseline estimate for single-line interactive controls (sky blue)
            if (b.getHeight() >= 20.0f && b.getHeight() <= 44.0f && b.getWidth() >= 24.0f)
            {
                const float baselineY = b.getCentreY() + 4.5f;
                g.setColour(juce::Colour(0x9940C4FF));
                g.drawHorizontalLine(static_cast<int>(std::round(baselineY)), b.getX() + 2.0f, b.getRight() - 2.0f);
            }

            drawComponentTree(g, child, origin + child->getPosition(), depth + 1);
        }
    }

    std::vector<ColumnGuide> columnGuides;
    std::vector<float> centerLinesY;
};

} // namespace starlight
