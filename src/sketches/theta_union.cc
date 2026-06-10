#include "sketches/theta_union.h"

#include <stdexcept>
#include <utility>

#include "theta_union.hpp"

namespace datasketches {

ThetaUnion::ThetaUnion(uint8_t lg_k, uint64_t seed)
    : impl_(), lg_k_(lg_k) {
    auto built = ::datasketches::theta_union::builder()
        .set_lg_k(lg_k)
        .set_seed(seed)
        .build();
    impl_.reset(new ::datasketches::theta_union(std::move(built)));
}

void ThetaUnion::update(const ThetaSketch& sketch) {
    if (sketch.update_impl() != nullptr) {
        impl_->update(*sketch.update_impl());
    } else if (sketch.compact_impl() != nullptr) {
        impl_->update(*sketch.compact_impl());
    } else {
        throw std::runtime_error("ThetaSketch has no internal state");
    }
}

ThetaSketch ThetaUnion::get_result() const {
    auto compact = impl_->get_result();
    return ThetaSketch::from_compact(std::move(compact), lg_k_);
}

}  // namespace datasketches
