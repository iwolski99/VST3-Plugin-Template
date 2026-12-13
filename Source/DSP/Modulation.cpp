#include "Modulation.h"
#include <cmath>
#include <algorithm>

namespace cw
{
juce::String modSourceName (int src)
{
    if (src >= srcLfo1 && src <= srcLfo4) return "LFO " + juce::String (src - srcLfo1 + 1);
    if (src >= srcMacro1 && src <= srcMacro4) return "Macro " + juce::String (src - srcMacro1 + 1);
    return {};
}

juce::StringArray LfoShape::presetNames()
{
    return { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Hump", "Ramp Curve" };
}

LfoShape LfoShape::preset (int which)
{
    LfoShape s;
    switch (which)
    {
        case 1:  s.points = { { 0, 0, 0 }, { 0.5f, 1, 0 }, { 1, 0, 0 } }; break;
        case 2:  s.points = { { 0, 0, 0 }, { 1, 1, 0 } }; break;
        case 3:  s.points = { { 0, 1, 0 }, { 1, 0, 0 } }; break;
        case 4:  s.points = { { 0, 1, 0 }, { 0.5f, 1, 0 }, { 0.5f, 0, 0 }, { 1, 0, 0 } }; break;
        case 5:  s.points = { { 0, 0, 0 }, { 0.48f, 1, -0.45f }, { 1, 0, 0.55f } }; break;
        case 6:  s.points = { { 0, 1, 0 }, { 1, 0, 0.6f } }; break;
        case 0:
        default:
            // A sine drawn from four bent segments, like a hand-built curve.
            s.points = { { 0, 0.5f, 0 }, { 0.25f, 1, -0.21f }, { 0.5f, 0.5f, 0.21f },
                         { 0.75f, 0, -0.21f }, { 1, 0.5f, 0.21f } };
            break;
    }
    return s;
}

float LfoShape::warp (float t, float curve) noexcept
{
    if (std::abs (curve) < 1.0e-4f)
        return t;
    const float p = std::pow (2.0f, curve * 4.0f);
    return std::pow (std::clamp (t, 0.0f, 1.0f), p);
}

float LfoShape::evaluate (float phase) const noexcept
{
    if (points.empty())
        return 0.0f;
    if (points.size() == 1)
        return points[0].y;
    phase = std::clamp (phase, 0.0f, 1.0f);
    for (size_t i = 1; i < points.size(); ++i)
    {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        if (phase <= b.x || i == points.size() - 1)
        {
            const float w = b.x - a.x;
            const float t = w > 1.0e-6f ? (phase - a.x) / w : 1.0f;
            return a.y + (b.y - a.y) * warp (t, b.curve);
        }
    }
    return points.back().y;
}

void LfoShape::sanitise()
{
    if (points.size() < 2)
    {
        *this = preset (0);
        return;
    }
    std::stable_sort (points.begin(), points.end(), [] (const Point& a, const Point& b) { return a.x < b.x; });
    points.front().x = 0.0f;
    points.back().x = 1.0f;
    for (auto& p : points)
    {
        p.x = std::clamp (p.x, 0.0f, 1.0f);
        p.y = std::clamp (p.y, 0.0f, 1.0f);
        p.curve = std::clamp (p.curve, -1.0f, 1.0f);
    }
}

juce::String LfoShape::toString() const
{
    juce::StringArray parts;
    for (auto& p : points)
        parts.add (juce::String (p.x, 5) + "," + juce::String (p.y, 5) + "," + juce::String (p.curve, 5));
    return parts.joinIntoString (";");
}

LfoShape LfoShape::fromString (const juce::String& str)
{
    LfoShape s;
    for (auto& part : juce::StringArray::fromTokens (str, ";", ""))
    {
        auto v = juce::StringArray::fromTokens (part, ",", "");
        if (v.size() == 3)
            s.points.push_back ({ v[0].getFloatValue(), v[1].getFloatValue(), v[2].getFloatValue() });
    }
    s.sanitise();
    return s;
}
}
