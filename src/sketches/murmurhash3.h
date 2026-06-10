#ifndef VALKEY_DATASKETCHES_MURMURHASH3_H_
#define VALKEY_DATASKETCHES_MURMURHASH3_H_

#include <cstdint>
#include <cstring>

namespace datasketches {

/**
 * MurmurHash3 finalizer mix for 64-bit.
 */
static inline uint64_t fmix64(uint64_t k) {
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdULL;
    k ^= k >> 33;
    k *= 0xc4ceb9fe1a85ec53ULL;
    k ^= k >> 33;
    return k;
}

/**
 * MurmurHash3_x64_128 - produces 128-bit hash from input bytes.
 * Based on the public domain implementation by Austin Appleby.
 */
static inline void MurmurHash3_x64_128(const void *key, int len,
                                         uint64_t seed,
                                         uint64_t out[2]) {
    const uint8_t *data = (const uint8_t *)key;
    const int nblocks = len / 16;

    uint64_t h1 = seed;
    uint64_t h2 = seed;

    const uint64_t c1 = 0x87c37b91114253d5ULL;
    const uint64_t c2 = 0x4cf5ad432745937fULL;

    // body
    const uint64_t *blocks = (const uint64_t *)(data);
    for (int i = 0; i < nblocks; i++) {
        uint64_t k1, k2;
        std::memcpy(&k1, &blocks[i * 2], sizeof(uint64_t));
        std::memcpy(&k2, &blocks[i * 2 + 1], sizeof(uint64_t));

        k1 *= c1;
        k1 = (k1 << 31) | (k1 >> 33);
        k1 *= c2;
        h1 ^= k1;

        h1 = (h1 << 27) | (h1 >> 37);
        h1 += h2;
        h1 = h1 * 5 + 0x52dce729;

        k2 *= c2;
        k2 = (k2 << 33) | (k2 >> 31);
        k2 *= c1;
        h2 ^= k2;

        h2 = (h2 << 31) | (h2 >> 33);
        h2 += h1;
        h2 = h2 * 5 + 0x38495ab5;
    }

    // tail
    const uint8_t *tail = data + nblocks * 16;
    uint64_t k1 = 0;
    uint64_t k2 = 0;

    switch (len & 15) {
    case 15: k2 ^= ((uint64_t)tail[14]) << 48; /* fall through */
    case 14: k2 ^= ((uint64_t)tail[13]) << 40; /* fall through */
    case 13: k2 ^= ((uint64_t)tail[12]) << 32; /* fall through */
    case 12: k2 ^= ((uint64_t)tail[11]) << 24; /* fall through */
    case 11: k2 ^= ((uint64_t)tail[10]) << 16; /* fall through */
    case 10: k2 ^= ((uint64_t)tail[ 9]) << 8;  /* fall through */
    case  9: k2 ^= ((uint64_t)tail[ 8]);
             k2 *= c2;
             k2 = (k2 << 33) | (k2 >> 31);
             k2 *= c1;
             h2 ^= k2;
             /* fall through */
    case  8: k1 ^= ((uint64_t)tail[ 7]) << 56; /* fall through */
    case  7: k1 ^= ((uint64_t)tail[ 6]) << 48; /* fall through */
    case  6: k1 ^= ((uint64_t)tail[ 5]) << 40; /* fall through */
    case  5: k1 ^= ((uint64_t)tail[ 4]) << 32; /* fall through */
    case  4: k1 ^= ((uint64_t)tail[ 3]) << 24; /* fall through */
    case  3: k1 ^= ((uint64_t)tail[ 2]) << 16; /* fall through */
    case  2: k1 ^= ((uint64_t)tail[ 1]) << 8;  /* fall through */
    case  1: k1 ^= ((uint64_t)tail[ 0]);
             k1 *= c1;
             k1 = (k1 << 31) | (k1 >> 33);
             k1 *= c2;
             h1 ^= k1;
    }

    // finalization
    h1 ^= (uint64_t)len;
    h2 ^= (uint64_t)len;

    h1 += h2;
    h2 += h1;

    h1 = fmix64(h1);
    h2 = fmix64(h2);

    h1 += h2;
    h2 += h1;

    out[0] = h1;
    out[1] = h2;
}

}  // namespace datasketches

#endif  // VALKEY_DATASKETCHES_MURMURHASH3_H_
