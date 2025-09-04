#include "waypoint.hpp"

#include <algorithm>
#include <cctype>

const Waypoint* FindWaypoint(std::string_view name)
{
    for (const auto& wp : kWaypoints)
        if (wp.name == name) return &wp;
    return nullptr;
}
