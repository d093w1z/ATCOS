#include "airspace.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

const Waypoint* Airspace::FindFix(std::string_view name) const
{
    for (const auto* list : {&fixes, &points})
        for (const auto& wp : *list)
            if (wp.name == name) return &wp;
    return nullptr;
}

namespace
{
float RunwayLength(const Runway& r)
{
    return Distance({r.thresholdX, r.thresholdY}, {r.endX, r.endY});
}

// The IAF for a gate: its first three letters + "AR"
std::string IafName(const std::string& gate)
{
    return gate.substr(0, 3) + "AR";
}

// N/E/S/W for the side a vector points to
char Compass(Vec2 v)
{
    if (std::fabs(v.x) > std::fabs(v.y)) return v.x > 0.f ? 'E' : 'W';
    return v.y > 0.f ? 'N' : 'S';
}

// The landing runway's frame: the threshold, the landing direction, its right-hand side
struct RunwayFrame
{
    Vec2 threshold;
    Vec2 ahead;
    Vec2 right;

    explicit RunwayFrame(const Runway& r)
        : threshold{r.thresholdX, r.thresholdY},
          ahead(HeadingVector(r.headingDeg)),
          right(HeadingVector(r.headingDeg + 90.f))
    {
    }
    [[nodiscard]] float Out(Vec2 p) const  // distance out on the approach side
    {
        const Vec2 d = p - threshold;
        return -(d.x * ahead.x + d.y * ahead.y);
    }
    [[nodiscard]] float Side(Vec2 p) const  // > 0: right of the landing direction
    {
        const Vec2 d = p - threshold;
        return d.x * right.x + d.y * right.y;
    }
};
}  // namespace

const Runway* Airspace::LandingRunway() const
{
    const Runway* best = nullptr;
    for (const Runway& r : runways)
        if (r.active && (!best || RunwayLength(r) > RunwayLength(*best) + 0.01f)) best = &r;
    return best;
}

std::vector<RouteLeg> Airspace::ApproachRoute(Vec2 from) const
{
    const Runway* rwy = LandingRunway();
    if (!rwy) return {};
    const RunwayFrame f(*rwy);
    const char side = Compass(f.right * (f.Side(from) >= 0.f ? 1.f : -1.f));
    const auto leg = [&](const std::string& name, float fl, float kt) -> std::optional<RouteLeg>
    {
        const Waypoint* wp = FindFix(name);
        if (!wp) return std::nullopt;
        return RouteLeg{wp->name, {wp->x, wp->y}, fl, kt};
    };
    // Beside or beyond the runway: downwind first. Lined up far out: straight to the IF.
    static constexpr float kDownwindBeforeNM = 8.f;
    static constexpr float kStraightInNM = 12.f;
    static constexpr float kStraightInSideNM = 3.f;
    std::vector<std::optional<RouteLeg>> legs;
    if (f.Out(from) < kDownwindBeforeNM)
        legs.push_back(leg(std::string("D") + side + rwy->id, kDownwindMaxFL, kDownwindMaxKt));
    if (!(f.Out(from) >= kStraightInNM && std::fabs(f.Side(from)) < kStraightInSideNM))
        legs.push_back(leg(std::string("B") + side + rwy->id, kBaseMaxFL, kBaseMaxKt));
    legs.push_back(leg("IF" + rwy->id, kIfMaxFL, kIfMaxKt));
    // Leave out a fix on top of the point before it (a gate right by the runway)
    static constexpr float kMinLegNM = 1.f;
    std::vector<RouteLeg> route;
    Vec2 last = from;
    for (const auto& l : legs)
        if (l && (Distance(last, l->pos) >= kMinLegNM || &l == &legs.back()))
        {
            route.push_back(*l);
            last = l->pos;
        }
    return route;
}

