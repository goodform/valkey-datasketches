#ifndef VALKEY_DATASKETCHES_VAROPT_SKETCH_H_
#define VALKEY_DATASKETCHES_VAROPT_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "var_opt_sketch.hpp"

namespace datasketches {

/**
 * VarOpt weighted sampling sketch over std::string items.
 *
 * Delegates to apache/datasketches-cpp var_opt_sketch<std::string>. The
 * wrapper preserves the existing public API (capacity, sample(), etc.).
 */
class VaroptSketch {
 public:
    static const uint32_t DEFAULT_CAPACITY = 100;
    static const uint32_t MIN_CAPACITY = 1;
    static const uint32_t MAX_CAPACITY = 1000000;

    explicit VaroptSketch(uint32_t capacity = DEFAULT_CAPACITY);
    VaroptSketch(const VaroptSketch& other);
    VaroptSketch(VaroptSketch&& other) noexcept;
    VaroptSketch& operator=(const VaroptSketch& other);
    VaroptSketch& operator=(VaroptSketch&& other) noexcept;
    ~VaroptSketch();

    void update(const std::string& item, double weight);
    void merge(const VaroptSketch& other);
    std::vector<std::string> sample(uint32_t n) const;

    uint32_t get_capacity() const;
    uint64_t get_n() const;
    double get_total_weight() const;
    uint32_t get_num_samples() const;
    bool is_empty() const;

    size_t get_serialized_size_bytes() const;
    std::vector<uint8_t> serialize() const;
    static VaroptSketch deserialize(const uint8_t* data, size_t len);

 private:
    using impl_t = ::datasketches::var_opt_sketch<std::string>;

    std::unique_ptr<impl_t> impl_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_VAROPT_SKETCH_H_
