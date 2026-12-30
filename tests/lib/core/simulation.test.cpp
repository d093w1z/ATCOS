#include <gtest/gtest.h>
#include <set>
#include <string>

#include "core/simulation.hpp"

namespace
{
// Positions in NM (x east, y north); default sector is x ±20, y ±16.7. The simulation
// runs at its default 15x time scale, so Advance() takes wall-clock seconds.
constexpr Rect kSector = Simulation::kDefaultSector;

Aircraft MakeAc(float x, float y, float hdg, unsigned int fl, float kt = 180.f)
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

FlightPlan Arrival()
{
    FlightPlan p;
    p.kind = FlightPlan::Kind::Arrival;
    return p;
}

FlightPlan Overflight(std::string fix, unsigned int fl)
{
    FlightPlan p;
    const Waypoint* wp = Airspace::Builtin().FindFix(fix);
    p.exitFixPos = wp ? Vec2{wp->x, wp->y} : Vec2{};
    p.exitFix = std::move(fix);
    p.exitFL = fl;
    return p;
}

Aircraft WithPlan(Aircraft a, FlightPlan plan)
{
    a.SetFlightPlan(std::move(plan));
    return a;
}

// Already handed on to the next sector
Aircraft Transferred(Aircraft a)
{
    a.SetControl(FlightPlan::Control::Transferred);
    return a;
}

void Advance(Simulation& sim, float seconds)
{
    constexpr float dt = 0.05f;
    for (float t = 0.f; t < seconds; t += dt) sim.Update(dt);
}
}  // namespace

// ─── Spawning ────────────────────────────────────────────────────────────────

TEST(Simulation, ResetSpawnsOpeningTraffic)
{
    Simulation sim(kSector, 1);
    sim.Reset();
    EXPECT_EQ(sim.GetAircraft().size(), static_cast<std::size_t>(Simulation::kInitialAircraft));
    EXPECT_EQ(sim.GetSession().score, 0);
}

TEST(Simulation, SpawnsFollowTheGameClock)
{
    Simulation sim(kSector, 1);
    sim.Reset();
    sim.SetTimeScale(60.f);
    const std::size_t opening = sim.GetAircraft().size();
    sim.Update(1.f);  // 60 game seconds
    sim.Update(1.f);  // 120
    EXPECT_EQ(sim.GetAircraft().size(), opening);
    sim.Update(1.f);  // 180: the first interval
    EXPECT_EQ(sim.GetAircraft().size(), opening + 1);
}

TEST(GameSession, SpawnsComeFasterAsTheScoreRises)
{
    GameSession session;
    EXPECT_FLOAT_EQ(session.SpawnInterval(), GameSession::kFirstSpawnInterval);
    session.score = 10;
    EXPECT_FLOAT_EQ(session.SpawnInterval(), 130.f);
    session.score = 100;
    EXPECT_FLOAT_EQ(session.SpawnInterval(), GameSession::kFastestSpawnInterval);
}

TEST(Simulation, SpawnedAircraftFileWhereFromAndToAndStartPending)
{
    Simulation sim(kSector, 3);
    while (sim.SpawnAircraft())
    {
    }
    for (const auto& [squawk, ac] : sim.GetAircraft())
    {
        const FlightPlan& plan = ac.GetFlightPlan();
        EXPECT_EQ(plan.control, FlightPlan::Control::Pending);
        EXPECT_FALSE(plan.origin.empty());
        EXPECT_FALSE(plan.destination.empty());
        EXPECT_EQ(plan.IsArrival(), plan.destination == "ATCOS");
        EXPECT_NE(plan.origin, plan.destination);
    }
}

TEST(Simulation, SpawnedAircraftHaveTheirOwnCallsigns)
{
    Simulation sim(kSector, 3);
    while (sim.SpawnAircraft())
    {
    }
    std::set<std::string> callsigns;
    for (const auto& [squawk, ac] : sim.GetAircraft())
    {
        EXPECT_EQ(Simulation::DisplayName(squawk, ac), ac.GetCallsign());
        EXPECT_TRUE(callsigns.insert(ac.GetCallsign()).second) << ac.GetCallsign();
    }
    // Commands take the callsign
    const auto& [squawk, ac] = *sim.GetAircraft().begin();
    EXPECT_TRUE(sim.Execute(ac.GetCallsign() + " HDG 090").ok);
    EXPECT_FLOAT_EQ(sim.GetAircraft().at(squawk).GetTargetHeading(), 90.f);
}

TEST(Simulation, SameSeedSameTraffic)
{
    Simulation a(kSector, 42), b(kSector, 42);
    a.Reset();
    b.Reset();
    ASSERT_EQ(a.GetAircraft().size(), b.GetAircraft().size());
    for (auto ia = a.GetAircraft().begin(), ib = b.GetAircraft().begin();
         ia != a.GetAircraft().end(); ++ia, ++ib)
    {
        EXPECT_EQ(ia->first, ib->first);
        EXPECT_FLOAT_EQ(ia->second.GetPosition().x, ib->second.GetPosition().x);
        EXPECT_EQ(ia->second.GetFlightLevel(), ib->second.GetFlightLevel());
    }
}

TEST(Simulation, ArrivalsEnterNearTheGlideslope)
{
    EXPECT_EQ(ArrivalLevel(20.f, 0U), 60U);  // 3.18 x 20 = 63.6 -> 6000 ft
    EXPECT_EQ(ArrivalLevel(20.f, 2U), 80U);
    EXPECT_EQ(ArrivalLevel(5.f, 0U), 40U);    // never below 4000 ft
    EXPECT_EQ(ArrivalLevel(40.f, 2U), 100U);  // nor above FL100
}

