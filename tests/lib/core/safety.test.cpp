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

TEST(Stca, WarnsBeforeSeparationIsLost)
{
    Simulation sim = Calm();
    // Head on, 16 NM apart at the same level: 2 minutes to the 3 NM minimum at 480 kt
    // closing (TAS at FL100)
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::A320, {-8.f, 20.f}, 90.f, 100U, 200.f));
    sim.AddAircraft(SquawkCode("2000"), MakeAc(AircraftType::A320, {8.f, 20.f}, 270.f, 100U, 200.f));
    sim.Update(0.01f);
    EXPECT_TRUE(sim.IsStca(SquawkCode("1000")));
    EXPECT_TRUE(sim.IsStca(SquawkCode("2000")));
    EXPECT_FALSE(sim.IsInConflict(SquawkCode("1000")));
    auto warnings = Warnings(sim);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_EQ(warnings[0].text, "STCA: 1000 / 2000 will lose separation");
    sim.Update(0.01f);
    EXPECT_TRUE(Warnings(sim).empty());  // once per encounter

    // A climb out of the way clears it
    sim.Execute("2000 FL 140");
    sim.Update(0.01f);
    EXPECT_FALSE(sim.IsStca(SquawkCode("1000")));
}

TEST(Stca, QuietForTrafficThatStaysApart)
{
    Simulation sim = Calm();
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::A320, {-8.f, 20.f}, 90.f, 100U, 200.f));
    sim.AddAircraft(SquawkCode("2000"), MakeAc(AircraftType::A320, {8.f, 20.f}, 270.f, 120U, 200.f));
    sim.AddAircraft(SquawkCode("3000"), MakeAc(AircraftType::A320, {8.f, -20.f}, 90.f, 100U, 200.f));
    sim.Update(0.01f);
    for (const char* s : {"1000", "2000", "3000"}) EXPECT_FALSE(sim.IsStca(SquawkCode(s)));
    EXPECT_TRUE(Warnings(sim).empty());
}

TEST(Wake, TooCloseBehindAHeavyOnFinal)
{
    Simulation sim = Calm();
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::B777, {6.8f, 0.f}, 270.f, 18U, 150.f));
    sim.AddAircraft(SquawkCode("2000"), MakeAc(AircraftType::A320, {9.8f, 0.f}, 270.f, 28U, 150.f));
    ASSERT_TRUE(sim.Execute("1000 ILS 27").ok);
    ASSERT_TRUE(sim.Execute("2000 ILS 27").ok);
    sim.Update(0.01f);
    const auto gap = sim.WakeInfringement(SquawkCode("2000"));
    ASSERT_TRUE(gap);
    EXPECT_NEAR(gap->nm, 3.f, 0.1f);
    EXPECT_EQ(gap->neededNM, 5.f);
    EXPECT_FALSE(sim.WakeInfringement(SquawkCode("1000")));
    EXPECT_FALSE(sim.IsStca(SquawkCode("2000")));  // the wake check spaces them
    const auto warnings = Warnings(sim);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_EQ(warnings[0].text, "Wake: 2000 is 3.0 NM behind 1000 (B777), needs 5 NM");
}

TEST(Wake, FarEnoughBehindIsFine)
{
    Simulation sim = Calm();
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::B777, {6.8f, 0.f}, 270.f, 18U, 150.f));
    sim.AddAircraft(SquawkCode("2000"), MakeAc(AircraftType::A320, {12.8f, 0.f}, 270.f, 38U, 150.f));
    sim.Execute("1000 ILS 27");
    sim.Execute("2000 ILS 27");
    sim.Update(0.01f);
    EXPECT_FALSE(sim.WakeInfringement(SquawkCode("2000")));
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

// ── Realistic mode ───────────────────────────────────────────────────────────

TEST(Realistic, AFlightMustBeAcceptedFirst)
{
    Simulation sim = Calm();
    sim.SetRealistic(true);
    Aircraft a = MakeAc(AircraftType::A320, {0.f, 15.f}, 90.f, 80U, 200.f);
    a.SetControl(FlightPlan::Control::Pending);
    sim.AddAircraft(SquawkCode("1000"), a);
    const auto refused = sim.Execute("1000 FL 60");
    EXPECT_FALSE(refused.ok);
    EXPECT_EQ(refused.text, "1000 isn't yours yet: accept it first (ACC)");
    EXPECT_TRUE(sim.Execute("1000 RADAR CONTACT DESCEND 6000").ok);
    EXPECT_EQ(sim.Find(SquawkCode("1000"))->GetFlightPlan().control, FlightPlan::Control::Assumed);
}

TEST(Realistic, PilotsTakeAFewSecondsToAct)
{
    Simulation sim = Calm();
    sim.SetRealistic(true);
    sim.SetTimeScale(1.f);
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::A320, {0.f, 15.f}, 90.f, 80U, 200.f));
    EXPECT_EQ(sim.Execute("1000 HDG 180").text, "1000, turn right heading 180");
    EXPECT_EQ(sim.Find(SquawkCode("1000"))->GetTargetHeading(), 90.f);  // not yet
    sim.Update(1.f);
    EXPECT_EQ(sim.Find(SquawkCode("1000"))->GetTargetHeading(), 90.f);
    for (int i = 0; i < 8; ++i) sim.Update(1.f);  // within 8 s
    EXPECT_EQ(sim.Find(SquawkCode("1000"))->GetTargetHeading(), 180.f);
}

