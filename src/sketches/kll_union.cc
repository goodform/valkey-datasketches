#include "sketches/kll_union.h"

#include <stdexcept>

namespace datasketches {

KllUnion::KllUnion(uint8_t lg_k) : lg_k_(lg_k), accumulator_(lg_k) {}

void KllUnion::update(const KllSketch& sketch) {
  if (sketch.get_lg_k() != lg_k_) {
    throw std::invalid_argument("Cannot merge sketches with different lg_k");
  }
  accumulator_.impl().merge(sketch.impl());
}

KllSketch KllUnion::get_result() const {
  return accumulator_;
}

}  // namespace datasketches
