#ifndef VALKEY_DATASKETCHES_REQ_UNION_H_
#define VALKEY_DATASKETCHES_REQ_UNION_H_

#include <cstdint>

#include "sketches/req_sketch.h"

namespace datasketches {

// REQ has no dedicated union class in the official library; the sketch
// itself supports merging. ReqUnion is kept as a thin wrapper to preserve
// the existing call-site API and to enforce the same k contract as
// before the migration.
class ReqUnion {
 public:
  explicit ReqUnion(uint16_t k = ReqSketch::DEFAULT_K);
  void update(const ReqSketch& sketch);
  ReqSketch get_result() const;

 private:
  uint16_t k_;
  ReqSketch accumulator_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_REQ_UNION_H_
