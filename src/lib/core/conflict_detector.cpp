#include "conflict_detector.hpp"

#include <cmath>

ConflictDetector::ConflictDetector(SeparationMinima minima) : mMinima(minima) {}

float ConflictDetector::HorizontalDistance(const Aircraft& a, const Aircraft& b)
{
    const auto& pa = a.GetPosition();
    const auto& pb = b.GetPosition();
    const float dx = pa.Lat - pb.Lat;
    const float dy = pa.Long - pb.Long;
    return std::sqrt(dx * dx + dy * dy);
}

std::vector<ConflictPair> ConflictDetector::Detect(
    const std::map<SquawkCode, std::shared_ptr<Aircraft>>& entities) const
{
    std::vector<ConflictPair> conflicts;

    for (auto it = entities.begin(); it != entities.end(); ++it)
    {
        for (auto jt = std::next(it); jt != entities.end(); ++jt)
        {
            const Aircraft& a = *it->second;
            const Aircraft& b = *jt->second;

            const float horiz = HorizontalDistance(a, b);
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
