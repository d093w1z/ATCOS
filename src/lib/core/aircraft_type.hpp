#pragma once
#include <cstddef>

enum class AircraftType { B777, B737, A320, ATR72, C172 };

struct AircraftPerformance {
    const char*  icaoCode;
    const char*  wtcLabel;       // "H", "M", "L"
    float        minSpeedKt;
    float        maxSpeedKt;
    float        approachSpeedKt;
    unsigned int maxFL;
    float        maxBankDeg;     // limits speed-dependent turn rate
};

constexpr std::size_t kAircraftTypeCount = 5;

// Scale between internal px/s and displayed knots (15px/nm, 15× compression)
static constexpr float kSpeedKtToInternal = 1.f / 15.f;
static constexpr float kSpeedInternalToKt = 15.f;

const AircraftPerformance& GetPerformance(AircraftType t);

// Turn-rate formula exposed so it can be unit-tested and used by path preview.
// Returns °/sec visual, capped at the standard-rate limit (45°/sec visual).
float ComputeTurnRate(float speedInternalPxs, float maxBankDeg);
