#ifndef VALKEY_DATASKETCHES_KLL_UNION_H_
#define VALKEY_DATASKETCHES_KLL_UNION_H_

#include <cstdint>

#include "sketches/kll_sketch.h"

namespace datasketches {

// KLL has no dedicated union class in the official library; the sketch
// itself supports merging. KllUnion is kept as a thin wrapper to preserve
// the existing call-site API and to enforce the same lg_k contract as
// before the migration.
class KllUnion {
 public:
  explicit KllUnion(uint8_t lg_k = KllSketch::DEFAULT_LG_K);
  void update(const KllSketch& sketch);
  KllSketch get_result() const;

 private:
  uint8_t lg_k_;
  KllSketch accumulator_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_KLL_UNION_H_
