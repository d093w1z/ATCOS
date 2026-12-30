#include <gtest/gtest.h>

#include "core/simulation.hpp"

namespace
{
const Rect kSector{-30.f, 30.f, -30.f, 30.f};

Aircraft MakeAc(AircraftType type, Vec2 pos, float hdg, unsigned int fl, float kt)
{
    Aircraft a;
    a.SetType(type);
    a.SetPosition(pos.x, pos.y);
    a.SetHeading(hdg);
    a.SetTargetHeading(hdg);
    a.SetSpeed(kt);
    a.SetTargetSpeed(kt);
    a.SetFlightLevel(fl);
    a.SetTargetFlightLevel(fl);
    FlightPlan plan;
    plan.kind = FlightPlan::Kind::Arrival;
    a.SetFlightPlan(plan);
    return a;
}

Simulation Calm()
{
    Simulation sim(kSector, 1);
    sim.SetAutoSpawn(false);
    sim.SetWind({270.f, 0.f});
    return sim;
}

std::vector<GameEvent> Warnings(Simulation& sim)
{
    std::vector<GameEvent> found;
    for (auto& e : sim.ConsumeEvents())
        if (e.kind == GameEvent::Kind::SafetyWarning) found.push_back(e);
    return found;
}
}  // namespace

TEST(Wake, SpacingByCategory)
{
    EXPECT_EQ(WakeSpacingNM("H", "H"), 4.f);
    EXPECT_EQ(WakeSpacingNM("H", "M"), 5.f);
    EXPECT_EQ(WakeSpacingNM("H", "L"), 6.f);
    EXPECT_EQ(WakeSpacingNM("M", "L"), 5.f);
    EXPECT_EQ(WakeSpacingNM("M", "M"), 3.f);
    EXPECT_EQ(WakeSpacingNM("L", "H"), 3.f);
}

TEST(Intercept, WarnsOfAWideIntercept)
{
    Simulation sim = Calm();
    // Crossing the extended centreline at 90 degrees, low enough: armed, joins in the cone
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::A320, {8.f, 2.f}, 180.f, 20U, 160.f));
    ASSERT_TRUE(sim.Execute("1000 ILS 27").ok);
    bool warned = false;
    for (int i = 0; i < 20 && !warned; ++i)
    {
        sim.Update(0.2f);
        for (const auto& e : Warnings(sim))
            warned |= e.text.find("1000 joined the localiser at") == 0 &&
                      e.text.find("more than 30") != std::string::npos;
    }
    EXPECT_TRUE(warned);
}

TEST(Intercept, NoWarningOnAGoodIntercept)
{
    Simulation sim = Calm();
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::A320, {12.f, 2.f}, 250.f, 20U, 160.f));
    ASSERT_TRUE(sim.Execute("1000 ILS 27").ok);
    for (int i = 0; i < 20; ++i) sim.Update(0.2f);
    EXPECT_TRUE(sim.Find(SquawkCode("1000"))->IsOnLocaliser());
    EXPECT_TRUE(Warnings(sim).empty());
}
