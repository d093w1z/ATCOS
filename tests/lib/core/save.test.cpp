#include <gtest/gtest.h>

#include <sstream>
#include <string>

#include "core/simulation.hpp"

namespace
{
std::string Saved(const Simulation& sim)
{
    std::ostringstream out;
    sim.Save(out);
    return out.str();
}

void Advance(Simulation& sim, float seconds)
{
    constexpr float dt = 0.05f;
    for (float t = 0.f; t < seconds; t += dt) sim.Update(dt);
}

// A game under way: spawned traffic, one aircraft on the ILS, one direct to a fix
Simulation GameUnderWay()
{
    Simulation sim(Simulation::kDefaultSector, 7);
    sim.SetMode(GameMode::Endless);
    sim.Reset();
    const auto& traffic = sim.GetAircraft();
    auto it = traffic.begin();
    const SquawkCode first = it->first;
    const SquawkCode second = (++it)->first;
    (void) sim.Execute(first.GetString() + " DCT ALPHA FL 60");
    (void) sim.Execute(second.GetString() + " HDG 270 ILS 27");
    Advance(sim, 5.f);
    return sim;
}
}  // namespace

TEST(Save, RoundTripKeepsTheGame)
{
    Simulation sim = GameUnderWay();
    sim.SetWind({120.f, 18.f});
    std::istringstream in(Saved(sim));
    Simulation loaded(Rect{-1.f, 1.f, -1.f, 1.f}, 99);
    ASSERT_TRUE(loaded.Load(in));
    EXPECT_EQ(Saved(loaded), Saved(sim));
    EXPECT_EQ(loaded.GetAirspace().ActiveRunways(), "09");
    EXPECT_EQ(loaded.GetSession().mode, GameMode::Endless);
    EXPECT_FLOAT_EQ(loaded.GetSector().maxX, Simulation::kDefaultSector.maxX);
    EXPECT_EQ(loaded.GetAircraft().size(), sim.GetAircraft().size());
}

TEST(Save, LoadedGamePlaysOnTheSame)
{
    Simulation sim = GameUnderWay();
    std::istringstream in(Saved(sim));
    Simulation loaded(Simulation::kDefaultSector, 99);
    ASSERT_TRUE(loaded.Load(in));
    // Same flights, autopilots and random spawns from here on
    Advance(sim, 60.f);
    Advance(loaded, 60.f);
    EXPECT_EQ(Saved(loaded), Saved(sim));
}

TEST(Save, AircraftKeepItsClearances)
{
    Aircraft a;
    a.SetPosition(12.f, -3.f);
    a.SetCallsign("NRV412");
    a.SetWaypoint({4.f, 5.f});
    ASSERT_TRUE(a.ArmILS({270.f, 0.8f, 0.f, kGlideslopeFLPerNM}));
    std::stringstream line;
    a.Save(line);
    const auto back = Aircraft::Load(line);
    ASSERT_TRUE(back);
    EXPECT_EQ(back->GetCallsign(), "NRV412");
    EXPECT_TRUE(back->IsOnILS());
    EXPECT_EQ(back->GetApproachMode(), a.GetApproachMode());
    EXPECT_EQ(back->GetWaypoint().has_value(), a.GetWaypoint().has_value());
    EXPECT_FLOAT_EQ(back->GetPosition().x, 12.f);
}

TEST(Save, OtherTextIsRefusedAndChangesNothing)
{
    Simulation sim = GameUnderWay();
    const std::string before = Saved(sim);
    for (const char* text : {"", "hello\n", "ATCOS-SAVE 1\n",
                             "ATCOS-SAVE 1\nsession 0 1 2\n",  // cut short
                             "ATCOS-SAVE 1\nsession 0 0 0 0 0 0 0 0 0 0 0\naircraft 1234 9\n"})
    {
        std::istringstream in(text);
        EXPECT_FALSE(sim.Load(in)) << text;
        EXPECT_EQ(Saved(sim), before);
    }
}

TEST(Save, TimeInSectorIsCountedAndKept)
{
    Simulation sim = GameUnderWay();
    Advance(sim, 160.f);  // 40 game minutes: some flights land or leave
    const auto& st = sim.GetSession().stats;
    ASSERT_GT(st.FlightsLeft(), 0);
    EXPECT_GT(st.AverageSecondsInSector(), 60.f);
    EXPECT_LT(st.AverageSecondsInSector(), sim.GetSession().simSeconds);
    EXPECT_LE(st.HandoffsMade(), st.FlightsLeft());

    Simulation loaded(Simulation::kDefaultSector, 1);
    std::istringstream in(Saved(sim));
    ASSERT_TRUE(loaded.Load(in));
    EXPECT_FLOAT_EQ(loaded.GetSession().stats.secondsInSector, st.secondsInSector);
    EXPECT_EQ(Saved(loaded), Saved(sim));
}