TEST(Simulation, SpawnRespectsAircraftCap)
{
    Simulation sim(kSector, 7);
    while (sim.SpawnAircraft()) {}
    EXPECT_LE(sim.GetAircraft().size(), Simulation::kMaxAircraft);
}

TEST(Simulation, SpawnsAreClearOfEachOther)
{
    for (unsigned int seed = 0; seed < 50; ++seed)
    {
        Simulation sim(kSector, seed);
        while (sim.SpawnAircraft()) {}
        sim.Update(0.f);  // evaluate separation without moving anything
        for (const auto& [squawk, ac] : sim.GetAircraft())
        {
            EXPECT_FALSE(sim.IsInConflict(squawk)) << "seed " << seed;
            EXPECT_FALSE(sim.IsInProximity(squawk)) << "seed " << seed;
        }
    }
}

TEST(Simulation, SpawnedAircraftHeadForTheSector)
{
    Simulation sim(kSector, 3);
    ASSERT_TRUE(sim.SpawnAircraft());
    const Aircraft& ac = sim.GetAircraft().begin()->second;
    // Flying toward its exit gate (or its arrival route's first fix): initial heading
    // within the spawn deviation of the bearing
    ASSERT_TRUE(ac.GetWaypoint().has_value() || ac.NextFix());
    const Vec2 to = ac.NextFix() ? ac.NextFix()->pos : *ac.GetWaypoint();
    EXPECT_LE(HeadingDiff(ac.GetHeading(), BearingDeg(ac.GetPosition(), to)), 20.5f);
}

// ─── Commands ────────────────────────────────────────────────────────────────

TEST(Simulation, ExecuteUnknownAircraft)
{
    Simulation sim(kSector, 1);
    EXPECT_EQ(sim.Execute("1234 HDG 090").text, "No aircraft: 1234");
}

TEST(Simulation, ExecuteReportsParseErrors)
{
    Simulation sim(kSector, 1);
    EXPECT_NE(sim.Execute("1234 XYZ 1").text.find("Unknown command"), std::string::npos);
}

TEST(Simulation, ExecuteSaysWhetherItWorked)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 2.f, 0.f, 100U));
    EXPECT_TRUE(sim.Execute("1234 HDG 090").ok);
    EXPECT_FALSE(sim.Execute("1234 DCT NOWHERE").ok);  // unknown fix
    EXPECT_FALSE(sim.Execute("1234 HND").ok);          // not near the boundary
    EXPECT_FALSE(sim.Execute("1234 XYZ 1").ok);        // parse error
    EXPECT_FALSE(sim.Execute("7777 HDG 090").ok);      // no such aircraft
}

TEST(Simulation, SpeedsAndLevelsStayWithinTheType)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 2.f, 0.f, 100U));
    const Aircraft& ac = *sim.Find(SquawkCode("1234"));
    const auto& perf = ac.GetPerf();

    EXPECT_NE(sim.Execute("1234 SPD 900").text.find("(max)"), std::string::npos);
    EXPECT_EQ(ac.GetTargetSpeed(), perf.maxSpeedKt);
    EXPECT_NE(sim.Execute("1234 SPD 10").text.find("(min)"), std::string::npos);
    EXPECT_EQ(ac.GetTargetSpeed(), perf.minSpeedKt);

    EXPECT_NE(sim.Execute("1234 FL 999").text.find("(max)"), std::string::npos);
    EXPECT_EQ(ac.GetTargetFlightLevel(), perf.maxFL);
    EXPECT_NE(sim.Execute("1234 FL 0").text.find("(min)"), std::string::npos);
    EXPECT_EQ(ac.GetTargetFlightLevel(), kMinAssignedFL);
    EXPECT_EQ(sim.Execute("1234 FL 120").text, "1234, climb FL120");
}

TEST(Simulation, SeveralInstructionsGetOneReadback)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 2.f, 0.f, 100U));
    const auto reply = sim.Execute("1234 FL 40 HDG 120 SPD 200");
    EXPECT_TRUE(reply.ok);
    EXPECT_EQ(reply.text, "1234, descend 4000 ft, turn right heading 120, increase speed 200 kt");
    const Aircraft& ac = *sim.Find(SquawkCode("1234"));
    EXPECT_EQ(ac.GetTargetFlightLevel(), 40U);
    EXPECT_FLOAT_EQ(ac.GetTargetHeading(), 120.f);
    EXPECT_FLOAT_EQ(ac.GetTargetSpeed(), 200.f);
    EXPECT_EQ(sim.Execute("1234 HDG 300").text, "1234, turn left heading 300");
}

TEST(Simulation, RefusedInstructionsFollowTheReadback)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 2.f, 0.f, 100U));
    const auto reply = sim.Execute("1234 FL 50 DCT NOWHERE");
    EXPECT_FALSE(reply.ok);
    EXPECT_EQ(reply.text, "1234, descend 5000 ft. Unknown waypoint 'NOWHERE'");
    EXPECT_EQ(sim.Find(SquawkCode("1234"))->GetTargetFlightLevel(), 50U);  // the rest stands
}

TEST(Simulation, LevelsBelowTheTransitionAreInFeet)
{
    EXPECT_EQ(LevelName(40.f), "4000 ft");
    EXPECT_EQ(LevelName(95.f), "9500 ft");
    EXPECT_EQ(LevelName(100.f), "FL100");
    EXPECT_EQ(LevelName(85.f + 300.f), "FL385");
}

