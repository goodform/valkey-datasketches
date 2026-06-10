#ifndef VALKEY_DATASKETCHES_REQ_SKETCH_H_
#define VALKEY_DATASKETCHES_REQ_SKETCH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "req_sketch.hpp"

namespace datasketches {

class ReqSketch {
 public:
  static const uint16_t DEFAULT_K = 12;
  static const uint16_t MIN_K = 4;
  static const uint16_t MAX_K = 1024;

  explicit ReqSketch(uint16_t k = DEFAULT_K);
  ReqSketch(const ReqSketch& other);
  ReqSketch(ReqSketch&& other) noexcept;
  ReqSketch& operator=(const ReqSketch& other);
  ReqSketch& operator=(ReqSketch&& other) noexcept;
  ~ReqSketch();

  void update(double value);
  void merge(const ReqSketch& other);
  bool is_empty() const;
  uint16_t get_k() const;
  uint64_t get_n() const;
  double get_quantile(double rank) const;
  double get_rank(double value) const;
  double get_min_value() const;
  double get_max_value() const;

  size_t get_serialized_size_bytes() const;
  std::vector<uint8_t> serialize() const;
  static ReqSketch deserialize(const uint8_t* data, size_t len);

  const ::datasketches::req_sketch<double>& impl() const { return *impl_; }
  ::datasketches::req_sketch<double>& impl() { return *impl_; }

 private:
  std::unique_ptr<::datasketches::req_sketch<double>> impl_;
  uint16_t k_;
};

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_REQ_SKETCH_H_
