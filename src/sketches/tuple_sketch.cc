#include "sketches/tuple_sketch.h"

#include <stdexcept>
#include <utility>

#include "theta_constants.hpp"
#include "tuple_a_not_b.hpp"
#include "tuple_intersection.hpp"
#include "tuple_sketch.hpp"
#include "tuple_union.hpp"

namespace datasketches {

const uint8_t TupleSketch::DEFAULT_LG_K;
const uint8_t TupleSketch::MIN_LG_K;
const uint8_t TupleSketch::MAX_LG_K;
const uint64_t TupleSketch::DEFAULT_SEED;

namespace {

struct sum_combine_policy {
    double create() const { return 0.0; }
    void operator()(double& summary, const double& incoming) const { summary += incoming; }
};

}  // namespace

uint8_t TupleSketch::clamp_lg_k(uint8_t lg_k) {
    if (lg_k < ::datasketches::theta_constants::MIN_LG_K) {
        return ::datasketches::theta_constants::MIN_LG_K;
    }
    if (lg_k > ::datasketches::theta_constants::MAX_LG_K) {
        return ::datasketches::theta_constants::MAX_LG_K;
    }
    return lg_k;
}

TupleSketch::TupleSketch(uint8_t lg_k, uint64_t seed)
    : update_(), compact_(), lg_k_(lg_k), seed_(seed) {
    if (lg_k < MIN_LG_K || lg_k > MAX_LG_K) {
        throw std::invalid_argument("tuple: lg_k out of range");
    }
    update_t built = update_t::builder(sum_policy())
        .set_lg_k(clamp_lg_k(lg_k))
        .set_seed(seed)
        .build();
    update_.reset(new update_t(std::move(built)));
}

TupleSketch::TupleSketch(const TupleSketch& other)
    : update_(), compact_(), lg_k_(other.lg_k_), seed_(other.seed_) {
    if (other.update_) update_.reset(new update_t(*other.update_));
    if (other.compact_) compact_.reset(new compact_t(*other.compact_));
}

TupleSketch::TupleSketch(TupleSketch&& other) noexcept = default;

TupleSketch& TupleSketch::operator=(const TupleSketch& other) {
    if (this != &other) {
        lg_k_ = other.lg_k_;
        seed_ = other.seed_;
        update_.reset(other.update_ ? new update_t(*other.update_) : nullptr);
        compact_.reset(other.compact_ ? new compact_t(*other.compact_) : nullptr);
    }
    return *this;
}

TupleSketch& TupleSketch::operator=(TupleSketch&& other) noexcept = default;

TupleSketch::~TupleSketch() = default;

void TupleSketch::update(const std::string& item, double value) {
    if (!update_) {
        throw std::logic_error(
            "tuple sketch is in compact (read-only) mode; SETRAW followed by ADD is not supported");
    }
    update_->update(item, value);
}

TupleSketch::compact_t TupleSketch::to_compact() const {
    if (update_) return update_->compact();
    return *compact_;
}

double TupleSketch::get_estimate() const {
    if (update_) return update_->get_estimate();
    return compact_->get_estimate();
}

double TupleSketch::get_est_sum() const {
    double total = 0.0;
    if (update_) {
        const update_t& u = *update_;
        for (update_t::const_iterator it = u.begin(); it != u.end(); ++it) {
            total += (*it).second;
        }
    } else {
        const compact_t& c = *compact_;
        for (compact_t::const_iterator it = c.begin(); it != c.end(); ++it) {
            total += (*it).second;
        }
    }
    return total;
}

uint32_t TupleSketch::get_num_entries() const {
    if (update_) return update_->get_num_retained();
    return compact_->get_num_retained();
}

bool TupleSketch::is_empty() const {
    if (update_) return update_->is_empty();
    return compact_->is_empty();
}

size_t TupleSketch::get_serialized_size_bytes() const {
    return serialize().size();
}

std::vector<uint8_t> TupleSketch::serialize() const {
    typename compact_t::vector_bytes bytes = to_compact().serialize();
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

TupleSketch TupleSketch::deserialize(const uint8_t* data, size_t len) {
    compact_t loaded = compact_t::deserialize(data, len, DEFAULT_SEED);
    TupleSketch out(DEFAULT_LG_K, DEFAULT_SEED);
    out.update_.reset();
    out.compact_.reset(new compact_t(std::move(loaded)));
    return out;
}

TupleSketch TupleSketch::get_union(const TupleSketch& other) const {
    uint8_t result_lg_k = lg_k_ > other.lg_k_ ? lg_k_ : other.lg_k_;
    using union_t = ::datasketches::tuple_union<double, sum_combine_policy>;
    union_t::builder b{sum_combine_policy()};
    union_t u = b.set_lg_k(clamp_lg_k(result_lg_k)).set_seed(seed_).build();
    u.update(this->to_compact());
    u.update(other.to_compact());
    compact_t result = u.get_result();
    TupleSketch out(result_lg_k, seed_);
    out.update_.reset();
    out.compact_.reset(new compact_t(std::move(result)));
    return out;
}

TupleSketch TupleSketch::get_intersection(const TupleSketch& other) const {
    uint8_t result_lg_k = lg_k_ > other.lg_k_ ? lg_k_ : other.lg_k_;
    ::datasketches::tuple_intersection<double, sum_combine_policy> i{seed_, sum_combine_policy()};
    i.update(this->to_compact());
    i.update(other.to_compact());
    compact_t result = i.get_result();
    TupleSketch out(result_lg_k, seed_);
    out.update_.reset();
    out.compact_.reset(new compact_t(std::move(result)));
    return out;
}

TupleSketch TupleSketch::get_difference(const TupleSketch& other) const {
    ::datasketches::tuple_a_not_b<double> op{seed_};
    compact_t result = op.compute(this->to_compact(), other.to_compact());
    TupleSketch out(lg_k_, seed_);
    out.update_.reset();
    out.compact_.reset(new compact_t(std::move(result)));
    return out;
}

}  // namespace datasketches