TEST(Simulation, HeadingCancelsDirectTo)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 2.f, 0.f, 100U));
    sim.Execute("1234 DCT ALPHA").text;
    ASSERT_TRUE(sim.Find(SquawkCode("1234"))->GetWaypoint().has_value());

    EXPECT_EQ(sim.Execute("1234 HDG 090").text, "1234, turn right heading 090");
    const Aircraft* ac = sim.Find(SquawkCode("1234"));
    EXPECT_FALSE(ac->GetWaypoint().has_value());
    EXPECT_FLOAT_EQ(ac->GetTargetHeading(), 90.f);
}

TEST(Simulation, SpeedAndLevelKeepDirectTo)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 2.f, 0.f, 100U));
    sim.Execute("1234 DCT ALPHA").text;
    sim.Execute("1234 SPD 200").text;
    sim.Execute("1234 FL 60").text;
    const Aircraft* ac = sim.Find(SquawkCode("1234"));
    EXPECT_TRUE(ac->GetWaypoint().has_value());
    EXPECT_EQ(ac->GetTargetFlightLevel(), 60U);
    EXPECT_FLOAT_EQ(ac->GetTargetSpeed(), 200.f);
}

TEST(Simulation, DirectToFlysToTheFixAndReleases)
{
    Simulation sim(kSector, 1);
    const Waypoint* alpha = Airspace::Builtin().FindFix("ALPHA");
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 2.f, 180.f, 100U));
    sim.Execute("1234 DCT ALPHA").text;

    float closest = 1e9f;
    for (int i = 0; i < 1200 && sim.Find(SquawkCode("1234"))->GetWaypoint(); ++i)
    {
        sim.Update(0.05f);
        closest = std::min(closest, Distance(sim.Find(SquawkCode("1234"))->GetPosition(),
                                             {alpha->x, alpha->y}));
    }
    EXPECT_FALSE(sim.Find(SquawkCode("1234"))->GetWaypoint().has_value());
    EXPECT_LT(closest, 1.4f);
}

TEST(Simulation, HandoffRejectedInsideSector)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 2.f, 0.f, 100U));
    EXPECT_NE(sim.Execute("1234 HND").text.find("Unable"), std::string::npos);
    EXPECT_NE(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.GetSession().score, 0);
}

TEST(Simulation, HandoffNearBoundaryScores)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(17.3f, 2.f, 90.f, 100U));
    EXPECT_EQ(sim.Execute("1234 HND").text, "1234, contact centre, good day");
    // Still on the scope until it leaves, but no longer ours to talk to
    ASSERT_NE(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.Execute("1234 FL 120").text, "1234 is with centre now");
    Advance(sim, 15.f);
    EXPECT_EQ(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.GetSession().score, GameSession::CleanExitPoints);
}

TEST(Simulation, SaysWhenAHandoffIsDue)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1111"), MakeAc(0.f, 2.f, 0.f, 100U));     // well inside
    sim.AddAircraft(SquawkCode("2222"), MakeAc(17.3f, 2.f, 90.f, 100U));  // near the edge
    EXPECT_FALSE(sim.TransferDue(SquawkCode("1111")));
    EXPECT_EQ(sim.TransferDue(SquawkCode("2222")), "HND");

    // Near the edge but just in, or not yet accepted: not due
    sim.AddAircraft(SquawkCode("4444"), MakeAc(17.3f, -2.f, 270.f, 100U));
    EXPECT_FALSE(sim.TransferDue(SquawkCode("4444")));
    Aircraft pending = MakeAc(17.3f, 4.f, 90.f, 100U);
    pending.SetControl(FlightPlan::Control::Pending);
    sim.AddAircraft(SquawkCode("5555"), pending);
    EXPECT_FALSE(sim.TransferDue(SquawkCode("5555")));
    (void) sim.Execute("5555 ACC");
    EXPECT_EQ(sim.TransferDue(SquawkCode("5555")), "HND");
    (void) sim.Execute("2222 HND");
    EXPECT_FALSE(sim.TransferDue(SquawkCode("2222")));  // done
    EXPECT_FALSE(sim.TransferDue(SquawkCode("7777")));  // no such aircraft

    // An arrival: tower, once it is on the localiser
    Aircraft arrival = MakeAc(8.f, 0.f, 270.f, 25U, 160.f);
    FlightPlan plan;
    plan.kind = FlightPlan::Kind::Arrival;
    arrival.SetFlightPlan(plan);
    sim.AddAircraft(SquawkCode("3333"), arrival);
    EXPECT_FALSE(sim.TransferDue(SquawkCode("3333")));
    (void) sim.Execute("3333 ILS 27");
    EXPECT_EQ(sim.TransferDue(SquawkCode("3333")), "TWR");
}

TEST(Simulation, LeavingWithoutAHandoffCostsAPoint)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(19.3f, 2.f, 90.f, 100U, 250.f));
    Advance(sim, 5.f);
    EXPECT_EQ(sim.GetSession().score,
              GameSession::CleanExitPoints + GameSession::MissedTransferPoints);
    EXPECT_EQ(sim.GetSession().stats.missedTransfers, 1);
    const auto events = sim.ConsumeEvents();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_NE(events[0].text.find("no hand-off"), std::string::npos);
}