std::vector<RouteLeg> Airspace::ArrivalRoute(std::string_view gate) const
{
    const Waypoint* g = nullptr;
    for (const auto& wp : fixes)
        if (wp.name == gate) g = &wp;
    const Waypoint* iaf = g ? FindFix(IafName(g->name)) : nullptr;
    if (!iaf || !LandingRunway()) return {};
    std::vector<RouteLeg> route{{g->name, {g->x, g->y}},
                                {iaf->name, {iaf->x, iaf->y}, kIafMaxFL, kIafMaxKt}};
    for (RouteLeg& leg : ApproachRoute({iaf->x, iaf->y})) route.push_back(std::move(leg));
    return route;
}

float Airspace::HoldInboundDeg(const Waypoint& fix, Vec2 from) const
{
    const Vec2 pos{fix.x, fix.y};
    for (const auto& gate : fixes)
        if (fix.name == IafName(gate.name)) return BearingDeg(pos, {kAirportX, kAirportY});
    if (const Runway* rwy = LandingRunway(); rwy && fix.name == "IF" + rwy->id)
        return rwy->headingDeg;
    return BearingDeg(from, pos);
}

void BuildProcedures(Airspace& airspace)
{
    airspace.points.clear();
    const auto add = [&](const std::string& name, Vec2 p)
    {
        if (!airspace.FindFix(name)) airspace.points.push_back({name, p.x, p.y});
    };
    // An IAF inside each gate, on the way in to the airport
    static constexpr float kIafShare = 0.6f;
    static constexpr float kIafMinNM = 8.f, kIafMaxNM = 14.f;
    for (const auto& g : airspace.fixes)
    {
        const Vec2 pos{g.x, g.y};
        const float out = Distance(pos, {kAirportX, kAirportY});
        if (out < 1.f) continue;
        const float at =
            std::min(out * kIafShare < kIafMinNM ? out * 0.7f : out * kIafShare, kIafMaxNM);
        add(IafName(g.name), pos * (at / out));
    }
    const Runway* rwy = airspace.LandingRunway();
    if (!rwy) return;
    const RunwayFrame f(*rwy);
    const Vec2 ifPos = f.threshold - f.ahead * kIfDistanceNM;
    add("IF" + rwy->id, ifPos);
    for (const float s : {1.f, -1.f})
    {
        const Vec2 side = f.right * (s * kPatternOffsetNM);
        const std::string c(1, Compass(side));
        add("B" + c + rwy->id, ifPos + side);
        add("D" + c + rwy->id, f.threshold + side);
    }
}

const Runway* Airspace::FindRunway(std::string_view id) const
{
    for (const auto& rwy : runways)
        if (rwy.id == id) return &rwy;
    return nullptr;
}

std::string Airspace::ActiveRunways() const
{
    std::string ids;
    for (const auto& rwy : runways)
        if (rwy.active) ids += (ids.empty() ? "" : " ") + rwy.id;
    return ids;
}

const Airspace& Airspace::Builtin()
{
    // RWY 09/27: 1.6 NM (~3 km) east-west through the aerodrome. Landing on 27 means
    // flying west, so its threshold is the EAST end and the 27 approach comes in from
    // the east.
    static const Airspace kBuiltin{
        "ATCOS",
        {
            {"ALPHA", -12.f, 14.f},
            {"BRAVO", 12.7f, 13.3f},
            {"CHARLIE", 16.f, -6.7f},
            {"DELTA", 5.3f, -10.7f},
            {"ECHO", -16.f, -7.3f},
        },
        {
            {"27", 0.8f, 0.f, 270.f, -0.8f, 0.f},
            {"09", -0.8f, 0.f, 90.f, 0.8f, 0.f},
        },
        {},
        {{"EHAM", 340.f},
         {"EDDF", 60.f},
         {"LOWW", 100.f},
         {"LIRF", 150.f},
         {"LEMD", 220.f},
         {"LFPG", 265.f},
         {"EGLL", 300.f}},
    };
    return kBuiltin;
}

