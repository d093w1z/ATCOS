#include <gtest/gtest.h>
#include "core/conflict_detector.hpp"

static Aircraft MakeAircraft(float x, float y, unsigned int fl)
{
    Aircraft a;
    a.SetPosition(x, y);
    a.SetFlightLevel(fl);
    return a;
}

TEST(ConflictDetector, EmptyMapReturnsNoConflicts)
{
    ConflictDetector cd;
    std::map<SquawkCode, Aircraft> entities;
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, SingleAircraftReturnsNoConflicts)
{
    ConflictDetector cd;
    std::map<SquawkCode, Aircraft> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, BothSeparationsViolated)
{
    ConflictDetector cd;  // 3 NM, 10 FL
    std::map<SquawkCode, Aircraft> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(2.f, 0.f, 10);  // horiz=2 < 3, vert=0 < 10
    auto result = cd.Detect(entities);
    ASSERT_EQ(result.size(), 1U);
    EXPECT_LT(result[0].horizSep, 3.f);
    EXPECT_LT(result[0].vertSep, 10U);
}

TEST(ConflictDetector, HorizontalOkNoConflict)
{
    ConflictDetector cd;
    std::map<SquawkCode, Aircraft> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(3.3333f, 0.f, 10);  // horiz=3.33 > 3, vert=0 < 10
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, VerticalOkNoConflict)
{
    ConflictDetector cd;
    std::map<SquawkCode, Aircraft> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(2.f, 0.f, 25);  // horiz=2 < 3, vert=15 > 10
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, BothOkNoConflict)
{
    ConflictDetector cd;
    std::map<SquawkCode, Aircraft> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(4.f, 0.f, 30);  // both OK
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, ThreeAircraftTwoPairs)
{
    ConflictDetector cd;
    std::map<SquawkCode, Aircraft> entities;
    // A and B conflict, B and C conflict, A and C do not
    // A-B: 1.33 NM (conflict), B-C: 2.93 NM (conflict), A-C: 4.27 NM (safe)
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(1.3333f, 0.f, 10);
    entities[SquawkCode("3000")] = MakeAircraft(4.2667f, 0.f, 10);
    auto result = cd.Detect(entities);
    EXPECT_EQ(result.size(), 2U);
}

TEST(ConflictDetector, CustomMinimaRespected)
{
    SeparationMinima tight{1.3333f, 5U};
    ConflictDetector cd(tight);
    std::map<SquawkCode, Aircraft> entities;
    // Would conflict with default minima but not with tight ones
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(2.f, 0.f, 10);  // horiz=2 > 1.33
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, DiagonalDistanceCorrect)
{
    ConflictDetector cd;  // 3 NM
    std::map<SquawkCode, Aircraft> entities;
    // 3-4-5 triangle: distance = 1.667 NM < 3, conflict expected
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(1.f, 1.3333f, 10);  // (1, 1.333): dist = 1.667
    auto result = cd.Detect(entities);
    ASSERT_EQ(result.size(), 1U);
    EXPECT_NEAR(result[0].horizSep, 1.6667f, 0.001f);
}
