#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#include "stub_abi.h"

#if defined(__linux__) && defined(__aarch64__)
#include <sys/auxv.h>
#ifndef HWCAP_CRC32
#define HWCAP_CRC32 (1UL << 7)
#endif
#elif defined(__APPLE__) && defined(__aarch64__)
#include <sys/sysctl.h>
#elif defined(__x86_64__) || defined(_M_X64)
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#include <nmmintrin.h>
#endif

#if defined(__aarch64__) && (defined(__ARM_NEON) || defined(__ARM_NEON__))
#include <arm_neon.h>
#define MBT_COMPRESS_NEON 1
#endif

/* Bit 0: checked, Bit 1: ARM64 CRC32, Bit 2: x86_64 SSE4.2 */
static _Atomic uint32_t g_mbt_compress_hw_caps = 0u;

static inline uint32_t mbt_compress_detect_caps(void) {
  uint32_t caps = atomic_load_explicit(&g_mbt_compress_hw_caps, memory_order_relaxed);
  if (caps != 0u) {
    return caps;
  }
  uint32_t detected = 1u;
#if defined(__linux__) && defined(__aarch64__)
  unsigned long hw = getauxval(AT_HWCAP);
  if ((hw & HWCAP_CRC32) != 0UL) {
    detected |= 2u;
  }
#elif defined(__APPLE__) && defined(__aarch64__)
  int val = 0;
  size_t len = sizeof(val);
  if (sysctlbyname("hw.optional.armv8_crc32", &val, &len, NULL, 0) == 0 && val != 0) {
    detected |= 2u;
  }
#elif defined(__x86_64__) || defined(_M_X64)
#if defined(_MSC_VER)
  int regs[4] = {0, 0, 0, 0};
  __cpuid(regs, 1);
  if ((regs[2] & (1 << 20)) != 0) {
    detected |= 4u;
  }
#else
  unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
  if (__get_cpuid(1, &eax, &ebx, &ecx, &edx)) {
    if ((ecx & (1u << 20)) != 0u) {
      detected |= 4u;
    }
  }
#endif
#endif
  atomic_store_explicit(&g_mbt_compress_hw_caps, detected, memory_order_relaxed);
  return detected;
}

static uint32_t mbt_crc32_poly_update_scalar(
    uint32_t crc, const uint8_t *data, int32_t len, uint32_t poly) {
  uint32_t c = crc;
  for (int32_t i = 0; i < len; i++) {
    c ^= (uint32_t)data[i];
    for (int k = 0; k < 8; k++) {
      uint32_t mask = -(c & 1u);
      c = (c >> 1) ^ (poly & mask);
    }
  }
  return c;
}

#if defined(__aarch64__)
static uint32_t mbt_crc32_ieee_arm64(uint32_t crc, const uint8_t *p, int32_t len) {
  uint32_t c = crc;
  while (len >= 8) {
    uint64_t v;
    memcpy(&v, p, 8);
    __asm__(".arch_extension crc\n\tcrc32x %w0, %w0, %x1" : "+r"(c) : "r"(v));
    p += 8;
    len -= 8;
  }
  if (len >= 4) {
    uint32_t v;
    memcpy(&v, p, 4);
    __asm__(".arch_extension crc\n\tcrc32w %w0, %w0, %w1" : "+r"(c) : "r"(v));
    p += 4;
    len -= 4;
  }
  if (len >= 2) {
    uint16_t v;
    memcpy(&v, p, 2);
    __asm__(".arch_extension crc\n\tcrc32h %w0, %w0, %w1" : "+r"(c) : "r"((uint32_t)v));
    p += 2;
    len -= 2;
  }
  if (len >= 1) {
    uint32_t v = (uint32_t)*p;
    __asm__(".arch_extension crc\n\tcrc32b %w0, %w0, %w1" : "+r"(c) : "r"(v));
  }
  return c;
}

