#ifndef VALKEY_DATASKETCHES_TUPLE_SKETCH_H_
#define VALKEY_DATASKETCHES_TUPLE_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "tuple_sketch.hpp"

namespace datasketches {

class TupleSketch {
 public:
    static const uint8_t DEFAULT_LG_K = 12;
    static const uint8_t MIN_LG_K = 4;
    static const uint8_t MAX_LG_K = 21;
    static const uint64_t DEFAULT_SEED = 9001;

    struct sum_policy {
        double create() const { return 0.0; }
        void update(double& summary, double incoming) const { summary += incoming; }
    };

    using update_t = ::datasketches::update_tuple_sketch<double, double, sum_policy>;
    using compact_t = ::datasketches::compact_tuple_sketch<double>;

    explicit TupleSketch(uint8_t lg_k = DEFAULT_LG_K, uint64_t seed = DEFAULT_SEED);
    TupleSketch(const TupleSketch& other);
    TupleSketch(TupleSketch&& other) noexcept;
    TupleSketch& operator=(const TupleSketch& other);
    TupleSketch& operator=(TupleSketch&& other) noexcept;
    ~TupleSketch();

    void update(const std::string& item, double value);
    TupleSketch get_union(const TupleSketch& other) const;
    TupleSketch get_intersection(const TupleSketch& other) const;
    TupleSketch get_difference(const TupleSketch& other) const;

    uint8_t get_lg_k() const { return lg_k_; }
    uint64_t get_seed() const { return seed_; }
    double get_estimate() const;
    double get_est_sum() const;
    uint32_t get_num_entries() const;
    bool is_empty() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static TupleSketch deserialize(const uint8_t* data, size_t len);

 private:
    // Exactly one of update_/compact_ is engaged at a time.
    // update_ is used when the sketch is built up via update(); compact_ is
    // used when the sketch was loaded from serialized bytes (read-only).
    std::unique_ptr<update_t> update_;
    std::unique_ptr<compact_t> compact_;
    uint8_t lg_k_;
    uint64_t seed_;

    static uint8_t clamp_lg_k(uint8_t lg_k);
    compact_t to_compact() const;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_TUPLE_SKETCH_H_
