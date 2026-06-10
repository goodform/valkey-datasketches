#include "sketches/countmin_sketch.h"

#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

#include "count_min.hpp"

namespace datasketches {

const uint32_t CountMinSketch::DEFAULT_WIDTH;
const uint32_t CountMinSketch::MIN_WIDTH;
const uint32_t CountMinSketch::MAX_WIDTH;
const uint32_t CountMinSketch::DEFAULT_DEPTH;
const uint32_t CountMinSketch::MIN_DEPTH;
const uint32_t CountMinSketch::MAX_DEPTH;
const uint64_t CountMinSketch::SEED;

namespace {

void validate_params(uint32_t width, uint32_t depth) {
    if (width < CountMinSketch::MIN_WIDTH || width > CountMinSketch::MAX_WIDTH) {
        throw std::invalid_argument("countmin: width out of range");
    }
    if (depth < CountMinSketch::MIN_DEPTH || depth > CountMinSketch::MAX_DEPTH) {
        throw std::invalid_argument("countmin: depth out of range");
    }
}

}  // namespace

CountMinSketch::CountMinSketch(uint32_t width, uint32_t depth)
    : impl_(), width_(width), depth_(depth) {
    validate_params(width, depth);
    impl_.reset(new impl_t(static_cast<uint8_t>(depth), width, SEED));
}

CountMinSketch::CountMinSketch(const CountMinSketch& other)
    : impl_(new impl_t(*other.impl_)), width_(other.width_), depth_(other.depth_) {}

CountMinSketch::CountMinSketch(CountMinSketch&& other) noexcept = default;

CountMinSketch& CountMinSketch::operator=(const CountMinSketch& other) {
    if (this != &other) {
        impl_.reset(new impl_t(*other.impl_));
        width_ = other.width_;
        depth_ = other.depth_;
    }
    return *this;
}

CountMinSketch& CountMinSketch::operator=(CountMinSketch&& other) noexcept = default;

CountMinSketch::~CountMinSketch() = default;

uint64_t CountMinSketch::get_total_weight() const { return impl_->get_total_weight(); }

bool CountMinSketch::is_empty() const { return impl_->is_empty(); }

void CountMinSketch::update(const char* key, size_t len, uint64_t weight) {
    if (weight == 0) return;
    impl_->update(static_cast<const void*>(key), len, weight);
}

uint64_t CountMinSketch::get_estimate(const char* key, size_t len) const {
    return impl_->get_estimate(static_cast<const void*>(key), len);
}

void CountMinSketch::merge(const CountMinSketch& other) {
    if (width_ != other.width_ || depth_ != other.depth_) {
        throw std::invalid_argument("countmin: incompatible dimensions for merge");
    }
    if (this == &other) return;
    impl_->merge(*other.impl_);
}

size_t CountMinSketch::get_serialized_size_bytes() const {
    return impl_->get_serialized_size_bytes();
}

std::vector<uint8_t> CountMinSketch::serialize() const {
    typename impl_t::vector_bytes bytes = impl_->serialize();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

CountMinSketch CountMinSketch::deserialize(const uint8_t* data, size_t len) {
    if (data == nullptr || len == 0) {
        throw std::invalid_argument("countmin: input too short");
    }
    impl_t loaded = impl_t::deserialize(data, len, SEED);
    uint32_t width = loaded.get_num_buckets();
    uint32_t depth = loaded.get_num_hashes();
    validate_params(width, depth);

    CountMinSketch out(width, depth);
    *out.impl_ = std::move(loaded);
    return out;
}

}  // namespace datasketches