static uint32_t mbt_crc32c_arm64(uint32_t crc, const uint8_t *p, int32_t len) {
  uint32_t c = crc;
  while (len >= 8) {
    uint64_t v;
    memcpy(&v, p, 8);
    __asm__(".arch_extension crc\n\tcrc32cx %w0, %w0, %x1" : "+r"(c) : "r"(v));
    p += 8;
    len -= 8;
  }
  if (len >= 4) {
    uint32_t v;
    memcpy(&v, p, 4);
    __asm__(".arch_extension crc\n\tcrc32cw %w0, %w0, %w1" : "+r"(c) : "r"(v));
    p += 4;
    len -= 4;
  }
  if (len >= 2) {
    uint16_t v;
    memcpy(&v, p, 2);
    __asm__(".arch_extension crc\n\tcrc32ch %w0, %w0, %w1" : "+r"(c) : "r"((uint32_t)v));
    p += 2;
    len -= 2;
  }
  if (len >= 1) {
    uint32_t v = (uint32_t)*p;
    __asm__(".arch_extension crc\n\tcrc32cb %w0, %w0, %w1" : "+r"(c) : "r"(v));
  }
  return c;
}
#endif

#if (defined(__x86_64__) || defined(_M_X64)) && !defined(_MSC_VER)
__attribute__((target("sse4.2")))
static uint32_t mbt_crc32c_sse42(uint32_t crc, const uint8_t *p, int32_t len) {
  uint64_t c = (uint64_t)crc;
  while (len >= 8) {
    uint64_t v;
    memcpy(&v, p, 8);
    c = _mm_crc32_u64(c, v);
    p += 8;
    len -= 8;
  }
  uint32_t c32 = (uint32_t)c;
  while (len >= 4) {
    uint32_t v;
    memcpy(&v, p, 4);
    c32 = _mm_crc32_u32(c32, v);
    p += 4;
    len -= 4;
  }
  while (len >= 1) {
    c32 = _mm_crc32_u8(c32, *p++);
    len -= 1;
  }
  return c32;
}
#endif

MOONBIT_FFI_EXPORT uint32_t mbt_compress_crc32_ieee(
    uint32_t crc, mbt_borrowed_bytes_t data, int32_t off, int32_t len) {
  if (len <= 0) {
    return crc;
  }
  int32_t data_len = Moonbit_array_length(data);
  if (off < 0 || len > data_len || off > data_len - len) {
    return crc;
  }
  const uint8_t *p = data + off;
  uint32_t caps = mbt_compress_detect_caps();
#if defined(__aarch64__)
  if ((caps & 2u) != 0u) {
    return mbt_crc32_ieee_arm64(crc, p, len);
  }
#else
  (void)caps;
#endif
  return mbt_crc32_poly_update_scalar(crc, p, len, 0xEDB88320u);
}

MOONBIT_FFI_EXPORT uint32_t mbt_compress_crc32_ieee_fixed(
    uint32_t crc, uint8_t *data, int32_t off, int32_t len) {
  return mbt_compress_crc32_ieee(crc, data, off, len);
}

MOONBIT_FFI_EXPORT uint32_t mbt_compress_crc32_castagnoli(
    uint32_t crc, mbt_borrowed_bytes_t data, int32_t off, int32_t len) {
  if (len <= 0) {
    return crc;
  }
  int32_t data_len = Moonbit_array_length(data);
  if (off < 0 || len > data_len || off > data_len - len) {
    return crc;
  }
  const uint8_t *p = data + off;
  uint32_t caps = mbt_compress_detect_caps();
#if defined(__aarch64__)
  if ((caps & 2u) != 0u) {
    return mbt_crc32c_arm64(crc, p, len);
  }
#elif (defined(__x86_64__) || defined(_M_X64)) && !defined(_MSC_VER)
  if ((caps & 4u) != 0u) {
    return mbt_crc32c_sse42(crc, p, len);
  }
#else
  (void)caps;
#endif
  return mbt_crc32_poly_update_scalar(crc, p, len, 0x82F63B78u);
}

MOONBIT_FFI_EXPORT uint32_t mbt_compress_crc32_castagnoli_fixed(
    uint32_t crc, uint8_t *data, int32_t off, int32_t len) {
  return mbt_compress_crc32_castagnoli(crc, data, off, len);
}

