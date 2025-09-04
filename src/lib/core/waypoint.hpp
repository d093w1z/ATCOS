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
// Comparison is case-insensitive; caller should uppercase before calling.
const Waypoint* FindWaypoint(std::string_view name);
