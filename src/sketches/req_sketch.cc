#include "sketches/req_sketch.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

#include "req_sketch.hpp"

namespace datasketches {

const uint16_t ReqSketch::DEFAULT_K;
const uint16_t ReqSketch::MIN_K;
const uint16_t ReqSketch::MAX_K;

ReqSketch::ReqSketch(uint16_t k) : impl_(), k_(k) {
    if (k < MIN_K || k > MAX_K) {
        throw std::invalid_argument("k must be between MIN_K and MAX_K");
    }
    impl_.reset(new ::datasketches::req_sketch<double>(k));
}

ReqSketch::ReqSketch(const ReqSketch& other)
    : impl_(new ::datasketches::req_sketch<double>(*other.impl_)), k_(other.k_) {}

ReqSketch::ReqSketch(ReqSketch&& other) noexcept = default;

ReqSketch& ReqSketch::operator=(const ReqSketch& other) {
    if (this != &other) {
        impl_.reset(new ::datasketches::req_sketch<double>(*other.impl_));
        k_ = other.k_;
    }
    return *this;
}

ReqSketch& ReqSketch::operator=(ReqSketch&& other) noexcept = default;

ReqSketch::~ReqSketch() = default;

void ReqSketch::update(double value) { impl_->update(value); }

void ReqSketch::merge(const ReqSketch& other) { impl_->merge(*other.impl_); }

bool ReqSketch::is_empty() const { return impl_->is_empty(); }
uint16_t ReqSketch::get_k() const { return k_; }
uint64_t ReqSketch::get_n() const { return impl_->get_n(); }

double ReqSketch::get_quantile(double rank) const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_quantile(rank);
}

double ReqSketch::get_rank(double value) const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_rank(value);
}

double ReqSketch::get_min_value() const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_min_item();
}

double ReqSketch::get_max_value() const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_max_item();
}

size_t ReqSketch::get_serialized_size_bytes() const {
    return impl_->get_serialized_size_bytes();
}

std::vector<uint8_t> ReqSketch::serialize() const {
    auto bytes = impl_->serialize();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

ReqSketch ReqSketch::deserialize(const uint8_t* data, size_t len) {
    auto official = ::datasketches::req_sketch<double>::deserialize(data, len);
    uint16_t k = official.get_k();
    if (k < MIN_K) k = MIN_K;
    if (k > MAX_K) k = MAX_K;
    ReqSketch out(k);
    *out.impl_ = std::move(official);
    return out;
}

}  // namespace datasketches
