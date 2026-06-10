#include <gtest/gtest.h>

#include <set>
#include <string>
#include <vector>

#include "sketches/cpc_sketch.h"
#include "sketches/cpc_union.h"

using datasketches::CpcSketch;
using datasketches::CpcUnion;

TEST(CpcSketch, EmptySketchEstimateIsZero) {
    CpcSketch sketch;
    EXPECT_TRUE(sketch.is_empty());
    EXPECT_EQ(sketch.get_estimate(), 0.0);
    EXPECT_EQ(sketch.get_num_coupons(), 0u);
}

TEST(CpcSketch, SingleUpdateEstimatePositive) {
    CpcSketch sketch;
    sketch.update("hello");
    EXPECT_FALSE(sketch.is_empty());
    EXPECT_GT(sketch.get_estimate(), 0.0);
    EXPECT_GT(sketch.get_num_coupons(), 0u);
}

TEST(CpcSketch, MultipleDistinctItems) {
    CpcSketch sketch(11);
    const int n = 10000;
    for (int i = 0; i < n; i++) {
        sketch.update(std::to_string(i));
    }
    double est = sketch.get_estimate();
    // Allow 20% relative error for this test
    EXPECT_GT(est, n * 0.8);
    EXPECT_LT(est, n * 1.2);
}

TEST(CpcSketch, DuplicateItemsDoNotInflateEstimate) {
    CpcSketch sketch(11);
    const int n = 1000;
    for (int repeat = 0; repeat < 10; repeat++) {
        for (int i = 0; i < n; i++) {
            sketch.update(std::to_string(i));
        }
    }
    double est = sketch.get_estimate();
    // Should estimate ~1000, not ~10000
    EXPECT_GT(est, n * 0.7);
    EXPECT_LT(est, n * 1.5);
}

TEST(CpcSketch, IntegerUpdate) {
    CpcSketch sketch;
    sketch.update(static_cast<uint64_t>(42));
    EXPECT_FALSE(sketch.is_empty());
    EXPECT_GT(sketch.get_estimate(), 0.0);
}

TEST(CpcSketch, GetLgK) {
    CpcSketch sketch4(4);
    CpcSketch sketch11(11);
    CpcSketch sketch14(14);
    EXPECT_EQ(sketch4.get_lg_k(), 4);
    EXPECT_EQ(sketch11.get_lg_k(), 11);
    EXPECT_EQ(sketch14.get_lg_k(), 14);
}

TEST(CpcSketch, BoundsAreOrdered) {
    CpcSketch sketch(11);
    for (int i = 0; i < 5000; i++) {
        sketch.update(std::to_string(i));
    }
    double lb = sketch.get_lower_bound(2);
    double est = sketch.get_estimate();
    double ub = sketch.get_upper_bound(2);
    EXPECT_LE(lb, est);
    EXPECT_LE(est, ub);
}

TEST(CpcSketch, SerializeDeserialize) {
    CpcSketch sketch(11);
    for (int i = 0; i < 5000; i++) {
        sketch.update(std::to_string(i));
    }

    std::vector<uint8_t> bytes = sketch.serialize();
    EXPECT_EQ(bytes.size(), sketch.get_serialized_size_bytes());

    CpcSketch restored = CpcSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_EQ(restored.get_lg_k(), sketch.get_lg_k());
    EXPECT_EQ(restored.get_num_coupons(), sketch.get_num_coupons());
    EXPECT_DOUBLE_EQ(restored.get_estimate(), sketch.get_estimate());
}

TEST(CpcSketch, SerializeDeserializeEmpty) {
    CpcSketch sketch(11);
    std::vector<uint8_t> bytes = sketch.serialize();
    CpcSketch restored = CpcSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_TRUE(restored.is_empty());
    EXPECT_EQ(restored.get_estimate(), 0.0);
}

TEST(CpcSketch, DeserializeInvalidDataThrows) {
    uint8_t bad_data[] = {0xFF, 0x00};
    EXPECT_THROW(CpcSketch::deserialize(bad_data, 2), std::exception);
}

TEST(CpcUnion, MergeTwoSketches) {
    CpcSketch sketch1(11);
    CpcSketch sketch2(11);

    for (int i = 0; i < 5000; i++) {
        sketch1.update(std::to_string(i));
    }
    for (int i = 5000; i < 10000; i++) {
        sketch2.update(std::to_string(i));
    }

    CpcUnion u(11);
    u.update(sketch1);
    u.update(sketch2);
    CpcSketch result = u.get_result();

    double est = result.get_estimate();
    // Should estimate ~10000
    EXPECT_GT(est, 10000 * 0.7);
    EXPECT_LT(est, 10000 * 1.3);
}

TEST(CpcUnion, MergeWithOverlap) {
    CpcSketch sketch1(11);
    CpcSketch sketch2(11);

    for (int i = 0; i < 5000; i++) {
        sketch1.update(std::to_string(i));
    }
    for (int i = 2500; i < 7500; i++) {
        sketch2.update(std::to_string(i));
    }

    CpcUnion u(11);
    u.update(sketch1);
    u.update(sketch2);
    CpcSketch result = u.get_result();

    double est = result.get_estimate();
    // Should estimate ~7500 (union of [0,5000) and [2500,7500))
    EXPECT_GT(est, 7500 * 0.7);
    EXPECT_LT(est, 7500 * 1.3);
}

TEST(CpcUnion, MergeEmptySketch) {
    CpcSketch sketch1(11);
    CpcSketch empty(11);

    for (int i = 0; i < 1000; i++) {
        sketch1.update(std::to_string(i));
    }

    CpcUnion u(11);
    u.update(sketch1);
    u.update(empty);
    CpcSketch result = u.get_result();

    double est = result.get_estimate();
    EXPECT_GT(est, 1000 * 0.7);
    EXPECT_LT(est, 1000 * 1.3);
}
