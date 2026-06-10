#include <gtest/gtest.h>

#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include "sketches/req_sketch.h"
#include "sketches/req_union.h"

using datasketches::ReqSketch;
using datasketches::ReqUnion;

TEST(ReqSketch, EmptySketch) {
  ReqSketch sketch;
  EXPECT_TRUE(sketch.is_empty());
  EXPECT_EQ(sketch.get_n(), 0u);
  EXPECT_TRUE(std::isnan(sketch.get_quantile(0.5)));
  EXPECT_TRUE(std::isnan(sketch.get_rank(42.0)));
}

TEST(ReqSketch, SingleUpdate) {
  ReqSketch sketch;
  sketch.update(3.14);
  EXPECT_FALSE(sketch.is_empty());
  EXPECT_EQ(sketch.get_n(), 1u);
  EXPECT_DOUBLE_EQ(sketch.get_min_value(), 3.14);
  EXPECT_DOUBLE_EQ(sketch.get_max_value(), 3.14);
  EXPECT_DOUBLE_EQ(sketch.get_quantile(0.5), 3.14);
}

TEST(ReqSketch, MultipleUpdates) {
  ReqSketch sketch(12);
  for (int i = 0; i < 1000; i++) {
    sketch.update(static_cast<double>(i));
  }
  EXPECT_EQ(sketch.get_n(), 1000u);
  EXPECT_DOUBLE_EQ(sketch.get_min_value(), 0.0);
  EXPECT_DOUBLE_EQ(sketch.get_max_value(), 999.0);

  double median = sketch.get_quantile(0.5);
  EXPECT_GT(median, 400.0);
  EXPECT_LT(median, 600.0);

  double q90 = sketch.get_quantile(0.9);
  EXPECT_GT(q90, 800.0);
  EXPECT_LT(q90, 1000.0);
}

TEST(ReqSketch, Rank) {
  ReqSketch sketch(12);
  for (int i = 0; i < 1000; i++) {
    sketch.update(static_cast<double>(i));
  }

  double rank_min = sketch.get_rank(0.0);
  EXPECT_LT(rank_min, 0.1);

  double rank_max = sketch.get_rank(999.0);
  EXPECT_GT(rank_max, 0.9);

  double rank_mid = sketch.get_rank(500.0);
  EXPECT_GT(rank_mid, 0.4);
  EXPECT_LT(rank_mid, 0.6);
}

TEST(ReqSketch, GetK) {
  ReqSketch sketch4(4);
  ReqSketch sketch12(12);
  ReqSketch sketch64(64);
  EXPECT_EQ(sketch4.get_k(), 4);
  EXPECT_EQ(sketch12.get_k(), 12);
  EXPECT_EQ(sketch64.get_k(), 64);
}

TEST(ReqSketch, MinMaxK) {
  ReqSketch sketch_min(ReqSketch::MIN_K);
  ReqSketch sketch_max(ReqSketch::MAX_K);
  EXPECT_EQ(sketch_min.get_k(), ReqSketch::MIN_K);
  EXPECT_EQ(sketch_max.get_k(), ReqSketch::MAX_K);
}

TEST(ReqSketch, InvalidKThrows) {
  EXPECT_THROW(ReqSketch(2), std::invalid_argument);
  EXPECT_THROW(ReqSketch(2000), std::invalid_argument);
}

TEST(ReqSketch, SerializeDeserialize) {
  ReqSketch sketch(12);
  for (int i = 0; i < 1000; i++) {
    sketch.update(static_cast<double>(i));
  }

  std::vector<uint8_t> bytes = sketch.serialize();
  EXPECT_EQ(bytes.size(), sketch.get_serialized_size_bytes());

  ReqSketch restored = ReqSketch::deserialize(bytes.data(), bytes.size());
  EXPECT_EQ(restored.get_k(), sketch.get_k());
  EXPECT_EQ(restored.get_n(), sketch.get_n());
  EXPECT_DOUBLE_EQ(restored.get_min_value(), sketch.get_min_value());
  EXPECT_DOUBLE_EQ(restored.get_max_value(), sketch.get_max_value());
  EXPECT_DOUBLE_EQ(restored.get_quantile(0.5), sketch.get_quantile(0.5));
}

TEST(ReqSketch, SerializeDeserializeEmpty) {
  ReqSketch sketch(12);
  std::vector<uint8_t> bytes = sketch.serialize();
  ReqSketch restored = ReqSketch::deserialize(bytes.data(), bytes.size());
  EXPECT_TRUE(restored.is_empty());
  EXPECT_EQ(restored.get_n(), 0u);
}

TEST(ReqSketch, DeserializeInvalidDataThrows) {
  uint8_t bad_data[] = {0xFF, 0x00};
  EXPECT_THROW(ReqSketch::deserialize(bad_data, 2), std::exception);
}

TEST(ReqUnion, MergeTwoSketches) {
  ReqSketch s1(12), s2(12);
  for (int i = 0; i < 500; i++) s1.update(static_cast<double>(i));
  for (int i = 500; i < 1000; i++) s2.update(static_cast<double>(i));

  ReqUnion u(12);
  u.update(s1);
  u.update(s2);
  ReqSketch result = u.get_result();

  EXPECT_EQ(result.get_n(), 1000u);
  EXPECT_DOUBLE_EQ(result.get_min_value(), 0.0);
  EXPECT_DOUBLE_EQ(result.get_max_value(), 999.0);

  double median = result.get_quantile(0.5);
  EXPECT_GT(median, 400.0);
  EXPECT_LT(median, 600.0);
}

TEST(ReqUnion, MergeWithOverlap) {
  ReqSketch s1(12), s2(12);
  for (int i = 0; i < 500; i++) s1.update(static_cast<double>(i));
  for (int i = 250; i < 750; i++) s2.update(static_cast<double>(i));

  ReqUnion u(12);
  u.update(s1);
  u.update(s2);
  ReqSketch result = u.get_result();

  EXPECT_EQ(result.get_n(), 1000u);
  double median = result.get_quantile(0.5);
  EXPECT_GT(median, 250.0);
  EXPECT_LT(median, 550.0);
}

TEST(ReqUnion, MergeEmptySketch) {
  ReqSketch s1(12), empty(12);
  for (int i = 0; i < 500; i++) s1.update(static_cast<double>(i));

  ReqUnion u(12);
  u.update(s1);
  u.update(empty);
  ReqSketch result = u.get_result();

  EXPECT_EQ(result.get_n(), 500u);
  EXPECT_DOUBLE_EQ(result.get_min_value(), 0.0);
  EXPECT_DOUBLE_EQ(result.get_max_value(), 499.0);
}
