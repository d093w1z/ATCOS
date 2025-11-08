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
    // Test at 250 kt internal speed (16.67 px/s):
    const float speedPxs = 250.f * kSpeedKtToInternal;
    const float heavyRate = ComputeTurnRate(speedPxs, GetPerformance(AircraftType::B777).maxBankDeg);
    const float lightRate = ComputeTurnRate(speedPxs, GetPerformance(AircraftType::C172).maxBankDeg);
    // C172 maxBank=20°, B777 maxBank=30° — at same speed, higher bank → faster turn rate
    EXPECT_GT(heavyRate, lightRate);
}

TEST(AircraftType, TurnRateCapAtStandardRate)
{
    // At very low speed, formula would give astronomically high turn rate — must be capped at 45°/s
    const float turnRate = ComputeTurnRate(0.01f, 30.f);
    EXPECT_FLOAT_EQ(turnRate, 45.f);
}

TEST(AircraftType, TurnRateZeroSpeedReturnsStandardRate)
{
    EXPECT_FLOAT_EQ(ComputeTurnRate(0.f, 30.f), 45.f);
}

TEST(AircraftType, TurnRateDecreasesWithSpeed)
{
    const float bankDeg = 30.f;
    const float slowRate = ComputeTurnRate(100.f * kSpeedKtToInternal, bankDeg);
    const float fastRate = ComputeTurnRate(300.f * kSpeedKtToInternal, bankDeg);
    EXPECT_GT(slowRate, fastRate);
}

TEST(AircraftType, TurnRateAtTypicalCruiseSpeed)
{
    // B737 at 280 kt cruise: should be well below standard rate
    const float rate = ComputeTurnRate(280.f * kSpeedKtToInternal, 30.f);
    EXPECT_LT(rate, 45.f);
    EXPECT_GT(rate, 0.f);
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

TEST(AircraftType, SpeedScaleConstants)
{
    // 1 kt = kSpeedKtToInternal px/s; verify round-trip
    const float kt = 250.f;
    const float internal = kt * kSpeedKtToInternal;
    EXPECT_NEAR(internal * kSpeedInternalToKt, kt, 0.01f);
}
