#include "sketches/varopt_sketch.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "var_opt_sketch.hpp"
#include "var_opt_union.hpp"

namespace datasketches {

const uint32_t VaroptSketch::DEFAULT_CAPACITY;
const uint32_t VaroptSketch::MIN_CAPACITY;
const uint32_t VaroptSketch::MAX_CAPACITY;

namespace {

void validate_capacity(uint32_t capacity) {
    if (capacity < VaroptSketch::MIN_CAPACITY || capacity > VaroptSketch::MAX_CAPACITY) {
        throw std::invalid_argument("varopt: capacity out of range");
    }
}

}  // namespace

VaroptSketch::VaroptSketch(uint32_t capacity) : impl_() {
    validate_capacity(capacity);
    impl_.reset(new impl_t(capacity));
}

VaroptSketch::VaroptSketch(const VaroptSketch& other)
    : impl_(new impl_t(*other.impl_)) {}

VaroptSketch::VaroptSketch(VaroptSketch&& other) noexcept = default;

VaroptSketch& VaroptSketch::operator=(const VaroptSketch& other) {
    if (this != &other) {
        impl_.reset(new impl_t(*other.impl_));
    }
    return *this;
}

VaroptSketch& VaroptSketch::operator=(VaroptSketch&& other) noexcept = default;

VaroptSketch::~VaroptSketch() = default;

uint32_t VaroptSketch::get_capacity() const { return impl_->get_k(); }

uint64_t VaroptSketch::get_n() const { return impl_->get_n(); }

double VaroptSketch::get_total_weight() const {
    return impl_->estimate_subset_sum([](const std::string&) { return true; })
        .total_sketch_weight;
}

uint32_t VaroptSketch::get_num_samples() const { return impl_->get_num_samples(); }

bool VaroptSketch::is_empty() const { return impl_->is_empty(); }

void VaroptSketch::update(const std::string& item, double weight) {
    if (!(weight > 0.0)) {
        throw std::invalid_argument("varopt: weight must be positive");
    }
    impl_->update(item, weight);
}

void VaroptSketch::merge(const VaroptSketch& other) {
    ::datasketches::var_opt_union<std::string> u(impl_->get_k());
    u.update(*impl_);
    u.update(*other.impl_);
    impl_t merged = u.get_result();
    *impl_ = std::move(merged);
}

std::vector<std::string> VaroptSketch::sample(uint32_t n) const {
    if (n == 0 || impl_->is_empty()) return std::vector<std::string>();
    std::vector<std::string> out;
    out.reserve(impl_->get_num_samples());
    for (impl_t::const_iterator it = impl_->begin(); it != impl_->end(); ++it) {
        out.push_back((*it).first);
        if (out.size() >= n) break;
    }
    return out;
}

size_t VaroptSketch::get_serialized_size_bytes() const {
    return impl_->get_serialized_size_bytes();
}

std::vector<uint8_t> VaroptSketch::serialize() const {
    impl_t::vector_bytes bytes = impl_->serialize();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

VaroptSketch VaroptSketch::deserialize(const uint8_t* data, size_t len) {
    if (data == nullptr || len == 0) {
        throw std::invalid_argument("varopt: input too short");
    }
    impl_t loaded = impl_t::deserialize(data, len);
    uint32_t capacity = loaded.get_k();
    if (capacity < MIN_CAPACITY || capacity > MAX_CAPACITY) {
        throw std::invalid_argument("varopt: deserialized capacity out of range");
    }
    VaroptSketch out(capacity);
    *out.impl_ = std::move(loaded);
    return out;
}

}  // namespace datasketches
