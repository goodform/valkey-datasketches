#include "sketches/tdigest_sketch.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

#include "tdigest.hpp"

namespace datasketches {

const uint32_t TdigestSketch::DEFAULT_COMPRESSION;
const uint32_t TdigestSketch::MIN_COMPRESSION;
const uint32_t TdigestSketch::MAX_COMPRESSION;

TdigestSketch::TdigestSketch(uint32_t compression)
    : impl_(), compression_(compression) {
    if (compression < MIN_COMPRESSION || compression > MAX_COMPRESSION) {
        throw std::invalid_argument("compression out of range");
    }
    impl_.reset(new ::datasketches::tdigest<double>(static_cast<uint16_t>(compression)));
}

TdigestSketch::TdigestSketch(const TdigestSketch& other)
    : impl_(new ::datasketches::tdigest<double>(*other.impl_)), compression_(other.compression_) {}

TdigestSketch::TdigestSketch(TdigestSketch&& other) noexcept = default;

TdigestSketch& TdigestSketch::operator=(const TdigestSketch& other) {
    if (this != &other) {
        impl_.reset(new ::datasketches::tdigest<double>(*other.impl_));
        compression_ = other.compression_;
    }
    return *this;
}

TdigestSketch& TdigestSketch::operator=(TdigestSketch&& other) noexcept = default;

TdigestSketch::~TdigestSketch() = default;

void TdigestSketch::update(double value) { impl_->update(value); }

void TdigestSketch::merge(const TdigestSketch& other) { impl_->merge(*other.impl_); }

bool TdigestSketch::is_empty() const { return impl_->is_empty(); }
uint64_t TdigestSketch::get_n() const { return impl_->get_total_weight(); }

double TdigestSketch::get_quantile(double rank) const {
    if (rank < 0.0 || rank > 1.0) {
        throw std::invalid_argument("rank out of range");
    }
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_quantile(rank);
}

double TdigestSketch::get_min_value() const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_min_value();
}

double TdigestSketch::get_max_value() const {
    if (impl_->is_empty()) return std::numeric_limits<double>::quiet_NaN();
    return impl_->get_max_value();
}

size_t TdigestSketch::get_serialized_size_bytes() const {
    return impl_->get_serialized_size_bytes();
}

std::vector<uint8_t> TdigestSketch::serialize() const {
    typename ::datasketches::tdigest<double>::vector_bytes bytes = impl_->serialize();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

TdigestSketch TdigestSketch::deserialize(const uint8_t* data, size_t len) {
    ::datasketches::tdigest<double> loaded =
        ::datasketches::tdigest<double>::deserialize(data, len);
    uint32_t compression = static_cast<uint32_t>(loaded.get_k());
    if (compression < MIN_COMPRESSION) compression = MIN_COMPRESSION;
    if (compression > MAX_COMPRESSION) compression = MAX_COMPRESSION;
    TdigestSketch out(compression);
    *out.impl_ = std::move(loaded);
    return out;
}

}  // namespace datasketches
