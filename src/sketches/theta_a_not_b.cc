#include "sketches/theta_a_not_b.h"

#include <stdexcept>
#include <utility>

#include "theta_a_not_b.hpp"

namespace datasketches {

namespace {

template <typename A, typename B>
::datasketches::compact_theta_sketch run(::datasketches::theta_a_not_b& op,
                                        const A& a, const B& b) {
    return op.compute(a, b);
}

}  // namespace

ThetaAnotB::ThetaAnotB(uint64_t seed)
    : impl_(new ::datasketches::theta_a_not_b(seed)) {}

ThetaSketch ThetaAnotB::compute(const ThetaSketch& a, const ThetaSketch& b) const {
    if (a.update_impl() && b.update_impl()) {
        auto r = run(*impl_, *a.update_impl(), *b.update_impl());
        return ThetaSketch::from_compact(std::move(r), a.get_lg_k());
    }
    if (a.update_impl() && b.compact_impl()) {
        auto r = run(*impl_, *a.update_impl(), *b.compact_impl());
        return ThetaSketch::from_compact(std::move(r), a.get_lg_k());
    }
    if (a.compact_impl() && b.update_impl()) {
        auto r = run(*impl_, *a.compact_impl(), *b.update_impl());
        return ThetaSketch::from_compact(std::move(r), a.get_lg_k());
    }
    if (a.compact_impl() && b.compact_impl()) {
        auto r = run(*impl_, *a.compact_impl(), *b.compact_impl());
        return ThetaSketch::from_compact(std::move(r), a.get_lg_k());
    }
    throw std::runtime_error("ThetaSketch has no internal state");
}

}  // namespace datasketches
