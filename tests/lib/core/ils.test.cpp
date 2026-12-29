#include <gtest/gtest.h>

#include "core/aircraft.hpp"
#include "core/airspace.hpp"

namespace
{
Aircraft MakeAc(float x, float y, float hdg, unsigned int fl)
{
    Aircraft a;
    a.SetPosition(x, y);
    a.SetHeading(hdg);
    a.SetTargetHeading(hdg);
    a.SetSpeed(140.f);
    a.SetTargetSpeed(140.f);
    a.SetFlightLevel(fl);
    a.SetTargetFlightLevel(fl);
    return a;
}

Aircraft::ILSTarget Ils(std::string_view rwyId)
{
    const Runway* rwy = Airspace::Builtin().FindRunway(rwyId);
    return {rwy->headingDeg, rwy->thresholdX, rwy->thresholdY, kGlideslopeFLPerNM};
}

// Step until landed, ILS dropped, or timeout (simulated seconds)
void Fly(Aircraft& a, float seconds)
{
    constexpr float dt = 0.25f;
    for (float t = 0.f; t < seconds && a.IsOnILS() && !a.IsLanded(); t += dt) a.Update(dt);
}
}  // namespace

// Positions in NM from the aerodrome. RWY 27's threshold is the east end (0.8, 0), so its
// approach comes in from the east; 140 kt covers 12 NM in about 5 minutes.

TEST(Ils, RunwayThresholdsAreAtTheLandingEnd)
{
    const Airspace& a = Airspace::Builtin();
    EXPECT_GT(a.FindRunway("27")->thresholdX, a.FindRunway("09")->thresholdX);
    EXPECT_EQ(a.FindRunway("18"), nullptr);
}

TEST(Ils, ArmAcceptedInsideCone)
{
    auto a = MakeAc(11.5f, -0.7f, 270.f, 40U);
    EXPECT_TRUE(a.ArmILS(Ils("27")));
    EXPECT_EQ(a.GetApproachMode(), Aircraft::ApproachMode::Intercepting);
}

TEST(Ils, ArmRejectedPastThreshold)
{
    auto a = MakeAc(-8.5f, 0.f, 270.f, 40U);
    EXPECT_FALSE(a.ArmILS(Ils("27")));
    EXPECT_FALSE(a.IsOnILS());
}

TEST(Ils, ArmRejectedOutsideCone)
{
    auto a = MakeAc(7.5f, -6.7f, 270.f, 40U);  // 6.7 NM out, 6.7 NM off course
    EXPECT_FALSE(a.ArmILS(Ils("27")));
}

TEST(Ils, ArmRejectedBeyondRange)
{
    auto a = MakeAc(0.8f + kIlsCaptureRangeNM + 0.7f, 0.f, 270.f, 40U);
    EXPECT_FALSE(a.ArmILS(Ils("27")));
}

TEST(Ils, ArmRejectedHeadingAway)
{
    auto a = MakeAc(7.5f, 0.f, 90.f, 40U);
    EXPECT_FALSE(a.ArmILS(Ils("27")));
}

TEST(Ils, InterceptsFromOffsetAndLands)
{
    auto a = MakeAc(12.8f, -1.3f, 270.f, 40U);  // 1.3 NM south of the centreline
    ASSERT_TRUE(a.ArmILS(Ils("27")));
    Fly(a, 600.f);
    EXPECT_TRUE(a.IsLanded());
}

TEST(Ils, LandsOnRunway09FromTheWest)
{
    auto a = MakeAc(-11.5f, 0.3f, 90.f, 35U);
    ASSERT_TRUE(a.ArmILS(Ils("09")));
    Fly(a, 600.f);
    EXPECT_TRUE(a.IsLanded());
}

TEST(Ils, TooHighGoesAround)
{
    auto a = MakeAc(12.8f, 0.f, 270.f, 100U);  // far above the glideslope
    ASSERT_TRUE(a.ArmILS(Ils("27")));
    Fly(a, 600.f);
    EXPECT_FALSE(a.IsLanded());
    EXPECT_FALSE(a.IsOnILS());
    EXPECT_GE(a.GetTargetFlightLevel(), 30U);
    EXPECT_FLOAT_EQ(a.GetTargetHeading(), 270.f);
    EXPECT_EQ(a.TakeGoAround(), "too high");
    EXPECT_EQ(a.TakeGoAround(), std::nullopt);  // reported once
}

TEST(Ils, GlideslopeLevelFallsTowardTheRunway)
{
    auto a = MakeAc(12.8f, 0.f, 270.f, 40U);
    EXPECT_EQ(a.GlideslopeFL(), std::nullopt);  // not cleared yet
    ASSERT_TRUE(a.ArmILS(Ils("27")));
    EXPECT_NEAR(*a.GlideslopeFL(), 12.f * kGlideslopeFLPerNM, 0.1f);  // 12 NM to go
}
