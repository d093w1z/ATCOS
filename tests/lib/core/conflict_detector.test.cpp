#include <gtest/gtest.h>
#include "core/conflict_detector.hpp"

// Minimal concrete Aircraft for testing (no SFML dependency)
struct TestAircraft : Aircraft
{
    void update() override {}
};

static std::shared_ptr<TestAircraft> MakeAircraft(float x, float y, unsigned int fl)
{
    auto a = std::make_shared<TestAircraft>();
    a->SetPosition(x, y);
    a->SetFlightLevel(fl);
    return a;
}

TEST(ConflictDetector, EmptyMapReturnsNoConflicts)
{
    ConflictDetector cd;
    std::map<SquawkCode, std::shared_ptr<Aircraft>> entities;
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, SingleAircraftReturnsNoConflicts)
{
    ConflictDetector cd;
    std::map<SquawkCode, std::shared_ptr<Aircraft>> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, BothSeparationsViolated)
{
    ConflictDetector cd;  // horizontal=40, vertical=10
    std::map<SquawkCode, std::shared_ptr<Aircraft>> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(30.f, 0.f, 10);  // horiz=30 < 40, vert=0 < 10
    auto result = cd.Detect(entities);
    ASSERT_EQ(result.size(), 1U);
    EXPECT_LT(result[0].horizSep, 40.f);
    EXPECT_LT(result[0].vertSep, 10U);
}

TEST(ConflictDetector, HorizontalOkNoConflict)
{
    ConflictDetector cd;
    std::map<SquawkCode, std::shared_ptr<Aircraft>> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(50.f, 0.f, 10);  // horiz=50 > 40, vert=0 < 10
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, VerticalOkNoConflict)
{
    ConflictDetector cd;
    std::map<SquawkCode, std::shared_ptr<Aircraft>> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(30.f, 0.f, 25);  // horiz=30 < 40, vert=15 > 10
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, BothOkNoConflict)
{
    ConflictDetector cd;
    std::map<SquawkCode, std::shared_ptr<Aircraft>> entities;
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(60.f, 0.f, 30);  // both OK
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, ThreeAircraftTwoPairs)
{
    ConflictDetector cd;
    std::map<SquawkCode, std::shared_ptr<Aircraft>> entities;
    // A and B conflict, B and C conflict, A and C do not
    // A-B: dist=20 < 45 (conflict), B-C: dist=44 < 45 (conflict), A-C: dist=64 > 45 (safe)
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(20.f, 0.f, 10);
    entities[SquawkCode("3000")] = MakeAircraft(64.f, 0.f, 10);
    auto result = cd.Detect(entities);
    EXPECT_EQ(result.size(), 2U);
}

TEST(ConflictDetector, CustomMinimaRespected)
{
    SeparationMinima tight{20.f, 5U};
    ConflictDetector cd(tight);
    std::map<SquawkCode, std::shared_ptr<Aircraft>> entities;
    // Would conflict with default minima but not with tight ones
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(30.f, 0.f, 10);  // horiz=30 > 20
    EXPECT_TRUE(cd.Detect(entities).empty());
}

TEST(ConflictDetector, DiagonalDistanceCorrect)
{
    ConflictDetector cd;  // horizontal=40
    std::map<SquawkCode, std::shared_ptr<Aircraft>> entities;
    // 3-4-5 triangle: distance = 25 < 40, conflict expected
    entities[SquawkCode("1000")] = MakeAircraft(0.f, 0.f, 10);
    entities[SquawkCode("2000")] = MakeAircraft(15.f, 20.f, 10);  // dist = sqrt(225+400)=25
    auto result = cd.Detect(entities);
    ASSERT_EQ(result.size(), 1U);
    EXPECT_NEAR(result[0].horizSep, 25.f, 0.01f);
}
