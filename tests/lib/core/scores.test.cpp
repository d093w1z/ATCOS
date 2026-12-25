#include <gtest/gtest.h>

#include <sstream>

#include "core/scores.hpp"

TEST(BestScores, RoundTripAndSkipBadLines)
{
    std::istringstream in("EGLL 42\nnonsense\nATCOS 17\n\nKJFK x\n");
    const BestScores scores = ReadBestScores(in);
    EXPECT_EQ(scores, (BestScores{{"ATCOS", 17}, {"EGLL", 42}}));

    std::ostringstream out;
    WriteBestScores(out, scores);
    std::istringstream again(out.str());
    EXPECT_EQ(ReadBestScores(again), scores);
}