Vec2 WindAt(const Wind& surface, float fl)
{
    static constexpr float kGradientFL = 30.f;
    static constexpr float kVeerDeg = 30.f;
    const float aloft = std::clamp(fl / kGradientFL, 0.f, 1.f);
    const float from = surface.fromDeg + kVeerDeg * aloft;
    return HeadingVector(from + 180.f) * (surface.kt * (1.f + aloft));
}

std::string Airspace::NeighbourToward(float bearingDeg) const
{
    const auto best = std::min_element(
        neighbours.begin(), neighbours.end(), [&](const Neighbour& a, const Neighbour& b)
        { return HeadingDiff(a.bearingDeg, bearingDeg) < HeadingDiff(b.bearingDeg, bearingDeg); });
    return best == neighbours.end() ? "" : best->icao;
}

std::vector<Airspace::Neighbour> NearbyAirports(std::istream& db, GeoPoint from, std::size_t count)
{
    static constexpr double kMinNM = 80.0, kMaxNM = 500.0;
    const LocalProjection projection(from);
    std::vector<std::pair<double, Airspace::Neighbour>> found;
    std::string line;
    while (std::getline(db, line))
    {
        if (line.rfind("A ", 0) != 0) continue;
        std::istringstream ss(line.substr(2));
        std::string icao;
        GeoPoint p;
        if (!(ss >> icao >> p.lat >> p.lon)) continue;
        const double nm = GreatCircleNM(from, p);
        if (nm >= kMinNM && nm <= kMaxNM)
            found.push_back({nm, {icao, BearingDeg({0.f, 0.f}, projection.ToLocal(p))}});
    }
    std::sort(found.begin(), found.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Airspace::Neighbour> nearest;
    for (std::size_t i = 0; i < found.size() && i < count; ++i) nearest.push_back(found[i].second);
    return nearest;
}

std::optional<AirportRecord> FindAirport(std::istream& db, std::string icao)
{
    std::transform(icao.begin(), icao.end(), icao.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    std::optional<AirportRecord> found;
    std::string line;
    while (std::getline(db, line))
    {
        std::istringstream ss(line);
        std::string kind;
        ss >> kind;
        if (kind == "A")
        {
            if (found) break;  // the next airport: done
            AirportRecord a;
            if (ss >> a.icao >> a.reference.lat >> a.reference.lon && a.icao == icao)
            {
                std::getline(ss >> std::ws, a.name);
                found = std::move(a);
            }
        }
        else if (found && kind == "R")
        {
            AirportRecord::RunwayEnds r;
            if (ss >> r.id1 >> r.threshold1.lat >> r.threshold1.lon >> r.id2 >> r.threshold2.lat >>
                r.threshold2.lon)
                found->runways.push_back(std::move(r));
        }
        else if (found && kind == "N")
        {
            AirportRecord::Navaid n;
            std::string type;
            if (ss >> n.ident >> n.position.lat >> n.position.lon >> type)
            {
                n.isVor = type.rfind("VOR", 0) == 0;
                found->navaids.push_back(std::move(n));
            }
        }
    }
    return found;
}

Airspace AirportAirspace(const AirportRecord& airport, const LocalProjection& projection)
{
    Airspace airspace{airport.icao, {}, {}};
    airspace.neighbours = airport.nearby;
    for (const auto& r : airport.runways)
    {
        const Vec2 a = projection.ToLocal(r.threshold1);
        const Vec2 b = projection.ToLocal(r.threshold2);
        // Landing on end 1 means flying from end 1 toward end 2
        airspace.runways.push_back({r.id1, a.x, a.y, BearingDeg(a, b), b.x, b.y});
        airspace.runways.push_back({r.id2, b.x, b.y, BearingDeg(b, a), a.x, a.y});
    }
    UseRunwaysForWind(airspace, Wind{}.fromDeg);
    return airspace;
}

void UseRunwaysForWind(Airspace& airspace, float windFromDeg)
{
    if (airspace.runways.empty()) return;
    static constexpr float kSameFlowDeg = 30.f;
    const auto& runways = airspace.runways;
    const Runway* main = &runways.front();
    for (const Runway& r : runways)
    {
        // Strips come in pairs of equal length: of the longest, the end into the wind
        const float dl = RunwayLength(r) - RunwayLength(*main);
        if (dl > 0.01f || (dl > -0.01f && HeadingDiff(r.headingDeg, windFromDeg) <
                                              HeadingDiff(main->headingDeg, windFromDeg)))
            main = &r;
    }
    const float flow = main->headingDeg;
    for (Runway& r : airspace.runways) r.active = HeadingDiff(r.headingDeg, flow) <= kSameFlowDeg;
    BuildProcedures(airspace);
}

namespace
{
constexpr float kMinEdgeNM = 1.f;  // a gate must be this far inside the sector
}

void KeepGatesInside(Airspace& airspace, const Rect& sector)
{
    for (Waypoint& gate : airspace.fixes)
    {
        const Vec2 p{gate.x - kAirportX, gate.y - kAirportY};
        if (sector.EdgeDistance({gate.x, gate.y}) >= kMinEdgeNM) continue;
        // Along the line from the airport, so it still lies the same way
        float scale = 1.f;
        if (p.x > 0.f) scale = std::min(scale, (sector.maxX - kMinEdgeNM - kAirportX) / p.x);
        if (p.x < 0.f) scale = std::min(scale, (sector.minX + kMinEdgeNM - kAirportX) / p.x);
        if (p.y > 0.f) scale = std::min(scale, (sector.maxY - kMinEdgeNM - kAirportY) / p.y);
        if (p.y < 0.f) scale = std::min(scale, (sector.minY + kMinEdgeNM - kAirportY) / p.y);
        gate.x = kAirportX + p.x * scale;
        gate.y = kAirportY + p.y * scale;
    }
    BuildProcedures(airspace);
}

void AddGates(Airspace& airspace, const AirportRecord& airport, const LocalProjection& projection,
              const Rect& sector)
{
    static constexpr std::size_t kMaxGates = 5;
    static constexpr float kMinSpreadDeg = 50.f;   // between any two gates, seen from the ARP
    static constexpr float kMinFromAirportNM = 6.f;
    static constexpr float kCompassInsetNM = 3.f;  // where compass-point gates are put

    const Vec2 arp{kAirportX, kAirportY};
    auto tryAdd = [&](const std::string& name, Vec2 pos) {
        if (airspace.fixes.size() >= kMaxGates || airspace.FindFix(name)) return;
        if (sector.EdgeDistance(pos) < kMinEdgeNM || Distance(arp, pos) < kMinFromAirportNM)
            return;
        const float bearing = BearingDeg(arp, pos);
        for (const auto& wp : airspace.fixes)
            if (HeadingDiff(bearing, BearingDeg(arp, {wp.x, wp.y})) < kMinSpreadDeg)
                return;
        airspace.fixes.push_back({name, pos.x, pos.y});
    };

    // VORs first, then the farthest out: gates belong near the sector edge
    std::vector<AirportRecord::Navaid> navaids = airport.navaids;
    std::stable_sort(navaids.begin(), navaids.end(), [&](const auto& a, const auto& b) {
        if (a.isVor != b.isVor) return a.isVor;
        return Distance(arp, projection.ToLocal(a.position)) >
               Distance(arp, projection.ToLocal(b.position));
    });
    for (const auto& n : navaids) tryAdd(n.ident, projection.ToLocal(n.position));

    // Fill empty directions with gates on the compass points
    tryAdd("NORTH", {0.f, sector.maxY - kCompassInsetNM});
    tryAdd("EAST", {sector.maxX - kCompassInsetNM, 0.f});
    tryAdd("SOUTH", {0.f, sector.minY + kCompassInsetNM});
    tryAdd("WEST", {sector.minX + kCompassInsetNM, 0.f});
    BuildProcedures(airspace);
}
