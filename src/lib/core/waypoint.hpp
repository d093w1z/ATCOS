#pragma once
#include <array>
#include <string_view>

struct Waypoint
{
    std::string_view name;  // 3–5 uppercase chars
    float x, y;             // screen-space position (px)
};

// Five published fixes distributed around the 600×500 radar display.
// Airport sits near (300, 280); these are entry/exit gates.
inline constexpr std::array<Waypoint, 5> kWaypoints{{
    {"ALPHA", 120.f, 70.f},
    {"BRAVO", 490.f, 80.f},
    {"CHARLIE", 540.f, 380.f},
    {"DELTA", 380.f, 440.f},
    {"ECHO", 60.f, 390.f},
}};

// Returns a pointer into kWaypoints, or nullptr if name not found.
// Comparison is exact; caller should uppercase before calling.
const Waypoint* FindWaypoint(std::string_view name);

// Aerodrome reference point (screen px); arrivals are routed toward it on entry
inline constexpr float kAirportX = 300.f;
inline constexpr float kAirportY = 280.f;

struct Runway
{
    std::string_view id;     // designator, e.g. "27"
    float thresholdX, thresholdY;  // touchdown end (screen px)
    float headingDeg;        // landing heading
};

// RWY 09/27 runs east-west through the airport at (300, 280). Landing on 27 means flying
// west, so its threshold is the EAST end; the 27 approach comes in from the east.
inline constexpr std::array<Runway, 2> kRunways{{
    {"27", 340.f, 280.f, 270.f},
    {"09", 260.f, 280.f, 90.f},
}};

// ILS capture zone: a cone opening from the threshold back along the approach course.
// Shared by the ILS clearance check and the radar display.
inline constexpr float kIlsCaptureRangePx = 200.f;
inline constexpr float kIlsCaptureHalfAngleDeg = 20.f;
// 3° glideslope in FL per px of distance to the threshold
inline constexpr float kGlideslopeFLPerPx = 0.21f;

const Runway* FindRunway(std::string_view id);
