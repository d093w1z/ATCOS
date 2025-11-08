#include <gtest/gtest.h>
#include "core/aircraft.hpp"

struct PhysicsAircraft : Aircraft
{
    void update() override {}
};

static PhysicsAircraft MakeAc(float x = 0.f, float y = 0.f, float hdg = 0.f,
                               float spd = 0.f, unsigned int fl = 0U)
{
    PhysicsAircraft a;
    a.SetPosition(x, y);
    a.SetHeading(hdg);
    a.SetTargetHeading(hdg);
    a.SetSpeed(spd);
    a.SetTargetSpeed(spd);
    a.SetFlightLevel(fl);
    a.SetTargetFlightLevel(fl);
    return a;
}

// ─── Heading wrap ─────────────────────────────────────────────────────────────

TEST(AircraftPhysics, SetHeading360WrapsToZero)
{
    auto a = MakeAc();
    a.SetHeading(360.f);
    EXPECT_FLOAT_EQ(a.GetHeading(), 0.f);
}

TEST(AircraftPhysics, SetHeadingNegativeWraps)
{
    auto a = MakeAc();
    a.SetHeading(-10.f);
    EXPECT_NEAR(a.GetHeading(), 350.f, 0.001f);
}

TEST(AircraftPhysics, SetHeadingLargePositiveWraps)
{
    auto a = MakeAc();
    a.SetHeading(720.f);
    EXPECT_FLOAT_EQ(a.GetHeading(), 0.f);
}

TEST(AircraftPhysics, SetTargetHeadingNegativeWraps)
{
    auto a = MakeAc();
    a.SetTargetHeading(-90.f);
    EXPECT_NEAR(a.GetTargetHeading(), 270.f, 0.001f);
}

// ─── Turn rate ────────────────────────────────────────────────────────────────

TEST(AircraftPhysics, TurnRateIs45DegPerSec)
{
    auto a = MakeAc(0.f, 0.f, 0.f);
    a.SetTargetHeading(90.f);
    a.Update(1.0f);  // 1 visual second
    EXPECT_NEAR(a.GetHeading(), 45.f, 0.5f);
}

TEST(AircraftPhysics, TurnStopsAtTarget)
{
    auto a = MakeAc(0.f, 0.f, 0.f);
    a.SetTargetHeading(30.f);
    // 30° at 45°/sec = 0.67 sec; update for 2 sec — must not overshoot
    a.Update(2.0f);
    EXPECT_NEAR(a.GetHeading(), 30.f, 0.01f);
}

TEST(AircraftPhysics, TurnClockwiseAcrossZero)
{
    // 350° → 10°: shortest path is +20° (clockwise)
    auto a = MakeAc(0.f, 0.f, 350.f);
    a.SetTargetHeading(10.f);
    a.Update(1.0f);  // 45°/sec × 1s = 45°, but target only 20° away
    EXPECT_NEAR(a.GetHeading(), 10.f, 0.01f);
}

TEST(AircraftPhysics, TurnCounterClockwiseAcrossZero)
{
    // 10° → 350°: shortest path is −20° (counterclockwise)
    auto a = MakeAc(0.f, 0.f, 10.f);
    a.SetTargetHeading(350.f);
    a.Update(1.0f);  // target only 20° away
    EXPECT_NEAR(a.GetHeading(), 350.f, 0.01f);
}

TEST(AircraftPhysics, TurnRatePartialStep)
{
    // Use 90° target (clearly clockwise from 0°); 45°/sec × 0.5s = 22.5° turned
    auto a = MakeAc(0.f, 0.f, 0.f);
    a.SetTargetHeading(90.f);
    a.Update(0.5f);
    EXPECT_NEAR(a.GetHeading(), 22.5f, 0.5f);
}

TEST(AircraftPhysics, TurnRateExactly180IsAmbiguous)
{
    // 180° target: formula picks the counterclockwise direction (delta = -180)
    // This documents the known behaviour rather than asserting a specific direction.
    auto a = MakeAc(0.f, 0.f, 0.f);
    a.SetTargetHeading(180.f);
    for (int i = 0; i < 5 * 144; ++i) a.Update(1.f / 144.f);
    // After plenty of time the aircraft must reach 180° via either direction
    EXPECT_NEAR(a.GetHeading(), 180.f, 1.f);
}

// ─── Movement direction ───────────────────────────────────────────────────────

