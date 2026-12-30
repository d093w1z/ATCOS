#include "simulation.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <istream>
#include <limits>
#include <ostream>
#include <sstream>
#include <utility>
#include <vector>

#include "log.hpp"
#include "airspace.hpp"

namespace
{
// Spawn weights: each entry is one ticket, so lighter traffic is more common
constexpr std::array kSpawnTypes{
    AircraftType::B737, AircraftType::B737, AircraftType::A320, AircraftType::A320,
    AircraftType::B777, AircraftType::ATR72, AircraftType::C172,
};

// Aircraft leave the sector this far outside its edge (NM)
constexpr float kExitMarginNM = 1.3f;
// Spawn this far outside the edge so the blip slides in
constexpr float kEntryMarginNM = 0.7f;
// Keep entry points this far from the sector corners
constexpr float kEntryCornerInsetNM = 4.f;

// "090" for a heading, 360 for north
std::string HeadingName(float deg)
{
    int h = static_cast<int>(std::lround(deg)) % 360;
    if (h <= 0) h += 360;
    char text[8];
    std::snprintf(text, sizeof text, "%03d", h);
    return text;
}

const char* LimitNote(float set, float asked)
{
    return set > asked ? " (min)" : set < asked ? " (max)" : "";
}
}  // namespace

Simulation::Simulation(Rect sector, unsigned int seed, Airspace airspace)
    : mSector(AtLeastMinimum(sector)), mAirspace(std::move(airspace)), mRng(seed)
{
    KeepGatesInside(mAirspace, mSector);
    SetWind(mWind);
}

void Simulation::SetWind(Wind wind)
{
    const std::string before = mAirspace.ActiveRunways();
    mWind = wind;
    UseRunwaysForWind(mAirspace, wind.fromDeg);
    if (mAirspace.ActiveRunways() != before) RerouteArrivals();
}

namespace
{
std::string WindName(const Wind& wind)
{
    return HeadingName(wind.fromDeg) + " at " + std::to_string(std::lround(wind.kt)) + " kt";
}

std::string RunwaysName(const Airspace& airspace)
{
    const std::string ids = airspace.ActiveRunways();
    return (ids.find(' ') == std::string::npos ? "runway " : "runways ") + ids;
}
}  // namespace

void Simulation::UpdateWind(float simDt)
{
    mWindTimer -= simDt;
    if (!mNextWind && mWindTimer <= kWindWarningSec)
    {
        // Veers or backs by up to 150°, so about one shift in three changes the runway
        std::uniform_real_distribution<float> turn(-150.f, 150.f);
        std::uniform_int_distribution<int> kt(5, 25);
        const float from = std::round((mWind.fromDeg + turn(mRng)) / 10.f) * 10.f;
        mNextWind = Wind{std::fmod(from + 360.f, 360.f), static_cast<float>(kt(mRng))};
        Airspace after = mAirspace;
        UseRunwaysForWind(after, mNextWind->fromDeg);
        const bool same = after.ActiveRunways() == mAirspace.ActiveRunways();
        mEvents.push_back({GameEvent::Kind::WindWarning,
                           {},
                           {},
                           0,
                           "Wind changing to " + WindName(*mNextWind) +
                               " in 3 min: " + RunwaysName(after) +
                               (same ? " stays in use" : " in use from then")});
    }
    if (mNextWind && mWindTimer <= 0.f)
    {
        const std::string before = mAirspace.ActiveRunways();
        SetWind(*mNextWind);
        mNextWind.reset();
        std::uniform_real_distribution<float> interval(1200.f, 2400.f);
        mWindTimer = interval(mRng);
        const bool same = mAirspace.ActiveRunways() == before;
        mEvents.push_back({GameEvent::Kind::WindChange,
                           {},
                           {},
                           0,
                           "Wind " + WindName(mWind) + ": " + RunwaysName(mAirspace) +
                               (same ? " stays in use" : " now in use")});
    }
}

void Simulation::SetTimeScale(float scale)
{
    mTimeScale = scale;
}

float Simulation::GetTimeScale() const
{
    return mTimeScale;
}

void Simulation::Reset()
{
    mAircraft.clear();
    mConflicting.clear();
    mProximate.clear();
    mStcaPairs.clear();
    mStca.clear();
    mStcaAhead.clear();
    mConflictPairs.clear();
    mProximityPairs.clear();
    mWake.clear();
    mDelayed.clear();
    mSession.Reset();
    mEvents.clear();
    SetWind(Wind{});
    mNextWind.reset();
    mWindTimer = kFirstWindShiftSec;
    if (mAutoSpawn)
        for (int i = 0; i < kInitialAircraft; ++i) SpawnAircraft();
}

void Simulation::Update(float dt)
{
    if (mSession.state == GameState::GameOver) return;

    const float simDt = dt * mTimeScale;
    mSession.simSeconds += simDt;
    mSession.spawnTimer += simDt;
    UpdateWind(simDt);
    // Instructions the pilots have got round to (realistic mode)
    for (auto d = mDelayed.begin(); d != mDelayed.end();)
    {
        if (d->due > mSession.simSeconds)
        {
            ++d;
            continue;
        }
        for (const auto& cmd : d->commands)
            if (const auto ac = mAircraft.find(cmd.target);
                ac != mAircraft.end() && !IsTransferred(ac->second))
                (void) Apply(cmd);
        d = mDelayed.erase(d);
    }
    StackHolds();
    for (auto& [squawk, aircraft] : mAircraft)
    {
        aircraft.SetWind(WindAt(mWind, static_cast<float>(aircraft.GetFlightLevel())));
        aircraft.Update(simDt);
        if (const auto warning = aircraft.TakeApproachWarning())
        {
            if (mRealistic)
                aircraft.GoAround(*warning);  // reported as a go-around just below
            else
                mEvents.push_back({GameEvent::Kind::SafetyWarning,
                                   {squawk},
                                   aircraft.GetPosition(),
                                   0,
                                   DisplayName(squawk, aircraft) + " " + *warning});
        }
        if (const auto reason = aircraft.TakeGoAround())
        {
            mSession.RegisterGoAround();
            const int points = mSession.mode == GameMode::Endless ? GameSession::GoAroundPoints : 0;
            mEvents.push_back({GameEvent::Kind::GoAround,
                               {squawk},
                               aircraft.GetPosition(),
                               points,
                               DisplayName(squawk, aircraft) + " went around, " + *reason +
                                   ": climbing to FL030, clear it for the ILS again" +
                                   (points ? "  " + std::to_string(points) : "")});
        }
    }

    UpdateSeparation();
    RemoveLandedAndExited();

    if (mSession.spawnTimer * mTrafficRate >= mSession.SpawnInterval())
    {
        if (mAutoSpawn) SpawnAircraft();
        mSession.spawnTimer = 0.f;
    }

    if (mSession.Update(dt, HasConflict()))
    {
        // Name everyone in conflict, at the middle of them
        GameEvent strike{GameEvent::Kind::ConflictStrike, {}, {}, 0, "Separation lost: "};
        for (const SquawkCode& squawk : mConflicting)
        {
            const Aircraft& ac = mAircraft.at(squawk);
            strike.text += (strike.aircraft.empty() ? "" : " / ") + DisplayName(squawk, ac);
            strike.aircraft.push_back(squawk);
            strike.position = strike.position + ac.GetPosition();
        }
        strike.position = strike.position * (1.f / static_cast<float>(mConflicting.size()));
        strike.text += ": " + mSession.Penalty();
        mEvents.push_back(std::move(strike));
    }
}

