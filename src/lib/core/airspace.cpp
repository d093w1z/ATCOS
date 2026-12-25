#include "airspace.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

const Waypoint* Airspace::FindFix(std::string_view name) const
{
    for (const auto& wp : fixes)
        if (wp.name == name) return &wp;
    return nullptr;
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
    };
    return kBuiltin;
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
    for (const auto& r : airport.runways)
    {
        const Vec2 a = projection.ToLocal(r.threshold1);
        const Vec2 b = projection.ToLocal(r.threshold2);
        // Landing on end 1 means flying from end 1 toward end 2
        airspace.runways.push_back({r.id1, a.x, a.y, BearingDeg(a, b), b.x, b.y});
        airspace.runways.push_back({r.id2, b.x, b.y, BearingDeg(b, a), a.x, a.y});
    }
    if (airspace.runways.empty()) return airspace;

    // ponytail: fixed westerly flow; real wind (METAR) would pick the direction if wanted
    static constexpr float kWindFromDeg = 270.f;
    static constexpr float kSameFlowDeg = 30.f;
    const auto length = [](const Runway& r)
    { return Distance({r.thresholdX, r.thresholdY}, {r.endX, r.endY}); };
    const auto& runways = airspace.runways;
    const Runway* main = &runways.front();
    for (const Runway& r : runways)
    {
        // Strips come in pairs of equal length: of the longest, the end into the wind
        const float dl = length(r) - length(*main);
        if (dl > 0.01f || (dl > -0.01f && HeadingDiff(r.headingDeg, kWindFromDeg) <
                                              HeadingDiff(main->headingDeg, kWindFromDeg)))
            main = &r;
    }
    const float flow = main->headingDeg;
    for (Runway& r : airspace.runways) r.active = HeadingDiff(r.headingDeg, flow) <= kSameFlowDeg;
    return airspace;
}

void AddGates(Airspace& airspace, const AirportRecord& airport, const LocalProjection& projection,
              const Rect& sector)
{
    static constexpr std::size_t kMaxGates = 5;
    static constexpr float kMinSpreadDeg = 50.f;   // between any two gates, seen from the ARP
    static constexpr float kMinFromAirportNM = 6.f;
    static constexpr float kMinEdgeNM = 1.f;       // a gate must be inside the sector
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
}
