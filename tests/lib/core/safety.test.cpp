#include <gtest/gtest.h>

#include "core/simulation.hpp"

TEST(Wake, SpacingByCategory)
{
    EXPECT_EQ(WakeSpacingNM("H", "H"), 4.f);
    EXPECT_EQ(WakeSpacingNM("H", "M"), 5.f);
    EXPECT_EQ(WakeSpacingNM("H", "L"), 6.f);
    EXPECT_EQ(WakeSpacingNM("M", "L"), 5.f);
    EXPECT_EQ(WakeSpacingNM("M", "M"), 3.f);
    EXPECT_EQ(WakeSpacingNM("L", "H"), 3.f);
}