void Simulation::UpdateSeparation()
{
    mConflicting.clear();
    mConflictPairs = mConflictDetector.Detect(mAircraft);
    for (const auto& pair : mConflictPairs)
    {
        mConflicting.insert(pair.a);
        mConflicting.insert(pair.b);
    }
    mProximate.clear();
    mProximityPairs = mProximityDetector.Detect(mAircraft);
    for (const auto& pair : mProximityPairs)
    {
        mProximate.insert(pair.a);
        mProximate.insert(pair.b);
    }
    UpdateStca();
    UpdateWake();
}

namespace
{
// Both on the same runway's localiser: the wake check spaces them, not STCA
bool SameFinal(const Aircraft& a, const Aircraft& b)
{
    const auto& ia = a.GetILSTarget();
    const auto& ib = b.GetILSTarget();
    return a.IsOnLocaliser() && b.IsOnLocaliser() && ia && ib && ia->thresholdX == ib->thresholdX &&
           ia->thresholdY == ib->thresholdY;
}
}  // namespace

void Simulation::UpdateStca()
{
    // Fly copies on as cleared (headings, routes, holds, approaches), a step at a time,
    // and look for the first loss of separation that isn't one already
    static constexpr float kStepSec = 5.f;
    const SeparationMinima& minima = mConflictDetector.GetMinima();
    std::vector<std::pair<SquawkCode, Aircraft>> ahead(mAircraft.begin(), mAircraft.end());
    std::map<std::pair<SquawkCode, SquawkCode>, float> pairs;  // the first time each meets
    for (float t = kStepSec; t <= kStcaLookaheadSec; t += kStepSec)
    {
        for (auto& [squawk, ac] : ahead) FlyAhead(ac, kStepSec);
        for (std::size_t i = 0; i < ahead.size(); ++i)
            for (std::size_t j = i + 1; j < ahead.size(); ++j)
            {
                const auto& [sa, a] = ahead[i];
                const auto& [sb, b] = ahead[j];
                if (a.IsLanded() || b.IsLanded() || SameFinal(a, b) || IsInConflict(sa) ||
                    IsInConflict(sb))
                    continue;
                const auto fla = static_cast<float>(a.GetFlightLevel());
                const auto flb = static_cast<float>(b.GetFlightLevel());
                if (Distance(a.GetPosition(), b.GetPosition()) < minima.horizontal &&
                    std::fabs(fla - flb) < static_cast<float>(minima.vertical))
                    pairs.emplace(std::make_pair(sa, sb), t);
            }
    }
    static constexpr float kEncounterSec = 60.f;
    const float now = mSession.simSeconds;
    for (auto it = mStcaPairs.begin(); it != mStcaPairs.end();)
        it = now - it->second > kEncounterSec ? mStcaPairs.erase(it) : std::next(it);
    mStca.clear();
    mStcaAhead = pairs;
    for (const auto& [pair, ahead] : pairs)
    {
        mStca.insert(pair.first);
        mStca.insert(pair.second);
        const bool known = mStcaPairs.count(pair) > 0;
        mStcaPairs[pair] = now;
        if (known) continue;
        const Aircraft& a = mAircraft.at(pair.first);
        const Aircraft& b = mAircraft.at(pair.second);
        mEvents.push_back({GameEvent::Kind::SafetyWarning,
                           {pair.first, pair.second},
                           (a.GetPosition() + b.GetPosition()) * 0.5f,
                           0,
                           "STCA: " + DisplayName(pair.first, a) + " / " +
                               DisplayName(pair.second, b) + " will lose separation"});
    }
}

void Simulation::UpdateWake()
{
    // Arrivals on each localiser, nearest the threshold first: each follower must be
    // its wake spacing behind the one ahead
    std::map<std::pair<float, float>, std::vector<std::pair<float, SquawkCode>>> finals;
    for (const auto& [squawk, ac] : mAircraft)
    {
        if (!ac.IsOnLocaliser() || !ac.GetILSTarget()) continue;
        const auto& ils = *ac.GetILSTarget();
        finals[{ils.thresholdX, ils.thresholdY}].push_back(
            {Distance(ac.GetPosition(), {ils.thresholdX, ils.thresholdY}), squawk});
    }
    std::map<SquawkCode, WakeGap> wake;
    for (auto& [threshold, queue] : finals)
    {
        std::sort(queue.begin(), queue.end());
        for (std::size_t i = 1; i < queue.size(); ++i)
        {
            const Aircraft& leader = mAircraft.at(queue[i - 1].second);
            const Aircraft& follower = mAircraft.at(queue[i].second);
            const float needed =
                WakeSpacingNM(leader.GetPerf().wtcLabel, follower.GetPerf().wtcLabel);
            const float gap = Distance(leader.GetPosition(), follower.GetPosition());
            if (gap >= needed) continue;
            const SquawkCode& squawk = queue[i].second;
            wake[squawk] = {gap, needed, queue[i - 1].second};
            if (mWake.count(squawk)) continue;
            char text[160];
            std::snprintf(text, sizeof text, "Wake: %s is %.1f NM behind %s (%s), needs %.0f NM",
                          DisplayName(squawk, follower).c_str(), gap,
                          DisplayName(queue[i - 1].second, leader).c_str(),
                          leader.GetPerf().icaoCode, needed);
            if (mRealistic)
            {
                mSession.RegisterWakeIncident();
                mEvents.push_back({GameEvent::Kind::WakeIncident,
                                   {squawk},
                                   follower.GetPosition(),
                                   0,
                                   std::string(text) + ": " + mSession.Penalty()});
            }
            else
                mEvents.push_back(
                    {GameEvent::Kind::SafetyWarning, {squawk}, follower.GetPosition(), 0, text});
        }
    }
    mWake = std::move(wake);
}

