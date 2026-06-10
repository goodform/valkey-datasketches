#include "sketches/theta_intersection.h"

#include <stdexcept>
#include <utility>

#include "theta_intersection.hpp"

namespace datasketches {

ThetaIntersection::ThetaIntersection(uint64_t seed)
    : impl_(new ::datasketches::theta_intersection(seed)) {}

void ThetaIntersection::update(const ThetaSketch& sketch) {
    if (sketch.update_impl() != nullptr) {
        impl_->update(*sketch.update_impl());
    } else if (sketch.compact_impl() != nullptr) {
        impl_->update(*sketch.compact_impl());
    } else {
        throw std::runtime_error("ThetaSketch has no internal state");
    }
}

bool ThetaIntersection::has_result() const {
    return impl_->has_result();
}

ThetaSketch ThetaIntersection::get_result() const {
    auto compact = impl_->get_result();
    return ThetaSketch::from_compact(std::move(compact), ThetaSketch::DEFAULT_LG_K);
}

}  // namespace datasketches
