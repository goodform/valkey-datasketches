#include "sketches/reservoir_sketch.h"

#include <algorithm>
#include <cstring>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace datasketches {

const uint32_t ReservoirSketch::DEFAULT_K;
const uint32_t ReservoirSketch::MIN_K;
const uint32_t ReservoirSketch::MAX_K;

ReservoirSketch::ReservoirSketch(uint32_t k)
    : k_(k), n_(0), samples_(), rng_(0) {
    if (k < MIN_K || k > MAX_K) {
        throw std::invalid_argument("k out of range");
    }
    samples_.reserve(k_ < 1024 ? k_ : 1024);
}

void ReservoirSketch::update(const char* data, size_t len) {
    if (samples_.size() < k_) {
        samples_.emplace_back(data, len);
    } else {
        // Uniform integer in [0, n_]; if it falls in [0, k_), replace.
        std::uniform_int_distribution<uint64_t> dist(0, n_);
        uint64_t j = dist(rng_);
        if (j < k_) {
            samples_[static_cast<size_t>(j)].assign(data, len);
        }
    }
    n_++;
}

std::vector<std::string> ReservoirSketch::sample(uint32_t n) const {
    if (n == 0 || samples_.empty()) return {};
    if (n >= samples_.size()) return samples_;

    // Use a local RNG seeded deterministically from current state so that
    // sample() has no side-effect on the shared rng_ used by update() and
    // is reproducible for a given sketch state.
    std::mt19937_64 local_rng(n_ ^ (static_cast<uint64_t>(samples_.size()) << 32));

    // Partial Fisher-Yates: pick n distinct indices from [0, samples_.size()).
    std::vector<size_t> indices(samples_.size());
    for (size_t i = 0; i < indices.size(); i++) indices[i] = i;
    for (uint32_t i = 0; i < n; i++) {
        std::uniform_int_distribution<size_t> dist(i, indices.size() - 1);
        size_t j = dist(local_rng);
        std::swap(indices[i], indices[j]);
    }
    std::vector<std::string> out;
    out.reserve(n);
    for (uint32_t i = 0; i < n; i++) {
        out.push_back(samples_[indices[i]]);
    }
    return out;
}

namespace {

constexpr uint8_t kMagic = 0x52;     // 'R'
constexpr uint8_t kVersion = 1;
constexpr size_t kHeaderSize = 20;   // see design spec

inline void write_u32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
    p[2] = static_cast<uint8_t>(v >> 16);
    p[3] = static_cast<uint8_t>(v >> 24);
}

inline void write_u64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

inline uint32_t read_u32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0])
         | (static_cast<uint32_t>(p[1]) << 8)
         | (static_cast<uint32_t>(p[2]) << 16)
         | (static_cast<uint32_t>(p[3]) << 24);
}

inline uint64_t read_u64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v |= static_cast<uint64_t>(p[i]) << (8 * i);
    return v;
}

}  // namespace

size_t ReservoirSketch::get_serialized_size_bytes() const {
    size_t total = kHeaderSize;
    for (const auto& s : samples_) {
        total += 4 + s.size();
    }
    return total;
}

std::vector<uint8_t> ReservoirSketch::serialize() const {
    std::vector<uint8_t> bytes(get_serialized_size_bytes(), 0);
    bytes[0] = kMagic;
    bytes[1] = kVersion;
    bytes[2] = is_empty() ? 1 : 0;   // flags bit0
    bytes[3] = 0;                     // padding
    write_u32(bytes.data() + 4, k_);
    write_u64(bytes.data() + 8, n_);
    write_u32(bytes.data() + 16, static_cast<uint32_t>(samples_.size()));

    size_t off = kHeaderSize;
    for (const auto& s : samples_) {
        write_u32(bytes.data() + off, static_cast<uint32_t>(s.size()));
        off += 4;
        if (!s.empty()) {
            std::memcpy(bytes.data() + off, s.data(), s.size());
            off += s.size();
        }
    }
    return bytes;
}

ReservoirSketch ReservoirSketch::deserialize(const uint8_t* data, size_t len) {
    if (data == nullptr || len < kHeaderSize) {
        throw std::invalid_argument("reservoir: input too short");
    }
    if (data[0] != kMagic) throw std::invalid_argument("reservoir: bad magic");
    if (data[1] != kVersion) throw std::invalid_argument("reservoir: bad version");

    uint32_t k = read_u32(data + 4);
    uint64_t n = read_u64(data + 8);
    uint32_t num = read_u32(data + 16);

    if (k < MIN_K || k > MAX_K) {
        throw std::invalid_argument("reservoir: k out of range");
    }
    if (num > k) {
        throw std::invalid_argument("reservoir: num_samples > k");
    }
    uint64_t expected_num = (n < k) ? n : k;
    if (num != expected_num) {
        throw std::invalid_argument("reservoir: num_samples inconsistent with n");
    }

    ReservoirSketch sketch(k);
    sketch.n_ = n;
    sketch.samples_.clear();
    sketch.samples_.reserve(num);

    size_t off = kHeaderSize;
    for (uint32_t i = 0; i < num; i++) {
        if (len - off < 4) throw std::invalid_argument("reservoir: truncated length");
        uint32_t slen = read_u32(data + off);
        off += 4;
        if (slen > len - off) throw std::invalid_argument("reservoir: truncated payload");
        sketch.samples_.emplace_back(reinterpret_cast<const char*>(data + off), slen);
        off += slen;
    }
    if (off != len) throw std::invalid_argument("reservoir: trailing bytes");

    // Re-seed RNG deterministically from n so post-deserialize behavior is stable.
    sketch.rng_.seed(n);
    return sketch;
}

}  // namespace datasketches