TEST(Realistic, TooCloseOnFinalIsAnIncident)
{
    Simulation sim = Calm();
    sim.SetRealistic(true);
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::B777, {6.8f, 0.f}, 270.f, 18U, 150.f));
    sim.AddAircraft(SquawkCode("2000"), MakeAc(AircraftType::A320, {9.8f, 0.f}, 270.f, 28U, 150.f));
    sim.Execute("1000 ILS 27");
    sim.Execute("2000 ILS 27");
    for (int i = 0; i < 7; ++i) sim.Update(0.1f);  // 10.5 game s: the pilots act
    EXPECT_EQ(sim.GetSession().strikes, 1);
    EXPECT_EQ(sim.GetSession().stats.wakeIncidents, 1);
    bool incident = false;
    for (const auto& e : sim.ConsumeEvents())
        incident |= e.kind == GameEvent::Kind::WakeIncident && e.IsStrike();
    EXPECT_TRUE(incident);
}

TEST(Realistic, AWideInterceptGoesAround)
{
    Simulation sim = Calm();
    sim.SetRealistic(true);
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::A320, {8.f, 2.f}, 180.f, 20U, 160.f));
    ASSERT_TRUE(sim.Execute("1000 ILS 27").ok);
    bool wentAround = false;
    for (int i = 0; i < 20 && !wentAround; ++i)
    {
        sim.Update(0.2f);
        for (const auto& e : sim.ConsumeEvents())
            wentAround |= e.kind == GameEvent::Kind::GoAround &&
                          e.text.find("joined the localiser at") != std::string::npos;
    }
    EXPECT_TRUE(wentAround);
    EXPECT_FALSE(sim.Find(SquawkCode("1000"))->IsOnILS());
}

TEST(Alerts, ListedWorstFirstWithDistanceHeightAndTime)
{
    Simulation sim = Calm();
    // Head on, 16 NM apart at the same level: STCA, about 2 minutes ahead
    sim.AddAircraft(SquawkCode("1000"),
                    MakeAc(AircraftType::A320, {-8.f, 20.f}, 90.f, 100U, 200.f));
    sim.AddAircraft(SquawkCode("2000"),
                    MakeAc(AircraftType::A320, {8.f, 20.f}, 270.f, 100U, 200.f));
    // 2 NM apart, 500 ft: separation lost
    sim.AddAircraft(SquawkCode("3000"), MakeAc(AircraftType::A320, {0.f, -10.f}, 0.f, 60U, 160.f));
    sim.AddAircraft(SquawkCode("4000"), MakeAc(AircraftType::A320, {2.f, -10.f}, 0.f, 65U, 160.f));
    sim.Update(0.01f);

    const auto alerts = sim.Alerts();
    ASSERT_GE(alerts.size(), 2u);
    EXPECT_EQ(alerts[0].tag, "CNF");
    EXPECT_EQ(alerts[0].level, Simulation::Alert::Level::Critical);
    EXPECT_NEAR(alerts[0].nm, 2.f, 0.1f);
    EXPECT_NEAR(alerts[0].feet, 500.f, 1.f);
    EXPECT_FALSE(alerts[0].inSec);
    const auto stca =
        std::find_if(alerts.begin(), alerts.end(), [](const auto& a) { return a.tag == "STCA"; });
    ASSERT_NE(stca, alerts.end());
    EXPECT_EQ(stca->level, Simulation::Alert::Level::Warning);
    EXPECT_NEAR(stca->nm, 16.f, 0.2f);
    EXPECT_EQ(stca->feet, 0.f);
    ASSERT_TRUE(stca->inSec);
    EXPECT_NEAR(*stca->inSec, 105.f, 20.f);
    // Nothing on the list is milder than the ones after it
    for (std::size_t i = 1; i < alerts.size(); ++i) EXPECT_GE(alerts[i - 1].level, alerts[i].level);

    // Climbing one out of the way clears its alerts
    sim.Execute("2000 FL 140");
    sim.Update(0.01f);
    for (const auto& a : sim.Alerts()) EXPECT_NE(a.tag, "STCA");
}

TEST(Alerts, ProximityIsAnAdvisory)
{
    Simulation sim = Calm();
    // 4 NM apart at the same level: inside 1.5x the minima, not yet lost
    sim.AddAircraft(SquawkCode("1000"), MakeAc(AircraftType::A320, {0.f, 0.f}, 0.f, 60U, 160.f));
    sim.AddAircraft(SquawkCode("2000"), MakeAc(AircraftType::A320, {4.f, 0.f}, 0.f, 60U, 160.f));
    sim.Update(0.01f);
    const auto alerts = sim.Alerts();
    ASSERT_FALSE(alerts.empty());
    EXPECT_EQ(alerts.back().tag, "PROX");
    EXPECT_EQ(alerts.back().level, Simulation::Alert::Level::Advisory);
}
