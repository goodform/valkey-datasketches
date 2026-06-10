#include <gtest/gtest.h>

#include <set>
#include <string>
#include <vector>

#include "sketches/theta_sketch.h"
#include "sketches/theta_a_not_b.h"
#include "sketches/theta_intersection.h"
#include "sketches/theta_union.h"

using datasketches::ThetaAnotB;
using datasketches::ThetaIntersection;
using datasketches::ThetaSketch;
using datasketches::ThetaUnion;

TEST(ThetaSketch, EmptySketchEstimateIsZero) {
    ThetaSketch sketch;
    EXPECT_TRUE(sketch.is_empty());
    EXPECT_EQ(sketch.get_estimate(), 0.0);
    EXPECT_EQ(sketch.get_num_retained(), 0u);
}

TEST(ThetaSketch, SingleUpdateEstimatePositive) {
    ThetaSketch sketch;
    sketch.update("hello");
    EXPECT_FALSE(sketch.is_empty());
    EXPECT_GT(sketch.get_estimate(), 0.0);
    EXPECT_EQ(sketch.get_num_retained(), 1u);
}

TEST(ThetaSketch, MultipleDistinctItems) {
    ThetaSketch sketch(12);
    const int n = 10000;
    for (int i = 0; i < n; i++) {
        sketch.update(std::to_string(i));
    }
    double est = sketch.get_estimate();
    EXPECT_GT(est, n * 0.8);
    EXPECT_LT(est, n * 1.2);
}

TEST(ThetaSketch, DuplicateItemsDoNotInflateEstimate) {
    ThetaSketch sketch(12);
    const int n = 1000;
    for (int repeat = 0; repeat < 10; repeat++) {
        for (int i = 0; i < n; i++) {
            sketch.update(std::to_string(i));
        }
    }
    double est = sketch.get_estimate();
    EXPECT_GT(est, n * 0.7);
    EXPECT_LT(est, n * 1.5);
}

TEST(ThetaSketch, IntegerUpdate) {
    ThetaSketch sketch;
    sketch.update(static_cast<uint64_t>(42));
    EXPECT_FALSE(sketch.is_empty());
    EXPECT_EQ(sketch.get_num_retained(), 1u);
}

TEST(ThetaSketch, GetLgK) {
    ThetaSketch sketch5(5);
    ThetaSketch sketch12(12);
    ThetaSketch sketch16(16);
    EXPECT_EQ(sketch5.get_lg_k(), 5);
    EXPECT_EQ(sketch12.get_lg_k(), 12);
    EXPECT_EQ(sketch16.get_lg_k(), 16);
}

TEST(ThetaSketch, BoundsAreOrdered) {
    ThetaSketch sketch(12);
    for (int i = 0; i < 5000; i++) {
        sketch.update(std::to_string(i));
    }
    double lb = sketch.get_lower_bound(2);
    double est = sketch.get_estimate();
    double ub = sketch.get_upper_bound(2);
    EXPECT_LE(lb, est);
    EXPECT_LE(est, ub);
}

TEST(ThetaSketch, SerializeDeserialize) {
    ThetaSketch sketch(12);
    for (int i = 0; i < 5000; i++) {
        sketch.update(std::to_string(i));
    }

    std::vector<uint8_t> bytes = sketch.serialize();
    EXPECT_EQ(bytes.size(), sketch.get_serialized_size_bytes());

    ThetaSketch restored = ThetaSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_EQ(restored.get_lg_k(), sketch.get_lg_k());
    EXPECT_EQ(restored.get_num_retained(), sketch.get_num_retained());
    EXPECT_DOUBLE_EQ(restored.get_theta_double(), sketch.get_theta_double());
    EXPECT_DOUBLE_EQ(restored.get_estimate(), sketch.get_estimate());
}

TEST(ThetaSketch, SerializeDeserializeEmpty) {
    ThetaSketch sketch(12);
    std::vector<uint8_t> bytes = sketch.serialize();
    ThetaSketch restored = ThetaSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_TRUE(restored.is_empty());
    EXPECT_EQ(restored.get_estimate(), 0.0);
}

TEST(ThetaSketch, DeserializeInvalidDataThrows) {
    uint8_t bad_data[] = {0xFF, 0x00};
    EXPECT_THROW(ThetaSketch::deserialize(bad_data, 2), std::exception);
}

