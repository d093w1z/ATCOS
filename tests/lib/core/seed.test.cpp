#include <gtest/gtest.h>

#include "core/seed.hpp"
#include "core/simulation.hpp"

namespace
{
TrafficTrack Track(Vec2 pos, float trackDeg, float altFt, float vrateFpm, float gsKt = 250.f)
{
    TrafficTrack t;
    t.last.icao24 = "abc123";
    t.last.callsign = "BAW123";
    t.last.type = "A20N";
    t.last.trackDeg = trackDeg;
    t.last.groundSpeedKt = gsKt;
    t.last.verticalRateFpm = vrateFpm;
    t.position = pos;
    t.altitudeFt = altFt;
    return t;
}

const Airspace& kAirspace = Airspace::Builtin();
const Rect kSector = Simulation::kDefaultSector;
}  // namespace

TEST(Seed, TypeMapping)
{
    EXPECT_EQ(TypeFromIcao("B789"), AircraftType::B777);
    EXPECT_EQ(TypeFromIcao("A388"), AircraftType::B777);
    EXPECT_EQ(TypeFromIcao("B38M"), AircraftType::B737);
    EXPECT_EQ(TypeFromIcao("A20N"), AircraftType::A320);
    EXPECT_EQ(TypeFromIcao("AT76"), AircraftType::ATR72);
    EXPECT_EQ(TypeFromIcao("C172"), AircraftType::C172);
    EXPECT_EQ(TypeFromIcao(""), AircraftType::A320);
}

TEST(Seed, DescendingTowardAirportIsArrival)
{
    const auto ac = AircraftFromTraffic(Track({10.f, 0.f}, 265.f, 6000.f, -800.f), kAirspace, kSector);
    ASSERT_TRUE(ac);
    EXPECT_TRUE(ac->GetFlightPlan().IsArrival());
    EXPECT_EQ(ac->GetCallsign(), "BAW123");
    EXPECT_EQ(ac->GetType(), AircraftType::A320);
    EXPECT_EQ(ac->GetFlightLevel(), 60u);
    EXPECT_FLOAT_EQ(ac->GetHeading(), 265.f);
    EXPECT_FLOAT_EQ(TrueAirspeed(ac->GetSpeed(), 60.f), 250.f);  // the reported 250 kt
    EXPECT_FLOAT_EQ(ac->GetPosition().x, 10.f);
}

TEST(Seed, ClimbingDepartureLeavesViaGateAheadHigher)
{
    // Climbing north-east from the airport: BRAVO (12.7, 13.3) is ahead
    const auto ac = AircraftFromTraffic(Track({2.f, 2.f}, 45.f, 8000.f, 2000.f), kAirspace, kSector);
    ASSERT_TRUE(ac);
    const FlightPlan& plan = ac->GetFlightPlan();
    EXPECT_FALSE(plan.IsArrival());
    EXPECT_EQ(plan.exitFix, "BRAVO");
    EXPECT_FLOAT_EQ(plan.exitFixPos.x, 12.7f);
    EXPECT_EQ(plan.exitFL, 130u);
}

TEST(Seed, LevelOverflightGetsANewLevel)
{
    const auto ac = AircraftFromTraffic(Track({-10.f, 0.f}, 90.f, 12000.f, 0.f), kAirspace, kSector);
    ASSERT_TRUE(ac);
    EXPECT_FALSE(ac->GetFlightPlan().IsArrival());
    EXPECT_NE(ac->GetFlightPlan().exitFL, ac->GetFlightLevel());
}

TEST(Seed, SkipsTrafficOutsideTheJob)
{
    // Cruising overhead, nearly on the ground, outside the sector, about to leave it
    EXPECT_FALSE(AircraftFromTraffic(Track({0.f, 5.f}, 90.f, 36000.f, 0.f), kAirspace, kSector));
    EXPECT_FALSE(AircraftFromTraffic(Track({0.f, 5.f}, 90.f, 800.f, -700.f), kAirspace, kSector));
    EXPECT_FALSE(AircraftFromTraffic(Track({30.f, 0.f}, 270.f, 8000.f, 0.f), kAirspace, kSector));
    EXPECT_FALSE(AircraftFromTraffic(Track({18.f, 0.f}, 90.f, 8000.f, 0.f), kAirspace, kSector));
}

TEST(Seed, SimulationTakesSeededAircraftByCallsign)
{
    Simulation sim(kSector, 1);
    sim.SetAutoSpawn(false);
    sim.Reset();
    EXPECT_TRUE(sim.GetAircraft().empty());

    const auto ac = AircraftFromTraffic(Track({10.f, 0.f}, 265.f, 6000.f, -800.f), kAirspace, kSector);
    const auto squawk = sim.AddSeeded(*ac);
    ASSERT_TRUE(squawk);
    EXPECT_EQ(sim.Find(*squawk)->GetSquawkCode(), squawk->GetString());

    EXPECT_EQ(sim.Execute("baw123 HDG 250").text, "BAW123, turn left heading 250");
    EXPECT_FLOAT_EQ(sim.Find(*squawk)->GetTargetHeading(), 250.f);
    EXPECT_EQ(sim.Execute(squawk->GetString() + " FL 40").text, "BAW123, descend 4000 ft");

    // A second aircraft on top of the first is not clear of traffic
    EXPECT_FALSE(sim.AddSeeded(*ac));
}

TEST(Seed, ArrivalOnFinalStaysOnTheIls)
{
    Airspace airspace = Airspace::Builtin();
    UseRunwaysForWind(airspace, 270.f);
    // 8 NM east of runway 27, heading west, on the glideslope
    const auto ac =
        AircraftFromTraffic(Track({8.8f, 0.2f}, 268.f, 2600.f, -700.f, 150.f), airspace, kSector);
    ASSERT_TRUE(ac);
    EXPECT_TRUE(ac->GetFlightPlan().IsArrival());
    EXPECT_TRUE(ac->IsOnILS());
    EXPECT_NE(ac->GetApproachMode(), Aircraft::ApproachMode::Armed);
}

TEST(Seed, ArrivalElsewhereFliesTheApproachRoute)
{
    Airspace airspace = Airspace::Builtin();
    UseRunwaysForWind(airspace, 270.f);
    // North of the airport heading south-east, descending: downwind, base, IF
    const auto ac =
        AircraftFromTraffic(Track({0.f, 10.f}, 120.f, 6000.f, -800.f), airspace, kSector);
    ASSERT_TRUE(ac);
    EXPECT_FALSE(ac->IsOnILS());
    EXPECT_TRUE(ac->IsOwnNav());
    ASSERT_FALSE(ac->GetRoute().empty());
    EXPECT_EQ(ac->GetRoute().back().fix, "IF27");
}
