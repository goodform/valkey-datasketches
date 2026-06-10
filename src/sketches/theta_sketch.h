#ifndef VALKEY_DATASKETCHES_THETA_SKETCH_H_
#define VALKEY_DATASKETCHES_THETA_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "theta_sketch.hpp"

namespace datasketches {

/**
 * Wrapper around the apache/datasketches-cpp Theta sketch.
 * Internally holds either an update_theta_sketch (mutable) or a
 * compact_theta_sketch (immutable). Set operations and deserialize
 * yield the compact form; calling update() on a compact instance
 * throws std::runtime_error.
 */
class ThetaSketch {
 public:
    static const uint8_t DEFAULT_LG_K = 12;
    static const uint8_t MIN_LG_K = 5;
    static const uint8_t MAX_LG_K = 26;
    static const uint64_t DEFAULT_SEED = 9001;

    explicit ThetaSketch(uint8_t lg_k = DEFAULT_LG_K, uint64_t seed = DEFAULT_SEED);
    ThetaSketch(const ThetaSketch& other);
    ThetaSketch(ThetaSketch&& other) noexcept;
    ThetaSketch& operator=(const ThetaSketch& other);
    ThetaSketch& operator=(ThetaSketch&& other) noexcept;
    ~ThetaSketch();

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
    double get_theta_double() const;
    uint32_t get_num_retained() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static ThetaSketch deserialize(const uint8_t* data, size_t len);

    // Internal accessors used by ThetaUnion / ThetaIntersection / ThetaAnotB.
    const ::datasketches::update_theta_sketch* update_impl() const { return update_.get(); }
    const ::datasketches::compact_theta_sketch* compact_impl() const { return compact_.get(); }

    static ThetaSketch from_compact(::datasketches::compact_theta_sketch&& c, uint8_t lg_k);

 private:
    std::unique_ptr<::datasketches::update_theta_sketch> update_;
    std::unique_ptr<::datasketches::compact_theta_sketch> compact_;
    uint8_t lg_k_;
    uint64_t seed_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_THETA_SKETCH_H_
