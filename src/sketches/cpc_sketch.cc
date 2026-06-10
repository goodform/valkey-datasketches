#include "sketches/cpc_sketch.h"

#include <cpc_sketch.hpp>

namespace datasketches {

CpcSketch::CpcSketch(uint8_t lg_k, uint64_t seed)
    : impl_(lg_k, seed), lg_k_(lg_k), seed_(seed) {}

void CpcSketch::update(const char* data, size_t len) {
    impl_.update(data, len);
}

void CpcSketch::update(const std::string& item) {
    impl_.update(item);
}

void CpcSketch::update(uint64_t item) { impl_.update(item); }

void CpcSketch::update(int64_t item) { impl_.update(item); }

double CpcSketch::get_estimate() const { return impl_.get_estimate(); }

double CpcSketch::get_lower_bound(unsigned kappa) const {
    return impl_.get_lower_bound(kappa);
}

double CpcSketch::get_upper_bound(unsigned kappa) const {
    return impl_.get_upper_bound(kappa);
}

bool CpcSketch::is_empty() const { return impl_.is_empty(); }

uint8_t CpcSketch::get_lg_k() const { return lg_k_; }

uint64_t CpcSketch::get_seed() const { return seed_; }

uint32_t CpcSketch::get_num_coupons() const {
    return impl_.get_num_coupons();
}

size_t CpcSketch::get_serialized_size_bytes() const {
    return impl_.serialize().size();
}

std::vector<uint8_t> CpcSketch::serialize() const {
    auto bytes = impl_.serialize();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

CpcSketch CpcSketch::deserialize(const uint8_t* data, size_t len) {
    auto official = ::datasketches::cpc_sketch::deserialize(data, len);
    CpcSketch out(official.get_lg_k(), DEFAULT_SEED);
    out.impl_ = std::move(official);
    return out;
}

}  // namespace datasketches
