#include <gtest/gtest.h>

#include "core/aircraft.hpp"

// Units: position NM (x east, y north), speed kt, level FL, time simulated seconds.

static Aircraft MakeAc(float x = 0.f, float y = 0.f, float hdg = 0.f, float kt = 0.f,
                       unsigned int fl = 0U)
{
    Aircraft a;
    a.SetPosition(x, y);
    a.SetHeading(hdg);
    a.SetTargetHeading(hdg);
    a.SetSpeed(kt);
    a.SetTargetSpeed(kt);
    a.SetFlightLevel(fl);
    a.SetTargetFlightLevel(fl);
    return a;
}

static void Fly(Aircraft& a, float seconds, float dt = 0.1f)
{
    for (float t = 0.f; t < seconds - 1e-4f; t += dt) a.Update(dt);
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

// ─── Turn rate (slow aircraft fly a standard-rate turn: 3°/s) ─────────────────

TEST(AircraftPhysics, SlowAircraftTurnsAtStandardRate)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 100.f);
    a.SetTargetHeading(90.f);
    Fly(a, 10.f);
    EXPECT_NEAR(a.GetHeading(), 30.f, 0.5f);
}

TEST(AircraftPhysics, TurnStopsAtTarget)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 100.f);
    a.SetTargetHeading(30.f);
    Fly(a, 60.f);  // 30° needs 10 s
    EXPECT_NEAR(a.GetHeading(), 30.f, 0.01f);
}

TEST(AircraftPhysics, TurnClockwiseAcrossZero)
{
    // 350° → 10°: shortest path is +20° (clockwise); after 3 s at 3°/s → 359°
    auto a = MakeAc(0.f, 0.f, 350.f, 100.f);
    a.SetTargetHeading(10.f);
    Fly(a, 3.f);
    EXPECT_NEAR(a.GetHeading(), 359.f, 0.5f);
    Fly(a, 10.f);
    EXPECT_NEAR(a.GetHeading(), 10.f, 0.01f);
}

TEST(AircraftPhysics, TurnCounterClockwiseAcrossZero)
{
    // 10° → 350°: shortest path is −20°; after 3 s at 3°/s → 1°
    auto a = MakeAc(0.f, 0.f, 10.f, 100.f);
    a.SetTargetHeading(350.f);
    Fly(a, 3.f);
    EXPECT_NEAR(a.GetHeading(), 1.f, 0.5f);
    Fly(a, 10.f);
    EXPECT_NEAR(a.GetHeading(), 350.f, 0.01f);
}

TEST(AircraftPhysics, FastAircraftTurnsSlowerThanStandardRate)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 300.f);
    a.SetTargetHeading(90.f);
    Fly(a, 10.f);
    EXPECT_LT(a.GetHeading(), 29.f);
    EXPECT_GT(a.GetHeading(), 15.f);
}

TEST(AircraftPhysics, TurnRateExactly180IsAmbiguous)
{
    // 180° target: the formula picks one direction; either way it must get there
    auto a = MakeAc(0.f, 0.f, 0.f, 100.f);
    a.SetTargetHeading(180.f);
    Fly(a, 70.f);
    EXPECT_NEAR(a.GetHeading(), 180.f, 1.f);
}

// ─── Movement direction (360 kt = 1 NM per 10 s) ──────────────────────────────

TEST(AircraftPhysics, MovesNorthAtHeading0)
{
    auto a = MakeAc(10.f, 10.f, 0.f, 180.f);
    Fly(a, 20.f);
    EXPECT_NEAR(a.GetPosition().x, 10.f, 0.01f);
    EXPECT_NEAR(a.GetPosition().y, 11.f, 0.01f);  // north = +y
}

TEST(AircraftPhysics, MovesEastAtHeading90)
{
    auto a = MakeAc(10.f, 10.f, 90.f, 180.f);
    Fly(a, 20.f);
    EXPECT_NEAR(a.GetPosition().x, 11.f, 0.01f);
    EXPECT_NEAR(a.GetPosition().y, 10.f, 0.01f);
}

TEST(AircraftPhysics, MovesSouthAtHeading180)
{
    auto a = MakeAc(10.f, 10.f, 180.f, 180.f);
    Fly(a, 20.f);
    EXPECT_NEAR(a.GetPosition().x, 10.f, 0.01f);
    EXPECT_NEAR(a.GetPosition().y, 9.f, 0.01f);
}

