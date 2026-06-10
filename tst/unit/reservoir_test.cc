#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "sketches/reservoir_sketch.h"

using datasketches::ReservoirSketch;

TEST(ReservoirSketch, DefaultConstructorIsEmpty) {
    ReservoirSketch sketch;
    EXPECT_TRUE(sketch.is_empty());
    EXPECT_EQ(sketch.get_n(), 0u);
    EXPECT_EQ(sketch.get_num_samples(), 0u);
    EXPECT_EQ(sketch.get_k(), ReservoirSketch::DEFAULT_K);
}

TEST(ReservoirSketch, CustomKConstructor) {
    ReservoirSketch sketch(50);
    EXPECT_TRUE(sketch.is_empty());
    EXPECT_EQ(sketch.get_k(), 50u);
}

TEST(ReservoirSketch, UpdateUnderCapacityKeepsAll) {
    ReservoirSketch sketch(10);
    for (int i = 0; i < 5; i++) {
        std::string s = "item" + std::to_string(i);
        sketch.update(s.data(), s.size());
    }
    EXPECT_FALSE(sketch.is_empty());
    EXPECT_EQ(sketch.get_n(), 5u);
    EXPECT_EQ(sketch.get_num_samples(), 5u);
}

TEST(ReservoirSketch, UpdateAtCapacityFillsExactly) {
    ReservoirSketch sketch(10);
    for (int i = 0; i < 10; i++) {
        std::string s = "item" + std::to_string(i);
        sketch.update(s.data(), s.size());
    }
    EXPECT_EQ(sketch.get_n(), 10u);
    EXPECT_EQ(sketch.get_num_samples(), 10u);
}

TEST(ReservoirSketch, UpdateOverCapacityStaysAtK) {
    ReservoirSketch sketch(10);
    for (int i = 0; i < 1000; i++) {
        std::string s = "item" + std::to_string(i);
        sketch.update(s.data(), s.size());
    }
    EXPECT_EQ(sketch.get_n(), 1000u);
    EXPECT_EQ(sketch.get_num_samples(), 10u);
}

TEST(ReservoirSketch, BinarySafeItems) {
    ReservoirSketch sketch(5);
    const char zeros[3] = {0, 0, 0};
    sketch.update(zeros, 3);
    EXPECT_EQ(sketch.get_num_samples(), 1u);
    EXPECT_EQ(sketch.get_n(), 1u);
}

TEST(ReservoirSketch, SampleZeroReturnsEmpty) {
    ReservoirSketch sketch(10);
    sketch.update("a", 1);
    EXPECT_TRUE(sketch.sample(0).empty());
}

TEST(ReservoirSketch, SampleAllReturnsAll) {
    ReservoirSketch sketch(10);
    for (int i = 0; i < 5; i++) {
        std::string s = "item" + std::to_string(i);
        sketch.update(s.data(), s.size());
    }
    auto out = sketch.sample(100);  // n > num_samples
    EXPECT_EQ(out.size(), 5u);
}

TEST(ReservoirSketch, SamplePartialReturnsRequestedCount) {
    ReservoirSketch sketch(100);
    for (int i = 0; i < 100; i++) {
        std::string s = "item" + std::to_string(i);
        sketch.update(s.data(), s.size());
    }
    auto out = sketch.sample(7);
    EXPECT_EQ(out.size(), 7u);
}

TEST(ReservoirSketch, SamplePartialReturnsDistinctItems) {
    ReservoirSketch sketch(100);
    for (int i = 0; i < 100; i++) {
        std::string s = "item" + std::to_string(i);
        sketch.update(s.data(), s.size());
    }
    auto out = sketch.sample(40);
    ASSERT_EQ(out.size(), 40u);
    // All returned items must be distinct (sampling without replacement).
    std::set<std::string> uniq(out.begin(), out.end());
    EXPECT_EQ(uniq.size(), 40u);
    // Every returned item must be one of the reservoir items.
    for (const auto& s : out) {
        EXPECT_EQ(s.rfind("item", 0), 0u);
    }
}

TEST(ReservoirSketch, SampleSpreadsAcrossReservoir) {
    // Aggregate many partial samples drawn from distinct reservoir states.
    // Each sketch with a different n produces a different deterministic
    // local RNG seed, so the union of selected indices should cover a wide
    // range of the reservoir rather than clustering at the start.
    std::set<int> selected;
    for (int extra = 0; extra < 50; extra++) {
        ReservoirSketch sketch(200);
        for (int i = 0; i < 200 + extra; i++) {
            std::string s = "item" + std::to_string(i);
            sketch.update(s.data(), s.size());
        }
        auto out = sketch.sample(20);
        for (const auto& s : out) {
            // recover stored item label; reservoir holds "itemX" strings
            selected.insert(std::stoi(s.substr(4)));
        }
    }
    // The selected labels should span a broad range, not just the first few.
    EXPECT_GT(selected.size(), 50u);
}