TEST(Simulation, TalkingToAPendingAircraftTakesItOver)
{
    Simulation sim(kSector, 1);
    Aircraft a = MakeAc(0.f, 10.f, 90.f, 100U);
    a.SetControl(FlightPlan::Control::Pending);
    sim.AddAircraft(SquawkCode("1234"), a);
    EXPECT_EQ(sim.Execute("1234 ACC").text, "1234, radar contact");
    EXPECT_EQ(sim.Find(SquawkCode("1234"))->GetFlightPlan().control, FlightPlan::Control::Assumed);

    a.SetControl(FlightPlan::Control::Pending);
    sim.AddAircraft(SquawkCode("2345"), a);
    EXPECT_TRUE(sim.Execute("2345 FL 80").ok);
    EXPECT_EQ(sim.Find(SquawkCode("2345"))->GetFlightPlan().control, FlightPlan::Control::Assumed);
}

// ─── Exits, landings, conflicts ──────────────────────────────────────────────

TEST(Simulation, UnconstrainedExitIsClean)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), Transferred(MakeAc(19.3f, 2.f, 90.f, 100U, 250.f)));
    Advance(sim, 5.f);
    EXPECT_EQ(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.GetSession().score, GameSession::CleanExitPoints);
}

// ─── Flight plans: arrivals and overflights ──────────────────────────────────

TEST(Simulation, OverflightExitOverFixAtLevelScoresTwo)
{
    Simulation sim(kSector, 1);
    const Waypoint* charlie = Airspace::Builtin().FindFix("CHARLIE");  // (540, 380), near the right edge
    sim.AddAircraft(SquawkCode("1234"),
                    Transferred(WithPlan(MakeAc(charlie->x - 4.f, charlie->y, 90.f, 120U, 250.f),
                                         Overflight("CHARLIE", 120U))));
    Advance(sim, 15.f);
    EXPECT_EQ(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.GetSession().score, GameSession::CleanExitPoints);
    const auto events = sim.ConsumeEvents();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].kind, GameEvent::Kind::CleanExit);
    EXPECT_EQ(events[0].aircraft, std::vector<SquawkCode>{SquawkCode("1234")});
    EXPECT_EQ(events[0].points, GameSession::CleanExitPoints);
    EXPECT_GT(events[0].position.x, charlie->x);  // out past the fix, at the edge
    EXPECT_EQ(sim.GetSession().stats.cleanExits, 1);
    EXPECT_NE(events[0].text.find("clean exit"), std::string::npos);
}

TEST(Simulation, OverflightAtWrongLevelScoresNothing)
{
    Simulation sim(kSector, 1);
    const Waypoint* charlie = Airspace::Builtin().FindFix("CHARLIE");
    sim.AddAircraft(SquawkCode("1234"), WithPlan(MakeAc(charlie->x - 4.f, charlie->y, 90.f,
                                                         100U, 250.f),
                                                  Overflight("CHARLIE", 120U)));
    Advance(sim, 15.f);
    EXPECT_EQ(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.GetSession().score, 0);
    EXPECT_EQ(sim.GetSession().strikes, 0);
}

TEST(Simulation, OverflightMissingItsFixScoresNothing)
{
    Simulation sim(kSector, 1);
    // Right level, but leaves through the right edge far from CHARLIE
    sim.AddAircraft(SquawkCode("1234"),
                    WithPlan(MakeAc(17.3f, 12.f, 90.f, 120U, 250.f), Overflight("CHARLIE", 120U)));
    Advance(sim, 8.f);
    EXPECT_EQ(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.GetSession().score, 0);
}

TEST(Simulation, ArrivalLeavingTheSectorIsAStrike)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"),
                    WithPlan(MakeAc(19.3f, 2.f, 90.f, 60U, 250.f), Arrival()));
    Advance(sim, 5.f);
    EXPECT_EQ(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.GetSession().strikes, 1);
    EXPECT_EQ(sim.GetSession().stats.missedArrivals, 1);
    EXPECT_EQ(sim.GetSession().score, 0);
}

TEST(Simulation, ArrivalCannotBeHandedOff)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"),
                    WithPlan(MakeAc(18.f, 2.f, 90.f, 60U), Arrival()));
    EXPECT_NE(sim.Execute("1234 HND").text.find("is an arrival"), std::string::npos);
    EXPECT_NE(sim.Find(SquawkCode("1234")), nullptr);
}

TEST(Simulation, OverflightCannotBeClearedForIls)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"),
                    WithPlan(MakeAc(13.3f, 0.f, 270.f, 30U, 140.f), Overflight("ALPHA", 100U)));
    EXPECT_NE(sim.Execute("1234 ILS 27").text.find("is an overflight"), std::string::npos);
    EXPECT_FALSE(sim.Find(SquawkCode("1234"))->IsOnILS());
}

TEST(Simulation, IlsArmedOutsideTheCone)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), WithPlan(MakeAc(10.f, 8.f, 180.f, 30U), Arrival()));
    EXPECT_EQ(sim.Execute("1234 ILS 27").text,
              "1234, cleared ILS 27 (armed, joins the localiser ahead)");
    EXPECT_TRUE(sim.Find(SquawkCode("1234"))->IsOnILS());
}

TEST(Simulation, SpawnedFlightPlansAreActionable)
{
    for (unsigned int seed = 0; seed < 30; ++seed)
    {
        Simulation sim(kSector, seed);
        while (sim.SpawnAircraft()) {}
        for (const auto& [squawk, ac] : sim.GetAircraft())
        {
            const FlightPlan& plan = ac.GetFlightPlan();
            if (plan.kind == FlightPlan::Kind::Departure) continue;  // runway heading
            if (plan.IsArrival())
            {
                // On its own along its arrival route: in by its gate, to the IF
                ASSERT_TRUE(ac.IsOwnNav());
                ASSERT_FALSE(ac.GetRoute().empty());
                EXPECT_EQ(ac.GetRoute().front().fix, plan.entryFix);
                EXPECT_EQ(ac.GetRoute().back().fix, "IF27");
                EXPECT_GT(sim.GetSector().EdgeDistance(ac.GetRoute().front().pos), 0.f);
            }
            else
            {
                ASSERT_TRUE(ac.GetWaypoint().has_value());
                // Routed to a real exit fix, and needs a level change to meet the plan
                const Waypoint* fix = Airspace::Builtin().FindFix(plan.exitFix);
                ASSERT_NE(fix, nullptr) << plan.exitFix;
                EXPECT_FLOAT_EQ(ac.GetWaypoint()->x, fix->x);
                EXPECT_NE(plan.exitFL, ac.GetFlightLevel());
            }
        }
    }
}

