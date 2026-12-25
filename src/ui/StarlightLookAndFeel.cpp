#include "ui/StarlightLookAndFeel.h"

namespace starlight
{

StarlightLookAndFeel::StarlightLookAndFeel()
{
    refreshThemeColours();
}

void StarlightLookAndFeel::refreshThemeColours()
{
    setColour(juce::ResizableWindow::backgroundColourId, theme::kCanvasBg);
    setColour(juce::PopupMenu::backgroundColourId, theme::kSurface);
    setColour(juce::PopupMenu::textColourId, theme::kTextPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, theme::kAccent.withAlpha(0.18f));
    setColour(juce::PopupMenu::highlightedTextColourId, theme::kAccent);
    setColour(juce::TooltipWindow::backgroundColourId, theme::kSurfaceElevated);
    setColour(juce::TooltipWindow::textColourId, theme::kTextPrimary);
    setColour(juce::TooltipWindow::outlineColourId, theme::kHairline);
    setColour(juce::ComboBox::backgroundColourId, theme::kSurface);
    setColour(juce::ComboBox::textColourId, theme::kTextPrimary);
    setColour(juce::ComboBox::outlineColourId, theme::kHairlineSubtle);
    setColour(juce::TextEditor::backgroundColourId, theme::kCanvasBg);
    setColour(juce::TextEditor::textColourId, theme::kTextPrimary);
    setColour(juce::TextEditor::outlineColourId, theme::kHairline);
}

void StarlightLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool hovered, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool on = b.getToggleState();
    auto fill = bg;
    if (on)
        fill = theme::kAccent.withAlpha(0.20f);
    else if (down)
        fill = fill.brighter(0.14f);
    else if (hovered)
        fill = fill.brighter(0.08f);

    const float radius = (r.getHeight() <= static_cast<float>(tokens::kHeightCompactBtn))
                             ? tokens::kRadiusCompact
                             : tokens::kRadiusStandard;

    g.setColour(fill);
    g.fillRoundedRectangle(r, radius);

    if (on)
    {
        g.setColour(theme::kAccent.withAlpha(0.45f));
        g.drawRoundedRectangle(r, radius, 1.0f);
    }
}

void StarlightLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool hovered, bool)
{
    const bool isMono = static_cast<bool>(b.getProperties().getWithDefault("mono", false));
    const auto txt = b.getButtonText();
    auto col = b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
    if (!b.isEnabled()) col = theme::kTextMuted;
    else if (hovered) col = col.brighter(0.12f);
    theme::drawText(g, txt, b.getLocalBounds().reduced(tokens::kSpaceSM, 0).toFloat(),
                    isMono ? theme::technicalFont() : theme::buttonFont(),
                    col, juce::Justification::centred, true, true);
}

void StarlightLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool hovered, bool)
{
    auto bounds = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();

    // Compact modern pill switch (replaces default JUCE square checkbox)
    const float pillW = 32.0f;
    const float pillH = 16.0f;
    auto pill = juce::Rectangle<float>(bounds.getRight() - pillW, bounds.getCentreY() - pillH * 0.5f, pillW, pillH);

    g.setColour(on ? theme::kAccent.withAlpha(0.32f) : (hovered ? theme::kSurfaceElevated : theme::kCanvasBg));
    g.fillRoundedRectangle(pill, pillH * 0.5f);
    g.setColour(on ? theme::kAccent.withAlpha(0.7f) : theme::kHairline);
    g.drawRoundedRectangle(pill, pillH * 0.5f, 1.0f);

    const float thumbD = pillH - 4.0f;
    const float thumbX = on ? (pill.getRight() - thumbD - 2.0f) : (pill.getX() + 2.0f);
    g.setColour(on ? theme::kAccent : theme::kTextSecondary);
    g.fillEllipse(thumbX, pill.getY() + 2.0f, thumbD, thumbD);

    const auto txt = b.getButtonText();
    theme::drawText(g, txt, bounds.withTrimmedRight(pillW + tokens::kSpaceSMf),
                    theme::paramLabelFont(),
                    on ? theme::kTextPrimary : theme::kTextSecondary,
                    juce::Justification::centredLeft, true);
}

void StarlightLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    g.fillAll(label.findColour(juce::Label::backgroundColourId));

    if (!label.isBeingEdited())
    {
        const float alpha = label.isEnabled() ? 1.0f : 0.5f;
        const auto textArea = getLabelBorderSize(label).subtractedFrom(label.getLocalBounds()).toFloat();
        const auto col = label.findColour(juce::Label::textColourId).withMultipliedAlpha(alpha);
        const auto baseFont = getLabelFont(label);

        // Never use JUCE's default drawFittedText() horizontal squishing or font shrinking!
        theme::drawText(g, label.getText(), textArea, baseFont, col, label.getJustificationType(), true);
    }
}

void StarlightLookAndFeel::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(w) - 1.0f, static_cast<float>(h) - 1.0f);
    const float radius = (h <= tokens::kHeightCompactBtn) ? tokens::kRadiusCompact : tokens::kRadiusStandard;
    g.setColour(box.isMouseOver() ? theme::kSurfaceElevated : theme::kSurface);
    g.fillRoundedRectangle(r, radius);
    g.setColour(theme::kHairlineSubtle);
    g.drawRoundedRectangle(r, radius, 1.0f);

    icons::drawIcon(g, icons::Kind::ChevronDown,
                    juce::Rectangle<float>(static_cast<float>(w) - tokens::kSpaceSMf - tokens::kIconSmall,
                                           (static_cast<float>(h) - tokens::kIconSmall) * 0.5f,
                                           tokens::kIconSmall, tokens::kIconSmall),
                    theme::kTextSecondary, 1.5f);
}

void StarlightLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int w, int h)
{
    auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h));
    g.setColour(theme::kSurface);
    g.fillRoundedRectangle(r, 8.0f);
    g.setColour(theme::kHairline);
    g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
}

void StarlightLookAndFeel::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                             bool isHighlighted, bool isTicked, bool, const juce::String& text,
                                             const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (isSeparator)
    {
        g.setColour(theme::kHairline);
        g.drawHorizontalLine(area.getCentreY(), static_cast<float>(area.getX() + 8), static_cast<float>(area.getRight() - 8));
        return;
    }

    auto r = area.toFloat().reduced(tokens::kSpaceXSf, 1.0f);
    if (isHighlighted && isActive)
    {
        g.setColour(theme::kAccent.withAlpha(0.16f));
        g.fillRoundedRectangle(r, tokens::kRadiusCompact);
    }

    const auto col = !isActive ? theme::kTextMuted : (isTicked || isHighlighted ? theme::kAccent : theme::kTextPrimary);
    theme::drawText(g, text, r.reduced(tokens::kSpaceSMf, 0.0f), theme::paramLabelFont(), col, juce::Justification::centredLeft, true);
}

void StarlightLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                                            float startAngle, float endAngle, juce::Slider& s)
{
    const float cx = static_cast<float>(x) + static_cast<float>(w) * 0.5f;
    const float cy = static_cast<float>(y) + static_cast<float>(h) * 0.5f;
    const float r = std::max(8.0f, std::min(static_cast<float>(w), static_cast<float>(h)) * 0.44f);
    const float angle = startAngle + sliderPos * (endAngle - startAngle);
    const auto accent = s.findColour(juce::Slider::rotarySliderFillColourId);
    const bool bipolar = static_cast<bool>(s.getProperties().getWithDefault("bipolar", false));

    // Soft inner dial body
    g.setColour(theme::kCanvasBg);
    g.fillEllipse(cx - r + 3.0f, cy - r + 3.0f, (r - 3.0f) * 2.0f, (r - 3.0f) * 2.0f);

    // Background track arc
    juce::Path bgArc;
    bgArc.addCentredArc(cx, cy, r, r, 0.0f, startAngle, endAngle, true);
    g.setColour(theme::kHairline);
    g.strokePath(bgArc, juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active value arc (bipolar emanates from 12 o'clock center)
    const float midAngle = 0.5f * (startAngle + endAngle);
    const float arcStart = bipolar ? std::min(midAngle, angle) : startAngle;
    const float arcEnd   = bipolar ? std::max(midAngle, angle) : angle;
    if (std::abs(arcEnd - arcStart) > 0.01f)
    {
        juce::Path valArc;
        valArc.addCentredArc(cx, cy, r, r, 0.0f, arcStart, arcEnd, true);
        g.setColour(accent);
        g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Crisp pointer dot
    const float px = cx + std::sin(angle) * (r * 0.62f);
    const float py = cy - std::cos(angle) * (r * 0.62f);
    g.setColour(theme::kTextPrimary);
    g.fillEllipse(px - 2.0f, py - 2.0f, 4.0f, 4.0f);
}

void StarlightLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                                            float, float, juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style == juce::Slider::LinearBar)
    {
        auto r = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)).reduced(0.5f);
        g.setColour(s.isMouseOver() ? theme::kSurfaceElevated : theme::kSurface);
        g.fillRoundedRectangle(r, tokens::kRadiusStandard);
        g.setColour(theme::kHairlineSubtle);
        g.drawRoundedRectangle(r, tokens::kRadiusStandard, 1.0f);
        return;
    }

    const float cy = static_cast<float>(y) + static_cast<float>(h) * 0.5f;
    const float x0 = static_cast<float>(x) + 4.0f;
    const float x1 = static_cast<float>(x + w) - 4.0f;
    const float thumbX = std::clamp(sliderPos, x0, x1);

    g.setColour(theme::kHairline);
    g.drawLine(x0, cy, x1, cy, 2.5f);
    g.setColour(s.findColour(juce::Slider::trackColourId));
    g.drawLine(x0, cy, thumbX, cy, 2.8f);
    g.setColour(theme::kTextPrimary);
    g.fillEllipse(thumbX - 4.5f, cy - 4.5f, 9.0f, 9.0f);
}

void StarlightLookAndFeel::drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h,
                                         bool isVertical, int thumbPos, int thumbSize, bool isMouseOver, bool)
{
    if (thumbSize <= 0) return;
    g.setColour(isMouseOver ? theme::kTextSecondary.withAlpha(0.55f) : theme::kHairline.withAlpha(0.75f));
    if (isVertical)
        g.fillRoundedRectangle(static_cast<float>(x) + 2.0f, static_cast<float>(thumbPos), static_cast<float>(w) - 4.0f, static_cast<float>(thumbSize), 3.0f);
    else
        g.fillRoundedRectangle(static_cast<float>(thumbPos), static_cast<float>(y) + 2.0f, static_cast<float>(thumbSize), static_cast<float>(h) - 4.0f, 3.0f);
}

juce::Font StarlightLookAndFeel::getTextButtonFont(juce::TextButton&, int)
{
    return theme::buttonFont();
}

juce::Font StarlightLookAndFeel::getComboBoxFont(juce::ComboBox& box)
{
    const auto base = static_cast<bool>(box.getProperties().getWithDefault("technical", false))
        ? theme::technicalFont()
        : theme::paramLabelFont();
    return theme::fontForText(box.getText(), base);
}

juce::Font StarlightLookAndFeel::getPopupMenuFont()
{
    return theme::paramLabelFont();
}

juce::Font StarlightLookAndFeel::getLabelFont(juce::Label& l)
{
    juce::Font base = theme::paramLabelFont();
    if (auto* parentSlider = dynamic_cast<juce::Slider*>(l.getParentComponent()))
    {
        if (parentSlider->getSliderStyle() == juce::Slider::LinearBar)
            base = theme::technicalFont();
    }
    else if (static_cast<bool>(l.getProperties().getWithDefault("technical", false)))
        base = theme::technicalFont();
    else if (static_cast<bool>(l.getProperties().getWithDefault("numeric", false)))
        base = theme::numericFont();
    return theme::fontForText(l.getText(), base);
}

} // namespace starlight
