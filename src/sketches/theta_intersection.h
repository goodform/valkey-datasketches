#ifndef VALKEY_DATASKETCHES_THETA_INTERSECTION_H_
#define VALKEY_DATASKETCHES_THETA_INTERSECTION_H_

#include <cstdint>
#include <memory>

#include "theta_intersection.hpp"

#include "sketches/theta_sketch.h"

namespace datasketches {

class ThetaIntersection {
 public:
    explicit ThetaIntersection(uint64_t seed = ThetaSketch::DEFAULT_SEED);

    void update(const ThetaSketch& sketch);
    ThetaSketch get_result() const;
    bool has_result() const;

 private:
    std::unique_ptr<::datasketches::theta_intersection> impl_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_THETA_INTERSECTION_H_