TEST(Simulation, LandingScoresThree)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"),
                    WithPlan(MakeAc(13.3f, 0.f, 270.f, 30U, 140.f), Arrival()));
    EXPECT_EQ(sim.Execute("1234 ILS 27").text, "1234, cleared ILS 27");
    EXPECT_EQ(sim.Execute("1234 TWR").text, "1234, contact tower, good day");
    Advance(sim, 40.f);
    EXPECT_EQ(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.GetSession().score, GameSession::LandingPoints);
    EXPECT_EQ(sim.GetSession().stats.landed, 1);
}

TEST(Simulation, IlsTooHighWarnsThenGoesAround)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"),
                    WithPlan(MakeAc(13.3f, 0.f, 270.f, 100U, 140.f), Arrival()));
    const auto reply = sim.Execute("1234 ILS 27");
    EXPECT_TRUE(reply.ok);
    EXPECT_NE(reply.text.find("HIGH: glideslope here is 4000 ft"), std::string::npos);

    bool wentAround = false;
    for (int i = 0; i < 400 && !wentAround; ++i)
    {
        sim.Update(1.f);
        for (const auto& e : sim.ConsumeEvents())
            wentAround |= e.kind == GameEvent::Kind::GoAround &&
                          e.text.find("1234 went around, too high") == 0;
    }
    EXPECT_TRUE(wentAround);
    EXPECT_NE(sim.Find(SquawkCode("1234")), nullptr);  // still there to try again
    EXPECT_FALSE(sim.GetSession().strikes > 0);
}

TEST(Simulation, TowerOnlyOnTheLocaliser)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), WithPlan(MakeAc(0.f, 12.f, 90.f, 50U), Arrival()));
    EXPECT_NE(sim.Execute("1234 TWR").text.find("not on the localiser"), std::string::npos);
    sim.AddAircraft(SquawkCode("2345"), MakeAc(0.f, -12.f, 90.f, 50U));
    EXPECT_NE(sim.Execute("2345 TWR").text.find("not landing here"), std::string::npos);
}

TEST(Simulation, LandingWithoutTowerCostsAPoint)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), WithPlan(MakeAc(13.3f, 0.f, 270.f, 30U, 140.f), Arrival()));
    sim.Execute("1234 ILS 27");
    Advance(sim, 40.f);
    EXPECT_EQ(sim.GetSession().score,
              GameSession::LandingPoints + GameSession::MissedTransferPoints);
}

TEST(Simulation, IlsRejectedPastTheRunway)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), WithPlan(MakeAc(0.f, 12.f, 270.f, 30U), Arrival()));
    EXPECT_NE(sim.Execute("1234 ILS 27").text.find("is past the runway"), std::string::npos);
    EXPECT_FALSE(sim.Find(SquawkCode("1234"))->IsOnILS());
}

TEST(Simulation, SustainedConflictCostsStrikesAndEndsGame)
{
    Simulation sim(kSector, 1);
    sim.SetWind({270.f, 0.f});  // calm: they stay put
    // Two stationary aircraft on top of each other
    sim.AddAircraft(SquawkCode("1000"), MakeAc(0.f, 2.f, 0.f, 100U, 0.f));
    sim.AddAircraft(SquawkCode("2000"), MakeAc(0.7f, 2.f, 0.f, 100U, 0.f));

    Advance(sim, GameSession::ConflictStrikeThreshold + 0.1f);
    EXPECT_TRUE(sim.HasConflict());
    EXPECT_EQ(sim.GetSession().strikes, 1);
    const auto events = sim.ConsumeEvents();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].kind, GameEvent::Kind::ConflictStrike);
    EXPECT_TRUE(events[0].IsStrike());
    EXPECT_EQ(events[0].aircraft.size(), 2U);
    EXPECT_NEAR(events[0].position.x, 0.35f, 0.01f);  // between the two
    EXPECT_EQ(events[0].text, "Separation lost: 1000 / 2000: strike");
    EXPECT_EQ(sim.GetSession().stats.conflictStrikes, 1);

    Advance(sim, 2 * GameSession::ConflictStrikeThreshold + 0.1f);
    EXPECT_EQ(sim.GetSession().state, GameState::GameOver);
}

TEST(Simulation, EndlessCostsPointsInsteadOfStrikes)
{
    Simulation sim(kSector, 1);
    sim.SetMode(GameMode::Endless);
    sim.AddAircraft(SquawkCode("1000"), MakeAc(0.f, 2.f, 0.f, 100U, 0.f));
    sim.AddAircraft(SquawkCode("2000"), MakeAc(0.7f, 2.f, 0.f, 100U, 0.f));

    Advance(sim, 4 * GameSession::ConflictStrikeThreshold + 0.5f);
    EXPECT_EQ(sim.GetSession().state, GameState::Playing);
    EXPECT_EQ(sim.GetSession().strikes, 0);
    EXPECT_EQ(sim.GetSession().stats.conflictStrikes, 4);
    EXPECT_EQ(sim.GetSession().score, 4 * GameSession::IncidentPoints);
    EXPECT_EQ(sim.ConsumeEvents()[0].text, "Separation lost: 1000 / 2000: -5");
    // Mistakes slow the traffic down
    EXPECT_GT(sim.GetSession().SpawnInterval(), GameSession::kFirstSpawnInterval);

    sim.Reset();
    EXPECT_EQ(sim.GetSession().mode, GameMode::Endless);  // a new game keeps the mode
}

