#pragma once

#include "ui/Icons.h"
#include "ui/Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace starlight
{

// Custom LookAndFeel replacing all default JUCE control rendering
// (TextButton, ToggleButton -> pill switches, ComboBox, Slider -> rotary arc & clean flat, PopupMenu, ScrollBar).
class StarlightLookAndFeel : public juce::LookAndFeel_V4
{
public:
    StarlightLookAndFeel();
    void refreshThemeColours();

    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool hovered, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool hovered, bool down) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool hovered, bool down) override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool isButtonDown, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void drawPopupMenuBackground(juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem(juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                           bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                           const juce::String& shortcutKeyText, const juce::Drawable* icon, const juce::Colour* textColour) override;
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float sliderPos,
                          float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int w, int h, float sliderPos,
                          float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawScrollbar(juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h,
                       bool isVertical, int thumbPos, int thumbSize, bool isMouseOver, bool isMouseDown) override;

    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getLabelFont(juce::Label&) override;
};

// Borderless icon-first button (with optional compact text label)
class StarlightIconButton : public juce::Button
{
public:
    StarlightIconButton(icons::Kind iconKind, const juce::String& labelText = {}, bool toggleable = false)
        : juce::Button(labelText.isEmpty() ? "iconBtn" : labelText), kind(iconKind), label(labelText)
    {
        setClickingTogglesState(toggleable);
    }

    void setIcon(icons::Kind k) { kind = k; repaint(); }
    void setLabel(const juce::String& t) { label = t; repaint(); }
    void setAccent(juce::Colour c) { accent = c; repaint(); }
    void setSurfaceStyle(bool filled) { surfaceFilled = filled; repaint(); }

    void paintButton(juce::Graphics& g, bool hovered, bool down) override
    {
        auto b = getLocalBounds().toFloat().reduced(0.5f);
        const bool on = getToggleState();
        const float radius = (b.getHeight() <= static_cast<float>(tokens::kHeightCompactBtn))
                                 ? tokens::kRadiusCompact
                                 : tokens::kRadiusStandard;

        if (on || hovered || down || surfaceFilled)
        {
            auto fill = on ? accent.withAlpha(0.20f)
                      : (down ? theme::kSurfaceElevated
                      : (hovered ? theme::kSurfaceElevated.withAlpha(0.85f)
                      : theme::kSurface));
            g.setColour(fill);
            g.fillRoundedRectangle(b, radius);
            if (on)
            {
                g.setColour(accent.withAlpha(0.45f));
                g.drawRoundedRectangle(b, radius, 1.0f);
            }
        }

        const auto fg = !isEnabled() ? theme::kTextMuted
                      : (on ? accent : (hovered || surfaceFilled ? theme::kTextPrimary : theme::kTextSecondary));

        if (label.isEmpty())
        {
            const float sz = (b.getHeight() <= static_cast<float>(tokens::kHeightCompactBtn))
                                 ? tokens::kIconStandard
                                 : tokens::kIconStandard;
            icons::drawIcon(g, kind,
                            juce::Rectangle<float>(b.getCentreX() - sz * 0.5f, b.getCentreY() - sz * 0.5f, sz, sz),
                            fg, 1.55f);
        }
        else
        {
            const float iconSz = tokens::kIconStandard;
            const float gap = tokens::kSpaceSMf;
            const float textW = typography::Fonts::instance().measureTextWidth(label, theme::buttonFont(), true);
            const float availW = b.getWidth() - tokens::kSpaceMDf * 2.0f;
            const float contentW = std::min(availW, iconSz + gap + textW);
            const float startX = surfaceFilled
                ? (b.getCentreX() - contentW * 0.5f)
                : (b.getX() + tokens::kSpaceSMf);

            auto iconRect = juce::Rectangle<float>(startX, b.getCentreY() - iconSz * 0.5f, iconSz, iconSz);
            icons::drawIcon(g, kind, iconRect, fg, 1.5f);

            auto textRect = juce::Rectangle<float>(iconRect.getRight() + gap, b.getY(),
                                                   std::max(10.0f, b.getRight() - tokens::kSpaceSMf - (iconRect.getRight() + gap)),
                                                   b.getHeight());
            theme::drawText(g, label, textRect, theme::buttonFont(), fg, juce::Justification::centredLeft, true, true);
        }
    }

private:
    icons::Kind kind;
    juce::String label;
    juce::Colour accent = theme::kAccent;
    bool surfaceFilled = false;
};

// Compact Arc Rotary Knob with integrated label & tabular value (replaces repetitive horizontal sliders)
class StarlightRotaryKnob : public juce::Component
{
public:
    StarlightRotaryKnob(const juce::String& name, juce::Colour accentCol = theme::kAccent, bool isBipolar = false)
        : title(name), accent(accentCol), bipolar(isBipolar)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        slider.setColour(juce::Slider::rotarySliderFillColourId, accent);
        slider.getProperties().set("bipolar", bipolar);
        slider.onValueChange = [this]() {
            repaint();
            if (onValueChange) onValueChange(slider.getValue());
        };
        addAndMakeVisible(slider);
    }

    juce::Slider& getSlider() noexcept { return slider; }
    void setValueFormatter(std::function<juce::String(double)> fmt) { formatter = std::move(fmt); repaint(); }
    void setAccent(juce::Colour c) { accent = c; slider.setColour(juce::Slider::rotarySliderFillColourId, c); repaint(); }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        theme::drawText(g, title, b.removeFromTop(14.0f), theme::paramLabelFont(), theme::kTextSecondary, juce::Justification::centred);

        const auto valStr = formatter ? formatter(slider.getValue()) : juce::String(slider.getValue(), 1);
        theme::drawText(g, valStr, b.removeFromBottom(14.0f), theme::monoFont(11.0f), theme::kTextPrimary, juce::Justification::centred, false);
    }

    void resized() override
    {
        slider.setBounds(getLocalBounds().reduced(2, 13));
    }

    std::function<void(double)> onValueChange;

private:
    juce::String title;
    juce::Colour accent;
    bool bipolar = false;
    juce::Slider slider;
    std::function<juce::String(double)> formatter;
};

} // namespace starlight
