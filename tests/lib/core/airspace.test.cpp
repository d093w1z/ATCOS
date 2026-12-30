#include <gtest/gtest.h>

#include <fstream>
#include <sstream>

#include "core/airspace.hpp"
#include "core/simulation.hpp"

namespace
{
// Heathrow-like entry: two parallel runways, two VORs and an NDB inside the default
// sector, one VOR outside it
const char* kDb =
    "# comment\n"
    "A EGKK 51.148 -0.190 London Gatwick Airport\n"
    "R 08R 51.1446 -0.2104 26L 51.1513 -0.1641\n"
    "A EGLL 51.470748 -0.459909 London Heathrow Airport\n"
    "R 09L 51.477490 -0.489439 27R 51.477681 -0.433227\n"
    "R 09R 51.464780 -0.486808 27L 51.464957 -0.434048\n"
    "N BNN 51.72610 -0.54972 VOR-DME\n"
    "N OCK 51.30500 -0.44722 VOR-DME\n"
    "N EPM 51.31940 -0.37194 NDB\n"
    "N CPT 51.49170 -1.21972 VOR-DME\n"
    "A EGSS 51.885 0.235 London Stansted Airport\n";

AirportRecord Heathrow()
{
    std::istringstream db(kDb);
    return *FindAirport(db, "egll");
}
}  // namespace

TEST(AirportDb, FindsAirportWithItsRunwaysAndNavaidsOnly)
{
    const AirportRecord a = Heathrow();
    EXPECT_EQ(a.icao, "EGLL");
    EXPECT_EQ(a.name, "London Heathrow Airport");
    EXPECT_NEAR(a.reference.lat, 51.470748, 1e-9);
    ASSERT_EQ(a.runways.size(), 2u);
    EXPECT_EQ(a.runways[0].id1, "09L");
    EXPECT_EQ(a.runways[0].id2, "27R");
    ASSERT_EQ(a.navaids.size(), 4u);
    EXPECT_TRUE(a.navaids[0].isVor);
    EXPECT_FALSE(a.navaids[2].isVor);

    std::istringstream db(kDb);
    EXPECT_FALSE(FindAirport(db, "KJFK"));
}

TEST(AirportDb, NearbyAirportsWithTheirBearings)
{
    std::istringstream db(std::string(kDb) +
                          "A LFPG 49.0097 2.5479 Paris Charles de Gaulle Airport\n"
                          "A EHAM 52.3086 4.7639 Amsterdam Airport Schiphol\n"
                          "A KJFK 40.6398 -73.7789 John F Kennedy International Airport\n");
    // Gatwick and Stansted are too close, New York too far; Paris is nearer
    const auto near = NearbyAirports(db, Heathrow().reference, 8);
    ASSERT_EQ(near.size(), 2u);
    EXPECT_EQ(near[0].icao, "LFPG");
    EXPECT_NEAR(near[0].bearingDeg, 143.f, 3.f);
    EXPECT_EQ(near[1].icao, "EHAM");
    EXPECT_NEAR(near[1].bearingDeg, 76.f, 3.f);

    Airspace a;
    a.neighbours = near;
    EXPECT_EQ(a.NeighbourToward(100.f), "EHAM");
    EXPECT_EQ(a.NeighbourToward(200.f), "LFPG");
    EXPECT_EQ(Airspace{}.NeighbourToward(0.f), "");
}

TEST(AirportDb, OneLandingDirectionIsActive)
{
    // Heathrow: both westerly runways
    const AirportRecord egll = Heathrow();
    EXPECT_EQ(AirportAirspace(egll, LocalProjection(egll.reference)).ActiveRunways(), "27R 27L");

    // A long 13/31 and a short crosswind 04/22: only 31 (lands on ~314°, nearer to into
    // the west wind than 13), and 22 (~217°) is more than 30° off 31, so it stays closed
    AirportRecord a{"TEST", "Test", {40.0, -74.0}, {}, {}};
    a.runways.push_back({"13", {40.03, -74.04}, "31", {39.97, -73.96}});
    a.runways.push_back({"04", {39.99, -74.01}, "22", {40.01, -73.99}});
    EXPECT_EQ(AirportAirspace(a, LocalProjection(a.reference)).ActiveRunways(), "31");
}

TEST(AirportDb, RunwaysInUseFollowTheWind)
{
    const AirportRecord egll = Heathrow();
    Airspace a = AirportAirspace(egll, LocalProjection(egll.reference));
    UseRunwaysForWind(a, 60.f);
    EXPECT_EQ(a.ActiveRunways(), "09L 09R");

    Airspace builtin = Airspace::Builtin();
    UseRunwaysForWind(builtin, 120.f);
    EXPECT_EQ(builtin.ActiveRunways(), "09");
    UseRunwaysForWind(builtin, 350.f);  // a crosswind: the end with less tailwind
    EXPECT_EQ(builtin.ActiveRunways(), "27");
}