std::vector<Simulation::Alert> Simulation::Alerts() const
{
    std::vector<Alert> alerts;
    const auto add = [&](Alert::Level level, const char* tag, const SquawkCode& a,
                         const SquawkCode& b, std::optional<float> inSec)
    {
        const auto ia = mAircraft.find(a);
        const auto ib = mAircraft.find(b);
        if (ia == mAircraft.end() || ib == mAircraft.end()) return;
        const float feet = std::fabs(static_cast<float>(ia->second.GetFlightLevel()) -
                                     static_cast<float>(ib->second.GetFlightLevel())) *
                           100.f;
        alerts.push_back({level, tag, a, b,
                          Distance(ia->second.GetPosition(), ib->second.GetPosition()), feet,
                          inSec});
    };
    using Level = Alert::Level;
    for (const auto& p : mConflictPairs) add(Level::Critical, "CNF", p.a, p.b, std::nullopt);
    for (const auto& [pair, ahead] : mStcaAhead)
        add(Level::Warning, "STCA", pair.first, pair.second, ahead);
    for (const auto& [follower, gap] : mWake)
        add(Level::Warning, "WAKE", follower, gap.leader, std::nullopt);
    for (const auto& p : mProximityPairs)
        if (!IsInConflict(p.a) && !IsInConflict(p.b))
            add(Level::Advisory, "PROX", p.a, p.b, std::nullopt);
    // Worst first; the closest first within a level
    std::stable_sort(alerts.begin(), alerts.end(), [](const Alert& x, const Alert& y)
                     { return x.level != y.level ? x.level > y.level : x.nm < y.nm; });
    return alerts;
}

std::optional<std::string> Simulation::TransferDue(const SquawkCode& squawk) const
{
    const auto it = mAircraft.find(squawk);
    if (it == mAircraft.end() || IsTransferred(it->second)) return std::nullopt;
    const Aircraft& ac = it->second;
    if (ac.GetFlightPlan().IsArrival())
        return ac.IsOnLocaliser() ? std::optional<std::string>("TWR") : std::nullopt;
    // Ours (a new flight is accepted first), near the edge and on its way out: one just in
    // from the edge isn't due
    const Vec2 pos = ac.GetPosition();
    const float edge = mSector.EdgeDistance(pos);
    const bool leaving = mSector.EdgeDistance(pos + HeadingVector(ac.GetTrack())) < edge;
    if (ac.GetFlightPlan().control == FlightPlan::Control::Assumed && edge <= kHandoffZoneNM &&
        leaving)
        return "HND";
    return std::nullopt;
}

bool Simulation::IsStca(const SquawkCode& squawk) const
{
    return mStca.count(squawk) > 0 && !IsInConflict(squawk);
}

std::optional<Simulation::WakeGap> Simulation::WakeInfringement(const SquawkCode& squawk) const
{
    const auto it = mWake.find(squawk);
    return it == mWake.end() ? std::nullopt : std::optional(it->second);
}

void Simulation::RemoveLandedAndExited()
{
    for (auto it = mAircraft.begin(); it != mAircraft.end();)
    {
        const Vec2 pos = it->second.GetPosition();
        const bool exited = mSector.EdgeDistance(pos) < -kExitMarginNM;
        if (it->second.IsLanded())
        {
            const bool transferred = IsTransferred(it->second);
            const int points = mSession.RegisterLanding(transferred);
            mEvents.push_back({GameEvent::Kind::Landed,
                               {it->first},
                               pos,
                               points,
                               DisplayName(it->first, it->second) + " landed" +
                                   (transferred ? "" : ", not sent to tower") + "  +" +
                                   std::to_string(points)});
        }
        else if (exited)
            ScoreExit(it->first, it->second);
        else
        {
            ++it;
            continue;
        }
        mSession.stats.secondsInSector +=
            mSession.simSeconds - it->second.GetFlightPlan().enteredAt;
        it = mAircraft.erase(it);
    }
}

void Simulation::ScoreExit(const SquawkCode& squawk, const Aircraft& aircraft)
{
    const std::string sqwk = DisplayName(squawk, aircraft);
    const Vec2 pos = aircraft.GetPosition();
    using Kind = GameEvent::Kind;
    if (aircraft.GetFlightPlan().IsArrival())
    {
        mSession.RegisterMissedArrival();
        mEvents.push_back({Kind::MissedArrival,
                           {squawk},
                           pos,
                           0,
                           "Missed arrival " + sqwk + ": " + mSession.Penalty()});
    }
    else if (aircraft.MeetsExitClearance())
    {
        const bool transferred = IsTransferred(aircraft);
        const int points = mSession.RegisterExit(true, transferred);
        mEvents.push_back({Kind::CleanExit,
                           {squawk},
                           pos,
                           points,
                           sqwk + " clean exit" + (transferred ? "" : ", no hand-off") + "  +" +
                               std::to_string(points)});
    }
    else
    {
        const int points = mSession.RegisterExit(false, IsTransferred(aircraft));
        const FlightPlan& plan = aircraft.GetFlightPlan();
        mEvents.push_back({Kind::OffClearanceExit,
                           {squawk},
                           pos,
                           points,
                           sqwk + " left off clearance (" + plan.exitFix + " FL" +
                               std::to_string(plan.exitFL) + ")  +" + std::to_string(points)});
    }
}

