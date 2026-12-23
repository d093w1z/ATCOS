#include <gtest/gtest.h>

#include "core/aircraft.hpp"
#include "core/waypoint.hpp"

namespace
{
struct IlsAircraft : Aircraft
{
    void update() override {}
};

IlsAircraft MakeAc(float x, float y, float hdg, unsigned int fl)
{
    IlsAircraft a;
    a.SetPosition(x, y);
    a.SetHeading(hdg);
    a.SetTargetHeading(hdg);
    a.SetSpeed(140.f * kSpeedKtToInternal);
    a.SetTargetSpeed(140.f * kSpeedKtToInternal);
    a.SetFlightLevel(fl);
    a.SetTargetFlightLevel(fl);
    return a;
}

Aircraft::ILSTarget Ils(std::string_view rwyId)
{
    const Runway* rwy = FindRunway(rwyId);
    return {rwy->headingDeg, rwy->thresholdX, rwy->thresholdY, kGlideslopeFLPerPx};
}

// Step until landed, ILS dropped, or timeout
void Fly(Aircraft& a, float seconds)
{
    constexpr float dt = 0.05f;
    for (float t = 0.f; t < seconds && a.IsOnILS() && !a.IsLanded(); t += dt) a.Update(dt);
}
}  // namespace

// RWY 27: threshold is the east end (340, 280); approach comes in from the east.

TEST(Ils, RunwayThresholdsAreAtTheLandingEnd)
{
    EXPECT_GT(FindRunway("27")->thresholdX, FindRunway("09")->thresholdX);
    EXPECT_EQ(FindRunway("18"), nullptr);
}

TEST(Ils, ArmAcceptedInsideCone)
{
    auto a = MakeAc(500.f, 290.f, 270.f, 40U);
    EXPECT_TRUE(a.ArmILS(Ils("27")));
    EXPECT_EQ(a.GetApproachMode(), Aircraft::ApproachMode::Intercepting);
}

TEST(Ils, ArmRejectedPastThreshold)
{
    auto a = MakeAc(200.f, 280.f, 270.f, 40U);
    EXPECT_FALSE(a.ArmILS(Ils("27")));
    EXPECT_FALSE(a.IsOnILS());
}

TEST(Ils, ArmRejectedOutsideCone)
{
    auto a = MakeAc(440.f, 380.f, 270.f, 40U);  // 100 px out, 100 px off course
    EXPECT_FALSE(a.ArmILS(Ils("27")));
}

TEST(Ils, ArmRejectedBeyondRange)
{
    auto a = MakeAc(340.f + kIlsCaptureRangePx + 10.f, 280.f, 270.f, 40U);
    EXPECT_FALSE(a.ArmILS(Ils("27")));
}

TEST(Ils, ArmRejectedHeadingAway)
{
    auto a = MakeAc(440.f, 280.f, 90.f, 40U);
    EXPECT_FALSE(a.ArmILS(Ils("27")));
}

TEST(Ils, InterceptsFromOffsetAndLands)
{
    auto a = MakeAc(520.f, 300.f, 270.f, 40U);  // 20 px south of the centreline
    ASSERT_TRUE(a.ArmILS(Ils("27")));
    Fly(a, 60.f);
    EXPECT_TRUE(a.IsLanded());
}

TEST(Ils, LandsOnRunway09FromTheWest)
{
    auto a = MakeAc(100.f, 275.f, 90.f, 35U);
    ASSERT_TRUE(a.ArmILS(Ils("09")));
    Fly(a, 60.f);
    EXPECT_TRUE(a.IsLanded());
}

TEST(Ils, TooHighGoesAround)
{
    auto a = MakeAc(520.f, 280.f, 270.f, 100U);  // far above the glideslope
    ASSERT_TRUE(a.ArmILS(Ils("27")));
    Fly(a, 60.f);
    EXPECT_FALSE(a.IsLanded());
    EXPECT_FALSE(a.IsOnILS());
    EXPECT_GE(a.GetTargetFlightLevel(), 30U);
    EXPECT_FLOAT_EQ(a.GetTargetHeading(), 270.f);
}
