#ifndef VALKEY_DATASKETCHES_THETA_A_NOT_B_H_
#define VALKEY_DATASKETCHES_THETA_A_NOT_B_H_

#include <cstdint>
#include <memory>

#include "theta_a_not_b.hpp"

#include "sketches/theta_sketch.h"

namespace datasketches {

class ThetaAnotB {
 public:
    explicit ThetaAnotB(uint64_t seed = ThetaSketch::DEFAULT_SEED);

    ThetaSketch compute(const ThetaSketch& a, const ThetaSketch& b) const;

 private:
    std::unique_ptr<::datasketches::theta_a_not_b> impl_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_THETA_A_NOT_B_H_
