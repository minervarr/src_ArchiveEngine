// AArch64 Advanced SIMD (NEON) kernels of arc_util. NEON is mandatory on AArch64, so nothing is probed at run time.
#include "kernels.hh"

#if defined(__aarch64__)

#include <arm_neon.h>

#include <cstring>

#define ARC_TARGET

namespace arc::detail {

bool neon_compiled() { return true; }

namespace {

// ---- base64 encode: vld3q_u8 de-interleaves 16 groups; vqtbl4q_u8 is the 64-entry alphabet lookup ------------------
std::size_t b64_encode_neon(const std::uint8_t* in, std::size_t n, char* out) {
    static const char kAlphabet[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const uint8x16x4_t tbl = vld1q_u8_x4(reinterpret_cast<const std::uint8_t*>(kAlphabet));
    std::size_t used = 0;
    while (n - used >= 48) {
        const uint8x16x3_t v = vld3q_u8(in + used);
        uint8x16x4_t idx;
        idx.val[0] = vshrq_n_u8(v.val[0], 2);
        idx.val[1] = vorrq_u8(vshlq_n_u8(vandq_u8(v.val[0], vdupq_n_u8(3)), 4), vshrq_n_u8(v.val[1], 4));
        idx.val[2] = vorrq_u8(vshlq_n_u8(vandq_u8(v.val[1], vdupq_n_u8(15)), 2), vshrq_n_u8(v.val[2], 6));
        idx.val[3] = vandq_u8(v.val[2], vdupq_n_u8(63));
        uint8x16x4_t r;
        for (int k = 0; k < 4; ++k) r.val[k] = vqtbl4q_u8(tbl, idx.val[k]);
        vst4q_u8(reinterpret_cast<std::uint8_t*>(out), r);
        out += 64;
        used += 48;
    }
    return used;
}

// ---- base64 decode: 64 characters -> 48 bytes; invalid anything stops the loop -------------------------------------
std::size_t b64_decode_neon(const std::uint8_t* in, std::size_t n, std::uint8_t* out) {
    alignas(16) static std::uint8_t tab[128];
    static const bool init = [] {
        for (int c = 0; c < 128; ++c) tab[c] = 0xFF;
        for (int c = 'A'; c <= 'Z'; ++c) tab[c] = static_cast<std::uint8_t>(c - 'A');
        for (int c = 'a'; c <= 'z'; ++c) tab[c] = static_cast<std::uint8_t>(c - 'a' + 26);
        for (int c = '0'; c <= '9'; ++c) tab[c] = static_cast<std::uint8_t>(c - '0' + 52);
        tab['+'] = 62;
        tab['/'] = 63;
        return true;
    }();
    (void)init;
    const uint8x16x4_t ta = vld1q_u8_x4(tab), tb = vld1q_u8_x4(tab + 64);
    const uint8x16_t ff = vdupq_n_u8(0xFF), c64 = vdupq_n_u8(64);
    std::size_t used = 0;
    while (n - used >= 64) {
        const uint8x16x4_t v = vld4q_u8(in + used);
        uint8x16x4_t r;
        for (int k = 0; k < 4; ++k) {
            // bytes 0..63 from the first table, 64..127 from the second, >= 128 stay 0xFF (invalid)
            r.val[k] = vqtbx4q_u8(vqtbx4q_u8(ff, ta, v.val[k]), tb, vsubq_u8(v.val[k], c64));
        }
        const uint8x16_t mx = vmaxq_u8(vmaxq_u8(r.val[0], r.val[1]), vmaxq_u8(r.val[2], r.val[3]));
        if (vmaxvq_u8(mx) > 63) break;
        uint8x16x3_t o;
        o.val[0] = vorrq_u8(vshlq_n_u8(r.val[0], 2), vshrq_n_u8(r.val[1], 4));
        o.val[1] = vorrq_u8(vshlq_n_u8(r.val[1], 4), vshrq_n_u8(r.val[2], 2));
        o.val[2] = vorrq_u8(vshlq_n_u8(r.val[2], 6), r.val[3]);
        vst3q_u8(out, o);
        out += 48;
        used += 64;
    }
    return used;
}

// ---- hex ---------------------------------------------------------------------------------------------------------
std::size_t hex_neon(const std::uint8_t* in, std::size_t n, char* out) {
    static const char kHex[17] = "0123456789abcdef";
    const uint8x16_t lut = vld1q_u8(reinterpret_cast<const std::uint8_t*>(kHex));
    std::size_t used = 0;
    while (n - used >= 16) {
        const uint8x16_t v = vld1q_u8(in + used);
        uint8x16x2_t r;
        r.val[0] = vqtbl1q_u8(lut, vshrq_n_u8(v, 4));
        r.val[1] = vqtbl1q_u8(lut, vandq_u8(v, vdupq_n_u8(15)));
        vst2q_u8(reinterpret_cast<std::uint8_t*>(out), r); // interleave: high nibble char, low nibble char
        out += 32;
        used += 16;
    }
    return used;
}

// ---- file-name sanitising (same nibble tables as the AVX2 kernel) -------------------------------------------------
inline uint8x16_t sanitize16(uint8x16_t v, uint8x16_t lut_lo, uint8x16_t lut_hi) {
    const uint8x16_t lo = vqtbl1q_u8(lut_lo, vandq_u8(v, vdupq_n_u8(15)));
    const uint8x16_t hi = vqtbl1q_u8(lut_hi, vshrq_n_u8(v, 4));
    const uint8x16_t bad = vorrq_u8(vtstq_u8(lo, hi), vcleq_u8(v, vdupq_n_u8(0x1F)));
    return vbslq_u8(bad, vdupq_n_u8('_'), v);
}

std::size_t sanitize_neon(const char* in, std::size_t n, char* out) {
    static const std::uint8_t lo_tab[16] = {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 3, 0, 14, 0, 2, 3};
    static const std::uint8_t hi_tab[16] = {0, 0, 1, 2, 0, 4, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0};
    const uint8x16_t lut_lo = vld1q_u8(lo_tab), lut_hi = vld1q_u8(hi_tab);
    std::size_t used = 0;
    while (n - used >= 16) {
        const uint8x16_t v = vld1q_u8(reinterpret_cast<const std::uint8_t*>(in + used));
        vst1q_u8(reinterpret_cast<std::uint8_t*>(out + used), sanitize16(v, lut_lo, lut_hi));
        used += 16;
    }
    if (used < n && n >= 16) { // overlapping last window (in/out are distinct, the operation is per byte)
        const uint8x16_t v = vld1q_u8(reinterpret_cast<const std::uint8_t*>(in + n - 16));
        vst1q_u8(reinterpret_cast<std::uint8_t*>(out + n - 16), sanitize16(v, lut_lo, lut_hi));
        used = n;
    }
    return used;
}

// ---- md5_many: 4 independent messages per vector --------------------------------------------------------------------
#define ARC_LANES 4
#define ARC_VEC uint32x4_t
#define ARC_ADD(a, b) vaddq_u32((a), (b))
#define ARC_SET1(k) vdupq_n_u32(static_cast<std::uint32_t>(k))
#define ARC_LOADV(p) vld1q_u32(p)
#define ARC_STOREV(p, v) vst1q_u32(p, (v))
#define ARC_ROL(x, s) vsriq_n_u32(vshlq_n_u32((x), (s)), (x), 32 - (s))
#define ARC_F(b, c, d) vbslq_u32((b), (c), (d))
#define ARC_G(b, c, d) vbslq_u32((d), (b), (c))
#define ARC_H(b, c, d) veorq_u32(veorq_u32((b), (c)), (d))
#define ARC_I(b, c, d) veorq_u32((c), vornq_u32((b), (d)))

static void arc_md5_load_block(const std::uint8_t* const* p, uint32x4_t* M) {
    for (int k = 0; k < 4; ++k) {
        const uint32x4_t r0 = vld1q_u32(reinterpret_cast<const std::uint32_t*>(p[0] + 16 * k));
        const uint32x4_t r1 = vld1q_u32(reinterpret_cast<const std::uint32_t*>(p[1] + 16 * k));
        const uint32x4_t r2 = vld1q_u32(reinterpret_cast<const std::uint32_t*>(p[2] + 16 * k));
        const uint32x4_t r3 = vld1q_u32(reinterpret_cast<const std::uint32_t*>(p[3] + 16 * k));
        const uint32x4_t t0 = vtrn1q_u32(r0, r1), t1 = vtrn2q_u32(r0, r1);
        const uint32x4_t t2 = vtrn1q_u32(r2, r3), t3 = vtrn2q_u32(r2, r3);
        M[4 * k + 0] = vreinterpretq_u32_u64(vtrn1q_u64(vreinterpretq_u64_u32(t0), vreinterpretq_u64_u32(t2)));
        M[4 * k + 1] = vreinterpretq_u32_u64(vtrn1q_u64(vreinterpretq_u64_u32(t1), vreinterpretq_u64_u32(t3)));
        M[4 * k + 2] = vreinterpretq_u32_u64(vtrn2q_u64(vreinterpretq_u64_u32(t0), vreinterpretq_u64_u32(t2)));
        M[4 * k + 3] = vreinterpretq_u32_u64(vtrn2q_u64(vreinterpretq_u64_u32(t1), vreinterpretq_u64_u32(t3)));
    }
}

#include "md5_multi.inc"

void md5_many_neon(const std::string_view* in, std::array<std::uint8_t, 16>* out, std::size_t count) {
    arc_md5_many_impl(in, out, count);
}

} // namespace

const Kernels kKernelsNeon = {b64_encode_neon, b64_decode_neon, hex_neon, sanitize_neon, md5_many_neon, nullptr, nullptr};

} // namespace arc::detail

// ---- SHA-1 / SHA-256 on the ARMv8 crypto extension (separate CPU feature: checked with AT_HWCAP in cpu.cc) -----------
#if defined(__clang__)
#define ARC_SHA_TARGET __attribute__((target("sha2")))
#else
#define ARC_SHA_TARGET __attribute__((target("+sha2")))
#endif

namespace arc::detail {

bool neon_sha_compiled() { return true; }

namespace {

ARC_SHA_TARGET void sha256_blocks_arm(std::uint32_t state[8], const std::uint8_t* data, std::size_t nblocks) {
    const std::uint32_t* K = sha256_k();
    uint32x4_t abcd = vld1q_u32(state), efgh = vld1q_u32(state + 4);
    for (; nblocks; --nblocks, data += 64) {
        const uint32x4_t abcd_save = abcd, efgh_save = efgh;
        uint32x4_t m[4];
        for (int i = 0; i < 4; ++i) m[i] = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 16 * i)));
#pragma GCC unroll 16
        for (int i = 0; i < 16; ++i) {
            const uint32x4_t wk = vaddq_u32(m[i & 3], vld1q_u32(K + 4 * i));
            if (i < 12) m[i & 3] = vsha256su1q_u32(vsha256su0q_u32(m[i & 3], m[(i + 1) & 3]), m[(i + 2) & 3], m[(i + 3) & 3]);
            const uint32x4_t prev = abcd;
            abcd = vsha256hq_u32(abcd, efgh, wk);
            efgh = vsha256h2q_u32(efgh, prev, wk);
        }
        abcd = vaddq_u32(abcd, abcd_save);
        efgh = vaddq_u32(efgh, efgh_save);
    }
    vst1q_u32(state, abcd);
    vst1q_u32(state + 4, efgh);
}