TEST(Simulation, TrafficRateSpawnsMoreOften)
{
    Simulation sim(kSector, 1);
    sim.SetTimeScale(1.f);
    sim.SetTrafficRate(2.f);
    sim.Update(GameSession::kFirstSpawnInterval / 2.f + 0.1f);
    EXPECT_EQ(sim.GetAircraft().size(), 1U);
}

TEST(Simulation, WindShiftIsWarnedAboutThenChangesTheRunway)
{
    Simulation sim(kSector, 3);
    sim.SetTimeScale(1.f);
    EXPECT_EQ(sim.GetAirspace().ActiveRunways(), "27");  // the prevailing westerly

    // Seeds until one turns the wind round to the east
    for (unsigned seed = 0;; ++seed)
    {
        sim = Simulation(kSector, seed);
        sim.SetTimeScale(1.f);
        sim.Update(1500.f - Simulation::kWindWarningSec + 1.f);
        const auto warning = sim.ConsumeEvents();
        ASSERT_EQ(warning.size(), 1U);
        EXPECT_EQ(warning[0].kind, GameEvent::Kind::WindWarning);
        if (warning[0].text.find("runway 09 in use from then") != std::string::npos) break;
        ASSERT_LT(seed, 50U);
    }
    EXPECT_EQ(sim.GetAirspace().ActiveRunways(), "27");  // not yet
    sim.Update(Simulation::kWindWarningSec);
    const auto change = sim.ConsumeEvents();
    ASSERT_EQ(change.size(), 1U);
    EXPECT_EQ(change[0].kind, GameEvent::Kind::WindChange);
    EXPECT_NE(change[0].text.find("runway 09 now in use"), std::string::npos);
    EXPECT_EQ(sim.GetAirspace().ActiveRunways(), "09");
    EXPECT_GT(HeadingDiff(sim.GetWind().fromDeg, 270.f), 90.f);
}

TEST(Simulation, DeparturesTakeOffFromTheRunwayInUse)
{
    for (unsigned seed = 0; seed < 50; ++seed)
    {
        Simulation sim(kSector, seed);
        ASSERT_TRUE(sim.SpawnAircraft());
        const auto& [squawk, ac] = *sim.GetAircraft().begin();
        const FlightPlan& plan = ac.GetFlightPlan();
        if (plan.kind != FlightPlan::Kind::Departure) continue;
        const Runway* rwy = sim.GetAirspace().FindRunway("27");
        EXPECT_FLOAT_EQ(ac.GetPosition().x, rwy->thresholdX);
        EXPECT_FLOAT_EQ(ac.GetHeading(), 270.f);
        EXPECT_EQ(ac.GetFlightLevel(), 0U);
        EXPECT_EQ(ac.GetTargetFlightLevel(), Simulation::kDepartureFL);
        EXPECT_FALSE(ac.GetWaypoint());  // runway heading until told otherwise
        EXPECT_NE(sim.GetAirspace().FindFix(plan.exitFix), nullptr);
        EXPECT_GE(plan.exitFL, 80U);
        EXPECT_NE(sim.Execute(squawk.GetString() + " ILS 27").text.find("is a departure"),
                  std::string::npos);

        // Not while the last one is still climbing out ahead of it
        Simulation busy(kSector, seed);
        busy.AddAircraft(SquawkCode("1234"), MakeAc(rwy->thresholdX - 3.f, 0.f, 270.f, 30U));
        EXPECT_FALSE(busy.SpawnAircraft());
        return;
    }
    FAIL() << "no departure in 50 seeds";
}

TEST(Simulation, DepartureLeavingOverItsGateAtLevelScoresLikeAnOverflight)
{
    Simulation sim(kSector, 1);
    const Waypoint* charlie = Airspace::Builtin().FindFix("CHARLIE");
    FlightPlan plan = Overflight("CHARLIE", 120U);
    plan.kind = FlightPlan::Kind::Departure;
    sim.AddAircraft(
        SquawkCode("1234"),
        Transferred(WithPlan(MakeAc(charlie->x - 4.f, charlie->y, 90.f, 120U, 250.f), plan)));
    Advance(sim, 15.f);
    EXPECT_EQ(sim.Find(SquawkCode("1234")), nullptr);
    EXPECT_EQ(sim.GetSession().score, GameSession::CleanExitPoints);
}

TEST(GameSession, EndlessGoAroundsCostAPoint)
{
    GameSession session;
    session.RegisterGoAround();
    EXPECT_EQ(session.score, 0);  // Challenge: counted, no points off
    session.mode = GameMode::Endless;
    session.RegisterGoAround();
    EXPECT_EQ(session.score, GameSession::GoAroundPoints);
    EXPECT_EQ(session.stats.goArounds, 2);
}

TEST(Simulation, GameClockRunsAtTheTimeScaleAndResets)
{
    Simulation sim(kSector, 1);
    sim.SetTimeScale(10.f);
    sim.Update(2.f);
    EXPECT_FLOAT_EQ(sim.GetSession().simSeconds, 20.f);
    sim.Reset();
    EXPECT_FLOAT_EQ(sim.GetSession().simSeconds, 0.f);
    EXPECT_EQ(sim.GetSession().stats.landed, 0);
}

