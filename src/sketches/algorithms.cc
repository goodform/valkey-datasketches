#include "sketches/algorithms.h"

#include <string>
#include <vector>

namespace datasketches {

const std::vector<std::string>& GetImplementedAlgorithms() {
    static const std::vector<std::string> algorithms = {
        "cpc",
        "theta",
        "kll",
        "hll",
        "tdigest",
        "tuple",
        "reservoir",
        "req",
        "varopt",
        "longsketch",
        "itemsketch",
        "countmin",
    };
    return algorithms;
}

}  // namespace datasketches
