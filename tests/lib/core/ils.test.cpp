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

TEST(Ils, ArmedOutsideConeGoesAroundIfItNeverJoins)
{
    auto a = MakeAc(7.5f, -6.7f, 270.f, 40U);  // 6.7 NM out, 6.7 NM off course
    ASSERT_TRUE(a.ArmILS(Ils("27")));
    EXPECT_EQ(a.GetApproachMode(), Aircraft::ApproachMode::Armed);
    Fly(a, 600.f);  // flies its heading parallel to the runway, past it
    EXPECT_FALSE(a.IsOnILS());
    EXPECT_EQ(a.TakeGoAround(), "never joined the localiser");
}

TEST(Ils, ArmedOnAnInterceptHeadingJoinsAndLands)
{
    auto a = MakeAc(13.f, -6.f, 315.f, 40U);  // south-east, heading for the centreline
    ASSERT_TRUE(a.ArmILS(Ils("27")));
    EXPECT_EQ(a.GetApproachMode(), Aircraft::ApproachMode::Armed);
    Fly(a, 900.f);
    EXPECT_TRUE(a.IsLanded());
}

TEST(Ils, ArmedBeyondRangeJoinsLater)
{
    auto a = MakeAc(0.8f + kIlsCaptureRangeNM + 3.f, 0.f, 270.f, 40U);
    ASSERT_TRUE(a.ArmILS(Ils("27")));
    EXPECT_EQ(a.GetApproachMode(), Aircraft::ApproachMode::Armed);
    Fly(a, 900.f);
    EXPECT_TRUE(a.IsLanded());
}

TEST(Ils, HeadingKeepsTheArmedIls)
{
    auto a = MakeAc(7.5f, 0.f, 90.f, 30U);  // on the centreline, flying away
    ASSERT_TRUE(a.ArmILS(Ils("27")));
    a.Update(10.f);
    EXPECT_EQ(a.GetApproachMode(), Aircraft::ApproachMode::Armed);
    a.AssignHeading(270.f);
    EXPECT_TRUE(a.IsOnILS());
    Fly(a, 900.f);
    EXPECT_TRUE(a.IsLanded());
}

TEST(Ils, CheckSaysWhenItWouldJoin)
{
    EXPECT_EQ(MakeAc(11.5f, -0.7f, 270.f, 40U).CheckIls(Ils("27")).join, Aircraft::IlsJoin::Now);
    EXPECT_EQ(MakeAc(7.5f, -6.7f, 270.f, 40U).CheckIls(Ils("27")).join, Aircraft::IlsJoin::Later);
    EXPECT_EQ(MakeAc(-8.5f, 0.f, 270.f, 40U).CheckIls(Ils("27")).join, Aircraft::IlsJoin::Never);
    EXPECT_NEAR(MakeAc(12.8f, 0.f, 270.f, 40U).CheckIls(Ils("27")).glideslopeFL,
                12.f * kGlideslopeFLPerNM, 0.1f);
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

TEST(Ils, LandsInACrosswind)
{
    auto a = MakeAc(13.3f, 0.f, 270.f, 30U);
    a.SetWind({0.f, 25.f});  // 25 kt from the south
    ASSERT_TRUE(a.ArmILS(Ils("27")));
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
