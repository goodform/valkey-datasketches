#ifndef VALKEY_DATASKETCHES_COUNTMIN_SKETCH_H_
#define VALKEY_DATASKETCHES_COUNTMIN_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "count_min.hpp"

namespace datasketches {

/**
 * CountMin sketch for binary-safe string keys.
 *
 * Delegates to the official count_min_sketch<uint64_t> implementation. The
 * wrapper preserves the existing width / depth API, the project-wide hash
 * seed (9001), and the SKETCH.CMS.* command surface.
 */
class CountMinSketch {
 public:
    static const uint32_t DEFAULT_WIDTH = 2048;
    static const uint32_t MIN_WIDTH = 16;
    static const uint32_t MAX_WIDTH = 1u << 26;
    static const uint32_t DEFAULT_DEPTH = 5;
    static const uint32_t MIN_DEPTH = 1;
    static const uint32_t MAX_DEPTH = 32;
    static const uint64_t SEED = 9001;

    explicit CountMinSketch(uint32_t width = DEFAULT_WIDTH, uint32_t depth = DEFAULT_DEPTH);
    CountMinSketch(const CountMinSketch& other);
    CountMinSketch(CountMinSketch&& other) noexcept;
    CountMinSketch& operator=(const CountMinSketch& other);
    CountMinSketch& operator=(CountMinSketch&& other) noexcept;
    ~CountMinSketch();

    void update(const char* key, size_t len, uint64_t weight = 1);
    void merge(const CountMinSketch& other);
    uint64_t get_estimate(const char* key, size_t len) const;

    uint32_t get_width() const { return width_; }
    uint32_t get_depth() const { return depth_; }
    uint64_t get_total_weight() const;
    bool is_empty() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static CountMinSketch deserialize(const uint8_t* data, size_t len);

 private:
    using impl_t = ::datasketches::count_min_sketch<uint64_t>;

    std::unique_ptr<impl_t> impl_;
    uint32_t width_;
    uint32_t depth_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_COUNTMIN_SKETCH_H_