TEST(AirportDb, RunwaysGetBothLandingDirections)
{
    const AirportRecord a = Heathrow();
    const Airspace airspace = AirportAirspace(a, LocalProjection(a.reference));
    EXPECT_EQ(airspace.name, "EGLL");
    ASSERT_EQ(airspace.runways.size(), 4u);
    EXPECT_TRUE(airspace.fixes.empty());

    const Runway* r27l = airspace.FindRunway("27L");
    const Runway* r09r = airspace.FindRunway("09R");
    ASSERT_TRUE(r27l && r09r);
    // 27L lands west from the east end, south of the airport reference point
    EXPECT_NEAR(r27l->headingDeg, 270.f, 1.f);
    EXPECT_NEAR(r09r->headingDeg, 90.f, 1.f);
    EXPECT_GT(r27l->thresholdX, 0.5f);
    EXPECT_LT(r27l->thresholdY, 0.f);
    EXPECT_FLOAT_EQ(r27l->endX, r09r->thresholdX);
    // ~3.9 km long
    EXPECT_NEAR(Distance({r27l->thresholdX, r27l->thresholdY}, {r27l->endX, r27l->endY}), 1.9f,
                0.1f);
}

TEST(AirportDb, GatesAreNavaidsInsideTheSectorSpreadApart)
{
    const AirportRecord a = Heathrow();
    const LocalProjection proj(a.reference);
    Airspace airspace = AirportAirspace(a, proj);
    AddGates(airspace, a, proj, Simulation::kDefaultSector);

    // BNN (north, 15 NM) and OCK (south, 10 NM) are VORs; EPM (NDB) is too close to OCK in
    // bearing; CPT is outside the sector. NORTH is too close to BNN; EAST and WEST fill
    // the gaps.
    std::vector<std::string> names;
    for (const auto& wp : airspace.fixes) names.push_back(wp.name);
    EXPECT_EQ(names, (std::vector<std::string>{"BNN", "OCK", "EAST", "WEST"}));
    for (const auto& wp : airspace.fixes)
        EXPECT_GE(Simulation::kDefaultSector.EdgeDistance({wp.x, wp.y}), 1.f) << wp.name;
}

TEST(AirportDb, NoNavaidsGivesCompassGates)
{
    AirportRecord a = Heathrow();
    a.navaids.clear();
    const LocalProjection proj(a.reference);
    Airspace airspace = AirportAirspace(a, proj);
    AddGates(airspace, a, proj, Simulation::kDefaultSector);
    ASSERT_EQ(airspace.fixes.size(), 4u);
    EXPECT_EQ(airspace.fixes[0].name, "NORTH");
    EXPECT_FLOAT_EQ(airspace.fixes[0].y, Simulation::kDefaultSector.maxY - 3.f);
}

TEST(AirportDb, GameAtARealAirport)
{
    const AirportRecord a = Heathrow();
    const LocalProjection proj(a.reference);
    Airspace airspace = AirportAirspace(a, proj);
    AddGates(airspace, a, proj, Simulation::kDefaultSector);
    Simulation sim(Simulation::kDefaultSector, 7, airspace);

    // Overflights leave via the airport's gates
    for (int i = 0; i < 40; ++i) (void)sim.SpawnAircraft();
    for (const auto& [sq, ac] : sim.GetAircraft())
        if (!ac.GetFlightPlan().IsArrival())
            EXPECT_TRUE(sim.GetAirspace().FindFix(ac.GetFlightPlan().exitFix))
                << ac.GetFlightPlan().exitFix;

    // An arrival on the 27L approach can be cleared for it; ALPHA isn't a fix here
    Aircraft ac;
    ac.SetPosition(10.f, -0.4f);
    ac.SetHeading(270.f);
    ac.SetSpeed(180.f);
    ac.SetFlightLevel(30);
    FlightPlan arrival;
    arrival.kind = FlightPlan::Kind::Arrival;
    ac.SetFlightPlan(arrival);
    sim.AddAircraft("7777", ac);
    EXPECT_EQ(sim.Execute("7777 ILS 27L").text, "7777, cleared ILS 27L");
    EXPECT_EQ(sim.Execute("7777 ILS 09R").text,
              "Unable ILS: runway 09R not in use, active 27R 27L");
    EXPECT_NE(sim.Execute("7777 DCT ALPHA").text.find("Unknown waypoint"), std::string::npos);
    EXPECT_EQ(sim.Execute("7777 DCT BNN").text, "7777, direct BNN");
}

