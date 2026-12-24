#pragma once
#include <array>
#include <string_view>

// Airspace of the built-in ATCOS aerodrome, in world NM (x east, y north) relative to the
// aerodrome reference point at the origin.

struct Waypoint
{
    std::string_view name;  // 3–5 uppercase chars
    float x, y;             // NM from the aerodrome reference point
};

// Five fixes around the sector edge, used as entry/exit gates
inline constexpr std::array<Waypoint, 5> kWaypoints{{
    {"ALPHA", -12.f, 14.f},
    {"BRAVO", 12.7f, 13.3f},
    {"CHARLIE", 16.f, -6.7f},
    {"DELTA", 5.3f, -10.7f},
    {"ECHO", -16.f, -7.3f},
}};

// Returns a pointer into kWaypoints, or nullptr if name not found.
// Comparison is exact; caller should uppercase before calling.
const Waypoint* FindWaypoint(std::string_view name);

// Aerodrome reference point; arrivals are routed toward it on entry
inline constexpr float kAirportX = 0.f;
inline constexpr float kAirportY = 0.f;

struct Runway
{
    std::string_view id;           // designator, e.g. "27"
    float thresholdX, thresholdY;  // touchdown end (NM)
    float headingDeg;              // landing heading
};

// RWY 09/27: 1.6 NM (~3 km) east-west through the aerodrome. Landing on 27 means flying
// west, so its threshold is the EAST end and the 27 approach comes in from the east.
inline constexpr std::array<Runway, 2> kRunways{{
    {"27", 0.8f, 0.f, 270.f},
    {"09", -0.8f, 0.f, 90.f},
}};

// ILS capture zone: a cone opening from the threshold back along the approach course.
// Shared by the ILS clearance check and the radar display.
inline constexpr float kIlsCaptureRangeNM = 14.f;
inline constexpr float kIlsCaptureHalfAngleDeg = 20.f;
// 3° glideslope: 318 ft per NM = 3.18 FL per NM from the threshold
inline constexpr float kGlideslopeFLPerNM = 3.18f;

const Runway* FindRunway(std::string_view id);