ARC_SHA_TARGET void sha1_blocks_arm(std::uint32_t state[5], const std::uint8_t* data, std::size_t nblocks) {
    static const std::uint32_t kRound[4] = {0x5a827999, 0x6ed9eba1, 0x8f1bbcdc, 0xca62c1d6};
    uint32x4_t abcd = vld1q_u32(state);
    std::uint32_t e0 = state[4];
    for (; nblocks; --nblocks, data += 64) {
        const uint32x4_t abcd_save = abcd;
        const std::uint32_t e_save = e0;
        uint32x4_t m[4];
        for (int i = 0; i < 4; ++i) m[i] = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 16 * i)));
#pragma GCC unroll 20
        for (int i = 0; i < 20; ++i) {
            const uint32x4_t wk = vaddq_u32(m[i & 3], vdupq_n_u32(kRound[i / 5]));
            if (i < 16) m[i & 3] = vsha1su1q_u32(vsha1su0q_u32(m[i & 3], m[(i + 1) & 3], m[(i + 2) & 3]), m[(i + 3) & 3]);
            const std::uint32_t e1 = vsha1h_u32(vgetq_lane_u32(abcd, 0));
            switch (i / 5) {
            case 0: abcd = vsha1cq_u32(abcd, e0, wk); break;
            case 2: abcd = vsha1mq_u32(abcd, e0, wk); break;
            default: abcd = vsha1pq_u32(abcd, e0, wk); break;
            }
            e0 = e1;
        }
        abcd = vaddq_u32(abcd, abcd_save);
        e0 += e_save;
    }
    vst1q_u32(state, abcd);
    state[4] = e0;
}

} // namespace

const Kernels kKernelsNeonSha = {nullptr, nullptr, nullptr, nullptr, nullptr, sha256_blocks_arm, sha1_blocks_arm};

} // namespace arc::detail

#else

namespace arc::detail {
bool neon_compiled() { return false; }
bool neon_sha_compiled() { return false; }
const Kernels kKernelsNeon = {};
const Kernels kKernelsNeonSha = {};
} // namespace arc::detail

#endif