TEST(AirportDb, BundledDatabaseHasMajorAirports)
{
    for (const char* icao : {"EGLL", "KJFK", "VABB", "RJTT", "YSSY"})
    {
        std::ifstream db(ATCOS_ASSETS_DIR "/airports.txt");
        ASSERT_TRUE(db) << "assets/airports.txt missing";
        const auto a = FindAirport(db, icao);
        ASSERT_TRUE(a) << icao;
        EXPECT_GE(a->runways.size(), 1u) << icao;
    }
}

namespace
{
std::vector<std::string> Names(const std::vector<RouteLeg>& route)
{
    std::vector<std::string> names;
    for (const auto& leg : route) names.push_back(leg.fix);
    return names;
}
}  // namespace

TEST(Procedures, IntermediateBaseAndDownwindFixesForTheLandingRunway)
{
    Airspace a = Airspace::Builtin();
    UseRunwaysForWind(a, 270.f);  // landing 27: threshold at the east end, from the east
    const Waypoint* inter = a.FindFix("IF27");
    ASSERT_NE(inter, nullptr);
    EXPECT_NEAR(inter->x, 0.8f + kIfDistanceNM, 1e-3);
    EXPECT_NEAR(inter->y, 0.f, 1e-3);
    ASSERT_NE(a.FindFix("BN27"), nullptr);
    EXPECT_NEAR(a.FindFix("BN27")->y, kPatternOffsetNM, 1e-3);
    ASSERT_NE(a.FindFix("DS27"), nullptr);
    EXPECT_NEAR(a.FindFix("DS27")->x, 0.8f, 1e-3);
    EXPECT_EQ(a.FindFix("IF09"), nullptr);  // only the runway in use has them

    UseRunwaysForWind(a, 90.f);  // the wind changes: so do the procedures
    EXPECT_EQ(a.FindFix("IF27"), nullptr);
    ASSERT_NE(a.FindFix("IF09"), nullptr);
    EXPECT_NEAR(a.FindFix("IF09")->x, -0.8f - kIfDistanceNM, 1e-3);
}

TEST(Procedures, AnIafInsideEveryGate)
{
    Airspace a = Airspace::Builtin();
    UseRunwaysForWind(a, 270.f);
    for (const auto& gate : a.fixes)
    {
        const Waypoint* iaf = a.FindFix(gate.name.substr(0, 3) + "AR");
        ASSERT_NE(iaf, nullptr) << gate.name;
        const float gateOut = Distance({gate.x, gate.y}, {0.f, 0.f});
        const float iafOut = Distance({iaf->x, iaf->y}, {0.f, 0.f});
        EXPECT_LT(iafOut, gateOut);
        EXPECT_LT(HeadingDiff(BearingDeg({0.f, 0.f}, {gate.x, gate.y}),
                              BearingDeg({0.f, 0.f}, {iaf->x, iaf->y})),
                  1.f);
    }
}

TEST(Procedures, ArrivalsFromBeyondTheRunwayFlyDownwindFirst)
{
    Airspace a = Airspace::Builtin();
    UseRunwaysForWind(a, 270.f);
    // ALPHA is north-west: beyond a runway landing west, on its right (north) side
    const auto alpha = a.ArrivalRoute("ALPHA");
    EXPECT_EQ(Names(alpha), (std::vector<std::string>{"ALPHA", "ALPAR", "DN27", "BN27", "IF27"}));
    EXPECT_EQ(alpha[0].maxFL, 0.f);  // nothing at the gate
    EXPECT_EQ(alpha[1].maxFL, kIafMaxFL);
    EXPECT_EQ(alpha[4].maxFL, kIfMaxFL);
    EXPECT_EQ(alpha[4].maxSpeedKt, kIfMaxKt);
    // CHARLIE is south-east, on the approach side: base then the IF
    EXPECT_EQ(Names(a.ArrivalRoute("CHARLIE")),
              (std::vector<std::string>{"CHARLIE", "CHAAR", "BS27", "IF27"}));
    EXPECT_TRUE(a.ArrivalRoute("NOWHERE").empty());
}

TEST(Procedures, LinedUpFarOutGoesStraightToTheIf)
{
    Airspace a = Airspace::Builtin();
    UseRunwaysForWind(a, 270.f);
    EXPECT_EQ(Names(a.ApproachRoute({20.f, 1.f})), (std::vector<std::string>{"IF27"}));
}

TEST(Wind, VeersAndStrengthensWithHeight)
{
    const Wind surface{270.f, 10.f};
    const Vec2 low = WindAt(surface, 0.f);  // from the west: the air moves east
    EXPECT_NEAR(low.x, 10.f, 0.01f);
    EXPECT_NEAR(low.y, 0.f, 0.01f);
    const Vec2 high = WindAt(surface, 60.f);  // from 300 at 20 kt
    EXPECT_NEAR(std::hypot(high.x, high.y), 20.f, 0.01f);
    EXPECT_NEAR(BearingDeg({0.f, 0.f}, high), 120.f, 0.1f);
}
