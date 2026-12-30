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

// One fix of a route, with what the aircraft must meet there: at or below a level, at
// or below a speed (0 = no constraint)
struct RouteLeg
{
    std::string fix;
    Vec2 pos;
    float maxFL = 0.f;
    float maxSpeedKt = 0.f;
};

struct Airspace
{
    std::string name;
    std::vector<Waypoint> fixes;   // entry/exit gates; DCT targets
    std::vector<Runway> runways;   // one entry per landing direction
    // Procedure fixes, made by BuildProcedures: an initial approach fix (IAF) inside each
    // gate, and for the landing runway an intermediate fix (IF) 10 NM out on the
    // centreline, base fixes beside it and downwind fixes abeam the threshold
    std::vector<Waypoint> points;
    // Other airports flights come from and go to, and which way they lie
    struct Neighbour
    {
        std::string icao;
        float bearingDeg = 0.f;
    };
    std::vector<Neighbour> neighbours;

    // The neighbour lying closest to `bearingDeg` from here; empty without neighbours
    [[nodiscard]] std::string NeighbourToward(float bearingDeg) const;
    // A gate or a procedure fix
    [[nodiscard]] const Waypoint* FindFix(std::string_view name) const;
    // The longest runway in use: the one arrival routes lead to
    [[nodiscard]] const Runway* LandingRunway() const;
    // An arrival's route from entry gate `gate`: the gate, its IAF, then ApproachRoute.
    // Empty without that gate or a runway in use.
    [[nodiscard]] std::vector<RouteLeg> ArrivalRoute(std::string_view gate) const;
    // From `from` to the landing runway's IF: downwind first when `from` is beside or
    // beyond the runway, then base unless already lined up far out, then the IF
    [[nodiscard]] std::vector<RouteLeg> ApproachRoute(Vec2 from) const;
    // The inbound course of the hold at `fix`: published at an IAF (toward the airport)
    // and an IF (the landing direction); anywhere else, the way in from `from`
    [[nodiscard]] float HoldInboundDeg(const Waypoint& fix, Vec2 from) const;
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

// The wind at a flight level for `surface` wind: veering by up to 30° and doubling by
// 3000 ft, above the surface's friction. As the air's velocity in kt (x east, y north).
[[nodiscard]] Vec2 WindAt(const Wind& surface, float fl);

// Marks the runways in use for wind from `windFromDeg`, as a real airport would: of the
// longest strip, the end that lands most nearly into the wind, plus every runway within
// 30° of it, e.g. both 27s at Heathrow. Builds the procedures for them again.
void UseRunwaysForWind(Airspace& airspace, float windFromDeg);

// Generated procedures (real ones aren't in the open data): replaces `points` with an
// IAF for each gate (its first three letters + "AR": LAM -> LAMAR) and the landing
// runway's IF ("IF27R"), base fixes ("BN27R" = base, north side) and downwind fixes
// ("DN27R")
void BuildProcedures(Airspace& airspace);

// Arrival route constraints: at or below these levels and speeds at each kind of fix
inline constexpr float kIafMaxFL = 80.f, kIafMaxKt = 250.f;
inline constexpr float kDownwindMaxFL = 50.f, kDownwindMaxKt = 220.f;
inline constexpr float kBaseMaxFL = 40.f, kBaseMaxKt = 210.f;
inline constexpr float kIfMaxFL = 30.f, kIfMaxKt = 180.f;
// The IF's distance out, and how far base and downwind are to the side of the centreline
inline constexpr float kIfDistanceNM = 10.f;
inline constexpr float kPatternOffsetNM = 5.f;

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
    std::vector<Airspace::Neighbour> nearby;  // NearbyAirports, when looked up
};

// Scans the database for `icao` (case-insensitive); nullopt if it isn't there
[[nodiscard]] std::optional<AirportRecord> FindAirport(std::istream& db, std::string icao);

// Up to `count` other airports 80-500 NM from `from`, nearest first, with their bearings
[[nodiscard]] std::vector<Airspace::Neighbour> NearbyAirports(std::istream& db, GeoPoint from,
                                                              std::size_t count);

// The airport's runways in the frame of `projection` (normally centred on the airport),
// with no fixes, in use for a westerly wind (the prevailing one at mid latitudes)
[[nodiscard]] Airspace AirportAirspace(const AirportRecord& airport,
                                       const LocalProjection& projection);

// Adds up to 5 entry/exit gates inside `sector`, spread around the airport: nearby VORs
// and NDBs where there are some, else NORTH / EAST / SOUTH / WEST
void AddGates(Airspace& airspace, const AirportRecord& airport,
              const LocalProjection& projection, const Rect& sector);

// Moves any gate less than 1 NM inside `sector` in towards the airport until it is, and
// rebuilds the procedures. The built-in gates are fixed, and a small window makes a small
// sector: a gate outside it sends arrivals straight back out.
void KeepGatesInside(Airspace& airspace, const Rect& sector);
