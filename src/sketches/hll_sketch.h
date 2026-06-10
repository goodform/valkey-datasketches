#ifndef VALKEY_DATASKETCHES_HLL_SKETCH_H_
#define VALKEY_DATASKETCHES_HLL_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "hll.hpp"

namespace datasketches {

/**
 * Wrapper around the apache/datasketches-cpp HLL sketch (HLL_8 target).
 * Public API is kept stable so the SKETCH.HLL.* command layer is
 * untouched. The `seed` parameter is preserved for backward source
 * compatibility but the upstream library uses a fixed internal seed.
 */
class HllSketch {
 public:
    static const uint8_t DEFAULT_LG_K = 11;
    static const uint8_t MIN_LG_K = 4;
    static const uint8_t MAX_LG_K = 21;
    static const uint64_t DEFAULT_SEED = 9001;

    explicit HllSketch(uint8_t lg_k = DEFAULT_LG_K, uint64_t seed = DEFAULT_SEED);

    void update(const char* data, size_t len);
    void update(const std::string& item);

    double get_estimate() const;

    void merge(const HllSketch& other);

    bool is_empty() const;
    uint8_t get_lg_k() const;
    uint64_t get_seed() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static HllSketch deserialize(const uint8_t* data, size_t len);

    size_t get_num_registers() const;

 private:
    explicit HllSketch(::datasketches::hll_sketch&& impl);

    ::datasketches::hll_sketch impl_;
    uint8_t lg_k_;
    uint64_t seed_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_HLL_SKETCH_H_
