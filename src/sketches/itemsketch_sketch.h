#ifndef VALKEY_DATASKETCHES_ITEMSKETCH_SKETCH_H_
#define VALKEY_DATASKETCHES_ITEMSKETCH_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "frequent_items_sketch.hpp"

namespace datasketches {

/**
 * Frequent Items sketch for binary-safe string keys (Misra-Gries algorithm).
 *
 * Delegates to the official frequent_items_sketch<std::string> implementation.
 * The wrapper preserves the existing max_map_size API: the value is rounded
 * up to the nearest power of two and translated to lg_max_map_size before
 * being passed to the official builder.
 */
class ItemSketchSketch {
 public:
    static const uint32_t DEFAULT_MAX_MAP_SIZE = 64;
    static const uint32_t MIN_MAX_MAP_SIZE = 8;
    static const uint32_t MAX_MAX_MAP_SIZE = 65536;

    explicit ItemSketchSketch(uint32_t max_map_size = DEFAULT_MAX_MAP_SIZE);
    ItemSketchSketch(const ItemSketchSketch& other);
    ItemSketchSketch(ItemSketchSketch&& other) noexcept;
    ItemSketchSketch& operator=(const ItemSketchSketch& other);
    ItemSketchSketch& operator=(ItemSketchSketch&& other) noexcept;
    ~ItemSketchSketch();

    void update(const std::string& item, uint64_t weight = 1);
    void merge(const ItemSketchSketch& other);

    struct FreqEstimate {
        std::string item;
        uint64_t estimate;
        uint64_t lower_bound;
        uint64_t upper_bound;
    };

    std::vector<FreqEstimate> get_top_k(uint32_t k) const;
    FreqEstimate get_freq(const std::string& item) const;

    uint32_t get_max_map_size() const { return max_map_size_; }
    uint64_t get_total_weight() const;
    uint32_t get_num_entries() const;
    uint64_t get_offset() const;
    bool is_empty() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static ItemSketchSketch deserialize(const uint8_t* data, size_t len);

 private:
    using impl_t = ::datasketches::frequent_items_sketch<std::string, uint64_t>;

    static uint8_t to_lg_max_map_size(uint32_t max_map_size);

    std::unique_ptr<impl_t> impl_;
    uint32_t max_map_size_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_ITEMSKETCH_SKETCH_H_
