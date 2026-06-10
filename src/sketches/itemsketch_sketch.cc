#include "sketches/itemsketch_sketch.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "frequent_items_sketch.hpp"

namespace datasketches {

const uint32_t ItemSketchSketch::DEFAULT_MAX_MAP_SIZE;
const uint32_t ItemSketchSketch::MIN_MAX_MAP_SIZE;
const uint32_t ItemSketchSketch::MAX_MAX_MAP_SIZE;

uint8_t ItemSketchSketch::to_lg_max_map_size(uint32_t max_map_size) {
    uint8_t lg = 0;
    uint32_t v = 1;
    while (v < max_map_size) {
        v <<= 1;
        ++lg;
    }
    if (lg < impl_t::LG_MIN_MAP_SIZE) lg = impl_t::LG_MIN_MAP_SIZE;
    return lg;
}

ItemSketchSketch::ItemSketchSketch(uint32_t max_map_size)
    : impl_(), max_map_size_(max_map_size) {
    if (max_map_size < MIN_MAX_MAP_SIZE || max_map_size > MAX_MAX_MAP_SIZE) {
        throw std::invalid_argument("max_map_size out of range");
    }
    impl_.reset(new impl_t(to_lg_max_map_size(max_map_size)));
}

ItemSketchSketch::ItemSketchSketch(const ItemSketchSketch& other)
    : impl_(new impl_t(*other.impl_)), max_map_size_(other.max_map_size_) {}

ItemSketchSketch::ItemSketchSketch(ItemSketchSketch&& other) noexcept = default;

ItemSketchSketch& ItemSketchSketch::operator=(const ItemSketchSketch& other) {
    if (this != &other) {
        impl_.reset(new impl_t(*other.impl_));
        max_map_size_ = other.max_map_size_;
    }
    return *this;
}

ItemSketchSketch& ItemSketchSketch::operator=(ItemSketchSketch&& other) noexcept = default;

ItemSketchSketch::~ItemSketchSketch() = default;

void ItemSketchSketch::update(const std::string& item, uint64_t weight) {
    if (weight == 0) return;
    impl_->update(item, weight);
}

void ItemSketchSketch::merge(const ItemSketchSketch& other) {
    impl_->merge(*other.impl_);
}

uint64_t ItemSketchSketch::get_total_weight() const { return impl_->get_total_weight(); }

uint32_t ItemSketchSketch::get_num_entries() const { return impl_->get_num_active_items(); }

uint64_t ItemSketchSketch::get_offset() const {
    // The wrapper exposes "offset" as the difference between the total weight
    // and the sum of weights retained in the sketch. The official library does
    // not expose this directly; derive it from get_estimate - get_lower_bound
    // for the highest-weighted item, falling back to 0 when the sketch is
    // empty.
    typename impl_t::vector_row rows =
        impl_->get_frequent_items(::datasketches::NO_FALSE_POSITIVES);
    uint64_t max_offset = 0;
    for (typename impl_t::vector_row::const_iterator it = rows.begin();
         it != rows.end(); ++it) {
        uint64_t off = it->get_upper_bound() - it->get_lower_bound();
        if (off > max_offset) max_offset = off;
    }
    return max_offset;
}

bool ItemSketchSketch::is_empty() const { return impl_->is_empty(); }

ItemSketchSketch::FreqEstimate ItemSketchSketch::get_freq(const std::string& item) const {
    FreqEstimate result;
    result.item = item;
    result.estimate = impl_->get_estimate(item);
    result.lower_bound = impl_->get_lower_bound(item);
    result.upper_bound = impl_->get_upper_bound(item);
    return result;
}

std::vector<ItemSketchSketch::FreqEstimate> ItemSketchSketch::get_top_k(uint32_t k) const {
    if (k == 0 || impl_->is_empty()) return std::vector<FreqEstimate>();

    typename impl_t::vector_row rows =
        impl_->get_frequent_items(::datasketches::NO_FALSE_POSITIVES);

    std::sort(rows.begin(), rows.end(),
              [](const typename impl_t::row& a, const typename impl_t::row& b) {
                  if (a.get_estimate() != b.get_estimate()) {
                      return a.get_estimate() > b.get_estimate();
                  }
                  return a.get_item() < b.get_item();
              });

    uint32_t count = (k < static_cast<uint32_t>(rows.size()))
                         ? k : static_cast<uint32_t>(rows.size());
    std::vector<FreqEstimate> result;
    result.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        FreqEstimate fe;
        fe.item = rows[i].get_item();
        fe.estimate = rows[i].get_estimate();
        fe.lower_bound = rows[i].get_lower_bound();
        fe.upper_bound = rows[i].get_upper_bound();
        result.push_back(fe);
    }
    return result;
}

size_t ItemSketchSketch::get_serialized_size_bytes() const {
    return impl_->get_serialized_size_bytes();
}

std::vector<uint8_t> ItemSketchSketch::serialize() const {
    typename impl_t::vector_bytes bytes = impl_->serialize();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

ItemSketchSketch ItemSketchSketch::deserialize(const uint8_t* data, size_t len) {
    if (data == nullptr || len == 0) {
        throw std::invalid_argument("itemsketch: input too short");
    }
    impl_t loaded = impl_t::deserialize(data, len);
    // The official binary format does not expose lg_max_map_size, so the
    // wrapper-level max_map_size resets to the default after a round trip.
    ItemSketchSketch out(DEFAULT_MAX_MAP_SIZE);
    *out.impl_ = std::move(loaded);
    return out;
}

}  // namespace datasketches
