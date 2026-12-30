#include "seed.hpp"

#include <algorithm>
#include <cmath>

AircraftType TypeFromIcao(const std::string& t)
{
    auto starts = [&t](const char* p) { return t.rfind(p, 0) == 0; };
    // Widebodies: Boeing 747/767/777/787, Airbus A330/A340/A350/A380
    if (starts("B74") || starts("B76") || starts("B77") || starts("B78") || starts("A33") ||
        starts("A34") || starts("A35") || starts("A38"))
        return AircraftType::B777;
    if (starts("B73") || starts("B38") || starts("B39") || starts("B3"))
        return AircraftType::B737;
    // Turboprops
    if (starts("AT") || starts("DH8") || starts("SF34") || starts("J41") || starts("E12"))
        return AircraftType::ATR72;
    // Light singles and twins: Cessna, Piper, Diamond, Cirrus, Beech
    if (starts("C1") || starts("C2") || starts("PA") || starts("P28") || starts("DA") ||
        starts("SR2") || starts("BE"))
        return AircraftType::C172;
    return AircraftType::A320;  // A32x/A22x/E-jets/CRJs and anything unknown
}

std::optional<Aircraft> AircraftFromTraffic(const TrafficTrack& track, const Airspace& airspace,
                                            const Rect& sector)
{
    static constexpr float kLookaheadSec = 120.f;
    static constexpr float kClimbDescentFpm = 300.f;
    static constexpr float kArrivalMaxOffCourseDeg = 90.f;
    static constexpr int kLevelChange = 50;  // FL, in the direction of the climb/descent
    static constexpr int kMinExitFL = 60, kMaxExitFL = 240;

    const TrafficReport& r = track.last;
    const float fl = track.altitudeFt / 100.f;
    if (fl < kSeedMinFL || fl > kSeedMaxFL) return std::nullopt;
    const Vec2 ahead =
        track.position + HeadingVector(r.trackDeg) * DistanceFlown(r.groundSpeedKt, kLookaheadSec);
    if (sector.EdgeDistance(track.position) < 0.f || sector.EdgeDistance(ahead) < 0.f)
        return std::nullopt;

    const AircraftType type = TypeFromIcao(r.type);
    const AircraftPerformance& perf = GetPerformance(type);
    // Reports give ground speed: roughly its indicated speed is that less the TAS gain
    const float speed =
        std::clamp(r.groundSpeedKt / TrueAirspeed(1.f, fl), perf.minSpeedKt, perf.maxSpeedKt);
    const auto level = static_cast<unsigned int>(std::lround(fl));

    Aircraft ac;
    ac.SetType(type);
    ac.SetCallsign(r.callsign);
    ac.SetPosition(track.position.x, track.position.y);
    ac.SetHeading(r.trackDeg);
    ac.SetTargetHeading(r.trackDeg);
    ac.SetSpeed(speed);
    ac.SetTargetSpeed(speed);
    ac.SetFlightLevel(level);
    ac.SetTargetFlightLevel(level);

    FlightPlan plan;
    const float toAirport = BearingDeg(track.position, {kAirportX, kAirportY});
    const bool descending = r.verticalRateFpm < -kClimbDescentFpm;
    if (airspace.fixes.empty() ||
        (descending && HeadingDiff(r.trackDeg, toAirport) < kArrivalMaxOffCourseDeg))
    {
        plan.kind = FlightPlan::Kind::Arrival;
    }
    else
    {
        // The gate most nearly straight ahead
        const Waypoint* gate = &airspace.fixes.front();
        auto offTrack = [&](const Waypoint& wp) {
            return HeadingDiff(r.trackDeg, BearingDeg(track.position, {wp.x, wp.y}));
        };
        for (const auto& wp : airspace.fixes)
            if (offTrack(wp) < offTrack(*gate)) gate = &wp;
        plan.exitFix = gate->name;
        plan.exitFixPos = {gate->x, gate->y};

        const int rounded = static_cast<int>(std::lround(fl / 10.f)) * 10;
        int change = kLevelChange;
        if (descending) change = -kLevelChange;
        int exitFL = std::clamp(rounded + change, kMinExitFL, kMaxExitFL);
        if (exitFL == static_cast<int>(level)) exitFL += 20;  // always some work to do
        plan.exitFL = static_cast<unsigned int>(exitFL);
    }
    ac.SetFlightPlan(plan);
    if (plan.IsArrival()) JoinApproach(ac, airspace, r.trackDeg);
    return ac;
}

void JoinApproach(Aircraft& ac, const Airspace& airspace, float trackDeg)
{
    // Already lined up on a runway in use (as a real arrival on final is): it carries on
    // down the ILS. Anywhere else it flies the approach route from where it is.
    static constexpr float kLinedUpDeg = 30.f;
    for (const Runway& rwy : airspace.runways)
    {
        if (!rwy.active || HeadingDiff(trackDeg, rwy.headingDeg) > kLinedUpDeg) continue;
        const Aircraft::ILSTarget ils{rwy.headingDeg, rwy.thresholdX, rwy.thresholdY,
                                      kGlideslopeFLPerNM};
        if (ac.CheckIls(ils).join == Aircraft::IlsJoin::Now && ac.ArmILS(ils)) return;
    }
    ac.SetRoute(airspace.ApproachRoute(ac.GetPosition()));
}