TEST(AircraftPhysics, MovesWestAtHeading270)
{
    auto a = MakeAc(10.f, 10.f, 270.f, 180.f);
    Fly(a, 20.f);
    EXPECT_NEAR(a.GetPosition().x, 9.f, 0.01f);
    EXPECT_NEAR(a.GetPosition().y, 10.f, 0.01f);
}

TEST(AircraftPhysics, ZeroSpeedDoesNotMove)
{
    auto a = MakeAc(5.f, 5.f, 45.f, 0.f);
    Fly(a, 50.f);
    EXPECT_FLOAT_EQ(a.GetPosition().x, 5.f);
    EXPECT_FLOAT_EQ(a.GetPosition().y, 5.f);
}

// ─── Flight level (1000 ft/min = 10 FL/min) ───────────────────────────────────

TEST(AircraftPhysics, ClimbsAndDescendsAtItsTypesRates)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 0.f, 100U);
    a.SetType(AircraftType::A320);  // 2200 fpm up, 2000 down
    a.SetTargetFlightLevel(140U);
    Fly(a, 60.f);
    EXPECT_EQ(a.GetFlightLevel(), 122U);
    a.SetTargetFlightLevel(80U);
    Fly(a, 30.f);
    EXPECT_EQ(a.GetFlightLevel(), 112U);

    auto c = MakeAc(0.f, 0.f, 0.f, 0.f, 50U);
    c.SetType(AircraftType::C172);  // 700 fpm
    c.SetTargetFlightLevel(80U);
    Fly(c, 60.f);
    EXPECT_EQ(c.GetFlightLevel(), 57U);
}

TEST(AircraftPhysics, FliesFasterThanItsIndicatedSpeedHighUp)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 250.f, 100U);  // FL100: TAS 20% above IAS
    EXPECT_NEAR(a.GetGroundSpeed(), 300.f, 0.5f);
    Fly(a, 60.f);
    EXPECT_NEAR(a.GetPosition().y, 5.f, 0.02f);
}

TEST(AircraftPhysics, NoFasterThan250KtBelowFL100)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 280.f, 120U);
    a.SetTargetFlightLevel(80U);
    Fly(a, 120.f);
    EXPECT_LE(a.GetTargetSpeed(), 250.f);
    EXPECT_LT(a.GetSpeed(), 280.f);
}

TEST(AircraftPhysics, DriftsWithTheWindOnAHeading)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 180.f, 0U);
    a.SetWind({20.f, 0.f});  // from the west
    Fly(a, 180.f);
    EXPECT_NEAR(a.GetPosition().x, 1.f, 0.02f);  // 20 kt for 3 minutes
    EXPECT_NEAR(a.GetPosition().y, 9.f, 0.02f);
    EXPECT_NEAR(a.GetTrack(), 6.3f, 0.2f);
}

TEST(AircraftPhysics, FlightLevelDoesNotOvershoot)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 0.f, 100U);
    a.SetTargetFlightLevel(105U);
    Fly(a, 300.f);
    EXPECT_EQ(a.GetFlightLevel(), 105U);
}

TEST(AircraftPhysics, FlightLevelAlreadyAtTargetStaysStill)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 0.f, 80U);
    Fly(a, 30.f);
    EXPECT_EQ(a.GetFlightLevel(), 80U);
}

// ─── Speed (2 kt per second) ──────────────────────────────────────────────────

TEST(AircraftPhysics, AcceleratesAtFixedRate)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 200.f);
    a.SetTargetSpeed(250.f);
    Fly(a, 10.f);
    EXPECT_NEAR(a.GetSpeed(), 220.f, 0.1f);
    Fly(a, 60.f);
    EXPECT_FLOAT_EQ(a.GetSpeed(), 250.f);
}

TEST(AircraftPhysics, SpeedDoesNotGoBelowZero)
{
    auto a = MakeAc(0.f, 0.f, 0.f, 5.f);
    a.SetTargetSpeed(-100.f);
    Fly(a, 100.f);
    EXPECT_GE(a.GetSpeed(), 0.f);
}