TEST(ReservoirSketch, UpdateProducesUniformSampleAcrossStream) {
    // Validate Algorithm R's k/n replacement probability: after streaming N
    // labeled items "0".."N-1" through a reservoir of size k, the surviving
    // items should be spread roughly uniformly across the whole [0, N) range
    // rather than clustering in any one region. Bucket the survivors into 10
    // equal ranges; each bucket's expected count is k/10. This is a single
    // deterministic run (fixed seed), so it is reproducible and non-flaky.
    const int k = 1000;
    const int total = 100000;     // 100x capacity -> heavy eviction pressure
    const int buckets = 10;
    const int bucket_size = total / buckets;   // 10000

    ReservoirSketch sketch(k);
    for (int i = 0; i < total; i++) {
        std::string s = std::to_string(i);
        sketch.update(s.data(), s.size());
    }
    auto out = sketch.sample(k);
    ASSERT_EQ(out.size(), static_cast<size_t>(k));

    int counts[buckets] = {0};
    for (const auto& s : out) {
        int idx = std::stoi(s);
        ASSERT_GE(idx, 0);
        ASSERT_LT(idx, total);
        counts[idx / bucket_size]++;
    }

    // Expected per bucket is k/buckets = 100. With a uniform sample the counts
    // concentrate around 100; allow a generous band to stay robust while still
    // failing if survivors clustered (e.g. all from the first items).
    const int expected = k / buckets;   // 100
    for (int b = 0; b < buckets; b++) {
        EXPECT_GT(counts[b], expected / 2)   // > 50
            << "bucket " << b << " underpopulated: " << counts[b];
        EXPECT_LT(counts[b], expected * 2)   // < 200
            << "bucket " << b << " overpopulated: " << counts[b];
    }
}

TEST(ReservoirSketch, SerializeEmptyRoundtrip) {
    ReservoirSketch sketch(50);
    auto bytes = sketch.serialize();
    EXPECT_EQ(bytes.size(), sketch.get_serialized_size_bytes());
    ReservoirSketch restored = ReservoirSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_EQ(restored.get_k(), 50u);
    EXPECT_EQ(restored.get_n(), 0u);
    EXPECT_EQ(restored.get_num_samples(), 0u);
}

TEST(ReservoirSketch, SerializeUnderCapacityRoundtrip) {
    ReservoirSketch sketch(10);
    for (int i = 0; i < 5; i++) {
        std::string s = "item" + std::to_string(i);
        sketch.update(s.data(), s.size());
    }
    auto bytes = sketch.serialize();
    ReservoirSketch restored = ReservoirSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_EQ(restored.get_k(), 10u);
    EXPECT_EQ(restored.get_n(), 5u);
    auto out = restored.sample(100);
    std::sort(out.begin(), out.end());
    ASSERT_EQ(out.size(), 5u);
    for (int i = 0; i < 5; i++) {
        EXPECT_EQ(out[i], "item" + std::to_string(i));
    }
}

TEST(ReservoirSketch, SerializeOverCapacityRoundtrip) {
    ReservoirSketch sketch(50);
    for (int i = 0; i < 1000; i++) {
        std::string s = "item" + std::to_string(i);
        sketch.update(s.data(), s.size());
    }
    auto bytes = sketch.serialize();
    ReservoirSketch restored = ReservoirSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_EQ(restored.get_k(), 50u);
    EXPECT_EQ(restored.get_n(), 1000u);
    EXPECT_EQ(restored.get_num_samples(), 50u);
}

TEST(ReservoirSketch, DeserializeRejectsBadMagic) {
    std::vector<uint8_t> bad = {0x00, 0x01, 0x00, 0x00, 0, 0, 0, 0,
                                 0, 0, 0, 0, 0, 0, 0, 0,
                                 0, 0, 0, 0};
    EXPECT_THROW(ReservoirSketch::deserialize(bad.data(), bad.size()), std::exception);
}

TEST(ReservoirSketch, DeserializeRejectsTruncated) {
    ReservoirSketch sketch(10);
    sketch.update("a", 1);
    auto bytes = sketch.serialize();
    bytes.pop_back();
    EXPECT_THROW(ReservoirSketch::deserialize(bytes.data(), bytes.size()), std::exception);
}

TEST(ReservoirSketch, DeserializeRejectsTooShort) {
    std::vector<uint8_t> tiny = {0x52, 0x01, 0x00, 0x00};
    EXPECT_THROW(ReservoirSketch::deserialize(tiny.data(), tiny.size()), std::exception);
}

TEST(ReservoirSketch, DeserializeRejectsBadVersion) {
    ReservoirSketch sketch(10);
    sketch.update("a", 1);
    auto bytes = sketch.serialize();
    bytes[1] = 99;  // corrupt version
    EXPECT_THROW(ReservoirSketch::deserialize(bytes.data(), bytes.size()),
                 std::exception);
}

TEST(ReservoirSketch, SerializeEmptyStringSampleRoundtrip) {
    ReservoirSketch sketch(5);
    sketch.update("", 0);          // empty item
    const char nul[2] = {0, 0};
    sketch.update(nul, 2);          // binary item with embedded NULs
    auto bytes = sketch.serialize();
    ReservoirSketch restored =
        ReservoirSketch::deserialize(bytes.data(), bytes.size());
    EXPECT_EQ(restored.get_n(), 2u);
    EXPECT_EQ(restored.get_num_samples(), 2u);
    auto out = restored.sample(100);
    ASSERT_EQ(out.size(), 2u);
    // One sample is empty, one is two NUL bytes (order is insertion order
    // since reservoir is under capacity).
    EXPECT_EQ(out[0].size(), 0u);
    EXPECT_EQ(out[1].size(), 2u);
    EXPECT_EQ(out[1], std::string(2, '\0'));
}
