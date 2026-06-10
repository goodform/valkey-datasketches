#include <gtest/gtest.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "sketches/itemsketch_sketch.h"

using datasketches::ItemSketchSketch;

// --------------------------------------------------------------------------
// Construction tests
// --------------------------------------------------------------------------

TEST(ItemSketchSketch, DefaultConstruction) {
    ItemSketchSketch sketch;
    EXPECT_EQ(sketch.get_max_map_size(), 64u);
    EXPECT_EQ(sketch.get_total_weight(), 0u);
    EXPECT_EQ(sketch.get_num_entries(), 0u);
    EXPECT_TRUE(sketch.is_empty());
    EXPECT_EQ(sketch.get_offset(), 0u);
}

TEST(ItemSketchSketch, CustomMaxMapSize) {
    ItemSketchSketch sketch(128);
    EXPECT_EQ(sketch.get_max_map_size(), 128u);
}

TEST(ItemSketchSketch, InvalidMaxMapSize) {
    EXPECT_THROW(ItemSketchSketch(7), std::invalid_argument);
    EXPECT_THROW(ItemSketchSketch(65537), std::invalid_argument);
}

// --------------------------------------------------------------------------
// Update tests
// --------------------------------------------------------------------------

TEST(ItemSketchSketch, SingleUpdate) {
    ItemSketchSketch sketch;
    sketch.update("hello");
    EXPECT_FALSE(sketch.is_empty());
    EXPECT_EQ(sketch.get_total_weight(), 1u);
    EXPECT_EQ(sketch.get_num_entries(), 1u);
    auto fe = sketch.get_freq("hello");
    EXPECT_EQ(fe.estimate, 1u);
}

TEST(ItemSketchSketch, MultipleUpdates) {
    ItemSketchSketch sketch;
    sketch.update("a");
    sketch.update("a");
    sketch.update("b");
    EXPECT_EQ(sketch.get_total_weight(), 3u);
    auto fea = sketch.get_freq("a");
    EXPECT_EQ(fea.estimate, 2u);
    auto feb = sketch.get_freq("b");
    EXPECT_EQ(feb.estimate, 1u);
}

TEST(ItemSketchSketch, ZeroWeightIgnored) {
    ItemSketchSketch sketch;
    sketch.update("x", 0);
    EXPECT_TRUE(sketch.is_empty());
}

TEST(ItemSketchSketch, WeightedUpdate) {
    ItemSketchSketch sketch;
    sketch.update("foo", 5);
    EXPECT_EQ(sketch.get_total_weight(), 5u);
    auto fe = sketch.get_freq("foo");
    EXPECT_EQ(fe.estimate, 5u);
}

TEST(ItemSketchSketch, BinarySafeKeys) {
    ItemSketchSketch sketch;
    std::string key_with_null("a\0b", 3);
    std::string different_key("a\0c", 3);
    sketch.update(key_with_null, 3);
    sketch.update(different_key, 1);
    EXPECT_EQ(sketch.get_num_entries(), 2u);
    EXPECT_EQ(sketch.get_freq(key_with_null).estimate, 3u);
    EXPECT_EQ(sketch.get_freq(different_key).estimate, 1u);
}

TEST(ItemSketchSketch, EmptyStringKey) {
    ItemSketchSketch sketch;
    sketch.update("", 7);
    EXPECT_EQ(sketch.get_freq("").estimate, 7u);
}

// --------------------------------------------------------------------------
// Trim (compaction) tests
// --------------------------------------------------------------------------

TEST(ItemSketchSketch, TrimReducesEntries) {
    ItemSketchSketch sketch(8);
    for (int i = 0; i < 16; i++) {
        sketch.update(std::string(1, static_cast<char>('a' + i)));
    }
    // Misra-Gries guarantees the sketch retains at most max_map_size entries.
    EXPECT_LE(sketch.get_num_entries(), 8u);
    EXPECT_EQ(sketch.get_total_weight(), 16u);
}

TEST(ItemSketchSketch, FrequentItemSurvivesTrim) {
    ItemSketchSketch sketch(8);
    for (int i = 0; i < 100; i++) {
        sketch.update("hot");
    }
    for (int i = 0; i < 50; i++) {
        sketch.update(std::string(1, static_cast<char>('a' + i % 26)));
    }
    auto fe = sketch.get_freq("hot");
    EXPECT_GT(fe.estimate, 0u);
    EXPECT_GE(fe.upper_bound, 100u);
}

// --------------------------------------------------------------------------
// TopK tests
// --------------------------------------------------------------------------

