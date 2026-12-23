#pragma once
#include <cmath>

// Screen-space conventions used throughout the simulation:
//   x grows right, y grows DOWN, heading 0 = up (north), 90 = right (east).

struct Vec2
{
    float x = 0.f;
    float y = 0.f;
};

inline constexpr float kPi = 3.14159265f;
inline constexpr float kDegToRad = kPi / 180.f;
inline constexpr float kRadToDeg = 180.f / kPi;

// Heading normalised to [0, 360)
inline float WrapHeading(float deg)
{
    return std::fmod(std::fmod(deg, 360.f) + 360.f, 360.f);
}

// Absolute difference between two headings, in [0, 180]
inline float HeadingDiff(float a, float b)
{
    return std::fabs(std::fmod(a - b + 540.f, 360.f) - 180.f);
}

// Heading (degrees) to fly from `from` to reach `to`
inline float BearingDeg(Vec2 from, Vec2 to)
{
    return WrapHeading(std::atan2(to.x - from.x, from.y - to.y) * kRadToDeg);
}

// Unit vector for a heading
inline Vec2 HeadingVector(float deg)
{
    const float rad = deg * kDegToRad;
    return {std::sin(rad), -std::cos(rad)};
}

inline float Distance(Vec2 a, Vec2 b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}
