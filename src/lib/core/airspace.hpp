#pragma once
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo.hpp"
#include "geometry.hpp"

// Airspace around one aerodrome, in world NM (x east, y north) relative to the aerodrome
// reference point at the origin: the built-in ATCOS aerodrome, or a real airport.

struct Waypoint
{
    std::string name;  // uppercase
    float x, y;        // NM from the aerodrome reference point
};

struct Runway
{
    std::string id;                // designator, e.g. "27" or "09L"
    float thresholdX, thresholdY;  // touchdown end (NM)
    float headingDeg;              // landing heading (true)
    float endX, endY;              // far end: the opposite direction's threshold
    bool active = true;            // in use for landing: ILS clearances accepted
};

struct Airspace
{
    std::string name;
    std::vector<Waypoint> fixes;   // entry/exit gates; DCT targets
    std::vector<Runway> runways;   // one entry per landing direction

    [[nodiscard]] const Waypoint* FindFix(std::string_view name) const;
    [[nodiscard]] const Runway* FindRunway(std::string_view id) const;
    // The active runways' designators, space-separated, e.g. "27L 27R"
    [[nodiscard]] std::string ActiveRunways() const;

    // The fictional ATCOS aerodrome: one runway, 09/27, and fixes ALPHA..ECHO
    [[nodiscard]] static const Airspace& Builtin();
};

// Where the wind blows from (true) and how hard
struct Wind
{
    float fromDeg = 270.f;
    float kt = 10.f;
};

// Marks the runways in use for wind from `windFromDeg`, as a real airport would: of the
// longest strip, the end that lands most nearly into the wind, plus every runway within
// 30° of it, e.g. both 27s at Heathrow
void UseRunwaysForWind(Airspace& airspace, float windFromDeg);

// Aerodrome reference point; arrivals are routed toward it on entry
inline constexpr float kAirportX = 0.f;
inline constexpr float kAirportY = 0.f;

// ILS capture zone: a cone opening from the threshold back along the approach course.
// Shared by the ILS clearance check and the radar display.
inline constexpr float kIlsCaptureRangeNM = 14.f;
inline constexpr float kIlsCaptureHalfAngleDeg = 20.f;
// 3° glideslope: 318 ft per NM = 3.18 FL per NM from the threshold
inline constexpr float kGlideslopeFLPerNM = 3.18f;

// ── Real airports (assets/airports.txt, built by tools/make_airports.py) ──────────────

struct AirportRecord
{
    struct RunwayEnds
    {
        std::string id1;
        GeoPoint threshold1;
        std::string id2;
        GeoPoint threshold2;
    };
    struct Navaid
    {
        std::string ident;
        GeoPoint position;
        bool isVor;  // VORs make better gates than NDBs (more prominent on charts)
    };

    std::string icao;
    std::string name;
    GeoPoint reference;
    std::vector<RunwayEnds> runways;
    std::vector<Navaid> navaids;  // within 30 NM
};

// Scans the database for `icao` (case-insensitive); nullopt if it isn't there
[[nodiscard]] std::optional<AirportRecord> FindAirport(std::istream& db, std::string icao);

// The airport's runways in the frame of `projection` (normally centred on the airport),
// with no fixes, in use for a westerly wind (the prevailing one at mid latitudes)
[[nodiscard]] Airspace AirportAirspace(const AirportRecord& airport,
                                       const LocalProjection& projection);

// Adds up to 5 entry/exit gates inside `sector`, spread around the airport: nearby VORs
// and NDBs where there are some, else NORTH / EAST / SOUTH / WEST
void AddGates(Airspace& airspace, const AirportRecord& airport,
              const LocalProjection& projection, const Rect& sector);