TEST(AircraftPhysics, MovesNorthAtHeading0)
{
    auto a = MakeAc(100.f, 100.f, 0.f, 10.f);
    a.SetTargetHeading(0.f);
    a.Update(1.0f);
    EXPECT_NEAR(a.GetPosition().Lat, 100.f, 0.1f);   // no x movement
    EXPECT_NEAR(a.GetPosition().Long, 90.f, 0.1f);   // y decreases (screen north)
}

TEST(AircraftPhysics, MovesEastAtHeading90)
{
    auto a = MakeAc(100.f, 100.f, 90.f, 10.f);
    a.SetTargetHeading(90.f);
    a.Update(1.0f);
    EXPECT_NEAR(a.GetPosition().Lat, 110.f, 0.1f);   // x increases
    EXPECT_NEAR(a.GetPosition().Long, 100.f, 0.1f);  // no y movement
}

TEST(AircraftPhysics, MovesSouthAtHeading180)
{
    auto a = MakeAc(100.f, 100.f, 180.f, 10.f);
    a.SetTargetHeading(180.f);
    a.Update(1.0f);
    EXPECT_NEAR(a.GetPosition().Lat, 100.f, 0.1f);   // no x movement
    EXPECT_NEAR(a.GetPosition().Long, 110.f, 0.1f);  // y increases
}

TEST(AircraftPhysics, MovesWestAtHeading270)
{
    auto a = MakeAc(100.f, 100.f, 270.f, 10.f);
    a.SetTargetHeading(270.f);
    a.Update(1.0f);
    EXPECT_NEAR(a.GetPosition().Lat, 90.f, 0.1f);    // x decreases
    EXPECT_NEAR(a.GetPosition().Long, 100.f, 0.1f);  // no y movement
}

TEST(AircraftPhysics, ZeroSpeedDoesNotMove)
{
    auto a = MakeAc(50.f, 50.f, 45.f, 0.f);
    a.Update(5.0f);
    EXPECT_FLOAT_EQ(a.GetPosition().Lat, 50.f);
    EXPECT_FLOAT_EQ(a.GetPosition().Long, 50.f);
}

// ─── Flight level ─────────────────────────────────────────────────────────────

TEST(AircraftPhysics, FlightLevelClimbsAtConstantRate)
{
    auto a = MakeAc();
    a.SetFlightLevel(100U);
    a.SetTargetFlightLevel(120U);  // 20 FL to climb
    // 2 FL/sec × 5 sec = 10 FL climbed
    for (int i = 0; i < 5 * 144; ++i) a.Update(1.f / 144.f);
    EXPECT_NEAR(static_cast<int>(a.GetFlightLevel()), 110, 1);
}

TEST(AircraftPhysics, FlightLevelDescendsCorrectly)
{
    auto a = MakeAc();
    a.SetFlightLevel(100U);
    a.SetTargetFlightLevel(90U);
    // 2 FL/sec × 3 sec = 6 FL descended
    for (int i = 0; i < 3 * 144; ++i) a.Update(1.f / 144.f);
    EXPECT_NEAR(static_cast<int>(a.GetFlightLevel()), 94, 1);
}

TEST(AircraftPhysics, FlightLevelDoesNotOvershoot)
{
    auto a = MakeAc();
    a.SetFlightLevel(100U);
    a.SetTargetFlightLevel(105U);
    // Way more time than needed
    for (int i = 0; i < 30 * 144; ++i) a.Update(1.f / 144.f);
    EXPECT_EQ(a.GetFlightLevel(), 105U);
}

TEST(AircraftPhysics, FlightLevelAlreadyAtTargetStaysStill)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 0.f, 80U);
    a.SetTargetFlightLevel(80U);
    for (int i = 0; i < 100; ++i) a.Update(1.f / 60.f);
    EXPECT_EQ(a.GetFlightLevel(), 80U);
}

// ─── Speed ────────────────────────────────────────────────────────────────────

TEST(AircraftPhysics, SpeedConvergesWithLerp)
{
    auto a = MakeAc();
    a.SetSpeed(0.f);
    a.SetTargetSpeed(100.f);
    // After 1 second (144 frames at 1/144 dt), should be ~63% of the way: ≈63 px/s
    for (int i = 0; i < 144; ++i) a.Update(1.f / 144.f);
    EXPECT_GT(a.GetSpeed(), 55.f);
    EXPECT_LT(a.GetSpeed(), 75.f);
}

TEST(AircraftPhysics, SpeedDoesNotGoBelowZero)
{
    auto a = MakeAc();
    a.SetSpeed(5.f);
    a.SetTargetSpeed(-100.f);
    for (int i = 0; i < 1000; ++i) a.Update(0.1f);
    EXPECT_GE(a.GetSpeed(), 0.f);
}