TEST(Simulation, FrozenAfterGameOver)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1000"), MakeAc(0.f, 2.f, 0.f, 100U, 0.f));
    sim.AddAircraft(SquawkCode("2000"), MakeAc(0.7f, 2.f, 0.f, 100U, 0.f));
    sim.AddAircraft(SquawkCode("3000"), MakeAc(-13.3f, 12.f, 90.f, 200U, 200.f));
    Advance(sim, 3 * GameSession::ConflictStrikeThreshold + 0.5f);
    ASSERT_EQ(sim.GetSession().state, GameState::GameOver);

    const Vec2 before = sim.Find(SquawkCode("3000"))->GetPosition();
    Advance(sim, 5.f);
    EXPECT_FLOAT_EQ(sim.Find(SquawkCode("3000"))->GetPosition().x, before.x);
}

// ─── Routes ──────────────────────────────────────────────────────────────────

namespace
{
// An arrival in from ALPHA (north-west), on its route
Aircraft RoutedArrival(const Simulation& sim)
{
    FlightPlan plan = Arrival();
    plan.entryFix = "ALPHA";
    Aircraft a = WithPlan(MakeAc(-12.f, 14.f, 140.f, 90U, 250.f), plan);
    a.SetRoute(sim.GetAirspace().ArrivalRoute("ALPHA"));
    return a;
}
}  // namespace

TEST(Simulation, ArrivalsLeftAloneStackUpAtTheirClearanceLimit)
{
    Simulation sim(kSector, 1);
    sim.SetAutoSpawn(false);
    int n = 0;
    for (const char* gate : {"ALPHA", "BRAVO", "DELTA"})
    {
        FlightPlan plan = Arrival();
        plan.entryFix = gate;
        const auto route = sim.GetAirspace().ArrivalRoute(gate);
        const Vec2 at = route.front().pos;
        Aircraft a = WithPlan(MakeAc(at.x, at.y, BearingDeg(at, route[1].pos), 80U, 250.f), plan);
        a.SetRoute(route);
        sim.AddAircraft(SquawkCode("100" + std::to_string(++n)), a);
    }
    Advance(sim, 40.f * 60.f / 15.f);  // 40 game minutes, nobody talking to them

    EXPECT_EQ(sim.GetSession().stats.conflictStrikes, 0);
    std::vector<int> levels;
    for (const auto& [sq, ac] : sim.GetAircraft())
    {
        ASSERT_TRUE(ac.IsHolding()) << sq.GetString();
        EXPECT_EQ(ac.GetHold()->fix, "IF27");
        levels.push_back(static_cast<int>(ac.GetFlightLevel()));
    }
    std::sort(levels.begin(), levels.end());
    EXPECT_EQ(levels, (std::vector<int>{30, 40, 50}));

    // The bottom one cleared off: the others step down
    const auto lowest = std::min_element(
        sim.GetAircraft().begin(), sim.GetAircraft().end(), [](const auto& a, const auto& b)
        { return a.second.GetFlightLevel() < b.second.GetFlightLevel(); });
    (void) sim.Execute(lowest->first.GetString() + " HDG 360");
    Advance(sim, 4.f * 60.f / 15.f);
    levels.clear();
    for (const auto& [sq, ac] : sim.GetAircraft())
        if (ac.IsHolding()) levels.push_back(static_cast<int>(ac.GetFlightLevel()));
    std::sort(levels.begin(), levels.end());
    EXPECT_EQ(levels, (std::vector<int>{30, 40}));
}

TEST(Simulation, DirectToAFixOnTheRouteThenCarriesOn)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), RoutedArrival(sim));
    EXPECT_EQ(sim.Execute("1234 DCT BN27").text, "1234, direct BN27, then the route");
    const Aircraft& a = *sim.Find(SquawkCode("1234"));
    EXPECT_TRUE(a.IsOwnNav());
    EXPECT_EQ(a.NextFix()->fix, "BN27");
    EXPECT_EQ(a.RemainingRoute().back().fix, "IF27");
}

TEST(Simulation, ResumeOwnNavigationAfterVectors)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), RoutedArrival(sim));
    sim.Execute("1234 HDG 180");
    EXPECT_FALSE(sim.Find(SquawkCode("1234"))->IsOwnNav());
    EXPECT_EQ(sim.Execute("1234 RES").text, "1234, resume own navigation, direct ALPHA");
    EXPECT_TRUE(sim.Find(SquawkCode("1234"))->IsOwnNav());

    sim.AddAircraft(SquawkCode("2345"), MakeAc(0.f, 10.f, 0.f, 90U));
    EXPECT_FALSE(sim.Execute("2345 RES").ok);
}

TEST(Simulation, HoldAtAFixThenResume)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), RoutedArrival(sim));
    const Waypoint* iaf = sim.GetAirspace().FindFix("ALPAR");
    ASSERT_NE(iaf, nullptr);
    const auto reply = sim.Execute("1234 HOLD ALPAR");
    ASSERT_TRUE(reply.ok) << reply.text;
    const Aircraft* a = sim.Find(SquawkCode("1234"));
    ASSERT_TRUE(a->IsHolding());
    // The published hold at an IAF: inbound toward the airport
    const float inbound = BearingDeg({iaf->x, iaf->y}, {kAirportX, kAirportY});
    EXPECT_NEAR(a->GetHold()->inboundDeg, inbound, 0.5f);
    EXPECT_NE(reply.text.find("hold at ALPAR, inbound"), std::string::npos);
    EXPECT_NE(reply.text.find("right turns"), std::string::npos);

    for (int i = 0; i < 40; ++i) sim.Update(1.f);  // 10 game minutes
    a = sim.Find(SquawkCode("1234"));
    ASSERT_NE(a, nullptr);
    EXPECT_TRUE(a->IsHolding());
    EXPECT_LT(Distance(a->GetPosition(), {iaf->x, iaf->y}), 7.f);

    ASSERT_TRUE(sim.Execute("1234 RES").ok);  // on along the route from the fix
    a = sim.Find(SquawkCode("1234"));
    EXPECT_FALSE(a->IsHolding());
    EXPECT_TRUE(a->IsOwnNav());
    EXPECT_NE(a->NextFix()->fix, "ALPAR");

    EXPECT_FALSE(sim.Execute("1234 HOLD NOWHERE").ok);
}

