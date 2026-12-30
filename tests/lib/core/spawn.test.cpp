#include <gtest/gtest.h>

#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "core/airspace.hpp"
#include "core/geo.hpp"
#include "core/simulation.hpp"

// Spawned traffic must come into the sector and stay there until the controller acts:
// an arrival that leaves is a strike the player could do nothing about. The sector comes
// from the window size, so the sizes here include slim ones.

namespace
{
struct Sector
{
    const char* name;
    Rect rect;
};

// The default, a minimum 720x560 window (scope 418x560 px at 15 px/NM), a window below
// the minimum (a window manager can ignore it) and a wide, short one
const std::vector<Sector> kSectors{{"default", Simulation::kDefaultSector},
                                   {"slim", Rect{-13.9f, 13.9f, -18.7f, 18.7f}},
                                   {"slimmer", Rect{-10.f, 10.f, -18.7f, 18.7f}},
                                   {"short", Rect{-30.f, 30.f, -12.f, 12.f}}};

// As RadarControl::Start makes it
Airspace Game(const std::string& icao, const Rect& window)
{
    const Rect sector = Simulation::AtLeastMinimum(window);
    if (icao.empty()) return Airspace::Builtin();
    std::ifstream db(ATCOS_ASSETS_DIR "/airports.txt");
    const auto airport = FindAirport(db, icao);
    EXPECT_TRUE(airport) << icao;
    const LocalProjection projection(airport->reference);
    Airspace airspace = AirportAirspace(*airport, projection);
    AddGates(airspace, *airport, projection, sector);
    return airspace;
}

const std::vector<std::string> kAirports{"", "EGLL", "VABB", "VAPO", "KJFK"};

std::string Where(const std::string& icao, const Sector& sector)
{
    return (icao.empty() ? std::string("built-in") : icao) + " in the " + sector.name +
           " sector";
}
}  // namespace

TEST(Spawns, GatesAndProceduresAreInsideTheSector)
{
    for (const auto& sector : kSectors)
        for (const auto& icao : kAirports)
        {
            const Simulation sim(sector.rect, 1, Game(icao, sector.rect));
            const Airspace& airspace = sim.GetAirspace();
            const Rect area = sim.GetSector();
            ASSERT_FALSE(airspace.fixes.empty()) << Where(icao, sector);
            for (const auto& gate : airspace.fixes)
                EXPECT_GE(area.EdgeDistance({gate.x, gate.y}), 1.f - 1e-3f)
                    << gate.name << ", " << Where(icao, sector);
            for (const auto& fix : airspace.points)
                EXPECT_GT(area.EdgeDistance({fix.x, fix.y}), 0.f)
                    << fix.name << ", " << Where(icao, sector);
        }
}

TEST(Spawns, ASmallWindowStillGetsTheMinimumSector)
{
    const Simulation sim(kSectors[2].rect, 1);
    const Rect area = sim.GetSector();
    EXPECT_FLOAT_EQ(area.minX, -Simulation::kMinSectorHalfNM);
    EXPECT_FLOAT_EQ(area.maxX, Simulation::kMinSectorHalfNM);
    EXPECT_FLOAT_EQ(area.maxY, 18.7f);  // already more than the minimum
}

TEST(Spawns, BuiltinGatesKeepTheirBearing)
{
    const Rect slim = kSectors[1].rect;
    const Simulation sim(slim, 1);
    const Airspace builtin = Airspace::Builtin();
    for (const auto& gate : builtin.fixes)
    {
        const Waypoint* moved = sim.GetAirspace().FindFix(gate.name);
        ASSERT_TRUE(moved) << gate.name;
        EXPECT_NEAR(HeadingDiff(BearingDeg({0.f, 0.f}, {gate.x, gate.y}),
                                BearingDeg({0.f, 0.f}, {moved->x, moved->y})),
                    0.f, 0.1f)
            << gate.name;
    }
}

TEST(Spawns, SpawnedTrafficFliesIntoTheSector)
{
    // Every new aircraft is at the edge and, a minute later, further inside it
    for (const auto& sector : kSectors)
        for (const auto& icao : kAirports)
        {
            Simulation sim(sector.rect, 3, Game(icao, sector.rect));
            sim.SetAutoSpawn(false);
            std::vector<SquawkCode> spawned;
            for (int i = 0; i < 12; ++i)
            {
                const auto before = sim.GetAircraft();
                if (!sim.SpawnAircraft()) continue;
                for (const auto& [sq, ac] : sim.GetAircraft())
                    if (!before.count(sq)) spawned.push_back(sq);
            }
            const Rect area = sim.GetSector();
            std::map<SquawkCode, float> start;
            for (const auto& sq : spawned)
                start[sq] = area.EdgeDistance(sim.GetAircraft().at(sq).GetPosition());
            const float wallSec = 60.f / sim.GetTimeScale();
            for (int step = 0; step < 10; ++step) sim.Update(wallSec / 10.f);
            for (const auto& sq : spawned)
            {
                const auto it = sim.GetAircraft().find(sq);
                ASSERT_NE(it, sim.GetAircraft().end())
                    << sq.GetString() << " left within a minute, " << Where(icao, sector);
                if (it->second.GetFlightPlan().kind == FlightPlan::Kind::Departure) continue;
                EXPECT_GT(area.EdgeDistance(it->second.GetPosition()), start[sq])
                    << it->second.GetCallsign() << " heads out, " << Where(icao, sector);
            }
        }
}

TEST(Spawns, NoArrivalLeavesWithoutInstructions)
{
    // Half an hour of traffic and no controller: arrivals fly their routes and hold, so
    // none of them leaves (each would be a strike)
    for (const auto& sector : kSectors)
        for (const auto& icao : kAirports)
            for (unsigned int seed = 1; seed <= 3; ++seed)
            {
                Simulation sim(sector.rect, seed, Game(icao, sector.rect));
                const float wallStep = 1.5f / sim.GetTimeScale();  // 1.5 game seconds
                for (int step = 0; step < 1200; ++step)
                {
                    sim.Update(wallStep);
                    for (const auto& e : sim.ConsumeEvents())
                        EXPECT_NE(e.kind, GameEvent::Kind::MissedArrival)
                            << e.text << ", " << Where(icao, sector) << ", seed " << seed;
                }
                EXPECT_EQ(sim.GetSession().stats.missedArrivals, 0) << Where(icao, sector);
            }
}
