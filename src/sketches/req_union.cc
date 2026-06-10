#include "sketches/req_union.h"

#include <stdexcept>

namespace datasketches {

ReqUnion::ReqUnion(uint16_t k) : k_(k), accumulator_(k) {}

void ReqUnion::update(const ReqSketch& sketch) {
  if (sketch.get_k() != k_) {
    throw std::invalid_argument("Cannot merge sketches with different k");
  }
  accumulator_.impl().merge(sketch.impl());
}

ReqSketch ReqUnion::get_result() const {
  return accumulator_;
}

}  // namespace datasketches
