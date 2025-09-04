#include "aircraft_type.hpp"

#include <algorithm>
#include <cmath>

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

float ComputeTurnRate(float speedInternalPxs, float maxBankDeg)
{
    static constexpr float kStandardRate = 45.f;  // °/sec visual (3°/sec × 15×)
    if (speedInternalPxs <= 0.f) return kStandardRate;

    // Convert internal px/s to real-world m/s:
    //   1 px/s visual = 1852 m/nm / 15 px/nm / 15 compression = 8.23 m/s
    static constexpr float kPxToMs = 8.23f;
    static constexpr float kG = 9.81f;
    static constexpr float kPi = 3.14159265f;
    static constexpr float kTimeCompression = 15.f;

    const float tasMs = speedInternalPxs * kPxToMs;
    const float bankRad = maxBankDeg * kPi / 180.f;
    const float trReal = kG * std::tan(bankRad) / tasMs;        // rad/s real
    const float trVisual = trReal * (180.f / kPi) * kTimeCompression; // °/s visual
    return std::min(kStandardRate, trVisual);
}
