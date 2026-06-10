#include "sketches/countmin_sketch.h"

#include <stdexcept>
#include <string>

#include "gtest/gtest.h"

using datasketches::CountMinSketch;

namespace {

void add(CountMinSketch* s, const std::string& k, uint64_t w = 1) {
    s->update(k.data(), k.size(), w);
}

uint64_t est(const CountMinSketch& s, const std::string& k) {
    return s.get_estimate(k.data(), k.size());
}

}  // namespace

TEST(CountMinSketch, DefaultConstruction) {
    CountMinSketch s;
    EXPECT_EQ(s.get_width(), 2048u);
    EXPECT_EQ(s.get_depth(), 5u);
    EXPECT_EQ(s.get_total_weight(), 0u);
    EXPECT_TRUE(s.is_empty());
}

TEST(CountMinSketch, ConstructionRejectsOutOfRange) {
    EXPECT_THROW(CountMinSketch(8, 5), std::invalid_argument);
    EXPECT_THROW(CountMinSketch(2048, 0), std::invalid_argument);
    EXPECT_THROW(CountMinSketch(2048, 33), std::invalid_argument);
    EXPECT_THROW(CountMinSketch((1u << 26) + 1, 5), std::invalid_argument);
}

TEST(CountMinSketch, UpdateEstimateUpperBound) {
    CountMinSketch s;
    for (int i = 0; i < 10; i++) add(&s, "apple");
    for (int i = 0; i < 3; i++) add(&s, "banana");
    EXPECT_GE(est(s, "apple"), 10u);
    EXPECT_GE(est(s, "banana"), 3u);
    EXPECT_EQ(s.get_total_weight(), 13u);
}

TEST(CountMinSketch, FewKeysNoCollisionExact) {
    CountMinSketch s;  // width 2048, few keys -> very likely exact
    add(&s, "x", 7);
    add(&s, "y", 4);
    EXPECT_EQ(est(s, "x"), 7u);
    EXPECT_EQ(est(s, "y"), 4u);
    EXPECT_EQ(est(s, "absent"), 0u);
}

TEST(CountMinSketch, ZeroWeightIsNoop) {
    CountMinSketch s;
    add(&s, "x", 0);
    EXPECT_TRUE(s.is_empty());
    EXPECT_EQ(est(s, "x"), 0u);
}

TEST(CountMinSketch, MergeCombinesCounts) {
    CountMinSketch a;
    CountMinSketch b;
    add(&a, "x", 5);
    add(&b, "x", 4);
    add(&b, "y", 2);
    a.merge(b);
    EXPECT_EQ(est(a, "x"), 9u);
    EXPECT_EQ(est(a, "y"), 2u);
    EXPECT_EQ(a.get_total_weight(), 11u);
}

TEST(CountMinSketch, MergeIncompatibleThrows) {
    CountMinSketch a(2048, 5);
    CountMinSketch b(1024, 5);
    EXPECT_THROW(a.merge(b), std::invalid_argument);
    CountMinSketch c(2048, 4);
    EXPECT_THROW(a.merge(c), std::invalid_argument);
}

TEST(CountMinSketch, SerializeRoundTrip) {
    CountMinSketch s(256, 4);
    add(&s, "alpha", 3);
    add(&s, "beta", 8);
    std::vector<uint8_t> bytes = s.serialize();
    CountMinSketch r = CountMinSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_EQ(r.get_width(), 256u);
    EXPECT_EQ(r.get_depth(), 4u);
    EXPECT_EQ(r.get_total_weight(), 11u);
    EXPECT_EQ(est(r, "alpha"), 3u);
    EXPECT_EQ(est(r, "beta"), 8u);
}

TEST(CountMinSketch, SerializeEmptyRoundTrip) {
    CountMinSketch s;
    std::vector<uint8_t> bytes = s.serialize();
    CountMinSketch r = CountMinSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_TRUE(r.is_empty());
    EXPECT_EQ(r.get_width(), 2048u);
    EXPECT_EQ(r.get_depth(), 5u);
}

TEST(CountMinSketch, DeserializeBadInputThrows) {
    CountMinSketch s(64, 3);
    std::vector<uint8_t> bytes = s.serialize();
    EXPECT_THROW(CountMinSketch::deserialize(bytes.data(), 4), std::exception);
    std::vector<uint8_t> truncated = bytes;
    truncated.pop_back();  // wrong length
    EXPECT_THROW(CountMinSketch::deserialize(truncated.data(), truncated.size()),
                 std::exception);
}