/* XXH3-64 native NEON / scalar */

static const uint64_t MBT_XXH3_PRIME64_1 = 0x9E3779B185EBCA87ULL;
static const uint64_t MBT_XXH3_PRIME64_2 = 0xC2B2AE3D27D4EB4FULL;
static const uint64_t MBT_XXH3_PRIME64_3 = 0x165667B19E3779F9ULL;
static const uint64_t MBT_XXH3_PRIME64_4 = 0x85EBCA77C2B2AE63ULL;
static const uint64_t MBT_XXH3_PRIME64_5 = 0x27D4EB2F165667C5ULL;
static const uint32_t MBT_XXH3_PRIME32_1 = 0x9E3779B1u;
static const uint32_t MBT_XXH3_PRIME32_2 = 0x85EBCA77u;
static const uint32_t MBT_XXH3_PRIME32_3 = 0xC2B2AE3Du;
static const uint64_t MBT_XXH3_PRIME_MX1 = 0x165667919E3779F9ULL;

static inline uint64_t mbt_read_le64(const uint8_t *p) {
  uint64_t v;
  memcpy(&v, p, 8);
  return v;
}

static inline uint64_t mbt_xxh3_mul128_fold64(uint64_t lhs, uint64_t rhs) {
#if defined(__SIZEOF_INT128__)
  __uint128_t prod = (__uint128_t)lhs * (__uint128_t)rhs;
  return (uint64_t)prod ^ (uint64_t)(prod >> 64);
#else
  uint64_t lo_lhs = lhs & 0xFFFFFFFFULL;
  uint64_t hi_lhs = lhs >> 32;
  uint64_t lo_rhs = rhs & 0xFFFFFFFFULL;
  uint64_t hi_rhs = rhs >> 32;
  uint64_t lo_lo = lo_lhs * lo_rhs;
  uint64_t lo_hi = lo_lhs * hi_rhs;
  uint64_t hi_lo = hi_lhs * lo_rhs;
  uint64_t hi_hi = hi_lhs * hi_rhs;
  uint64_t cross = (lo_lo >> 32) + (lo_hi & 0xFFFFFFFFULL) + (hi_lo & 0xFFFFFFFFULL);
  uint64_t lo = (cross << 32) | (lo_lo & 0xFFFFFFFFULL);
  uint64_t hi = hi_hi + (lo_hi >> 32) + (hi_lo >> 32) + (cross >> 32);
  return lo ^ hi;
#endif
}

static inline uint64_t mbt_xxh3_avalanche(uint64_t h) {
  h ^= h >> 37;
  h *= MBT_XXH3_PRIME_MX1;
  h ^= h >> 32;
  return h;
}

static inline void mbt_xxh3_acc512_impl(
    uint64_t *acc, const uint8_t *data, const uint8_t *sec) {
#if defined(MBT_COMPRESS_NEON)
  for (int i = 0; i < 4; i++) {
    uint64x2_t d;
    uint64x2_t k;
    uint64x2_t a;
    memcpy(&d, data + i * 16, 16);
    memcpy(&k, sec + i * 16, 16);
    memcpy(&a, acc + i * 2, 16);
    uint64x2_t dk = veorq_u64(d, k);
    uint32x2_t dk_lo = vmovn_u64(dk);
    uint32x2_t dk_hi = vshrn_n_u64(dk, 32);
    uint64x2_t d_swap = vextq_u64(d, d, 1);
    a = vaddq_u64(a, d_swap);
    a = vmlal_u32(a, dk_lo, dk_hi);
    memcpy(acc + i * 2, &a, 16);
  }
#else
  for (int i = 0; i < 8; i++) {
    uint64_t d = mbt_read_le64(data + i * 8);
    uint64_t k = d ^ mbt_read_le64(sec + i * 8);
    acc[i ^ 1] += d;
    acc[i] += (k & 0xFFFFFFFFULL) * (k >> 32);
  }
#endif
}

