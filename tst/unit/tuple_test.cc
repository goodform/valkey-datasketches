#include <gtest/gtest.h>

#include <vector>

#include "sketches/tuple_sketch.h"

using datasketches::TupleSketch;

TEST(TupleSketch, AddsDistinctItemsAndTracksSum) {
    TupleSketch sketch(12);
    sketch.update("alpha", 1.5);
    sketch.update("beta", 2.5);

    EXPECT_DOUBLE_EQ(sketch.get_estimate(), 2.0);
    EXPECT_DOUBLE_EQ(sketch.get_est_sum(), 4.0);
    EXPECT_EQ(sketch.get_num_entries(), 2u);
}

TEST(TupleSketch, DuplicateUpdatesAccumulateSummary) {
    TupleSketch sketch(12);
    sketch.update("alpha", 1.5);
    sketch.update("alpha", 2.0);

    EXPECT_DOUBLE_EQ(sketch.get_estimate(), 1.0);
    EXPECT_DOUBLE_EQ(sketch.get_est_sum(), 3.5);
    EXPECT_EQ(sketch.get_num_entries(), 1u);
}

TEST(TupleSketch, SerializeRoundTripPreservesEntries) {
    TupleSketch sketch(12);
    sketch.update("alpha", 1.0);
    sketch.update("beta", 2.0);

    std::vector<uint8_t> bytes = sketch.serialize();
    TupleSketch restored = TupleSketch::deserialize(bytes.data(), bytes.size());

    EXPECT_EQ(restored.get_num_entries(), sketch.get_num_entries());
    EXPECT_DOUBLE_EQ(restored.get_estimate(), sketch.get_estimate());
    EXPECT_DOUBLE_EQ(restored.get_est_sum(), sketch.get_est_sum());
}

TEST(TupleSketch, UnionCombinesEntries) {
    TupleSketch left(12);
    TupleSketch right(12);
    left.update("a", 1.0);
    left.update("b", 2.0);
    right.update("b", 3.0);
    right.update("c", 4.0);

    TupleSketch merged = left.get_union(right);

    EXPECT_DOUBLE_EQ(merged.get_estimate(), 3.0);
    EXPECT_DOUBLE_EQ(merged.get_est_sum(), 10.0);
}

TEST(TupleSketch, IntersectionKeepsSharedEntries) {
    TupleSketch left(12);
    TupleSketch right(12);
    left.update("a", 1.0);
    left.update("b", 2.0);
    right.update("b", 3.0);
    right.update("c", 4.0);

    TupleSketch inter = left.get_intersection(right);

    EXPECT_DOUBLE_EQ(inter.get_estimate(), 1.0);
    EXPECT_DOUBLE_EQ(inter.get_est_sum(), 5.0);
}

TEST(TupleSketch, DifferenceRemovesRightEntries) {
    TupleSketch left(12);
    TupleSketch right(12);
    left.update("a", 1.0);
    left.update("b", 2.0);
    right.update("b", 3.0);

    TupleSketch diff = left.get_difference(right);

    EXPECT_DOUBLE_EQ(diff.get_estimate(), 1.0);
    EXPECT_DOUBLE_EQ(diff.get_est_sum(), 1.0);
}
