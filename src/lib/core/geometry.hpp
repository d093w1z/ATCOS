#pragma once
#include <cmath>

// World frame used throughout the simulation: a flat local plane around the airport
// reference point, in nautical miles. x grows east, y grows north; heading 0 = north,
// 90 = east. Speeds are knots, levels are flight levels, time is simulated seconds.

struct Vec2
{
    float x = 0.f;
    float y = 0.f;
};

inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(Vec2 a, float s) { return {a.x * s, a.y * s}; }

// Axis-aligned area of the world (NM)
struct Rect
{
    float minX = 0.f, maxX = 0.f, minY = 0.f, maxY = 0.f;

    [[nodiscard]] bool Contains(Vec2 p) const
    {
        return p.x >= minX && p.x <= maxX && p.y >= minY && p.y <= maxY;
    }
    // Distance from an inside point to the nearest edge (negative outside)
    [[nodiscard]] float EdgeDistance(Vec2 p) const
    {
        return std::fmin(std::fmin(p.x - minX, maxX - p.x), std::fmin(p.y - minY, maxY - p.y));
    }
};

inline constexpr float kSecondsPerHour = 3600.f;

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
    return WrapHeading(std::atan2(to.x - from.x, to.y - from.y) * kRadToDeg);
}

// Unit vector for a heading
inline Vec2 HeadingVector(float deg)
{
    const float rad = deg * kDegToRad;
    return {std::sin(rad), std::cos(rad)};
}

// Distance (NM) covered in `seconds` at `knots`
inline float DistanceFlown(float knots, float seconds)
{
    return knots * seconds / kSecondsPerHour;
}

inline float Distance(Vec2 a, Vec2 b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}