static inline void mbt_xxh3_scramble_impl(uint64_t *acc, const uint8_t *sec) {
  for (int i = 0; i < 8; i++) {
    uint64_t key64 = mbt_read_le64(sec + i * 8);
    uint64_t a = acc[i];
    a ^= a >> 47;
    a ^= key64;
    a *= (uint64_t)MBT_XXH3_PRIME32_1;
    acc[i] = a;
  }
}

MOONBIT_FFI_EXPORT void mbt_compress_xxh3_accumulate_512(
    uint64_t *acc,
    mbt_borrowed_bytes_t data,
    int32_t d_off,
    uint8_t *secret,
    int32_t s_off) {
  int32_t d_len = Moonbit_array_length(data);
  int32_t s_len = Moonbit_array_length(secret);
  if (d_off < 0 || s_off < 0 || d_len < 64 || s_len < 64 ||
      d_off > d_len - 64 || s_off > s_len - 64) {
    return;
  }
  mbt_xxh3_acc512_impl(acc, data + d_off, secret + s_off);
}

MOONBIT_FFI_EXPORT void mbt_compress_xxh3_accumulate_512_fixed(
    uint64_t *acc,
    uint8_t *data,
    int32_t d_off,
    uint8_t *secret,
    int32_t s_off) {
  int32_t d_len = Moonbit_array_length(data);
  int32_t s_len = Moonbit_array_length(secret);
  if (d_off < 0 || s_off < 0 || d_len < 64 || s_len < 64 ||
      d_off > d_len - 64 || s_off > s_len - 64) {
    return;
  }
  mbt_xxh3_acc512_impl(acc, data + d_off, secret + s_off);
}

MOONBIT_FFI_EXPORT uint64_t mbt_compress_xxh3_hash_long(
    mbt_borrowed_bytes_t data,
    int32_t off,
    int32_t len,
    uint8_t *secret) {
  int32_t data_len = Moonbit_array_length(data);
  int32_t sec_len = Moonbit_array_length(secret);
  if (off < 0 || len < 65 || len > data_len || off > data_len - len ||
      sec_len < 192) {
    return 0ULL;
  }
  uint64_t acc[8] = {
    (uint64_t)MBT_XXH3_PRIME32_3,
    MBT_XXH3_PRIME64_1,
    MBT_XXH3_PRIME64_2,
    MBT_XXH3_PRIME64_3,
    MBT_XXH3_PRIME64_4,
    (uint64_t)MBT_XXH3_PRIME32_2,
    MBT_XXH3_PRIME64_5,
    (uint64_t)MBT_XXH3_PRIME32_1,
  };
  const uint8_t *p = data + off;
  const int32_t block_len = 1024;
  int32_t nb_blocks = (len - 1) / block_len;
  for (int32_t n = 0; n < nb_blocks; n++) {
    const uint8_t *bp = p + n * block_len;
    for (int32_t s = 0; s < 16; s++) {
      mbt_xxh3_acc512_impl(acc, bp + s * 64, secret + s * 8);
    }
    mbt_xxh3_scramble_impl(acc, secret + 128);
  }
  int32_t nb_stripes = (len - 1 - block_len * nb_blocks) / 64;
  const uint8_t *lp = p + nb_blocks * block_len;
  for (int32_t s = 0; s < nb_stripes; s++) {
    mbt_xxh3_acc512_impl(acc, lp + s * 64, secret + s * 8);
  }
  mbt_xxh3_acc512_impl(acc, p + len - 64, secret + 121);
  uint64_t result = (uint64_t)(uint32_t)len * MBT_XXH3_PRIME64_1;
  for (int i = 0; i < 4; i++) {
    uint64_t k0 = mbt_read_le64(secret + 11 + i * 16);
    uint64_t k1 = mbt_read_le64(secret + 11 + i * 16 + 8);
    result += mbt_xxh3_mul128_fold64(acc[i * 2] ^ k0, acc[i * 2 + 1] ^ k1);
  }
  return mbt_xxh3_avalanche(result);
}
