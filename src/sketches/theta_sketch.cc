#include "sketches/theta_sketch.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "theta_sketch.hpp"

namespace datasketches {

const uint8_t ThetaSketch::DEFAULT_LG_K;
const uint8_t ThetaSketch::MIN_LG_K;
const uint8_t ThetaSketch::MAX_LG_K;
const uint64_t ThetaSketch::DEFAULT_SEED;

namespace {

std::unique_ptr<::datasketches::update_theta_sketch> make_update(uint8_t lg_k, uint64_t seed) {
    auto built = ::datasketches::update_theta_sketch::builder()
        .set_lg_k(lg_k)
        .set_seed(seed)
        .build();
    return std::unique_ptr<::datasketches::update_theta_sketch>(
        new ::datasketches::update_theta_sketch(std::move(built)));
}

}  // namespace

ThetaSketch::ThetaSketch(uint8_t lg_k, uint64_t seed)
    : update_(make_update(lg_k, seed)), compact_(), lg_k_(lg_k), seed_(seed) {}

ThetaSketch::ThetaSketch(const ThetaSketch& other)
    : update_(), compact_(), lg_k_(other.lg_k_), seed_(other.seed_) {
    if (other.update_) {
        update_.reset(new ::datasketches::update_theta_sketch(*other.update_));
    }
    if (other.compact_) {
        compact_.reset(new ::datasketches::compact_theta_sketch(*other.compact_));
    }
}

ThetaSketch::ThetaSketch(ThetaSketch&& other) noexcept = default;

ThetaSketch& ThetaSketch::operator=(const ThetaSketch& other) {
    if (this != &other) {
        ThetaSketch tmp(other);
        *this = std::move(tmp);
    }
    return *this;
}

ThetaSketch& ThetaSketch::operator=(ThetaSketch&& other) noexcept = default;

ThetaSketch::~ThetaSketch() = default;

ThetaSketch ThetaSketch::from_compact(::datasketches::compact_theta_sketch&& c, uint8_t lg_k) {
    ThetaSketch out(lg_k);
    out.update_.reset();
    out.compact_.reset(new ::datasketches::compact_theta_sketch(std::move(c)));
    return out;
}

void ThetaSketch::update(const char* data, size_t len) {
    if (!update_) throw std::runtime_error("sketch is in compact (read-only) state");
    update_->update(data, len);
}

void ThetaSketch::update(const std::string& item) {
    if (!update_) throw std::runtime_error("sketch is in compact (read-only) state");
    update_->update(item);
}

void ThetaSketch::update(uint64_t item) {
    if (!update_) throw std::runtime_error("sketch is in compact (read-only) state");
    update_->update(item);
}

void ThetaSketch::update(int64_t item) {
    if (!update_) throw std::runtime_error("sketch is in compact (read-only) state");
    update_->update(item);
}

#define THETA_DELEGATE(METHOD)                  \
    if (update_) return update_->METHOD;        \
    return compact_->METHOD;

double ThetaSketch::get_estimate() const { THETA_DELEGATE(get_estimate()) }
double ThetaSketch::get_lower_bound(unsigned kappa) const { THETA_DELEGATE(get_lower_bound(kappa)) }
double ThetaSketch::get_upper_bound(unsigned kappa) const { THETA_DELEGATE(get_upper_bound(kappa)) }
bool ThetaSketch::is_empty() const { THETA_DELEGATE(is_empty()) }
double ThetaSketch::get_theta_double() const { THETA_DELEGATE(get_theta()) }
uint32_t ThetaSketch::get_num_retained() const { THETA_DELEGATE(get_num_retained()) }

#undef THETA_DELEGATE

uint8_t ThetaSketch::get_lg_k() const { return lg_k_; }
uint64_t ThetaSketch::get_seed() const { return seed_; }

std::vector<uint8_t> ThetaSketch::serialize() const {
    if (update_) {
        auto compact = update_->compact();
        auto bytes = compact.serialize();
        return std::vector<uint8_t>(bytes.begin(), bytes.end());
    }
    auto bytes = compact_->serialize();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

size_t ThetaSketch::get_serialized_size_bytes() const {
    return serialize().size();
}

ThetaSketch ThetaSketch::deserialize(const uint8_t* data, size_t len) {
    auto compact = ::datasketches::compact_theta_sketch::deserialize(data, len, DEFAULT_SEED);
    return from_compact(std::move(compact), DEFAULT_LG_K);
}

}  // namespace datasketches