TEST(ItemSketchSketch, TopKEmpty) {
    ItemSketchSketch sketch;
    auto results = sketch.get_top_k(5);
    EXPECT_TRUE(results.empty());
}

TEST(ItemSketchSketch, TopKBasic) {
    ItemSketchSketch sketch(64);
    sketch.update("hot", 10);
    sketch.update("warm", 5);
    sketch.update("cold", 1);
    auto results = sketch.get_top_k(2);
    EXPECT_EQ(results.size(), 2u);
    EXPECT_EQ(results[0].item, "hot");
    EXPECT_EQ(results[0].estimate, 10u);
    EXPECT_EQ(results[1].item, "warm");
    EXPECT_EQ(results[1].estimate, 5u);
}

TEST(ItemSketchSketch, TopKMoreThanEntries) {
    ItemSketchSketch sketch(64);
    sketch.update("a", 3);
    sketch.update("b", 1);
    auto results = sketch.get_top_k(100);
    EXPECT_EQ(results.size(), 2u);
}

// --------------------------------------------------------------------------
// Freq tests
// --------------------------------------------------------------------------

TEST(ItemSketchSketch, FreqNonexistentItem) {
    ItemSketchSketch sketch(64);
    sketch.update("a", 5);
    auto fe = sketch.get_freq("nonexistent");
    EXPECT_EQ(fe.estimate, 0u);
    EXPECT_EQ(fe.lower_bound, 0u);
}

// --------------------------------------------------------------------------
// Merge tests
// --------------------------------------------------------------------------

TEST(ItemSketchSketch, MergeEmpty) {
    ItemSketchSketch a(64);
    a.update("x", 5);
    ItemSketchSketch b(64);
    a.merge(b);
    EXPECT_EQ(a.get_total_weight(), 5u);
    EXPECT_EQ(a.get_freq("x").estimate, 5u);
}

TEST(ItemSketchSketch, MergeBasic) {
    ItemSketchSketch a(64);
    a.update("x", 5);
    a.update("y", 3);

    ItemSketchSketch b(64);
    b.update("x", 2);
    b.update("z", 4);

    a.merge(b);
    EXPECT_EQ(a.get_total_weight(), 14u);
    EXPECT_EQ(a.get_freq("x").estimate, 7u);
    EXPECT_EQ(a.get_freq("y").estimate, 3u);
    EXPECT_EQ(a.get_freq("z").estimate, 4u);
}

// --------------------------------------------------------------------------
// Serialization tests
// --------------------------------------------------------------------------

TEST(ItemSketchSketch, SerializeEmpty) {
    ItemSketchSketch sketch(64);
    auto bytes = sketch.serialize();
    EXPECT_GT(bytes.size(), 0u);
    auto restored = ItemSketchSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_TRUE(restored.is_empty());
}

TEST(ItemSketchSketch, SerializeRoundTrip) {
    ItemSketchSketch sketch(32);
    sketch.update("hello", 10);
    sketch.update("world", 7);
    sketch.update("", 3);

    auto bytes = sketch.serialize();
    auto restored = ItemSketchSketch::deserialize(bytes.data(), bytes.size());

    EXPECT_EQ(restored.get_total_weight(), 20u);
    EXPECT_EQ(restored.get_num_entries(), 3u);
    EXPECT_EQ(restored.get_freq("hello").estimate, 10u);
    EXPECT_EQ(restored.get_freq("world").estimate, 7u);
    EXPECT_EQ(restored.get_freq("").estimate, 3u);
}

TEST(ItemSketchSketch, SerializeBinaryKey) {
    ItemSketchSketch sketch(32);
    std::string binary("\x00\x01\x02\xff", 4);
    sketch.update(binary, 13);

    auto bytes = sketch.serialize();
    auto restored = ItemSketchSketch::deserialize(bytes.data(), bytes.size());

    EXPECT_EQ(restored.get_freq(binary).estimate, 13u);
}

TEST(ItemSketchSketch, DeserializeInvalidMagic) {
    std::vector<uint8_t> bad(20, 0);
    bad[0] = 0xFF;
    EXPECT_THROW(ItemSketchSketch::deserialize(bad.data(), bad.size()),
                 std::exception);
}

TEST(ItemSketchSketch, DeserializeTooShort) {
    std::vector<uint8_t> bad(5, 0);
    EXPECT_THROW(ItemSketchSketch::deserialize(bad.data(), bad.size()),
                 std::exception);
}

TEST(ItemSketchSketch, DeserializeNullptr) {
    EXPECT_THROW(ItemSketchSketch::deserialize(nullptr, 0), std::exception);
}
