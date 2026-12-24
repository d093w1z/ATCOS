#include "aircraft_type.hpp"

#include <algorithm>
#include <cmath>

#include "geometry.hpp"

static const AircraftPerformance kTable[kAircraftTypeCount] = {
    // icaoCode  wtc  minKt  maxKt  appKt  maxFL  bankDeg
    {"B777", "H", 160.f, 320.f, 145.f, 430U, 30.f},
    {"B737", "M", 130.f, 280.f, 140.f, 410U, 30.f},
    {"A320", "M", 130.f, 270.f, 138.f, 390U, 30.f},
    {"ATR72", "M", 100.f, 250.f, 110.f, 250U, 25.f},
    {"C172", "L", 55.f, 120.f, 65.f, 140U, 20.f},
};

const AircraftPerformance& GetPerformance(AircraftType t)
{
    return kTable[static_cast<std::size_t>(t)];
}

float ComputeTurnRate(float speedKt, float maxBankDeg)
{
    if (speedKt <= 0.f) return kStandardRateDegPerSec;

    static constexpr float kMsPerKt = 0.514444f;
    static constexpr float kG = 9.81f;
    const float tasMs = speedKt * kMsPerKt;
    const float rateDeg = kG * std::tan(maxBankDeg * kDegToRad) / tasMs * kRadToDeg;
    return std::min(kStandardRateDegPerSec, rateDeg);
}
