#include "simulation.hpp"

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include "log.hpp"
#include "waypoint.hpp"

namespace
{
// Spawn weights: each entry is one ticket, so lighter traffic is more common
constexpr std::array kSpawnTypes{
    AircraftType::B737, AircraftType::B737, AircraftType::A320, AircraftType::A320,
    AircraftType::B777, AircraftType::ATR72, AircraftType::C172,
};

// Aircraft leave the sector this far outside the window edge
constexpr float kExitMarginPx = 20.f;
// Spawn this far outside the edge so the blip slides in
constexpr float kEntryMarginPx = 10.f;

std::string HeadingText(float value)
{
    return std::to_string(static_cast<int>(value));
}
}  // namespace

Simulation::Simulation(Vec2 sectorSize, unsigned int seed) : mSectorSize(sectorSize), mRng(seed)
{
}

void Simulation::Reset()
{
    mAircraft.clear();
    mConflicting.clear();
    mProximate.clear();
    mSession.Reset();
    mEvents.clear();
    for (int i = 0; i < kInitialAircraft; ++i) SpawnAircraft();
    mSession.spawnTimer = 0.f;  // next spawn one full interval from now
}

void Simulation::Update(float dt)
{
    if (mSession.state == GameState::GameOver) return;

    for (auto& [squawk, aircraft] : mAircraft) aircraft.Update(dt);

    UpdateSeparation();
    RemoveLandedAndExited();

    if (mSession.spawnTimer >= GameSession::SpawnInterval)
    {
        SpawnAircraft();
        mSession.spawnTimer = 0.f;
    }

    mSession.Update(dt, HasConflict());
}

void Simulation::UpdateSeparation()
{
    mConflicting.clear();
    for (const auto& pair : mConflictDetector.Detect(mAircraft))
    {
        mConflicting.insert(pair.a);
        mConflicting.insert(pair.b);
    }
    mProximate.clear();
    for (const auto& pair : mProximityDetector.Detect(mAircraft))
    {
        mProximate.insert(pair.a);
        mProximate.insert(pair.b);
    }
}

void Simulation::RemoveLandedAndExited()
{
    for (auto it = mAircraft.begin(); it != mAircraft.end();)
    {
        const Vec2 pos = it->second.GetPosition();
        const bool exited = pos.x < -kExitMarginPx || pos.x > mSectorSize.x + kExitMarginPx ||
                            pos.y < -kExitMarginPx || pos.y > mSectorSize.y + kExitMarginPx;
        if (it->second.IsLanded())
        {
            mSession.RegisterLanding();
            mEvents.push_back(it->first.GetString() + " landed  +" +
                              std::to_string(GameSession::LandingPoints));
        }
        else if (exited)
            ScoreExit(it->first, it->second);
        else
        {
            ++it;
            continue;
        }
        it = mAircraft.erase(it);
    }
}

void Simulation::ScoreExit(const SquawkCode& squawk, const Aircraft& aircraft)
{
    const std::string sqwk = squawk.GetString();
    if (aircraft.GetFlightPlan().IsArrival())
    {
        mSession.RegisterStrike();
        mEvents.push_back("Missed arrival " + sqwk + ": strike");
    }
    else if (aircraft.MeetsExitClearance())
    {
        mSession.RegisterExit(true);
        mEvents.push_back(sqwk + " clean exit  +" + std::to_string(GameSession::CleanExitPoints));
    }
    else
    {
        mSession.RegisterExit(false);
        const FlightPlan& plan = aircraft.GetFlightPlan();
        mEvents.push_back(sqwk + " left off clearance (" + plan.exitFix + " FL" +
                          std::to_string(plan.exitFL) + ")  +0");
    }
}

std::string Simulation::Execute(std::string_view commandText)
{
    auto result = CommandParser::Parse(commandText);
    if (!result.command) return result.error;
    return Execute(*result.command);
}

