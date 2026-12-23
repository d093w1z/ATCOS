#include "conflict_detector.hpp"

#include "geometry.hpp"

ConflictDetector::ConflictDetector(SeparationMinima minima) : mMinima(minima) {}

std::vector<ConflictPair> ConflictDetector::Detect(
    const std::map<SquawkCode, Aircraft>& entities) const
{
    std::vector<ConflictPair> conflicts;

    for (auto it = entities.begin(); it != entities.end(); ++it)
    {
        for (auto jt = std::next(it); jt != entities.end(); ++jt)
        {
            const Aircraft& a = it->second;
            const Aircraft& b = jt->second;

            const float horiz = Distance(a.GetPosition(), b.GetPosition());
            const unsigned int vert =
                a.GetFlightLevel() > b.GetFlightLevel()
                    ? a.GetFlightLevel() - b.GetFlightLevel()
                    : b.GetFlightLevel() - a.GetFlightLevel();

            if (horiz < mMinima.horizontal && vert < mMinima.vertical)
            {
                conflicts.push_back({it->first, jt->first, horiz, vert});
            }
        }
    }

    return conflicts;
}
