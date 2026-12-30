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
    float climbFpm;              // at low level, as in approach control
    float descentFpm;
    float accelKtPerSec;  // speeding up or slowing down
};

constexpr std::size_t kAircraftTypeCount = 5;

// Rate-one (standard rate) turn: 360° in two minutes
inline constexpr float kStandardRateDegPerSec = 3.f;

const AircraftPerformance& GetPerformance(AircraftType t);

// Bank-angle-limited turn rate in °/s at a true airspeed in knots, capped at standard
// rate (so slow aircraft fly rate-one turns and fast ones turn wider).
float ComputeTurnRate(float speedKt, float maxBankDeg);

// ICAO wake turbulence separation on final, NM, for a follower behind a leader of these
// categories ("H", "M", "L"); 3 NM (the radar minimum) where wake needs no more
[[nodiscard]] float WakeSpacingNM(const char* leaderWtc, const char* followerWtc);

// True airspeed for an indicated one at a flight level: about 2% more per 1000 ft
inline float TrueAirspeed(float iasKt, float fl)
{
    return iasKt * (1.f + 0.02f * fl / 10.f);
}