std::string Simulation::Execute(const ParsedCommand& cmd)
{
    auto it = mAircraft.find(cmd.target);
    const std::string sqwk = cmd.target.GetString();
    if (it == mAircraft.end()) return "No aircraft: " + sqwk;
    Aircraft& ac = it->second;

    switch (cmd.type)
    {
        case CommandType::Heading:
            ac.AssignHeading(cmd.value);
            return "HDG " + sqwk + " -> " + HeadingText(cmd.value);

        case CommandType::Speed:
            ac.SetTargetSpeed(cmd.value * kSpeedKtToInternal);
            return "SPD " + sqwk + " -> " + HeadingText(cmd.value) + "kt";

        case CommandType::FlightLevel:
            ac.SetTargetFlightLevel(static_cast<unsigned int>(cmd.value));
            return "FL " + sqwk + " -> FL" + HeadingText(cmd.value);

        case CommandType::Dct: {
            const Waypoint* wp = FindWaypoint(cmd.strValue);
            if (!wp) return "Unknown waypoint '" + cmd.strValue + "'";
            ac.SetWaypoint({wp->x, wp->y});
            return "DCT " + sqwk + " -> " + cmd.strValue;
        }

        case CommandType::Ils: {
            const Runway* rwy = FindRunway(cmd.strValue);
            if (!rwy) return "Unknown runway: " + cmd.strValue;
            if (!ac.GetFlightPlan().IsArrival())
                return "Unable ILS: " + sqwk + " is an overflight, exit via " +
                       ac.GetFlightPlan().exitFix;
            if (!ac.ArmILS({rwy->headingDeg, rwy->thresholdX, rwy->thresholdY,
                            kGlideslopeFLPerPx}))
                return "Unable ILS " + cmd.strValue + ": " + sqwk + " not inside the approach cone";
            return "ILS RWY" + cmd.strValue + " " + sqwk;
        }

        case CommandType::Handoff: {
            const Vec2 pos = ac.GetPosition();
            const float edgeDist =
                std::min({pos.x, mSectorSize.x - pos.x, pos.y, mSectorSize.y - pos.y});
            if (ac.GetFlightPlan().IsArrival())
                return "Unable HND: " + sqwk + " is an arrival, clear it for the ILS";
            if (edgeDist > kHandoffZonePx)
                return "Unable HND: " + sqwk + " not near the sector boundary";
            ScoreExit(cmd.target, ac);
            mAircraft.erase(it);
            mConflicting.erase(cmd.target);
            mProximate.erase(cmd.target);
            return "HND " + sqwk + " -> CTR  " + mEvents.back();
        }
    }
    return {};
}

SquawkCode Simulation::NextFreeSquawk()
{
    // Monotonic counter over the 4096 octal codes; callers cap traffic far below that
    SquawkCode squawk;
    do
    {
        const unsigned int n = mNextSquawk++ % 4096U;
        squawk = SquawkCode(n / 512U, (n / 64U) % 8U, (n / 8U) % 8U, n % 8U);
    } while (mAircraft.count(squawk) > 0);
    return squawk;
}

bool Simulation::IsClearOfTraffic(Vec2 pos, unsigned int fl) const
{
    return std::none_of(mAircraft.begin(), mAircraft.end(), [&](const auto& entry) {
        const unsigned int ofl = entry.second.GetFlightLevel();
        const unsigned int vert = ofl > fl ? ofl - fl : fl - ofl;
        return Distance(entry.second.GetPosition(), pos) < kProximityMinima.horizontal &&
               vert < kProximityMinima.vertical;
    });
}