void Simulation::StackHolds()
{
    struct Member
    {
        Aircraft* aircraft;
        bool holding;
        float key;  // holding: its level, lowest first; inbound: the distance it has left
    };
    std::map<std::string, std::vector<Member>> stacks;
    std::map<std::string, float> baseFL;
    for (auto& [squawk, ac] : mAircraft)
    {
        const auto& route = ac.GetRoute();
        if (!ac.GetFlightPlan().IsArrival() || route.empty() || ac.IsLevelAssigned() ||
            ac.GetApproachMode() != Aircraft::ApproachMode::None || route.back().maxFL <= 0.f)
            continue;
        const RouteLeg& limit = route.back();
        const bool holding = ac.IsHolding() && ac.GetHold()->fix == limit.fix;
        if (!holding && !ac.IsOwnNav()) continue;
        float key = static_cast<float>(ac.GetFlightLevel());
        if (!holding)
        {
            Vec2 from = ac.GetPosition();
            key = 0.f;
            for (const RouteLeg& leg : ac.RemainingRoute())
            {
                key += Distance(from, leg.pos);
                from = leg.pos;
            }
        }
        stacks[limit.fix].push_back({&ac, holding, key});
        baseFL[limit.fix] = limit.maxFL;
    }
    for (auto& [fix, members] : stacks)
    {
        std::sort(members.begin(), members.end(), [](const Member& a, const Member& b)
                  { return a.holding != b.holding ? a.holding : a.key < b.key; });
        float level = baseFL[fix];
        for (const Member& m : members)
        {
            m.aircraft->SetTargetFlightLevel(static_cast<unsigned>(level));
            level += kStackStepFL;
        }
    }
}

bool Simulation::IsTransferred(const Aircraft& aircraft)
{
    return aircraft.GetFlightPlan().control == FlightPlan::Control::Transferred;
}

std::string Simulation::DisplayName(const SquawkCode& squawk, const Aircraft& aircraft)
{
    return aircraft.GetCallsign().empty() ? squawk.GetString() : aircraft.GetCallsign();
}

