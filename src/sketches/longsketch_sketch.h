#ifndef VALKEY_DATASKETCHES_LONGSKETCH_SKETCH_H_
#define VALKEY_DATASKETCHES_LONGSKETCH_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "frequent_items_sketch.hpp"

namespace datasketches {

/**
 * Frequent Items sketch for int64 keys (Misra-Gries algorithm).
 *
 * Delegates to the official frequent_items_sketch<int64_t> implementation.
 * The wrapper preserves the existing max_map_size API: the value is rounded
 * up to the nearest power of two and translated to lg_max_map_size before
 * being passed to the official builder.
 */
class LongSketchSketch {
 public:
    static const uint32_t DEFAULT_MAX_MAP_SIZE = 64;
    static const uint32_t MIN_MAX_MAP_SIZE = 8;
    static const uint32_t MAX_MAX_MAP_SIZE = 65536;

    explicit LongSketchSketch(uint32_t max_map_size = DEFAULT_MAX_MAP_SIZE);
    LongSketchSketch(const LongSketchSketch& other);
    LongSketchSketch(LongSketchSketch&& other) noexcept;
    LongSketchSketch& operator=(const LongSketchSketch& other);
    LongSketchSketch& operator=(LongSketchSketch&& other) noexcept;
    ~LongSketchSketch();

    void update(int64_t value, uint64_t weight = 1);
    void merge(const LongSketchSketch& other);

    struct FreqEstimate {
        int64_t value;
        uint64_t estimate;
        uint64_t lower_bound;
        uint64_t upper_bound;
    };

    std::vector<FreqEstimate> get_top_k(uint32_t k) const;
    FreqEstimate get_freq(int64_t item) const;

    uint32_t get_max_map_size() const { return max_map_size_; }
    uint64_t get_total_weight() const;
    uint32_t get_num_entries() const;
    uint64_t get_offset() const;
    bool is_empty() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static LongSketchSketch deserialize(const uint8_t* data, size_t len);

 private:
    using impl_t = ::datasketches::frequent_items_sketch<int64_t, uint64_t>;

    static uint8_t to_lg_max_map_size(uint32_t max_map_size);

    std::unique_ptr<impl_t> impl_;
    uint32_t max_map_size_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_LONGSKETCH_SKETCH_H_
