#include "sketches/cpc_union.h"

#include <cpc_union.hpp>

namespace datasketches {

CpcUnion::CpcUnion(uint8_t lg_k, uint64_t seed) : impl_(lg_k, seed) {}

void CpcUnion::update(const CpcSketch& sketch) {
    impl_.update(sketch.impl());
}

CpcSketch CpcUnion::get_result() const {
    auto official = impl_.get_result();
    auto bytes = official.serialize();
    return CpcSketch::deserialize(bytes.data(), bytes.size());
}

}  // namespace datasketches