bool Simulation::SpawnAircraft()
{
    if (mAircraft.size() >= kMaxAircraft) return false;

    const float w = mSectorSize.x;
    const float h = mSectorSize.y;
    std::uniform_real_distribution<float> edgePosX(60.f, w - 60.f);
    std::uniform_real_distribution<float> edgePosY(40.f, h - 60.f);
    std::uniform_real_distribution<float> deviationDeg(-20.f, 20.f);
    std::uniform_int_distribution<std::size_t> typeDist(0, kSpawnTypes.size() - 1);
    std::uniform_int_distribution<int> edgeDist(0, 3);
    std::bernoulli_distribution arrivalDist(kArrivalShare);
    const bool arrival = arrivalDist(mRng);
    // Arrivals enter low, overflights higher (FL x10)
    std::uniform_int_distribution<unsigned int> flDist(arrival ? 5U : 8U, arrival ? 10U : 15U);

    // Entry point on a random edge. Retry until clear of traffic; give up for this cycle
    // if the entry gates are too busy.
    static constexpr int kSpawnAttempts = 10;
    Vec2 entry;
    unsigned int fl = 0U;
    bool clear = false;
    for (int attempt = 0; attempt < kSpawnAttempts && !clear; ++attempt)
    {
        switch (edgeDist(mRng))
        {
            case 0:  // top
                entry = {edgePosX(mRng), -kEntryMarginPx};
                break;
            case 1:  // right
                entry = {w + kEntryMarginPx, edgePosY(mRng)};
                break;
            case 2:  // bottom
                entry = {edgePosX(mRng), h + kEntryMarginPx};
                break;
            default:  // left
                entry = {-kEntryMarginPx, edgePosY(mRng)};
                break;
        }
        fl = flDist(mRng) * 10U;
        clear = IsClearOfTraffic(entry, fl);
    }
    if (!clear)
    {
        ATCOS_LIB_DEBUG("Spawn skipped: no conflict-free entry found");
        return false;
    }

    const AircraftType type = kSpawnTypes[typeDist(mRng)];
    const auto& perf = GetPerformance(type);
    // Approach control typically works traffic well inside the speed envelope
    std::uniform_real_distribution<float> ktDist(perf.minSpeedKt * 1.2f, perf.maxSpeedKt * 0.85f);
    const float kt = ktDist(mRng);
    // Route: arrivals toward the airport, overflights to the exit fix farthest from entry
    // (crossing the sector), at a different level than they entered at.
    FlightPlan plan;
    Vec2 route{kAirportX, kAirportY};
    if (arrival)
        plan.kind = FlightPlan::Kind::Arrival;
    else
    {
        const Waypoint* exitFix = &kWaypoints.front();
        for (const auto& wp : kWaypoints)
            if (Distance(entry, {wp.x, wp.y}) > Distance(entry, {exitFix->x, exitFix->y}))
                exitFix = &wp;
        plan.exitFix = std::string(exitFix->name);
        route = {exitFix->x, exitFix->y};
        std::uniform_int_distribution<unsigned int> exitFlDist(6U, 15U);
        do plan.exitFL = exitFlDist(mRng) * 10U;
        while (plan.exitFL == fl);
    }
    const float heading = BearingDeg(entry, route) + deviationDeg(mRng);

    const SquawkCode squawk = NextFreeSquawk();
    Aircraft ac;
    ac.SetType(type);
    ac.SetSquawkCode(squawk.GetString());
    ac.SetPosition(entry.x, entry.y);
    ac.SetHeading(heading);
    ac.SetTargetHeading(heading);
    ac.SetSpeed(kt * kSpeedKtToInternal);
    ac.SetTargetSpeed(kt * kSpeedKtToInternal);
    ac.SetFlightLevel(fl);
    ac.SetTargetFlightLevel(fl);
    ac.SetWaypoint(route);
    ac.SetFlightPlan(plan);
    AddAircraft(squawk, ac);

    ATCOS_LIB_INFO("Spawned {} {} FL{} {}kt {}", perf.icaoCode, squawk.GetString(), fl,
                   static_cast<int>(kt),
                   arrival ? "ARR" : plan.exitFix + "/" + std::to_string(plan.exitFL));
    return true;
}

Aircraft& Simulation::AddAircraft(const SquawkCode& squawk, const Aircraft& aircraft)
{
    return mAircraft[squawk] = aircraft;
}

const std::map<SquawkCode, Aircraft>& Simulation::GetAircraft() const
{
    return mAircraft;
}

Aircraft* Simulation::Find(const SquawkCode& squawk)
{
    auto it = mAircraft.find(squawk);
    return it == mAircraft.end() ? nullptr : &it->second;
}

bool Simulation::IsInConflict(const SquawkCode& squawk) const
{
    return mConflicting.count(squawk) > 0;
}

bool Simulation::IsInProximity(const SquawkCode& squawk) const
{
    return mProximate.count(squawk) > 0 && !IsInConflict(squawk);
}

bool Simulation::HasConflict() const
{
    return !mConflicting.empty();
}

const GameSession& Simulation::GetSession() const
{
    return mSession;
}

Vec2 Simulation::GetSectorSize() const
{
    return mSectorSize;
}

std::vector<std::string> Simulation::ConsumeEvents()
{
    return std::exchange(mEvents, {});
}
