#ifndef VALKEY_DATASKETCHES_CPC_UNION_H_
#define VALKEY_DATASKETCHES_CPC_UNION_H_

#include <cstdint>

#include "cpc_union.hpp"
#include "sketches/cpc_sketch.h"

namespace datasketches {

/**
 * CPC Union wrapper that delegates to apache/datasketches-cpp cpc_union.
 */
class CpcUnion {
 public:
    explicit CpcUnion(uint8_t lg_k = CpcSketch::DEFAULT_LG_K, uint64_t seed = CpcSketch::DEFAULT_SEED);

    void update(const CpcSketch& sketch);
    CpcSketch get_result() const;

 private:
    ::datasketches::cpc_union impl_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_CPC_UNION_H_
