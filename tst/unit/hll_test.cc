#include <gtest/gtest.h>

#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

#include "sketches/hll_sketch.h"

using datasketches::HllSketch;

TEST(HllSketch, DefaultConstructorIsEmpty) {
    HllSketch sketch;
    EXPECT_TRUE(sketch.is_empty());
    EXPECT_EQ(sketch.get_lg_k(), HllSketch::DEFAULT_LG_K);
    EXPECT_EQ(sketch.get_seed(), HllSketch::DEFAULT_SEED);
    EXPECT_DOUBLE_EQ(sketch.get_estimate(), 0.0);
}

TEST(HllSketch, RegisterCountIsTwoPowLgK) {
    HllSketch sketch(8);
    EXPECT_EQ(sketch.get_num_registers(), 256u);
}

TEST(HllSketch, ConstructorRejectsInvalidLgK) {
    EXPECT_THROW(HllSketch(3), std::exception);
    EXPECT_THROW(HllSketch(22), std::exception);
}

TEST(HllSketch, SingleUpdateMakesNonEmpty) {
    HllSketch sketch(11);
    sketch.update("hello", 5);
    EXPECT_FALSE(sketch.is_empty());
}

TEST(HllSketch, DuplicateUpdatesAreIdempotentEstimate) {
    HllSketch a(11);
    HllSketch b(11);
    a.update("x", 1);
    for (int i = 0; i < 100; i++) b.update("x", 1);
    EXPECT_DOUBLE_EQ(a.get_estimate(), b.get_estimate());
}

TEST(HllSketch, EstimateSmallCardinalityAccurate) {
    HllSketch sketch(12);
    for (int i = 0; i < 1000; i++) {
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "item-%d", i);
        sketch.update(buf, static_cast<size_t>(n));
    }
    double est = sketch.get_estimate();
    // 1.04/sqrt(2^12) ~= 1.6% std error; allow a wide 10% band.
    EXPECT_GT(est, 1000.0 * 0.90);
    EXPECT_LT(est, 1000.0 * 1.10);
}

TEST(HllSketch, EstimateLargeCardinalityAccurate) {
    HllSketch sketch(12);
    for (int i = 0; i < 100000; i++) {
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "k-%d", i);
        sketch.update(buf, static_cast<size_t>(n));
    }
    double est = sketch.get_estimate();
    EXPECT_GT(est, 100000.0 * 0.90);
    EXPECT_LT(est, 100000.0 * 1.10);
}

TEST(HllSketch, MergeCombinesDisjointSets) {
    HllSketch a(12);
    HllSketch b(12);
    for (int i = 0; i < 5000; i++) {
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "a-%d", i);
        a.update(buf, static_cast<size_t>(n));
    }
    for (int i = 0; i < 5000; i++) {
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "b-%d", i);
        b.update(buf, static_cast<size_t>(n));
    }
    a.merge(b);
    double est = a.get_estimate();
    EXPECT_GT(est, 10000.0 * 0.90);
    EXPECT_LT(est, 10000.0 * 1.10);
}

TEST(HllSketch, MergeIsIdempotent) {
    HllSketch a(11);
    HllSketch b(11);
    for (int i = 0; i < 1000; i++) {
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "x-%d", i);
        a.update(buf, static_cast<size_t>(n));
        b.update(buf, static_cast<size_t>(n));
    }
    double before = a.get_estimate();
    a.merge(b);
    double after = a.get_estimate();
    EXPECT_GT(after, before * 0.95);
    EXPECT_LT(after, before * 1.05);
}

TEST(HllSketch, MergeRejectsMismatchedLgK) {
    HllSketch a(11);
    HllSketch b(12);
    EXPECT_THROW(a.merge(b), std::invalid_argument);
}

TEST(HllSketch, SerializeRoundTripPreservesEstimate) {
    HllSketch sketch(12);
    for (int i = 0; i < 5000; i++) {
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "r-%d", i);
        sketch.update(buf, static_cast<size_t>(n));
    }
    std::vector<uint8_t> bytes = sketch.serialize();
    HllSketch restored = HllSketch::deserialize(bytes.data(), bytes.size());

    EXPECT_EQ(restored.get_lg_k(), sketch.get_lg_k());
    EXPECT_EQ(restored.get_seed(), sketch.get_seed());
    EXPECT_DOUBLE_EQ(restored.get_estimate(), sketch.get_estimate());
}

TEST(HllSketch, SerializedSizeIsNonZero) {
    HllSketch sketch(8);
    std::vector<uint8_t> bytes = sketch.serialize();
    EXPECT_GT(bytes.size(), 0u);
}

TEST(HllSketch, DeserializeRejectsShortData) {
    uint8_t buf[4] = {0, 0, 0, 0};
    EXPECT_THROW(HllSketch::deserialize(buf, 4), std::exception);
}
