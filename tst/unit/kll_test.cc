#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <vector>

#include "sketches/kll_sketch.h"
#include "sketches/kll_union.h"

using datasketches::KllSketch;
using datasketches::KllUnion;

TEST(KllSketch, EmptySketch) {
  KllSketch sketch;
  EXPECT_TRUE(sketch.is_empty());
  EXPECT_EQ(sketch.get_n(), 0u);
  EXPECT_TRUE(std::isnan(sketch.get_quantile(0.5)));
  EXPECT_TRUE(std::isnan(sketch.get_rank(42.0)));
}

TEST(KllSketch, SingleUpdate) {
  KllSketch sketch;
  sketch.update(3.14);
  EXPECT_FALSE(sketch.is_empty());
  EXPECT_EQ(sketch.get_n(), 1u);
  EXPECT_DOUBLE_EQ(sketch.get_min_value(), 3.14);
  EXPECT_DOUBLE_EQ(sketch.get_max_value(), 3.14);
  EXPECT_DOUBLE_EQ(sketch.get_quantile(0.5), 3.14);
}

TEST(KllSketch, MultipleUpdates) {
  KllSketch sketch(8);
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

TEST(KllSketch, Rank) {
  KllSketch sketch(8);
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

TEST(KllSketch, GetLgK) {
  KllSketch sketch4(4);
  KllSketch sketch8(8);
  KllSketch sketch12(12);
  EXPECT_EQ(sketch4.get_lg_k(), 4);
  EXPECT_EQ(sketch8.get_lg_k(), 8);
  EXPECT_EQ(sketch12.get_lg_k(), 12);
}

TEST(KllSketch, SerializeDeserialize) {
  KllSketch sketch(8);
  for (int i = 0; i < 1000; i++) {
    sketch.update(static_cast<double>(i));
  }

  std::vector<uint8_t> bytes = sketch.serialize();
  EXPECT_EQ(bytes.size(), sketch.get_serialized_size_bytes());

  KllSketch restored = KllSketch::deserialize(bytes.data(), bytes.size());
  EXPECT_EQ(restored.get_lg_k(), sketch.get_lg_k());
  EXPECT_EQ(restored.get_n(), sketch.get_n());
  EXPECT_DOUBLE_EQ(restored.get_min_value(), sketch.get_min_value());
  EXPECT_DOUBLE_EQ(restored.get_max_value(), sketch.get_max_value());
  EXPECT_DOUBLE_EQ(restored.get_quantile(0.5), sketch.get_quantile(0.5));
}

TEST(KllSketch, SerializeDeserializeEmpty) {
  KllSketch sketch(8);
  std::vector<uint8_t> bytes = sketch.serialize();
  KllSketch restored = KllSketch::deserialize(bytes.data(), bytes.size());
  EXPECT_TRUE(restored.is_empty());
  EXPECT_EQ(restored.get_n(), 0u);
}

TEST(KllSketch, DeserializeInvalidDataThrows) {
  uint8_t bad_data[] = {0xFF, 0x00};
  EXPECT_THROW(KllSketch::deserialize(bad_data, 2), std::exception);
}

TEST(KllUnion, MergeTwoSketches) {
  KllSketch sketch1(8);
  KllSketch sketch2(8);

  for (int i = 0; i < 500; i++) {
    sketch1.update(static_cast<double>(i));
  }
  for (int i = 500; i < 1000; i++) {
    sketch2.update(static_cast<double>(i));
  }

  KllUnion u(8);
  u.update(sketch1);
  u.update(sketch2);
  KllSketch result = u.get_result();

  EXPECT_EQ(result.get_n(), 1000u);
  EXPECT_DOUBLE_EQ(result.get_min_value(), 0.0);
  EXPECT_DOUBLE_EQ(result.get_max_value(), 999.0);

  double median = result.get_quantile(0.5);
  EXPECT_GT(median, 400.0);
  EXPECT_LT(median, 600.0);
}

TEST(KllUnion, MergeWithOverlap) {
  KllSketch sketch1(8);
  KllSketch sketch2(8);

  for (int i = 0; i < 500; i++) {
    sketch1.update(static_cast<double>(i));
  }
  for (int i = 250; i < 750; i++) {
    sketch2.update(static_cast<double>(i));
  }

  KllUnion u(8);
  u.update(sketch1);
  u.update(sketch2);
  KllSketch result = u.get_result();

  EXPECT_EQ(result.get_n(), 1000u);
  double median = result.get_quantile(0.5);
  EXPECT_GT(median, 250.0);
  EXPECT_LT(median, 550.0);
}

TEST(KllUnion, MergeEmptySketch) {
  KllSketch sketch1(8);
  KllSketch empty(8);

  for (int i = 0; i < 500; i++) {
    sketch1.update(static_cast<double>(i));
  }

  KllUnion u(8);
  u.update(sketch1);
  u.update(empty);
  KllSketch result = u.get_result();

  EXPECT_EQ(result.get_n(), 500u);
  EXPECT_DOUBLE_EQ(result.get_min_value(), 0.0);
  EXPECT_DOUBLE_EQ(result.get_max_value(), 499.0);
}

TEST(KllSketch, MinMaxLgK) {
  KllSketch sketch_min(KllSketch::MIN_LG_K);
  KllSketch sketch_max(KllSketch::MAX_LG_K);
  EXPECT_EQ(sketch_min.get_lg_k(), KllSketch::MIN_LG_K);
  EXPECT_EQ(sketch_max.get_lg_k(), KllSketch::MAX_LG_K);
}
