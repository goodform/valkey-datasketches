#include <gtest/gtest.h>

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "sketches/longsketch_sketch.h"

using datasketches::LongSketchSketch;

// --------------------------------------------------------------------------
// Construction tests
// --------------------------------------------------------------------------

TEST(LongSketchSketch, DefaultConstruction) {
    LongSketchSketch sketch;
    EXPECT_EQ(sketch.get_max_map_size(), 64u);
    EXPECT_EQ(sketch.get_total_weight(), 0u);
    EXPECT_EQ(sketch.get_num_entries(), 0u);
    EXPECT_TRUE(sketch.is_empty());
    EXPECT_EQ(sketch.get_offset(), 0u);
}

TEST(LongSketchSketch, CustomMaxMapSize) {
    LongSketchSketch sketch(128);
    EXPECT_EQ(sketch.get_max_map_size(), 128u);
}

TEST(LongSketchSketch, InvalidMaxMapSize) {
    EXPECT_THROW(LongSketchSketch(7), std::invalid_argument);
    EXPECT_THROW(LongSketchSketch(65537), std::invalid_argument);
}

// --------------------------------------------------------------------------
// Update tests
// --------------------------------------------------------------------------

TEST(LongSketchSketch, SingleUpdate) {
    LongSketchSketch sketch;
    sketch.update(42);
    EXPECT_FALSE(sketch.is_empty());
    EXPECT_EQ(sketch.get_total_weight(), 1u);
    EXPECT_EQ(sketch.get_num_entries(), 1u);
    auto fe = sketch.get_freq(42);
    EXPECT_EQ(fe.estimate, 1u);
}

TEST(LongSketchSketch, MultipleUpdates) {
    LongSketchSketch sketch;
    sketch.update(1);
    sketch.update(1);
    sketch.update(2);
    EXPECT_EQ(sketch.get_total_weight(), 3u);
    auto fe1 = sketch.get_freq(1);
    EXPECT_EQ(fe1.estimate, 2u);
    auto fe2 = sketch.get_freq(2);
    EXPECT_EQ(fe2.estimate, 1u);
}

TEST(LongSketchSketch, ZeroWeightIgnored) {
    LongSketchSketch sketch;
    sketch.update(1, 0);
    EXPECT_TRUE(sketch.is_empty());
}

TEST(LongSketchSketch, WeightedUpdate) {
    LongSketchSketch sketch;
    sketch.update(10, 5);
    EXPECT_EQ(sketch.get_total_weight(), 5u);
    auto fe = sketch.get_freq(10);
    EXPECT_EQ(fe.estimate, 5u);
}

// --------------------------------------------------------------------------
// Trim (compaction) tests
// --------------------------------------------------------------------------

TEST(LongSketchSketch, TrimReducesEntries) {
    // Use min map size to force trim quickly
    LongSketchSketch sketch(8);
    // Add 16 distinct items — should trigger trim
    for (int64_t i = 0; i < 16; i++) {
        sketch.update(i);
    }
    EXPECT_LE(sketch.get_num_entries(), 8u);
    EXPECT_EQ(sketch.get_total_weight(), 16u);
}

TEST(LongSketchSketch, FrequentItemSurvivesTrim) {
    LongSketchSketch sketch(8);
    // Item 0 appears 100 times
    for (int i = 0; i < 100; i++) {
        sketch.update(0);
    }
    // Plus 50 distinct fillers
    for (int64_t i = 1; i <= 50; i++) {
        sketch.update(i);
    }
    auto fe = sketch.get_freq(0);
    EXPECT_GT(fe.estimate, 0u);
    EXPECT_GE(fe.upper_bound, 100u);
}

// --------------------------------------------------------------------------
// TopK tests
// --------------------------------------------------------------------------

TEST(LongSketchSketch, TopKEmpty) {
    LongSketchSketch sketch;
    auto results = sketch.get_top_k(5);
    EXPECT_TRUE(results.empty());
}

TEST(LongSketchSketch, TopKBasic) {
    LongSketchSketch sketch(64);
    sketch.update(1, 10);
    sketch.update(2, 5);
    sketch.update(3, 1);
    auto results = sketch.get_top_k(2);
    EXPECT_EQ(results.size(), 2u);
    EXPECT_EQ(results[0].value, 1);
    EXPECT_EQ(results[0].estimate, 10u);
    EXPECT_EQ(results[1].value, 2);
    EXPECT_EQ(results[1].estimate, 5u);
}

