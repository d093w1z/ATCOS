#pragma once
#include "geometry.hpp"

// Geographic position in decimal degrees (WGS-84 as reported by ADS-B)
struct GeoPoint
{
    double lat = 0.0;
    double lon = 0.0;
};

// Great-circle distance in nautical miles (haversine on a spherical earth)
double GreatCircleNM(GeoPoint a, GeoPoint b);

// Flat local plane around a reference point (the airport): equirectangular projection,
// x east / y north in NM. Error stays well under 1% within ~100 NM of the reference,
// far below radar display resolution, and it is trivially invertible.
class LocalProjection
{
   public:
    explicit LocalProjection(GeoPoint reference);

    [[nodiscard]] Vec2 ToLocal(GeoPoint p) const;
    [[nodiscard]] GeoPoint ToGeo(Vec2 p) const;
    [[nodiscard]] GeoPoint Reference() const { return mRef; }

   private:
    GeoPoint mRef;
    double mNMPerDegLon;  // shrinks with latitude
};
