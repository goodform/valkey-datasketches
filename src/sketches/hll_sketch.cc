#include "sketches/hll_sketch.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "hll.hpp"

namespace datasketches {

const uint8_t HllSketch::DEFAULT_LG_K;
const uint8_t HllSketch::MIN_LG_K;
const uint8_t HllSketch::MAX_LG_K;
const uint64_t HllSketch::DEFAULT_SEED;

HllSketch::HllSketch(uint8_t lg_k, uint64_t seed)
    : impl_(lg_k, ::datasketches::HLL_8), lg_k_(lg_k), seed_(seed) {
    if (lg_k < MIN_LG_K || lg_k > MAX_LG_K) {
        throw std::invalid_argument("lg_k must be between 4 and 21");
    }
}

HllSketch::HllSketch(::datasketches::hll_sketch&& impl)
    : impl_(std::move(impl)), lg_k_(impl_.get_lg_config_k()), seed_(DEFAULT_SEED) {}

bool HllSketch::is_empty() const { return impl_.is_empty(); }
uint8_t HllSketch::get_lg_k() const { return lg_k_; }
uint64_t HllSketch::get_seed() const { return seed_; }

size_t HllSketch::get_num_registers() const {
    return static_cast<size_t>(1ULL << lg_k_);
}

void HllSketch::update(const char* data, size_t len) {
    impl_.update(data, len);
}

void HllSketch::update(const std::string& item) {
    impl_.update(item);
}

double HllSketch::get_estimate() const {
    return impl_.get_estimate();
}

void HllSketch::merge(const HllSketch& other) {
    if (other.lg_k_ != lg_k_) {
        throw std::invalid_argument("merge requires identical lg_k");
    }
    ::datasketches::hll_union u(lg_k_);
    u.update(impl_);
    u.update(other.impl_);
    impl_ = u.get_result(::datasketches::HLL_8);
}

size_t HllSketch::get_serialized_size_bytes() const {
    return impl_.serialize_compact().size();
}

std::vector<uint8_t> HllSketch::serialize() const {
    auto bytes = impl_.serialize_compact();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

HllSketch HllSketch::deserialize(const uint8_t* data, size_t len) {
    auto official = ::datasketches::hll_sketch::deserialize(data, len);
    return HllSketch(std::move(official));
}

}  // namespace datasketches
