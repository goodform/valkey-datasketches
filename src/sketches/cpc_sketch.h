#ifndef VALKEY_DATASKETCHES_CPC_SKETCH_H_
#define VALKEY_DATASKETCHES_CPC_SKETCH_H_

#include <cstdint>
#include <string>
#include <vector>

#include "cpc_sketch.hpp"

namespace datasketches {

/**
 * CPC (Compressed Probabilistic Counting) Sketch wrapper.
 *
 * Delegates to apache/datasketches-cpp cpc_sketch. The wrapper preserves the
 * public API used by the command layer; serialization produces the upstream
 * standard format.
 */
class CpcSketch {
 public:
    static const uint8_t DEFAULT_LG_K = 11;
    static const uint8_t MIN_LG_K = 4;
    static const uint8_t MAX_LG_K = 26;
    static const uint64_t DEFAULT_SEED = 9001;

    explicit CpcSketch(uint8_t lg_k = DEFAULT_LG_K, uint64_t seed = DEFAULT_SEED);

    void update(const char* data, size_t len);
    void update(const std::string& item);
    void update(uint64_t item);
    void update(int64_t item);

    double get_estimate() const;
    double get_lower_bound(unsigned kappa) const;
    double get_upper_bound(unsigned kappa) const;

    bool is_empty() const;
    uint8_t get_lg_k() const;
    uint64_t get_seed() const;
    uint32_t get_num_coupons() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static CpcSketch deserialize(const uint8_t* data, size_t len);

    // Internal accessor for CpcUnion bridging (not exposed to command layer)
    const ::datasketches::cpc_sketch& impl() const { return impl_; }
    ::datasketches::cpc_sketch& impl() { return impl_; }

 private:
    ::datasketches::cpc_sketch impl_;
    uint8_t lg_k_;
    uint64_t seed_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_CPC_SKETCH_H_