TEST(ThetaUnion, MergeTwoSketches) {
    ThetaSketch s1(12), s2(12);
    for (int i = 0; i < 5000; i++) s1.update(std::to_string(i));
    for (int i = 5000; i < 10000; i++) s2.update(std::to_string(i));

    ThetaUnion u(12);
    u.update(s1);
    u.update(s2);
    ThetaSketch result = u.get_result();

    double est = result.get_estimate();
    EXPECT_GT(est, 10000 * 0.7);
    EXPECT_LT(est, 10000 * 1.3);
    EXPECT_FALSE(result.is_empty());
}

TEST(ThetaUnion, MergeWithOverlap) {
    ThetaSketch s1(12), s2(12);
    for (int i = 0; i < 5000; i++) s1.update(std::to_string(i));
    for (int i = 2500; i < 7500; i++) s2.update(std::to_string(i));

    ThetaUnion u(12);
    u.update(s1);
    u.update(s2);
    ThetaSketch result = u.get_result();

    double est = result.get_estimate();
    EXPECT_GT(est, 7500 * 0.7);
    EXPECT_LT(est, 7500 * 1.3);
}

TEST(ThetaUnion, MergeEmptySketch) {
    ThetaSketch s1(12), empty(12);
    for (int i = 0; i < 1000; i++) s1.update(std::to_string(i));

    ThetaUnion u(12);
    u.update(s1);
    u.update(empty);
    ThetaSketch result = u.get_result();

    double est = result.get_estimate();
    EXPECT_GT(est, 1000 * 0.7);
    EXPECT_LT(est, 1000 * 1.3);
}

TEST(ThetaIntersection, IntersectionWithOverlap) {
    ThetaSketch s1(12), s2(12);
    for (int i = 0; i < 5000; i++) s1.update(std::to_string(i));
    for (int i = 2500; i < 7500; i++) s2.update(std::to_string(i));

    ThetaIntersection inter;
    inter.update(s1);
    inter.update(s2);
    ASSERT_TRUE(inter.has_result());
    ThetaSketch result = inter.get_result();

    double est = result.get_estimate();
    EXPECT_GT(est, 2500 * 0.6);
    EXPECT_LT(est, 2500 * 1.4);
}

TEST(ThetaIntersection, IntersectionDisjointIsEmpty) {
    ThetaSketch s1(12), s2(12);
    for (int i = 0; i < 1000; i++) s1.update("a" + std::to_string(i));
    for (int i = 0; i < 1000; i++) s2.update("b" + std::to_string(i));

    ThetaIntersection inter;
    inter.update(s1);
    inter.update(s2);
    ThetaSketch result = inter.get_result();
    EXPECT_EQ(result.get_estimate(), 0.0);
}

TEST(ThetaIntersection, IntersectionWithEmpty) {
    ThetaSketch s1(12), empty(12);
    for (int i = 0; i < 1000; i++) s1.update(std::to_string(i));

    ThetaIntersection inter;
    inter.update(s1);
    inter.update(empty);
    ThetaSketch result = inter.get_result();
    EXPECT_EQ(result.get_estimate(), 0.0);
}

TEST(ThetaAnotB, BasicDifference) {
    ThetaSketch a(12), b(12);
    for (int i = 0; i < 5000; i++) a.update(std::to_string(i));
    for (int i = 2500; i < 7500; i++) b.update(std::to_string(i));

    ThetaAnotB op;
    ThetaSketch result = op.compute(a, b);

    double est = result.get_estimate();
    EXPECT_GT(est, 2500 * 0.6);
    EXPECT_LT(est, 2500 * 1.4);
}

TEST(ThetaAnotB, MinusEmptyEqualsA) {
    ThetaSketch a(12), empty(12);
    for (int i = 0; i < 1000; i++) a.update(std::to_string(i));

    ThetaAnotB op;
    ThetaSketch result = op.compute(a, empty);

    double est = result.get_estimate();
    EXPECT_GT(est, 1000 * 0.7);
    EXPECT_LT(est, 1000 * 1.3);
}

TEST(ThetaAnotB, MinusSelfIsEmpty) {
    ThetaSketch a(12);
    for (int i = 0; i < 1000; i++) a.update(std::to_string(i));

    ThetaAnotB op;
    ThetaSketch result = op.compute(a, a);
    EXPECT_EQ(result.get_estimate(), 0.0);
}