TEST(LongSketchSketch, TopKMoreThanEntries) {
    LongSketchSketch sketch(64);
    sketch.update(1, 3);
    sketch.update(2, 1);
    auto results = sketch.get_top_k(100);
    EXPECT_EQ(results.size(), 2u);
}

// --------------------------------------------------------------------------
// Freq tests
// --------------------------------------------------------------------------

TEST(LongSketchSketch, FreqNonexistentItem) {
    LongSketchSketch sketch(64);
    sketch.update(1, 5);
    auto fe = sketch.get_freq(999);
    EXPECT_EQ(fe.estimate, 0u);
    EXPECT_EQ(fe.lower_bound, 0u);
    // upper_bound == offset since it's not in counters
}

// --------------------------------------------------------------------------
// Merge tests
// --------------------------------------------------------------------------

TEST(LongSketchSketch, MergeEmpty) {
    LongSketchSketch a(64);
    a.update(1, 5);
    LongSketchSketch b(64);
    a.merge(b);
    EXPECT_EQ(a.get_total_weight(), 5u);
    EXPECT_EQ(a.get_freq(1).estimate, 5u);
}

TEST(LongSketchSketch, MergeBasic) {
    LongSketchSketch a(64);
    a.update(1, 5);
    a.update(2, 3);

    LongSketchSketch b(64);
    b.update(1, 2);
    b.update(3, 4);

    a.merge(b);
    EXPECT_EQ(a.get_total_weight(), 14u);
    EXPECT_EQ(a.get_freq(1).estimate, 7u);
    EXPECT_EQ(a.get_freq(2).estimate, 3u);
    EXPECT_EQ(a.get_freq(3).estimate, 4u);
}

// --------------------------------------------------------------------------
// Serialization tests
// --------------------------------------------------------------------------

TEST(LongSketchSketch, SerializeEmpty) {
    LongSketchSketch sketch(64);
    auto bytes = sketch.serialize();
    EXPECT_GT(bytes.size(), 0u);
    auto restored = LongSketchSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_TRUE(restored.is_empty());
}

TEST(LongSketchSketch, SerializeRoundTrip) {
    LongSketchSketch sketch(32);
    sketch.update(100, 10);
    sketch.update(-50, 7);
    sketch.update(0, 3);

    auto bytes = sketch.serialize();
    auto restored = LongSketchSketch::deserialize(bytes.data(), bytes.size());

    EXPECT_EQ(restored.get_total_weight(), 20u);
    EXPECT_EQ(restored.get_num_entries(), 3u);
    EXPECT_EQ(restored.get_freq(100).estimate, 10u);
    EXPECT_EQ(restored.get_freq(-50).estimate, 7u);
    EXPECT_EQ(restored.get_freq(0).estimate, 3u);
}

TEST(LongSketchSketch, DeserializeInvalidMagic) {
    std::vector<uint8_t> bad(20, 0);
    bad[0] = 0xFF;
    EXPECT_THROW(LongSketchSketch::deserialize(bad.data(), bad.size()),
                 std::exception);
}

TEST(LongSketchSketch, DeserializeTooShort) {
    std::vector<uint8_t> bad(5, 0);
    EXPECT_THROW(LongSketchSketch::deserialize(bad.data(), bad.size()),
                 std::exception);
}

TEST(LongSketchSketch, DeserializeNullptr) {
    EXPECT_THROW(LongSketchSketch::deserialize(nullptr, 0), std::exception);
}

// --------------------------------------------------------------------------
// Module test update
// --------------------------------------------------------------------------

TEST(LongSketchSketch, NegativeValues) {
    LongSketchSketch sketch(64);
    sketch.update(-1, 3);
    sketch.update(-2, 7);
    auto results = sketch.get_top_k(2);
    EXPECT_EQ(results[0].value, -2);
    EXPECT_EQ(results[0].estimate, 7u);
    EXPECT_EQ(results[1].value, -1);
    EXPECT_EQ(results[1].estimate, 3u);
}
