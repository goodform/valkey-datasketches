#ifndef VALKEY_DATASKETCHES_KLL_SKETCH_H_
#define VALKEY_DATASKETCHES_KLL_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "kll_sketch.hpp"

namespace datasketches {

class KllSketch {
 public:
    static const uint8_t DEFAULT_LG_K = 8;
    static const uint8_t MIN_LG_K = 4;
    static const uint8_t MAX_LG_K = 16;

    explicit KllSketch(uint8_t lg_k = DEFAULT_LG_K);
    KllSketch(const KllSketch& other);
    KllSketch(KllSketch&& other) noexcept;
    KllSketch& operator=(const KllSketch& other);
    KllSketch& operator=(KllSketch&& other) noexcept;
    ~KllSketch();

    void update(double value);
    void merge(const KllSketch& other);
    bool is_empty() const;
    uint8_t get_lg_k() const;
    uint32_t get_n() const;
    double get_quantile(double rank) const;
    double get_rank(double value) const;
    double get_min_value() const;
    double get_max_value() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static KllSketch deserialize(const uint8_t* data, size_t len);

    const ::datasketches::kll_sketch<double>& impl() const { return *impl_; }
    ::datasketches::kll_sketch<double>& impl() { return *impl_; }

 private:
    static uint16_t lg_k_to_k(uint8_t lg_k);

    std::unique_ptr<::datasketches::kll_sketch<double>> impl_;
    uint8_t lg_k_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_KLL_SKETCH_H_
