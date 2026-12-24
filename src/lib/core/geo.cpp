#include "geo.hpp"

#include <cmath>

namespace
{
constexpr double kNMPerDegLat = 60.0;  // 1 arc-minute of latitude = 1 NM
constexpr double kEarthRadiusNM = 3440.065;
constexpr double kDeg = 3.14159265358979323846 / 180.0;
}  // namespace

double GreatCircleNM(GeoPoint a, GeoPoint b)
{
    const double dLat = (b.lat - a.lat) * kDeg;
    const double dLon = (b.lon - a.lon) * kDeg;
    const double h = std::sin(dLat / 2) * std::sin(dLat / 2) +
                     std::cos(a.lat * kDeg) * std::cos(b.lat * kDeg) * std::sin(dLon / 2) *
                         std::sin(dLon / 2);
    return 2.0 * kEarthRadiusNM * std::asin(std::sqrt(h));
}

LocalProjection::LocalProjection(GeoPoint reference)
    : mRef(reference), mNMPerDegLon(kNMPerDegLat * std::cos(reference.lat * kDeg))
{
}

Vec2 LocalProjection::ToLocal(GeoPoint p) const
{
    return {static_cast<float>((p.lon - mRef.lon) * mNMPerDegLon),
            static_cast<float>((p.lat - mRef.lat) * kNMPerDegLat)};
}

GeoPoint LocalProjection::ToGeo(Vec2 p) const
{
    return {mRef.lat + p.y / kNMPerDegLat, mRef.lon + p.x / mNMPerDegLon};
}
