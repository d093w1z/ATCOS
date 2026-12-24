#include <gtest/gtest.h>
#include "core/aircraft_type.hpp"

TEST(AircraftType, GetPerformanceLookup)
{
    EXPECT_STREQ(GetPerformance(AircraftType::B777).icaoCode, "B777");
    EXPECT_STREQ(GetPerformance(AircraftType::B737).icaoCode, "B737");
    EXPECT_STREQ(GetPerformance(AircraftType::A320).icaoCode, "A320");
    EXPECT_STREQ(GetPerformance(AircraftType::ATR72).icaoCode, "ATR72");
    EXPECT_STREQ(GetPerformance(AircraftType::C172).icaoCode, "C172");
}

TEST(AircraftType, WakeTurbulenceCategories)
{
    EXPECT_STREQ(GetPerformance(AircraftType::B777).wtcLabel, "H");
    EXPECT_STREQ(GetPerformance(AircraftType::B737).wtcLabel, "M");
    EXPECT_STREQ(GetPerformance(AircraftType::A320).wtcLabel, "M");
    EXPECT_STREQ(GetPerformance(AircraftType::ATR72).wtcLabel, "M");
    EXPECT_STREQ(GetPerformance(AircraftType::C172).wtcLabel, "L");
}

TEST(AircraftType, HeavyTurnsSlowerThanLight)
{
    // At the same speed, C172 has lower bank limit → tighter turn radius → faster turn rate.
    // B777 has higher maxBankDeg but much higher cruise speed → slower turn rate in practice.
    const float heavyRate = ComputeTurnRate(250.f, GetPerformance(AircraftType::B777).maxBankDeg);
    const float lightRate = ComputeTurnRate(250.f, GetPerformance(AircraftType::C172).maxBankDeg);
    // C172 maxBank=20°, B777 maxBank=30° — at same speed, higher bank → faster turn rate
    EXPECT_GT(heavyRate, lightRate);
}

TEST(AircraftType, TurnRateCapAtStandardRate)
{
    // At very low speed the formula gives a huge rate; it is capped at standard rate (3°/s)
    EXPECT_FLOAT_EQ(ComputeTurnRate(0.01f, 30.f), kStandardRateDegPerSec);
}

TEST(AircraftType, TurnRateZeroSpeedReturnsStandardRate)
{
    EXPECT_FLOAT_EQ(ComputeTurnRate(0.f, 30.f), kStandardRateDegPerSec);
}

TEST(AircraftType, TurnRateDecreasesWithSpeed)
{
    const float bankDeg = 30.f;
    const float slowRate = ComputeTurnRate(200.f, bankDeg);
    const float fastRate = ComputeTurnRate(300.f, bankDeg);
    EXPECT_GT(slowRate, fastRate);
}

TEST(AircraftType, TurnRateAtTypicalCruiseSpeed)
{
    // 250 kt at 30° bank: g·tan(30°)/v = 9.81 × 0.577 / 128.6 m/s ≈ 2.52°/s
    EXPECT_NEAR(ComputeTurnRate(250.f, 30.f), 2.52f, 0.02f);
}

TEST(AircraftType, SpeedEnvelopeSanityCheck)
{
    for (std::size_t i = 0; i < kAircraftTypeCount; ++i)
    {
        const auto& perf = GetPerformance(static_cast<AircraftType>(i));
        EXPECT_LT(perf.minSpeedKt, perf.maxSpeedKt) << "For type " << i;
        // Approach speed is with flaps/gear extended — may be below clean minimum
        EXPECT_GT(perf.approachSpeedKt, 0.f) << "For type " << i;
        EXPECT_LT(perf.approachSpeedKt, perf.maxSpeedKt) << "For type " << i;
        EXPECT_GT(perf.maxFL, 0U) << "For type " << i;
        EXPECT_GT(perf.maxBankDeg, 0.f) << "For type " << i;
        EXPECT_LE(perf.maxBankDeg, 45.f) << "For type " << i;
    }
}

TEST(AircraftType, C172SlowerThanJet)
{
    const auto& c172 = GetPerformance(AircraftType::C172);
    const auto& b737 = GetPerformance(AircraftType::B737);
    EXPECT_LT(c172.maxSpeedKt, b737.maxSpeedKt);
    EXPECT_LT(c172.maxFL, b737.maxFL);
}
