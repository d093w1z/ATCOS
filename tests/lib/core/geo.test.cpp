#include <gtest/gtest.h>

#include "core/geo.hpp"

// Reference points are arbitrary coordinates, not tied to any real airport
namespace
{
constexpr GeoPoint kMidLatitude{48.0, 11.0};
}

TEST(Geo, OneDegreeOfLatitudeIsSixtyNM)
{
    EXPECT_NEAR(GreatCircleNM({0.0, 0.0}, {1.0, 0.0}), 60.0, 0.05);
}

TEST(Geo, LongitudeShrinksWithLatitude)
{
    // At 60° latitude a degree of longitude is half as long as at the equator
    EXPECT_NEAR(GreatCircleNM({60.0, 0.0}, {60.0, 1.0}), 30.0, 0.05);
}

TEST(Geo, ReferenceProjectsToOrigin)
{
    const LocalProjection proj(kMidLatitude);
    const Vec2 p = proj.ToLocal(kMidLatitude);
    EXPECT_FLOAT_EQ(p.x, 0.f);
    EXPECT_FLOAT_EQ(p.y, 0.f);
}

TEST(Geo, AxesPointEastAndNorth)
{
    const LocalProjection proj(kMidLatitude);
    const Vec2 north = proj.ToLocal({kMidLatitude.lat + 0.1, kMidLatitude.lon});
    const Vec2 east = proj.ToLocal({kMidLatitude.lat, kMidLatitude.lon + 0.1});
    EXPECT_NEAR(north.y, 6.f, 1e-3f);
    EXPECT_NEAR(north.x, 0.f, 1e-4f);
    EXPECT_GT(east.x, 0.f);
    EXPECT_NEAR(east.y, 0.f, 1e-4f);
}

TEST(Geo, RoundTrip)
{
    const LocalProjection proj(kMidLatitude);
    const GeoPoint p{48.37, 11.62};
    const GeoPoint back = proj.ToGeo(proj.ToLocal(p));
    EXPECT_NEAR(back.lat, p.lat, 1e-5);
    EXPECT_NEAR(back.lon, p.lon, 1e-5);
}

TEST(Geo, ProjectionMatchesGreatCircleWithinRadarRange)
{
    // Every direction at 50 NM: flat distance within 0.5% of the true great-circle one
    const LocalProjection proj(kMidLatitude);
    for (int bearing = 0; bearing < 360; bearing += 15)
    {
        const GeoPoint p = proj.ToGeo(HeadingVector(static_cast<float>(bearing)) * 50.f);
        const double flat = Distance(proj.ToLocal(p), {0.f, 0.f});
        const double sphere = GreatCircleNM(kMidLatitude, p);
        EXPECT_NEAR(flat, sphere, sphere * 0.005) << "bearing " << bearing;
    }
}
