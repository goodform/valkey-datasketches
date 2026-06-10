#include <gtest/gtest.h>

#include <algorithm>

#include "sketches/algorithms.h"

TEST(SketchInfo, GetImplementedAlgorithmsReturnsVector) {
    const auto &algorithms = datasketches::GetImplementedAlgorithms();
    EXPECT_FALSE(algorithms.empty());
    EXPECT_EQ(algorithms.size(), 12u);
    EXPECT_EQ(algorithms[0], "cpc");
    EXPECT_EQ(algorithms[1], "theta");
    EXPECT_EQ(algorithms[2], "kll");
    EXPECT_EQ(algorithms[3], "hll");
    EXPECT_EQ(algorithms[4], "tdigest");
    EXPECT_EQ(algorithms[5], "tuple");
    EXPECT_EQ(algorithms[6], "reservoir");
    EXPECT_EQ(algorithms[7], "req");
    EXPECT_EQ(algorithms[8], "varopt");
    EXPECT_EQ(algorithms[9], "longsketch");
    EXPECT_EQ(algorithms[10], "itemsketch");
    EXPECT_EQ(algorithms[11], "countmin");
}

TEST(SketchInfo, GetImplementedAlgorithmsIsStable) {
    const auto &a = datasketches::GetImplementedAlgorithms();
    const auto &b = datasketches::GetImplementedAlgorithms();
    EXPECT_EQ(&a, &b);
}
