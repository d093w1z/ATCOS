#include "waypoint.hpp"

#include <algorithm>
#include <cctype>

const Waypoint* FindWaypoint(std::string_view name)
{
    for (const auto& wp : kWaypoints)
        if (wp.name == name) return &wp;
    return nullptr;
}

const Runway* FindRunway(std::string_view id)
{
    for (const auto& rwy : kRunways)
        if (rwy.id == id) return &rwy;
    return nullptr;
}
