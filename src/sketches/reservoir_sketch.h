#ifndef VALKEY_DATASKETCHES_RESERVOIR_SKETCH_H_
#define VALKEY_DATASKETCHES_RESERVOIR_SKETCH_H_

#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace datasketches {

/**
 * Reservoir Sampling sketch (Algorithm R, Vitter 1985).
 *
 * Maintains a uniform random sample of fixed capacity k from a data
 * stream of arbitrary length. Items are stored as binary-safe strings.
 */
class ReservoirSketch {
 public:
    static const uint32_t DEFAULT_K = 1000;
    static const uint32_t MIN_K = 1;
    static const uint32_t MAX_K = 1000000;

    explicit ReservoirSketch(uint32_t k = DEFAULT_K);

    void update(const char* data, size_t len);

    /**
     * Returns up to n items chosen without replacement from the current
     * reservoir. If n >= the reservoir size, returns all retained items.
     * The selection is deterministic for a given sketch state (seeded from
     * n and the reservoir size), so it has no side effect on update()'s
     * random sequence.
     */
    std::vector<std::string> sample(uint32_t n) const;

    uint32_t get_k() const { return k_; }
    uint64_t get_n() const { return n_; }
    uint32_t get_num_samples() const { return static_cast<uint32_t>(samples_.size()); }
    bool is_empty() const { return n_ == 0; }

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static ReservoirSketch deserialize(const uint8_t* data, size_t len);

 private:
    uint32_t k_;
    uint64_t n_;
    std::vector<std::string> samples_;
    std::mt19937_64 rng_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_RESERVOIR_SKETCH_H_
