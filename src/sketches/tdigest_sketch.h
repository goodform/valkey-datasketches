#ifndef VALKEY_DATASKETCHES_TDIGEST_SKETCH_H_
#define VALKEY_DATASKETCHES_TDIGEST_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "tdigest.hpp"

namespace datasketches {

class TdigestSketch {
 public:
    static const uint32_t DEFAULT_COMPRESSION = 100;
    static const uint32_t MIN_COMPRESSION = 10;
    static const uint32_t MAX_COMPRESSION = 1000;

    explicit TdigestSketch(uint32_t compression = DEFAULT_COMPRESSION);
    TdigestSketch(const TdigestSketch& other);
    TdigestSketch(TdigestSketch&& other) noexcept;
    TdigestSketch& operator=(const TdigestSketch& other);
    TdigestSketch& operator=(TdigestSketch&& other) noexcept;
    ~TdigestSketch();

    void update(double value);
    void merge(const TdigestSketch& other);

    double get_quantile(double rank) const;
    uint32_t get_compression() const { return compression_; }
    uint64_t get_n() const;
    bool is_empty() const;
    double get_min_value() const;
    double get_max_value() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static TdigestSketch deserialize(const uint8_t* data, size_t len);

 private:
    std::unique_ptr<::datasketches::tdigest<double>> impl_;
    uint32_t compression_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_TDIGEST_SKETCH_H_
