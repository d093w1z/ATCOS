#include <gtest/gtest.h>

#include <sstream>

#include "core/aircraft.hpp"

namespace
{
// Flying north at FL100, 250 kt, with a route north then east
Aircraft OnRoute()
{
    Aircraft a;
    a.SetType(AircraftType::A320);
    a.SetPosition(0.f, 0.f);
    a.SetHeading(0.f);
    a.SetTargetHeading(0.f);
    a.SetSpeed(250.f);
    a.SetTargetSpeed(250.f);
    a.SetFlightLevel(100U);
    a.SetTargetFlightLevel(100U);
    a.SetRoute({{"ONE", {0.f, 10.f}, 80.f, 220.f}, {"TWO", {10.f, 10.f}, 50.f, 200.f}});
    return a;
}

void Fly(Aircraft& a, float seconds)
{
    for (float t = 0.f; t < seconds; t += 1.f) a.Update(1.f);
}
}  // namespace

TEST(Route, FliesEachFixInTurnMeetingItsConstraints)
{
    Aircraft a = OnRoute();
    EXPECT_TRUE(a.IsOwnNav());
    ASSERT_NE(a.NextFix(), nullptr);
    EXPECT_EQ(a.NextFix()->fix, "ONE");
    EXPECT_EQ(a.GetTargetFlightLevel(), 50U);  // descends for the lowest level ahead
    EXPECT_EQ(a.GetTargetSpeed(), 220.f);      // slows for the next fix only

    Fly(a, 180.f);  // past ONE
    ASSERT_NE(a.NextFix(), nullptr);
    EXPECT_EQ(a.NextFix()->fix, "TWO");
    EXPECT_EQ(a.GetTargetFlightLevel(), 50U);
    EXPECT_NEAR(a.GetTargetHeading(), BearingDeg(a.GetPosition(), {10.f, 10.f}), 0.5f);

    Fly(a, 300.f);  // the end of the route, its clearance limit: it holds there
    EXPECT_TRUE(a.IsHolding());
    EXPECT_EQ(a.NextFix(), nullptr);
    for (int i = 0; i < 10; ++i)
    {
        Fly(a, 30.f);
        EXPECT_LT(Distance(a.GetPosition(), {10.f, 10.f}), 6.5f);
    }
    a.AssignHeading(90.f);  // until told otherwise
    EXPECT_FALSE(a.IsHolding());
}

TEST(Route, AssignedLevelAndSpeedOutrankTheRoute)
{
    Aircraft a = OnRoute();
    a.AssignLevel(90.f);
    a.AssignSpeed(240.f);
    Fly(a, 180.f);
    EXPECT_EQ(a.NextFix()->fix, "TWO");
    EXPECT_EQ(a.GetTargetFlightLevel(), 90U);
    EXPECT_EQ(a.GetTargetSpeed(), 240.f);
}

TEST(Route, AHeadingLeavesTheRouteAndResumeRejoinsIt)
{
    Aircraft a = OnRoute();
    a.AssignHeading(300.f);
    EXPECT_FALSE(a.IsOwnNav());
    Fly(a, 30.f);
    EXPECT_NEAR(a.GetHeading(), 300.f, 0.5f);

    EXPECT_TRUE(a.Resume());
    a.Update(1.f);
    EXPECT_NEAR(a.GetTargetHeading(), BearingDeg(a.GetPosition(), {0.f, 10.f}), 0.5f);
}

TEST(Route, DirectToAFixAheadSkipsTheOnesBefore)
{
    Aircraft a = OnRoute();
    EXPECT_FALSE(a.DirectTo("NOWHERE"));
    EXPECT_TRUE(a.DirectTo("TWO"));
    EXPECT_EQ(a.NextFix()->fix, "TWO");
    EXPECT_EQ(a.RemainingRoute().size(), 1u);
    EXPECT_FALSE(a.DirectTo("ONE"));  // behind it now
}

TEST(Route, SavedAndLoadedWithTheAircraft)
{
    Aircraft a = OnRoute();
    a.AssignLevel(90.f);
    FlightPlan plan;
    plan.origin = "EHAM";
    plan.destination = "EGLL";
    plan.control = FlightPlan::Control::Transferred;
    a.SetFlightPlan(plan);
    Fly(a, 180.f);
    std::stringstream ss;
    a.Save(ss);
    const auto b = Aircraft::Load(ss);
    ASSERT_TRUE(b);
    EXPECT_TRUE(b->IsOwnNav());
    ASSERT_NE(b->NextFix(), nullptr);
    EXPECT_EQ(b->NextFix()->fix, "TWO");
    EXPECT_EQ(b->GetRoute().size(), 2u);
    EXPECT_EQ(b->GetRoute()[1].maxFL, 50.f);
    EXPECT_EQ(b->GetFlightPlan().origin, "EHAM");
    EXPECT_EQ(b->GetFlightPlan().destination, "EGLL");
    EXPECT_EQ(b->GetFlightPlan().control, FlightPlan::Control::Transferred);
    // Still flying its assigned level, not the route's
    Aircraft c = *b;
    Fly(c, 10.f);
    EXPECT_EQ(c.GetTargetFlightLevel(), 90U);
}

TEST(Route, OldSavesWithoutARouteStillLoad)
{
    Aircraft a;
    std::stringstream ss;
    a.Save(ss);
    std::string line = ss.str();
    line = line.substr(0, line.find(" route"));
    std::istringstream in(line);
    const auto b = Aircraft::Load(in);
    ASSERT_TRUE(b);
    EXPECT_TRUE(b->GetRoute().empty());
    EXPECT_FALSE(in.fail());
}

TEST(Route, CrabsIntoACrosswindToHoldItsTrack)
{
    Aircraft a = OnRoute();
    a.SetWind({30.f, 0.f});  // 30 kt from the west, across the way to ONE
    Fly(a, 60.f);
    EXPECT_NEAR(a.GetPosition().x, 0.f, 0.1f);  // still on the line north to ONE
    EXPECT_LT(a.GetHeading(), 360.f);
    EXPECT_GT(a.GetHeading(), 350.f);  // heading a little left, into the wind
    EXPECT_LT(HeadingDiff(a.GetTrack(), 0.f), 1.f);
}
