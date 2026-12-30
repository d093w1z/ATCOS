#include <gtest/gtest.h>

#include <cmath>
#include <sstream>

#include "core/aircraft.hpp"

namespace
{
// At FL100 and 220 kt, heading `heading` from 8 NM out, told to hold at the origin, inbound 360
Aircraft Holding(float heading)
{
    Aircraft a;
    a.SetType(AircraftType::A320);
    const float back = heading + 180.f;
    a.SetPosition(8.f * std::sin(back * 3.14159265f / 180.f),
                  8.f * std::cos(back * 3.14159265f / 180.f));
    a.SetHeading(heading);
    a.SetTargetHeading(heading);
    a.SetSpeed(220.f);
    a.SetTargetSpeed(220.f);
    a.SetFlightLevel(100U);
    a.SetTargetFlightLevel(100U);
    a.EnterHold({"FIX", {0.f, 0.f}, 0.f, true, HoldLegSec(100.f)});
    return a;
}

void Fly(Aircraft& a, float seconds)
{
    for (float t = 0.f; t < seconds; t += 1.f) a.Update(1.f);
}

// Flies 20 minutes once established and checks the racetrack: close to the fix, on the
// holding (east, south) side, crossing the fix on the inbound heading
void ExpectRacetrack(Aircraft& a)
{
    Fly(a, 420.f);  // the entry
    int crossings = 0;
    bool near = false;
    for (int t = 0; t < 1200; ++t)
    {
        a.Update(1.f);
        const Vec2 p = a.GetPosition();
        ASSERT_TRUE(a.IsHolding());
        EXPECT_LT(Distance(p, {0.f, 0.f}), 7.5f);  // 1-min legs at TAS 264 kt
        EXPECT_GT(p.x, -1.f);
        EXPECT_LT(p.y, 2.5f);  // past the fix in the turn out
        const bool nowNear = Distance(p, {0.f, 0.f}) < 0.8f;
        if (nowNear && !near)
        {
            ++crossings;
            EXPECT_LT(std::abs(HeadingDiff(a.GetHeading(), 0.f)), 30.f);
        }
        near = nowNear;
    }
    EXPECT_GE(crossings, 4);  // a 4-minute pattern
}
}  // namespace

TEST(Hold, LegTimesAndSpeedsFollowTheLevel)
{
    EXPECT_EQ(HoldLegSec(100.f), 60.f);
    EXPECT_EQ(HoldLegSec(150.f), 90.f);
    EXPECT_EQ(HoldMaxSpeedKt(100.f), 230.f);
    EXPECT_EQ(HoldMaxSpeedKt(150.f), 240.f);
    EXPECT_EQ(HoldMaxSpeedKt(210.f), 265.f);
}

TEST(Hold, DirectEntry)
{
    Aircraft a = Holding(0.f);
    ExpectRacetrack(a);
}

TEST(Hold, ParallelEntry)
{
    Aircraft a = Holding(200.f);
    ExpectRacetrack(a);
}

TEST(Hold, TeardropEntry)
{
    Aircraft a = Holding(110.f);
    ExpectRacetrack(a);
}

TEST(Hold, SlowsToTheHoldingSpeed)
{
    Aircraft a = Holding(0.f);
    a.SetTargetSpeed(280.f);
    a.EnterHold({"FIX", {0.f, 0.f}, 0.f, true, 60.f});
    EXPECT_LE(a.GetTargetSpeed(), 230.f);
}

TEST(Hold, AHeadingLeavesIt)
{
    Aircraft a = Holding(0.f);
    Fly(a, 200.f);
    a.AssignHeading(90.f);
    EXPECT_FALSE(a.IsHolding());
}

TEST(Hold, SavedAndLoadedMidPattern)
{
    Aircraft a = Holding(200.f);
    Fly(a, 400.f);
    std::stringstream s;
    a.Save(s);
    auto b = Aircraft::Load(s);
    ASSERT_TRUE(b.has_value());
    ASSERT_TRUE(b->IsHolding());
    EXPECT_EQ(b->GetHold()->fix, "FIX");
    for (int i = 0; i < 600; ++i)
    {
        a.Update(1.f);
        b->Update(1.f);
    }
    EXPECT_LT(Distance(a.GetPosition(), b->GetPosition()), 0.01f);
}
