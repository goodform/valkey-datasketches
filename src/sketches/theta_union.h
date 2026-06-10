#ifndef VALKEY_DATASKETCHES_THETA_UNION_H_
#define VALKEY_DATASKETCHES_THETA_UNION_H_

#include <cstdint>
#include <memory>

#include "theta_union.hpp"

#include "sketches/theta_sketch.h"

namespace datasketches {

class ThetaUnion {
 public:
    explicit ThetaUnion(uint8_t lg_k = ThetaSketch::DEFAULT_LG_K,
                        uint64_t seed = ThetaSketch::DEFAULT_SEED);

    void update(const ThetaSketch& sketch);
    ThetaSketch get_result() const;

 private:
    std::unique_ptr<::datasketches::theta_union> impl_;
    uint8_t lg_k_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_THETA_UNION_H_