Simulation::CommandResult Simulation::Execute(std::string_view commandText)
{
    // A callsign in place of the squawk: substitute the squawk and parse as usual
    std::string text(commandText);
    const auto start = text.find_first_not_of(' ');
    if (start != std::string::npos)
    {
        const auto end = text.find(' ', start);
        std::string first = text.substr(start, end == std::string::npos ? end : end - start);
        std::transform(first.begin(), first.end(), first.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        for (const auto& [squawk, ac] : mAircraft)
            if (!ac.GetCallsign().empty() && ac.GetCallsign() == first)
                text.replace(start, first.size(), squawk.GetString());
    }
    auto result = CommandParser::ParseAll(text);
    if (result.commands.empty()) return {false, result.error};
    return Execute(result.commands);
}

std::string LevelName(float fl)
{
    const int level = static_cast<int>(std::lround(fl));
    if (level < static_cast<int>(kTransitionFL)) return std::to_string(level * 100) + " ft";
    char text[8];
    std::snprintf(text, sizeof text, "FL%03d", level);
    return text;
}

Simulation::CommandResult Simulation::Execute(const ParsedCommand& cmd)
{
    return Execute(std::vector<ParsedCommand>{cmd});
}

Simulation::CommandResult Simulation::Execute(const std::vector<ParsedCommand>& commands)
{
    if (commands.empty()) return {false, "Empty command"};
    const SquawkCode target = commands.front().target;
    const auto it = mAircraft.find(target);
    if (it == mAircraft.end()) return {false, "No aircraft: " + target.GetString()};
    const std::string name = DisplayName(target, it->second);
    // Transferred: on another frequency now. Pending: talking to it takes it over.
    if (IsTransferred(it->second))
        return {false, name + " is with " +
                           (it->second.GetFlightPlan().IsArrival() ? "tower" : "centre") + " now"};
    if (it->second.GetFlightPlan().control == FlightPlan::Control::Pending)
    {
        const bool accepts =
            std::any_of(commands.begin(), commands.end(),
                        [](const ParsedCommand& c) { return c.type == CommandType::Accept; });
        if (mRealistic && !accepts)
            return {false, name + " isn't yours yet: accept it first (ACC)"};
        it->second.SetControl(FlightPlan::Control::Assumed);
    }
    // Realistic: the pilot reads back now and acts in a few seconds. Work out the reply
    // on the aircraft as it is, then put it back as it was and queue the instructions;
    // who has the flight (ACC, TWR, HND) changes at once.
    const std::optional<Aircraft> before =
        mRealistic ? std::optional<Aircraft>(it->second) : std::nullopt;

    // In the order given; a transfer ends the list
    std::string readback;
    std::string refused;
    for (const auto& cmd : commands)
    {
        if (IsTransferred(it->second)) break;
        const auto clause = Apply(cmd);
        std::string& to = clause.ok ? readback : refused;
        to += (to.empty() ? "" : clause.ok ? ", " : "; ") + clause.text;
    }
    if (before)
    {
        const auto control = it->second.GetFlightPlan().control;
        it->second = *before;
        it->second.SetControl(control);
        Delayed later{mSession.simSeconds + std::uniform_real_distribution<float>(
                                                kPilotDelayMinSec, kPilotDelayMaxSec)(mRng),
                      {}};
        for (const auto& cmd : commands)
            if (cmd.type != CommandType::Accept && cmd.type != CommandType::Handoff &&
                cmd.type != CommandType::Tower)
                later.commands.push_back(cmd);
        if (!later.commands.empty()) mDelayed.push_back(std::move(later));
    }
    std::string text = readback.empty() ? "" : name + ", " + readback;
    if (!refused.empty()) text += (text.empty() ? "" : ". ") + refused;
    return {refused.empty(), text};
}

Simulation::CommandResult Simulation::Apply(const ParsedCommand& cmd)
{
    auto it = mAircraft.find(cmd.target);
    if (it == mAircraft.end()) return {false, "No aircraft: " + cmd.target.GetString()};
    const std::string sqwk = DisplayName(cmd.target, it->second);
    Aircraft& ac = it->second;

    switch (cmd.type)
    {
        case CommandType::Heading:
        {
            // Which way it will turn: as told (TL / TR), else the shorter way round
            const int dir = cmd.strValue == "L" ? -1 : cmd.strValue == "R" ? 1 : 0;
            float turn = std::remainder(cmd.value - ac.GetHeading(), 360.f);
            if (dir != 0 && std::fabs(turn) >= 1.f) turn = static_cast<float>(dir);
            ac.AssignHeading(cmd.value, dir);
            const char* verb = std::fabs(turn) < 1.f ? "fly heading "
                               : turn > 0.f          ? "turn right heading "
                                                     : "turn left heading ";
            return {true, verb + HeadingName(cmd.value)};
        }

        // Speeds and levels are held to what the type can fly, and the reply says so
        case CommandType::Speed:
        {
            const auto& perf = ac.GetPerf();
            // and to 250 kt below FL100
            static constexpr unsigned int kLowLevelFL = 100U;
            static constexpr float kLowLevelMaxKt = 250.f;
            const float max = ac.GetFlightLevel() < kLowLevelFL
                                  ? std::min(perf.maxSpeedKt, kLowLevelMaxKt)
                                  : perf.maxSpeedKt;
            const float kt = std::clamp(cmd.value, perf.minSpeedKt, max);
            const float now = ac.GetSpeed();
            ac.AssignSpeed(kt);
            const char* verb = std::fabs(kt - now) < 1.f ? "maintain "
                               : kt < now                ? "reduce speed "
                                                         : "increase speed ";
            return {true,
                    verb + std::to_string(static_cast<int>(kt)) + " kt" + LimitNote(kt, cmd.value)};
        }

        case CommandType::FlightLevel:
        {
            const float fl = std::clamp(cmd.value, static_cast<float>(kMinAssignedFL),
                                        static_cast<float>(ac.GetPerf().maxFL));
            const auto now = static_cast<float>(ac.GetFlightLevel());
            ac.AssignLevel(std::round(fl));
            const char* verb = std::fabs(fl - now) < 1.f ? "maintain "
                               : fl < now                ? "descend "
                                                         : "climb ";
            return {true, verb + LevelName(fl) + LimitNote(fl, cmd.value)};
        }

        case CommandType::Dct: {
            // A fix ahead on its route: straight there, then on along the route
            if (ac.DirectTo(cmd.strValue))
                return {true, "direct " + cmd.strValue + ", then the route"};
            const Waypoint* wp = mAirspace.FindFix(cmd.strValue);
            if (!wp) return {false, "Unknown waypoint '" + cmd.strValue + "'"};
            ac.SetWaypoint({wp->x, wp->y});
            return {true, "direct " + cmd.strValue};
        }

        case CommandType::Ils: {
            const Runway* rwy = mAirspace.FindRunway(cmd.strValue);
            if (!rwy) return {false, "Unknown runway: " + cmd.strValue};
            if (!rwy->active)
                return {false, "Unable ILS: runway " + cmd.strValue + " not in use, active " +
                                   mAirspace.ActiveRunways()};
            if (!ac.GetFlightPlan().IsArrival())
                return {false, "Unable ILS: " + sqwk +
                                   (ac.GetFlightPlan().kind == FlightPlan::Kind::Departure
                                        ? " is a departure"
                                        : " is an overflight") +
                                   ", exit via " + ac.GetFlightPlan().exitFix};
            if (!ac.ArmILS({rwy->headingDeg, rwy->thresholdX, rwy->thresholdY,
                            kGlideslopeFLPerNM}))
                return {false, "Unable ILS " + cmd.strValue + ": " + sqwk + " is past the runway"};
            {
                std::string reply = "cleared ILS " + cmd.strValue;
                if (ac.GetApproachMode() == Aircraft::ApproachMode::Armed)
                    return {true, reply + " (armed, joins the localiser ahead)"};
                // Above the glideslope it descends at its usual rate, which may not be enough
                static constexpr float kHighMarginFL = 5.f;
                const float glideslope = ac.GlideslopeFL().value_or(0.f);
                if (static_cast<float>(ac.GetFlightLevel()) > glideslope + kHighMarginFL)
                    reply += " (HIGH: glideslope here is " + LevelName(glideslope) +
                             ", it may go around)";
                return {true, reply};
            }
        }

        case CommandType::Resume:
        {
            if (!ac.Resume()) return {false, "Unable RES: " + sqwk + " has no route ahead"};
            return {true, "resume own navigation, direct " + ac.NextFix()->fix};
        }

        case CommandType::Hold:
        {
            const Waypoint* wp = mAirspace.FindFix(cmd.strValue);
            if (!wp) return {false, "Unknown fix '" + cmd.strValue + "'"};
            const float inbound = mAirspace.HoldInboundDeg(*wp, ac.GetPosition());
            ac.EnterHold({wp->name,
                          {wp->x, wp->y},
                          inbound,
                          true,
                          HoldLegSec(static_cast<float>(ac.GetFlightLevel()))});
            return {true,
                    "hold at " + wp->name + ", inbound " + HeadingName(inbound) + ", right turns"};
        }

        case CommandType::Handoff: {
            if (ac.GetFlightPlan().IsArrival())
                return {false, "Unable HND: " + sqwk + " is an arrival, clear it for the ILS"};
            if (mSector.EdgeDistance(ac.GetPosition()) > kHandoffZoneNM)
                return {false, "Unable HND: " + sqwk + " not near the sector boundary"};
            ac.SetControl(FlightPlan::Control::Transferred);
            return {true, "contact centre, good day"};
        }

        case CommandType::Accept:
            return {true, "radar contact"};  // Execute took it over

        case CommandType::Tower:
            if (!ac.GetFlightPlan().IsArrival())
                return {false, "Unable TWR: " + sqwk + " is not landing here"};
            if (const auto mode = ac.GetApproachMode();
                mode != Aircraft::ApproachMode::Intercepting &&
                mode != Aircraft::ApproachMode::OnGlideslope)
                return {false, "Unable TWR: " + sqwk + " is not on the localiser yet"};
            ac.SetControl(FlightPlan::Control::Transferred);
            return {true, "contact tower, good day"};
    }
    return {false, "Unknown command"};
}

std::string Simulation::NewCallsign()
{
    // Invented operators: the generated traffic shouldn't pose as real airlines
    static constexpr std::array<const char*, 6> kOperators{"AXL", "NRV", "SKR",
                                                           "TLN", "OBR", "VEX"};
    std::uniform_int_distribution<std::size_t> opDist(0, kOperators.size() - 1);
    std::uniform_int_distribution<int> numberDist(10, 989);
    std::string callsign;
    const auto taken = [&]
    {
        return std::any_of(mAircraft.begin(), mAircraft.end(),
                           [&](const auto& e) { return e.second.GetCallsign() == callsign; });
    };
    do callsign = kOperators[opDist(mRng)] + std::to_string(numberDist(mRng));
    while (taken());
    return callsign;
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

unsigned int ArrivalLevel(float distanceNM, unsigned int extraThousands)
{
    static constexpr float kLowest = 4.f;  // thousands of feet
    static constexpr float kHighest = 10.f;
    const float onSlope = std::round(distanceNM * kGlideslopeFLPerNM / 10.f);
    return static_cast<unsigned int>(
               std::clamp(onSlope + static_cast<float>(extraThousands), kLowest, kHighest)) *
           10U;
}

bool Simulation::SpawnAircraft()
{
    if (mAircraft.size() >= kMaxAircraft) return false;

    const Rect& s = mSector;
    std::uniform_real_distribution<float> edgePosX(s.minX + kEntryCornerInsetNM,
                                                   s.maxX - kEntryCornerInsetNM);
    std::uniform_real_distribution<float> edgePosY(s.minY + kEntryCornerInsetNM,
                                                   s.maxY - kEntryCornerInsetNM);
    std::uniform_real_distribution<float> deviationDeg(-20.f, 20.f);
    std::uniform_int_distribution<std::size_t> typeDist(0, kSpawnTypes.size() - 1);
    std::uniform_int_distribution<int> edgeDist(0, 3);
    std::bernoulli_distribution arrivalDist(kArrivalShare);
    // Without gates there is nowhere for an overflight to go
    const bool arrival = arrivalDist(mRng) || mAirspace.fixes.empty();
    if (!arrival && std::bernoulli_distribution(kDepartureShare)(mRng) &&
        !mAirspace.ActiveRunways().empty())
        return SpawnDeparture();
    // Overflights cruise at FL80-150. Arrivals enter on or a little above the glideslope
    // for their distance out, so a direct descent can still make it (FL40-100).
    std::uniform_int_distribution<unsigned int> flDist(8U, 15U);
    std::uniform_int_distribution<unsigned int> aboveGlideslope(0U, 2U);

    // Arrivals come in by a gate, from the sector edge beyond it, and fly its arrival
    // route; overflights enter on a random edge. Retry until clear of traffic; give up
    // for this cycle if the entries are too busy.
    static constexpr int kSpawnAttempts = 10;
    std::uniform_int_distribution<std::size_t> gateDist(0, mAirspace.fixes.size() - 1);
    const Waypoint* gate = nullptr;
    Vec2 entry;
    unsigned int fl = 0U;
    bool clear = false;
    for (int attempt = 0; attempt < kSpawnAttempts && !clear; ++attempt)
    {
        gate = arrival && !mAirspace.fixes.empty() ? &mAirspace.fixes[gateDist(mRng)] : nullptr;
        if (gate && mAirspace.ArrivalRoute(gate->name).empty()) gate = nullptr;
        if (gate)
            entry = EdgeBeyond({gate->x, gate->y});
        else
            switch (edgeDist(mRng))
            {
                case 0:  // top
                    entry = {edgePosX(mRng), s.maxY + kEntryMarginNM};
                    break;
                case 1:  // right
                    entry = {s.maxX + kEntryMarginNM, edgePosY(mRng)};
                    break;
                case 2:  // bottom
                    entry = {edgePosX(mRng), s.minY - kEntryMarginNM};
                    break;
                default:  // left
                    entry = {s.minX - kEntryMarginNM, edgePosY(mRng)};
                    break;
            }
        fl = arrival ? ArrivalLevel(Distance(entry, {kAirportX, kAirportY}), aboveGlideslope(mRng))
                     : flDist(mRng) * 10U;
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
    if (gate) route = {gate->x, gate->y};
    if (arrival)
    {
        plan.kind = FlightPlan::Kind::Arrival;
        if (gate) plan.entryFix = gate->name;
    }
    else
    {
        const Waypoint* exitFix = &mAirspace.fixes.front();
        for (const auto& wp : mAirspace.fixes)
            if (Distance(entry, {wp.x, wp.y}) > Distance(entry, {exitFix->x, exitFix->y}))
                exitFix = &wp;
        plan.exitFix = exitFix->name;
        route = {exitFix->x, exitFix->y};
        plan.exitFixPos = route;
        std::uniform_int_distribution<unsigned int> exitFlDist(6U, 15U);
        do plan.exitFL = exitFlDist(mRng) * 10U;
        while (plan.exitFL == fl);
    }
    const float heading = BearingDeg(entry, route) + (gate ? 0.f : deviationDeg(mRng));
    // From the airport that lies the way it came in, to here or the way it goes out;
    // the approach sector before ours has it until it is accepted
    const Vec2 home{kAirportX, kAirportY};
    plan.origin = mAirspace.NeighbourToward(BearingDeg(home, entry));
    plan.destination =
        arrival ? mAirspace.name : mAirspace.NeighbourToward(BearingDeg(home, route));
    plan.control = FlightPlan::Control::Pending;

    const SquawkCode squawk = NextFreeSquawk();
    Aircraft ac;
    ac.SetType(type);
    ac.SetSquawkCode(squawk.GetString());
    ac.SetCallsign(NewCallsign());
    ac.SetPosition(entry.x, entry.y);
    ac.SetHeading(heading);
    ac.SetTargetHeading(heading);
    ac.SetSpeed(kt);
    ac.SetTargetSpeed(kt);
    ac.SetFlightLevel(fl);
    ac.SetTargetFlightLevel(fl);
    ac.SetFlightPlan(plan);
    if (gate)
        ac.SetRoute(mAirspace.ArrivalRoute(gate->name));
    else
        ac.SetWaypoint(route);
    AddAircraft(squawk, ac);

    ATCOS_LIB_INFO("Spawned {} {} FL{} {}kt {}", perf.icaoCode, ac.GetCallsign(), fl,
                   static_cast<int>(kt),
                   arrival ? "ARR" : plan.exitFix + "/" + std::to_string(plan.exitFL));
    return true;
}

Vec2 Simulation::EdgeBeyond(Vec2 point) const
{
    // Out from the airport through `point` to the sector edge, and a little past it
    const float out = Distance(point, {kAirportX, kAirportY});
    if (out < 1e-3f) return point;
    const Vec2 dir = point * (1.f / out);
    float t = std::numeric_limits<float>::max();
    if (dir.x > 1e-6f) t = std::min(t, mSector.maxX / dir.x);
    if (dir.x < -1e-6f) t = std::min(t, mSector.minX / dir.x);
    if (dir.y > 1e-6f) t = std::min(t, mSector.maxY / dir.y);
    if (dir.y < -1e-6f) t = std::min(t, mSector.minY / dir.y);
    return dir * (t + kEntryMarginNM);
}

void Simulation::RerouteArrivals()
{
    // The runway changed: arrivals still flying in to their IAF keep that part, the rest
    // are routed to the new runway from where they are. One holding at a fix the old
    // runway's procedures had (its old clearance limit) leaves the hold and flies the new
    // route; a hold at a fix that is still there stands.
    for (auto& [squawk, ac] : mAircraft)
    {
        if (!ac.GetFlightPlan().IsArrival() || ac.IsOnILS() || ac.GetRoute().empty()) continue;
        if (ac.IsHolding() && !mAirspace.FindFix(ac.GetHold()->fix))
        {
            ac.Reroute(mAirspace.ApproachRoute(ac.GetPosition()));
            (void) ac.Resume();
            continue;
        }
        const auto remaining = ac.RemainingRoute();
        if (remaining.empty()) continue;
        auto route = mAirspace.ArrivalRoute(ac.GetFlightPlan().entryFix);
        const auto from = std::find_if(route.begin(), route.end(), [&](const RouteLeg& leg)
                                       { return leg.fix == remaining.front().fix; });
        if (from != route.end() && from - route.begin() <= 1)
            route.erase(route.begin(), from);
        else
            route = mAirspace.ApproachRoute(ac.GetPosition());
        ac.Reroute(std::move(route));
    }
}

bool Simulation::SpawnDeparture()
{
    std::vector<const Runway*> inUse;
    for (const auto& rwy : mAirspace.runways)
        if (rwy.active) inUse.push_back(&rwy);
    const Runway& rwy =
        *inUse[std::uniform_int_distribution<std::size_t>(0, inUse.size() - 1)(mRng)];
    const Vec2 start{rwy.thresholdX, rwy.thresholdY};
    // Nothing low near the runway: a departure behind a slower one at the same level
    // would be in conflict before the controller could act
    static constexpr float kClearRadiusNM = 5.f;
    const bool busy =
        std::any_of(mAircraft.begin(), mAircraft.end(),
                    [&](const auto& e)
                    {
                        return Distance(e.second.GetPosition(), start) < kClearRadiusNM &&
                               e.second.GetFlightLevel() < kDepartureFL + kProximityMinima.vertical;
                    });
    if (busy)
    {
        ATCOS_LIB_DEBUG("Departure skipped: runway {} busy", rwy.id);
        return false;
    }

    // Lifting off at its slowest, accelerating to a climb speed; the controller gives it
    // a gate and a level
    const AircraftType type =
        kSpawnTypes[std::uniform_int_distribution<std::size_t>(0, kSpawnTypes.size() - 1)(mRng)];
    const auto& perf = GetPerformance(type);
    const float kt = std::uniform_real_distribution<float>(perf.minSpeedKt * 1.2f,
                                                           perf.maxSpeedKt * 0.85f)(mRng);
    const Waypoint& exit =
        mAirspace
            .fixes[std::uniform_int_distribution<std::size_t>(0, mAirspace.fixes.size() - 1)(mRng)];
    FlightPlan plan;
    plan.kind = FlightPlan::Kind::Departure;
    plan.exitFix = exit.name;
    plan.exitFixPos = {exit.x, exit.y};
    plan.exitFL = std::uniform_int_distribution<unsigned int>(8U, 15U)(mRng) * 10U;
    plan.origin = mAirspace.name;
    plan.destination =
        mAirspace.NeighbourToward(BearingDeg({kAirportX, kAirportY}, {exit.x, exit.y}));
    plan.control = FlightPlan::Control::Pending;  // tower has it until it is airborne

    const SquawkCode squawk = NextFreeSquawk();
    Aircraft ac;
    ac.SetType(type);
    ac.SetSquawkCode(squawk.GetString());
    ac.SetCallsign(NewCallsign());
    ac.SetPosition(start.x, start.y);
    ac.SetHeading(rwy.headingDeg);
    ac.SetTargetHeading(rwy.headingDeg);
    ac.SetSpeed(perf.minSpeedKt);
    ac.SetTargetSpeed(kt);
    ac.SetFlightLevel(0U);
    ac.SetTargetFlightLevel(kDepartureFL);
    ac.SetFlightPlan(plan);
    AddAircraft(squawk, ac);
    ATCOS_LIB_INFO("Departure {} {} RWY {} {}/{}", perf.icaoCode, ac.GetCallsign(), rwy.id,
                   plan.exitFix, plan.exitFL);
    return true;
}

Aircraft& Simulation::AddAircraft(const SquawkCode& squawk, const Aircraft& aircraft)
{
    Aircraft& added = mAircraft[squawk] = aircraft;
    FlightPlan plan = added.GetFlightPlan();
    plan.enteredAt = mSession.simSeconds;
    added.SetFlightPlan(plan);
    return added;
}

std::optional<SquawkCode> Simulation::AddSeeded(const Aircraft& aircraft)
{
    if (mAircraft.size() >= kMaxAircraft ||
        !IsClearOfTraffic(aircraft.GetPosition(), aircraft.GetFlightLevel()))
        return std::nullopt;
    const SquawkCode squawk = NextFreeSquawk();
    Aircraft& added = AddAircraft(squawk, aircraft);
    added.SetSquawkCode(squawk.GetString());
    added.SetControl(FlightPlan::Control::Pending);
    return squawk;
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

Rect Simulation::AtLeastMinimum(Rect sector)
{
    sector.minX = std::min(sector.minX, kAirportX - kMinSectorHalfNM);
    sector.maxX = std::max(sector.maxX, kAirportX + kMinSectorHalfNM);
    sector.minY = std::min(sector.minY, kAirportY - kMinSectorHalfNM);
    sector.maxY = std::max(sector.maxY, kAirportY + kMinSectorHalfNM);
    return sector;
}

void Simulation::FlyAhead(Aircraft& aircraft, float seconds) const
{
    // 1 s steps: a few frames' worth. Much longer ones turn a whole step's worth at once,
    // cut corners and change hold legs: the path drifts from where it will really go.
    static constexpr float kStepSec = 1.f;
    for (float t = 0.f; t < seconds && !aircraft.IsLanded(); t += kStepSec)
    {
        aircraft.SetWind(WindAt(mWind, static_cast<float>(aircraft.GetFlightLevel())));
        aircraft.Update(std::min(kStepSec, seconds - t));
    }
}

Rect Simulation::GetSector() const
{
    return mSector;
}

std::vector<GameEvent> Simulation::ConsumeEvents()
{
    return std::exchange(mEvents, {});
}

namespace
{
constexpr const char* kSaveHeader = "ATCOS-SAVE 1";
}  // namespace

void Simulation::Save(std::ostream& out) const
{
    const auto precision = out.precision(std::numeric_limits<float>::max_digits10);
    const GameSession& g = mSession;
    out << kSaveHeader << "\n"
        << "sector " << mSector.minX << ' ' << mSector.maxX << ' ' << mSector.minY << ' '
        << mSector.maxY << "\n"
        << "session " << static_cast<int>(g.mode) << ' ' << g.score << ' ' << g.strikes << ' '
        << g.spawnTimer << ' ' << g.simSeconds << ' ' << g.stats.landed << ' ' << g.stats.cleanExits
        << ' ' << g.stats.offClearanceExits << ' ' << g.stats.missedArrivals << ' '
        << g.stats.conflictStrikes << ' ' << g.stats.goArounds << ' ' << g.stats.missedTransfers
        << ' ' << g.stats.wakeIncidents << ' ' << g.stats.secondsInSector << "\n"
        << "next " << mNextSquawk << "\n"
        << "rng " << mRng << "\n"
        << "wind " << mWind.fromDeg << ' ' << mWind.kt << ' ' << mWindTimer << ' '
        << mNextWind.has_value() << ' ' << mNextWind.value_or(Wind{}).fromDeg << ' '
        << mNextWind.value_or(Wind{}).kt << "\n";
    for (const auto& [squawk, aircraft] : mAircraft)
    {
        out << "aircraft " << squawk << ' ';
        aircraft.Save(out);
        out << "\n";
    }
    out.precision(precision);
}

bool Simulation::Load(std::istream& in)
{
    std::string line;
    if (!std::getline(in, line) || line != kSaveHeader) return false;
    Rect sector;
    GameSession session;
    unsigned int nextSquawk = 0;
    std::mt19937 rng;
    std::map<SquawkCode, Aircraft> aircraft;
    bool sawSession = false;
    Wind wind;  // games saved before there was wind had the westerly
    std::optional<Wind> nextWind;
    float windTimer = kFirstWindShiftSec;
    while (std::getline(in, line))
    {
        std::istringstream words(line);
        std::string key;
        words >> key;
        if (key == "sector")
        {
            words >> sector.minX >> sector.maxX >> sector.minY >> sector.maxY;
        }
        else if (key == "session")
        {
            int mode = 0;
            auto& st = session.stats;
            words >> mode >> session.score >> session.strikes >> session.spawnTimer >>
                session.simSeconds >> st.landed >> st.cleanExits >> st.offClearanceExits >>
                st.missedArrivals >> st.conflictStrikes >> st.goArounds;
            if (!words || (mode != 0 && mode != 1)) return false;
            if (!(words >> st.missedTransfers >> st.wakeIncidents >> st.secondsInSector))
                words.clear();  // older saves stop before them
            session.mode = static_cast<GameMode>(mode);
            sawSession = true;
        }
        else if (key == "next")
        {
            words >> nextSquawk;
        }
        else if (key == "rng")
        {
            words >> rng;
        }
        else if (key == "wind")
        {
            bool hasNext = false;
            Wind next;
            words >> wind.fromDeg >> wind.kt >> windTimer >> hasNext >> next.fromDeg >> next.kt;
            if (hasNext) nextWind = next;
        }
        else if (key == "aircraft")
        {
            SquawkCode squawk;
            words >> squawk;
            auto ac = Aircraft::Load(words);
            if (!words || !ac) return false;
            ac->SetSquawkCode(squawk.GetString());
            aircraft.emplace(squawk, std::move(*ac));
            continue;
        }
        if (!words) return false;  // a line cut short
    }
    // A game that was over isn't saved, but a file could say so
    if (!sawSession || session.strikes >= GameSession::MaxStrikes) return false;

    mSector = sector;
    mSession = session;
    mNextSquawk = nextSquawk;
    mRng = rng;
    SetWind(wind);  // before the aircraft: their routes are already for its runway
    mDelayed.clear();  // not saved: a few seconds of instructions
    mAircraft = std::move(aircraft);
    mNextWind = nextWind;
    mWindTimer = windTimer;
    mEvents.clear();
    UpdateSeparation();
    return true;
}
