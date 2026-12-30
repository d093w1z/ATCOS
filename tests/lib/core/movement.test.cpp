#include <gtest/gtest.h>

#include <functional>
#include <string>
#include <vector>

#include "core/aircraft.hpp"
#include "core/airspace.hpp"
#include "core/simulation.hpp"

// The predicted path on the scope and STCA fly copies of an aircraft ahead
// (Simulation::FlyAhead). They must go where the aircraft really will: the game flies it
// in frame-sized steps, in the wind for its level.

namespace
{
Aircraft Make(Vec2 p, float heading, float kt, unsigned int fl)
{
    Aircraft a;
    a.SetType(AircraftType::A320);
    a.SetPosition(p.x, p.y);
    a.SetHeading(heading);
    a.SetTargetHeading(heading);
    a.SetSpeed(kt);
    a.SetTargetSpeed(kt);
    a.SetFlightLevel(fl);
    a.SetTargetFlightLevel(fl);
    return a;
}

// As Simulation::Update flies it: 60 frames a second at 15x
void FlyLikeTheGame(Aircraft& a, const Wind& wind, float seconds)
{
    static constexpr float kFrameSec = 0.25f;
    for (float t = 0.f; t < seconds && !a.IsLanded(); t += kFrameSec)
    {
        a.SetWind(WindAt(wind, static_cast<float>(a.GetFlightLevel())));
        a.Update(kFrameSec);
    }
}

struct Scenario
{
    std::string name;
    std::function<Aircraft(const Airspace&)> make;
};

std::vector<Scenario> Scenarios()
{
    const Aircraft::ILSTarget ils{270.f, 0.8f, 0.f, kGlideslopeFLPerNM};
    return {
        {"route to a hold at the IF",
         [](const Airspace& as)
         {
             auto a = Make({-12.f, 14.f}, 135.f, 250.f, 90);
             a.SetRoute(as.ArrivalRoute("ALPHA"));
             return a;
         }},
        {"departure climbing on runway heading",
         [](const Airspace&)
         {
             auto a = Make({0.8f, 0.f}, 270.f, 160.f, 0);
             a.SetTargetSpeed(250.f);
             a.SetTargetFlightLevel(90);
             return a;
         }},
        {"direct to a fix behind",
         [](const Airspace&)
         {
             auto a = Make({0.f, -10.f}, 90.f, 220.f, 60);
             a.SetWaypoint({-16.f, -7.3f});
             return a;
         }},
        {"ILS armed, joining from a wide angle",
         [ils](const Airspace&)
         {
             auto a = Make({18.f, 6.f}, 200.f, 200.f, 40);
             EXPECT_TRUE(a.ArmILS(ils));
             return a;
         }},
        {"hold entry",
         [](const Airspace&)
         {
             auto a = Make({0.f, 10.f}, 90.f, 220.f, 70);
             a.EnterHold({"ALPHA", {-12.f, 14.f}, 135.f, true, 60.f});
             return a;
         }},
        {"turn left the long way",
         [](const Airspace&)
         {
             auto a = Make({0.f, 0.f}, 0.f, 220.f, 70);
             a.AssignHeading(180.f, -1);
             return a;
         }},
    };
}

const std::vector<Wind> kWinds{{270.f, 10.f}, {0.f, 0.f}, {200.f, 35.f}};
}  // namespace

TEST(Movement, PredictionFollowsTheFlight)
{
    Airspace airspace = Airspace::Builtin();
    UseRunwaysForWind(airspace, 270.f);
    for (const Wind& wind : kWinds)
        for (const Scenario& s : Scenarios())
        {
            Simulation sim;
            sim.SetWind(wind);
            Aircraft truth = s.make(airspace);
            Aircraft ghost = truth;
            // 20 minutes, drawn in 15 s pieces as the scope does
            for (int minute = 1; minute <= 20; ++minute)
            {
                FlyLikeTheGame(truth, wind, 60.f);
                for (int i = 0; i < 4; ++i) sim.FlyAhead(ghost, 15.f);
                EXPECT_LT(Distance(truth.GetPosition(), ghost.GetPosition()), 1.f)
                    << s.name << ", wind " << wind.fromDeg << "/" << wind.kt << ", minute "
                    << minute;
                EXPECT_NEAR(static_cast<float>(truth.GetFlightLevel()),
                            static_cast<float>(ghost.GetFlightLevel()), 1.f)
                    << s.name << ", minute " << minute;
            }
        }
}

TEST(Movement, AHoldInAStrongWindStaysAtItsFix)
{
    // 35 kt at the surface is 70 at FL70: far enough off the inbound course that it
    // passes the fix more than 2 NM away. It must still turn outbound there.
    const Vec2 fix{-12.f, 14.f};
    for (const Wind& wind : kWinds)
    {
        Aircraft a = Make({0.f, 10.f}, 90.f, 220.f, 70);
        a.EnterHold({"ALPHA", fix, 135.f, true, 60.f});
        FlyLikeTheGame(a, wind, 300.f);  // there and the entry
        for (int minute = 0; minute < 60; ++minute)
        {
            FlyLikeTheGame(a, wind, 60.f);
            EXPECT_TRUE(a.IsHolding());
            EXPECT_LT(Distance(a.GetPosition(), fix), 7.5f)
                << "wind " << wind.fromDeg << "/" << wind.kt << ", minute " << minute;
        }
    }
}

TEST(Movement, ARouteEndsHoldingAtItsLastFixInAnyWind)
{
    Airspace airspace = Airspace::Builtin();
    UseRunwaysForWind(airspace, 270.f);
    const auto route = airspace.ArrivalRoute("CHARLIE");
    const Vec2 last = route.back().pos;
    for (const Wind& wind : kWinds)
    {
        Aircraft a = Make({16.f, -6.7f}, 280.f, 250.f, 90);
        a.SetRoute(route);
        FlyLikeTheGame(a, wind, 20.f * 60.f);
        EXPECT_TRUE(a.IsHolding()) << "wind " << wind.fromDeg << "/" << wind.kt;
        EXPECT_LT(Distance(a.GetPosition(), last), 6.f) << "wind " << wind.fromDeg << "/" << wind.kt;
    }
}