TEST(Simulation, ClearedForTheIlsFromTheHold)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), WithPlan(MakeAc(18.f, 0.f, 270.f, 30U, 180.f), Arrival()));
    ASSERT_TRUE(sim.Execute("1234 HOLD IF27").ok);
    for (int i = 0; i < 20; ++i) sim.Update(1.f);  // 5 game minutes: in the hold
    ASSERT_TRUE(sim.Find(SquawkCode("1234"))->IsHolding());
    ASSERT_TRUE(sim.Execute("1234 ILS 27").ok);
    bool landed = false;
    for (int i = 0; i < 200 && !landed; ++i)
    {
        sim.Update(1.f);
        landed = sim.Find(SquawkCode("1234")) == nullptr;
    }
    EXPECT_TRUE(landed);
    EXPECT_EQ(sim.GetSession().strikes, 0);
}

TEST(Simulation, NoMoreThan250KtBelowFL100)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 10.f, 90.f, 80U, 220.f));
    EXPECT_EQ(sim.Execute("1234 SPD 280").text, "1234, increase speed 250 kt (max)");
}

TEST(Simulation, TurnsTheWayItIsTold)
{
    Simulation sim(kSector, 1);
    sim.SetWind({270.f, 0.f});
    sim.AddAircraft(SquawkCode("1234"), MakeAc(0.f, 10.f, 360.f, 60U));
    // 090 is a right turn the short way; told left it goes round through west
    EXPECT_EQ(sim.Execute("1234 TURN LEFT HEADING 090").text, "1234, turn left heading 090");
    sim.Update(1.f);  // 15 game seconds
    EXPECT_GT(sim.Find(SquawkCode("1234"))->GetHeading(), 270.f);
    for (int i = 0; i < 12; ++i) sim.Update(1.f);
    EXPECT_NEAR(sim.Find(SquawkCode("1234"))->GetHeading(), 90.f, 0.5f);
}

TEST(Simulation, AssignedLevelHoldsOverTheRoute)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), RoutedArrival(sim));
    sim.Execute("1234 FL 70");
    for (int i = 0; i < 16; ++i) sim.Update(1.f);  // 4 game minutes: past the IAF (FL80)
    const Aircraft* a = sim.Find(SquawkCode("1234"));
    ASSERT_NE(a, nullptr);
    EXPECT_NE(a->NextFix()->fix, "ALPAR");
    EXPECT_EQ(a->GetTargetFlightLevel(), 70U);
}

TEST(Simulation, ARunwayChangeRoutesArrivalsToTheNewRunway)
{
    Simulation sim(kSector, 1);
    sim.AddAircraft(SquawkCode("1234"), RoutedArrival(sim));
    sim.SetWind({90.f, 10.f});  // landing 09 now
    const Aircraft& a = *sim.Find(SquawkCode("1234"));
    EXPECT_TRUE(a.IsOwnNav());
    EXPECT_EQ(a.GetRoute().front().fix, "ALPHA");  // still in by its gate and IAF
    EXPECT_EQ(a.GetRoute()[1].fix, "ALPAR");
    EXPECT_EQ(a.GetRoute().back().fix, "IF09");
}

TEST(Simulation, ARunwayChangeTakesArrivalsOutOfTheOldRunwaysHold)
{
    Simulation sim(kSector, 1);
    sim.SetAutoSpawn(false);
    sim.SetWind({270.f, 0.f});
    sim.AddAircraft(SquawkCode("1234"), RoutedArrival(sim));
    Advance(sim, 20.f * 60.f / 15.f);  // left alone: it holds at IF27
    ASSERT_TRUE(sim.Find(SquawkCode("1234"))->IsHolding());
    ASSERT_EQ(sim.Find(SquawkCode("1234"))->GetHold()->fix, "IF27");

    // A hold the controller gave at a fix that stays (a gate) is kept
    Aircraft held = RoutedArrival(sim);
    const Waypoint* alpha = sim.GetAirspace().FindFix("ALPHA");
    held.EnterHold({"ALPHA", {alpha->x, alpha->y}, 135.f, true, 60.f});
    sim.AddAircraft(SquawkCode("2345"), held);

    sim.SetWind({90.f, 10.f});  // landing 09 now
    const Aircraft& a = *sim.Find(SquawkCode("1234"));
    EXPECT_FALSE(a.IsHolding());
    EXPECT_TRUE(a.IsOwnNav());
    EXPECT_EQ(a.GetRoute().back().fix, "IF09");
    EXPECT_EQ(sim.Find(SquawkCode("2345"))->GetHold()->fix, "ALPHA");

    Advance(sim, 20.f * 60.f / 15.f);
    EXPECT_TRUE(a.IsHolding());
    EXPECT_EQ(a.GetHold()->fix, "IF09");
}
