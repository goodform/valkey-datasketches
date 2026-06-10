#ifndef VALKEY_DATASKETCHES_ALGORITHMS_H_
#define VALKEY_DATASKETCHES_ALGORITHMS_H_

#include <vector>
#include <string>

namespace datasketches {

/**
 * Returns the list of currently implemented sketch algorithms.
 * Each entry is the algorithm name (e.g., "hll", "cms", "cpc").
 */
const std::vector<std::string>& GetImplementedAlgorithms();

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_ALGORITHMS_H_
