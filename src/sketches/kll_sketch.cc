#include "sketches/kll_sketch.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "kll_sketch.hpp"

namespace datasketches {

const uint8_t KllSketch::DEFAULT_LG_K;
const uint8_t KllSketch::MIN_LG_K;
const uint8_t KllSketch::MAX_LG_K;

uint16_t KllSketch::lg_k_to_k(uint8_t lg_k) {
    uint32_t k = 1U << lg_k;
    if (k < ::datasketches::kll_constants::MIN_K) k = ::datasketches::kll_constants::MIN_K;
    if (k > ::datasketches::kll_constants::MAX_K) k = ::datasketches::kll_constants::MAX_K;
    return static_cast<uint16_t>(k);
}

KllSketch::KllSketch(uint8_t lg_k)
    : impl_(new ::datasketches::kll_sketch<double>(lg_k_to_k(lg_k))), lg_k_(lg_k) {}

KllSketch::KllSketch(const KllSketch& other)
    : impl_(new ::datasketches::kll_sketch<double>(*other.impl_)), lg_k_(other.lg_k_) {}

KllSketch::KllSketch(KllSketch&& other) noexcept = default;

KllSketch& KllSketch::operator=(const KllSketch& other) {
    if (this != &other) {
        impl_.reset(new ::datasketches::kll_sketch<double>(*other.impl_));
        lg_k_ = other.lg_k_;
    }
    return *this;
}

KllSketch& KllSketch::operator=(KllSketch&& other) noexcept = default;

KllSketch::~KllSketch() = default;

void KllSketch::update(double value) { impl_->update(value); }

void KllSketch::merge(const KllSketch& other) { impl_->merge(*other.impl_); }

bool KllSketch::is_empty() const { return impl_->is_empty(); }
uint8_t KllSketch::get_lg_k() const { return lg_k_; }

uint32_t KllSketch::get_n() const {
    return static_cast<uint32_t>(impl_->get_n());
}

double KllSketch::get_quantile(double rank) const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_quantile(rank);
}

double KllSketch::get_rank(double value) const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_rank(value);
}

double KllSketch::get_min_value() const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_min_item();
}

double KllSketch::get_max_value() const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_max_item();
}

size_t KllSketch::get_serialized_size_bytes() const {
    return impl_->get_serialized_size_bytes();
}

std::vector<uint8_t> KllSketch::serialize() const {
    auto bytes = impl_->serialize();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

KllSketch KllSketch::deserialize(const uint8_t* data, size_t len) {
    auto official = ::datasketches::kll_sketch<double>::deserialize(data, len);
    uint16_t k = official.get_k();
    uint8_t lg_k = DEFAULT_LG_K;
    for (uint8_t i = MIN_LG_K; i <= MAX_LG_K; ++i) {
        if (lg_k_to_k(i) == k) { lg_k = i; break; }
    }
    KllSketch out(lg_k);
    *out.impl_ = std::move(official);
    return out;
}

}  // namespace datasketches
