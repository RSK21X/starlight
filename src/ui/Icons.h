#pragma once

#include "model/StarlightState.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace starlight::icons
{

enum class Kind
{
    Play,
    Stop,
    Lock,
    Unlock,
    Collide,
    Undo,
    Redo,
    FolderPlus,
    Export,
    Precision,
    Settings,
    Mute,
    Solo,
    Close,
    Trash,
    Plus,
    Motion,
    ChevronDown,
    Shuffle,
    Sun,
    Moon
};

inline void drawIcon(juce::Graphics& g, Kind kind, juce::Rectangle<float> bounds, juce::Colour color, float strokeWidth = 1.55f)
{
    g.setColour(color);
    const auto b = bounds.reduced(bounds.getWidth() * 0.22f, bounds.getHeight() * 0.22f);
    const auto stroke = juce::PathStrokeType(strokeWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path p;

    switch (kind)
    {
        case Kind::Play:
            p.addTriangle(b.getX() + b.getWidth() * 0.16f, b.getY(),
                          b.getRight(), b.getCentreY(),
                          b.getX() + b.getWidth() * 0.16f, b.getBottom());
            g.fillPath(p);
            return;

        case Kind::Stop:
            g.fillRoundedRectangle(b.reduced(1.5f), 2.2f);
            return;

        case Kind::Lock:
        {
            const float bodyH = b.getHeight() * 0.54f;
            p.addRoundedRectangle(b.getX() + 0.5f, b.getBottom() - bodyH, b.getWidth() - 1.0f, bodyH, 2.0f);
            const float shW = b.getWidth() * 0.54f;
            p.addCentredArc(b.getCentreX(), b.getBottom() - bodyH, shW * 0.5f, b.getHeight() * 0.36f,
                            0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            break;
        }

        case Kind::Unlock:
        {
            const float bodyH = b.getHeight() * 0.54f;
            p.addRoundedRectangle(b.getX() + 0.5f, b.getBottom() - bodyH, b.getWidth() - 1.0f, bodyH, 2.0f);
            const float shW = b.getWidth() * 0.54f;
            p.addCentredArc(b.getCentreX(), b.getBottom() - bodyH, shW * 0.5f, b.getHeight() * 0.36f,
                            0.0f, -juce::MathConstants<float>::halfPi, 0.25f, true);
            break;
        }

        case Kind::Collide:
        {
            const auto c = b.getCentre();
            const float rOut = b.getWidth() * 0.50f;
            const float rIn = b.getWidth() * 0.18f;
            for (int i = 0; i < 6; ++i)
            {
                const float a = static_cast<float>(i) * juce::MathConstants<float>::twoPi / 6.0f - 0.3f;
                p.startNewSubPath(c.x + std::cos(a) * rIn, c.y + std::sin(a) * rIn);
                p.lineTo(c.x + std::cos(a) * rOut, c.y + std::sin(a) * rOut);
            }
            g.fillEllipse(c.x - 2.3f, c.y - 2.3f, 4.6f, 4.6f);
            break;
        }

        case Kind::Undo:
            p.startNewSubPath(b.getX() + b.getWidth() * 0.36f, b.getY() + b.getHeight() * 0.15f);
            p.lineTo(b.getX(), b.getY() + b.getHeight() * 0.42f);
            p.lineTo(b.getX() + b.getWidth() * 0.36f, b.getY() + b.getHeight() * 0.68f);
            p.startNewSubPath(b.getX(), b.getY() + b.getHeight() * 0.42f);
            p.lineTo(b.getX() + b.getWidth() * 0.72f, b.getY() + b.getHeight() * 0.42f);
            p.quadraticTo(b.getRight(), b.getY() + b.getHeight() * 0.42f, b.getRight(), b.getBottom() - b.getHeight() * 0.14f);
            break;

        case Kind::Redo:
            p.startNewSubPath(b.getRight() - b.getWidth() * 0.36f, b.getY() + b.getHeight() * 0.15f);
            p.lineTo(b.getRight(), b.getY() + b.getHeight() * 0.42f);
            p.lineTo(b.getRight() - b.getWidth() * 0.36f, b.getY() + b.getHeight() * 0.68f);
            p.startNewSubPath(b.getRight(), b.getY() + b.getHeight() * 0.42f);
            p.lineTo(b.getX() + b.getWidth() * 0.28f, b.getY() + b.getHeight() * 0.42f);
            p.quadraticTo(b.getX(), b.getY() + b.getHeight() * 0.42f, b.getX(), b.getBottom() - b.getHeight() * 0.14f);
            break;

        case Kind::FolderPlus:
            p.startNewSubPath(b.getX(), b.getY() + b.getHeight() * 0.22f);
            p.lineTo(b.getX(), b.getBottom());
            p.lineTo(b.getRight(), b.getBottom());
            p.lineTo(b.getRight(), b.getY() + b.getHeight() * 0.32f);
            p.lineTo(b.getX() + b.getWidth() * 0.46f, b.getY() + b.getHeight() * 0.32f);
            p.lineTo(b.getX() + b.getWidth() * 0.36f, b.getY() + b.getHeight() * 0.14f);
            p.lineTo(b.getX(), b.getY() + b.getHeight() * 0.14f);
            p.closeSubPath();
            p.startNewSubPath(b.getCentreX(), b.getCentreY() - 0.5f);
            p.lineTo(b.getCentreX(), b.getCentreY() + b.getHeight() * 0.32f);
            p.startNewSubPath(b.getCentreX() - b.getWidth() * 0.16f, b.getCentreY() + b.getHeight() * 0.15f);
            p.lineTo(b.getCentreX() + b.getWidth() * 0.16f, b.getCentreY() + b.getHeight() * 0.15f);
            break;

        case Kind::Export:
            p.startNewSubPath(b.getCentreX(), b.getBottom() - b.getHeight() * 0.28f);
            p.lineTo(b.getCentreX(), b.getY());
            p.startNewSubPath(b.getCentreX() - b.getWidth() * 0.26f, b.getY() + b.getHeight() * 0.26f);
            p.lineTo(b.getCentreX(), b.getY());
            p.lineTo(b.getCentreX() + b.getWidth() * 0.26f, b.getY() + b.getHeight() * 0.26f);
            p.startNewSubPath(b.getX(), b.getBottom() - b.getHeight() * 0.25f);
            p.lineTo(b.getX(), b.getBottom());
            p.lineTo(b.getRight(), b.getBottom());
            p.lineTo(b.getRight(), b.getBottom() - b.getHeight() * 0.25f);
            break;

        case Kind::Precision:
            for (int r = 0; r < 3; ++r)
            {
                const float y = b.getY() + (static_cast<float>(r) + 0.5f) * (b.getHeight() / 3.0f);
                p.startNewSubPath(b.getX(), y);
                p.lineTo(b.getRight(), y);
                const float knobX = b.getX() + b.getWidth() * (r == 0 ? 0.28f : (r == 1 ? 0.72f : 0.46f));
                g.fillEllipse(knobX - 2.1f, y - 2.1f, 4.2f, 4.2f);
            }
            break;

        case Kind::Settings:
            p.addEllipse(b.reduced(b.getWidth() * 0.26f));
            for (int i = 0; i < 6; ++i)
            {
                const float a = static_cast<float>(i) * juce::MathConstants<float>::twoPi / 6.0f;
                p.startNewSubPath(b.getCentreX() + std::cos(a) * b.getWidth() * 0.34f,
                                  b.getCentreY() + std::sin(a) * b.getHeight() * 0.34f);
                p.lineTo(b.getCentreX() + std::cos(a) * b.getWidth() * 0.50f,
                         b.getCentreY() + std::sin(a) * b.getHeight() * 0.50f);
            }
            break;

        case Kind::Mute:
            p.startNewSubPath(b.getX() + 1.0f, b.getY() + 1.0f);
            p.lineTo(b.getRight() - 1.0f, b.getBottom() - 1.0f);
            p.startNewSubPath(b.getRight() - 1.0f, b.getY() + 1.0f);
            p.lineTo(b.getX() + 1.0f, b.getBottom() - 1.0f);
            break;

        case Kind::Solo:
            p.addEllipse(b.reduced(1.5f));
            g.fillEllipse(b.reduced(b.getWidth() * 0.36f));
            break;

        case Kind::Close:
            p.startNewSubPath(b.getX() + 1.5f, b.getY() + 1.5f);
            p.lineTo(b.getRight() - 1.5f, b.getBottom() - 1.5f);
            p.startNewSubPath(b.getRight() - 1.5f, b.getY() + 1.5f);
            p.lineTo(b.getX() + 1.5f, b.getBottom() - 1.5f);
            break;

        case Kind::Trash:
            p.startNewSubPath(b.getX(), b.getY() + b.getHeight() * 0.22f);
            p.lineTo(b.getRight(), b.getY() + b.getHeight() * 0.22f);
            p.addRoundedRectangle(b.getX() + b.getWidth() * 0.16f, b.getY() + b.getHeight() * 0.22f,
                                  b.getWidth() * 0.68f, b.getHeight() * 0.78f, 1.5f);
            break;

        case Kind::Plus:
            p.startNewSubPath(b.getCentreX(), b.getY() + 1.0f);
            p.lineTo(b.getCentreX(), b.getBottom() - 1.0f);
            p.startNewSubPath(b.getX() + 1.0f, b.getCentreY());
            p.lineTo(b.getRight() - 1.0f, b.getCentreY());
            break;

        case Kind::Motion:
        {
            const auto c = b.getCentre();
            p.addCentredArc(c.x, c.y, b.getWidth() * 0.45f, b.getHeight() * 0.45f, 0.0f, 0.4f, 5.2f, true);
            p.addCentredArc(c.x, c.y, b.getWidth() * 0.22f, b.getHeight() * 0.22f, 0.0f, 1.8f, 6.0f, true);
            break;
        }

        case Kind::ChevronDown:
            p.startNewSubPath(b.getX() + 1.0f, b.getCentreY() - 2.0f);
            p.lineTo(b.getCentreX(), b.getCentreY() + 2.5f);
            p.lineTo(b.getRight() - 1.0f, b.getCentreY() - 2.0f);
            break;

        case Kind::Shuffle:
            // Lucide-style crossed shuffle arrows
            p.startNewSubPath(b.getX(), b.getY() + b.getHeight() * 0.22f);
            p.lineTo(b.getX() + b.getWidth() * 0.34f, b.getY() + b.getHeight() * 0.22f);
            p.lineTo(b.getX() + b.getWidth() * 0.66f, b.getBottom() - b.getHeight() * 0.22f);
            p.lineTo(b.getRight(), b.getBottom() - b.getHeight() * 0.22f);

            p.startNewSubPath(b.getX(), b.getBottom() - b.getHeight() * 0.22f);
            p.lineTo(b.getX() + b.getWidth() * 0.34f, b.getBottom() - b.getHeight() * 0.22f);
            p.lineTo(b.getX() + b.getWidth() * 0.66f, b.getY() + b.getHeight() * 0.22f);
            p.lineTo(b.getRight(), b.getY() + b.getHeight() * 0.22f);

            // Arrowheads on right
            p.startNewSubPath(b.getRight() - b.getWidth() * 0.22f, b.getY() + b.getHeight() * 0.04f);
            p.lineTo(b.getRight(), b.getY() + b.getHeight() * 0.22f);
            p.lineTo(b.getRight() - b.getWidth() * 0.22f, b.getY() + b.getHeight() * 0.40f);

            p.startNewSubPath(b.getRight() - b.getWidth() * 0.22f, b.getBottom() - b.getHeight() * 0.40f);
            p.lineTo(b.getRight(), b.getBottom() - b.getHeight() * 0.22f);
            p.lineTo(b.getRight() - b.getWidth() * 0.22f, b.getBottom() - b.getHeight() * 0.04f);
            break;

        case Kind::Sun:
        {
            const auto c = b.getCentre();
            const float rCore = b.getWidth() * 0.23f;
            const float r0 = b.getWidth() * 0.36f;
            const float r1 = b.getWidth() * 0.50f;
            p.addEllipse(c.x - rCore, c.y - rCore, rCore * 2.0f, rCore * 2.0f);
            for (int i = 0; i < 8; ++i)
            {
                const float a = static_cast<float>(i) * juce::MathConstants<float>::twoPi / 8.0f;
                p.startNewSubPath(c.x + std::cos(a) * r0, c.y + std::sin(a) * r0);
                p.lineTo(c.x + std::cos(a) * r1, c.y + std::sin(a) * r1);
            }
            break;
        }

        case Kind::Moon:
        {
            const auto c = b.getCentre();
            const float r = b.getWidth() * 0.44f;
            p.addCentredArc(c.x, c.y, r, r, 0.0f, 0.45f, 4.45f, true);
            p.quadraticTo(c.x - r * 0.15f, c.y + r * 0.15f,
                          c.x + std::sin(0.45f) * r, c.y - std::cos(0.45f) * r);
            break;
        }
    }

    g.strokePath(p, stroke);
}

inline void drawLfoWaveform(juce::Graphics& g, LfoWaveform wf, juce::Rectangle<float> bounds, juce::Colour color, float strokeWidth = 1.6f)
{
    g.setColour(color);
    const auto b = bounds.reduced(3.0f, 4.0f);
    juce::Path p;
    constexpr int steps = 36;
    for (int i = 0; i <= steps; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        float v = 0.0f;
        switch (wf)
        {
            case LfoWaveform::Sine:     v = std::sin(t * juce::MathConstants<float>::twoPi); break;
            case LfoWaveform::Triangle: v = t < 0.25f ? t * 4.0f : (t < 0.75f ? 2.0f - t * 4.0f : t * 4.0f - 4.0f); break;
            case LfoWaveform::SawUp:    v = t * 2.0f - 1.0f; break;
            case LfoWaveform::SawDown:  v = 1.0f - t * 2.0f; break;
            case LfoWaveform::Square:   v = t < 0.5f ? 0.9f : -0.9f; break;
            case LfoWaveform::SampleAndHold:
            {
                static constexpr float kLevels[4] { 0.65f, -0.55f, 0.25f, -0.85f };
                v = kLevels[std::min(3, static_cast<int>(t * 4.0f))];
                break;
            }
            case LfoWaveform::Count:
            default: break;
        }
        const float x = b.getX() + t * b.getWidth();
        const float y = b.getCentreY() - v * (b.getHeight() * 0.44f);
        if (i == 0) p.startNewSubPath(x, y);
        else p.lineTo(x, y);
    }
    g.strokePath(p, juce::PathStrokeType(strokeWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

} // namespace starlight::icons
