// AVX2 kernels of arc_util. Compiled into every x86-64 build with per-function target attributes (no global -mavx2),
// and only called after arc::isa_available(Isa::Avx2) said the CPU can run them.
#include "kernels.hh"

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))

#include <immintrin.h>

#include <cstring>

#define ARC_TARGET __attribute__((target("avx2,bmi2")))

namespace arc::detail {

bool avx2_compiled() { return true; }

namespace {

// ---- base64 encode: 24 input bytes -> 32 characters per step -------------------------------------------------------
ARC_TARGET std::size_t b64_encode_avx2(const std::uint8_t* in, std::size_t n, char* out) {
    const __m256i shuf = _mm256_setr_epi8(1, 0, 2, 1, 4, 3, 5, 4, 7, 6, 8, 7, 10, 9, 11, 10, 1, 0, 2, 1, 4, 3, 5, 4, 7, 6, 8,
                                          7, 10, 9, 11, 10);
    const __m256i m0 = _mm256_set1_epi32(0x0fc0fc00), mul0 = _mm256_set1_epi32(0x04000040);
    const __m256i m1 = _mm256_set1_epi32(0x003f03f0), mul1 = _mm256_set1_epi32(0x01000010);
    const __m256i lut = _mm256_setr_epi8(71, -4, -4, -4, -4, -4, -4, -4, -4, -4, -4, -19, -16, 65, 0, 0, 71, -4, -4, -4, -4,
                                         -4, -4, -4, -4, -4, -4, -19, -16, 65, 0, 0);
    std::size_t used = 0;
    while (n - used >= 28) { // each step reads 28 bytes (two 16-byte loads), consumes 24
        const __m128i lo = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in + used));
        const __m128i hi = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in + used + 12));
        __m256i v = _mm256_inserti128_si256(_mm256_castsi128_si256(lo), hi, 1);
        v = _mm256_shuffle_epi8(v, shuf);
        const __m256i t1 = _mm256_mulhi_epu16(_mm256_and_si256(v, m0), mul0);
        const __m256i t3 = _mm256_mullo_epi16(_mm256_and_si256(v, m1), mul1);
        const __m256i idx = _mm256_or_si256(t1, t3); // 32 six-bit values
        __m256i r = _mm256_subs_epu8(idx, _mm256_set1_epi8(51));
        const __m256i less = _mm256_cmpgt_epi8(_mm256_set1_epi8(26), idx);
        r = _mm256_or_si256(r, _mm256_and_si256(less, _mm256_set1_epi8(13)));
        r = _mm256_add_epi8(_mm256_shuffle_epi8(lut, r), idx);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(out), r);
        out += 32;
        used += 24;
    }
    return used;
}

// ---- base64 decode: 32 characters -> 24 bytes per step; stops at the first block holding a non-alphabet byte ---------
ARC_TARGET std::size_t b64_decode_avx2(const std::uint8_t* in, std::size_t n, std::uint8_t* out) {
    const __m256i lut_lo = _mm256_setr_epi8(0x15, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x13, 0x1A, 0x1B, 0x1B,
                                            0x1B, 0x1A, 0x15, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x13,
                                            0x1A, 0x1B, 0x1B, 0x1B, 0x1A);
    const __m256i lut_hi = _mm256_setr_epi8(0x10, 0x10, 0x01, 0x02, 0x04, 0x08, 0x04, 0x08, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10,
                                            0x10, 0x10, 0x10, 0x10, 0x01, 0x02, 0x04, 0x08, 0x04, 0x08, 0x10, 0x10, 0x10,
                                            0x10, 0x10, 0x10, 0x10, 0x10);
    const __m256i lut_roll = _mm256_setr_epi8(0, 16, 19, 4, -65, -65, -71, -71, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 19, 4, -65, -65,
                                              -71, -71, 0, 0, 0, 0, 0, 0, 0, 0);
    const __m256i mask_0f = _mm256_set1_epi8(0x0f), mask_2f = _mm256_set1_epi8(0x2f);
    const __m256i pack1 = _mm256_set1_epi32(0x01400140), pack2 = _mm256_set1_epi32(0x00011000);
    const __m256i compact = _mm256_setr_epi8(2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, -1, -1, -1, -1, 2, 1, 0, 6, 5, 4, 10, 9,
                                             8, 14, 13, 12, -1, -1, -1, -1);
    const __m256i perm = _mm256_setr_epi32(0, 1, 2, 4, 5, 6, 7, 7);
    std::size_t used = 0;
    while (n - used >= 32) {
        __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(in + used));
        const __m256i hi_nib = _mm256_and_si256(_mm256_srli_epi32(v, 4), mask_0f);
        const __m256i lo_nib = _mm256_and_si256(v, mask_0f);
        const __m256i lo = _mm256_shuffle_epi8(lut_lo, lo_nib);
        const __m256i hi = _mm256_shuffle_epi8(lut_hi, hi_nib);
        if (!_mm256_testz_si256(lo, hi)) break; // something that is not a base64 alphabet character
        const __m256i eq_2f = _mm256_cmpeq_epi8(v, mask_2f);
        const __m256i roll = _mm256_shuffle_epi8(lut_roll, _mm256_add_epi8(eq_2f, hi_nib));
        v = _mm256_add_epi8(v, roll); // now 6-bit values
        v = _mm256_madd_epi16(_mm256_maddubs_epi16(v, pack1), pack2);
        v = _mm256_shuffle_epi8(v, compact);
        v = _mm256_permutevar8x32_epi32(v, perm);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), _mm256_castsi256_si128(v));
        _mm_storel_epi64(reinterpret_cast<__m128i*>(out + 16), _mm256_extracti128_si256(v, 1));
        out += 24;
        used += 32;
    }
    return used;
}

// ---- hex: 16 bytes -> 32 characters per step ----------------------------------------------------------------------
ARC_TARGET std::size_t hex_avx2(const std::uint8_t* in, std::size_t n, char* out) {
    const __m256i lut = _mm256_setr_epi8('0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f', '0', '1',
                                         '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f');
    const __m256i m = _mm256_set1_epi8(0x0f);
    std::size_t used = 0;
    while (n - used >= 16) {
        const __m256i w = _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(in + used)));
        // 0x00XY -> bytes [X, Y]: high nibble first.
        const __m256i t = _mm256_and_si256(_mm256_or_si256(_mm256_srli_epi16(w, 4), _mm256_slli_epi16(w, 8)), m);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(out), _mm256_shuffle_epi8(lut, t));
        out += 32;
        used += 16;
    }
    return used;
}

// ---- file-name sanitising: 32 bytes per step ----------------------------------------------------------------------
ARC_TARGET std::size_t sanitize_avx2(const char* in, std::size_t n, char* out) {
    // Invalid: bytes 0x00-0x1F and / \ : * ? " < > |. Nibble tables: bit k of lut_lo[l] set when the character with
    // high nibble class k and low nibble l is invalid; lut_hi maps the high nibble (2,3,5,7) to its class bit.
    alignas(32) static const std::int8_t lo_tab[16] = {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 3, 0, 14, 0, 2, 3};
    //   low nibble: 2 -> '"'(0x22) class0 ; A -> '*'(0x2A) class0 + ':'(0x3A) class1 ; C -> '<'(0x3C) class1,
    //   '\\'(0x5C) class2, '|'(0x7C) class3 ; E -> '>'(0x3E) class1 ; F -> '/'(0x2F) class0 + '?'(0x3F) class1
    // (values: 2->1, A->1|2=3, C->2|4|8=14, E->2, F->1|2=3)
    const __m128i l128 = _mm_load_si128(reinterpret_cast<const __m128i*>(lo_tab));
    const __m256i lut_lo = _mm256_broadcastsi128_si256(l128);
    const __m256i lut_hi = _mm256_setr_epi8(0, 0, 1, 2, 0, 4, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 0, 4, 0, 8, 0, 0, 0, 0,
                                            0, 0, 0, 0);
    const __m256i mask_0f = _mm256_set1_epi8(0x0f), c1f = _mm256_set1_epi8(0x1f), under = _mm256_set1_epi8('_');
    const __m256i zero = _mm256_setzero_si256();
    std::size_t used = 0;
    while (n - used >= 32) {
        const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(in + used));
        const __m256i lo = _mm256_shuffle_epi8(lut_lo, _mm256_and_si256(v, mask_0f));
        const __m256i hi = _mm256_shuffle_epi8(lut_hi, _mm256_and_si256(_mm256_srli_epi32(v, 4), mask_0f));
        const __m256i not_listed = _mm256_cmpeq_epi8(_mm256_and_si256(lo, hi), zero);
        const __m256i is_ctrl = _mm256_cmpeq_epi8(_mm256_min_epu8(v, c1f), v); // v <= 0x1F
        const __m256i ok = _mm256_andnot_si256(is_ctrl, not_listed);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(out + used), _mm256_blendv_epi8(under, v, ok));
        used += 32;
    }
    // Tail: one last overlapping window over the final 32 bytes (the operation is per byte and in/out are distinct
    // buffers, so re-doing some bytes is harmless). Needs n >= 32.
    if (used < n && n >= 32) {
        const std::size_t at = n - 32;
        const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(in + at));
        const __m256i lo = _mm256_shuffle_epi8(lut_lo, _mm256_and_si256(v, mask_0f));
        const __m256i hi = _mm256_shuffle_epi8(lut_hi, _mm256_and_si256(_mm256_srli_epi32(v, 4), mask_0f));
        const __m256i not_listed = _mm256_cmpeq_epi8(_mm256_and_si256(lo, hi), zero);
        const __m256i is_ctrl = _mm256_cmpeq_epi8(_mm256_min_epu8(v, c1f), v);
        const __m256i ok = _mm256_andnot_si256(is_ctrl, not_listed);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(out + at), _mm256_blendv_epi8(under, v, ok));
        used = n;
    }
    return used;
}

// ---- md5_many: 8 independent messages per vector ------------------------------------------------------------------
#define ARC_LANES 8
#define ARC_VEC __m256i
#define ARC_ADD(a, b) _mm256_add_epi32((a), (b))
#define ARC_SET1(k) _mm256_set1_epi32(static_cast<int>(k))
#define ARC_LOADV(p) _mm256_load_si256(reinterpret_cast<const __m256i*>(p))
#define ARC_STOREV(p, v) _mm256_store_si256(reinterpret_cast<__m256i*>(p), (v))
#define ARC_ROL(x, s) _mm256_or_si256(_mm256_slli_epi32((x), (s)), _mm256_srli_epi32((x), 32 - (s)))
#define ARC_F(b, c, d) _mm256_xor_si256((d), _mm256_and_si256((b), _mm256_xor_si256((c), (d))))
#define ARC_G(b, c, d) _mm256_xor_si256((c), _mm256_and_si256((d), _mm256_xor_si256((b), (c))))
#define ARC_H(b, c, d) _mm256_xor_si256(_mm256_xor_si256((b), (c)), (d))
#define ARC_I(b, c, d) _mm256_xor_si256((c), _mm256_or_si256((b), _mm256_xor_si256((d), _mm256_set1_epi32(-1))))

// Word w of each lane's block -> M[w] (8x8 transpose, twice).
ARC_TARGET static void arc_md5_load_block(const std::uint8_t* const* p, __m256i* M) {
    for (int half = 0; half < 2; ++half) {
        __m256i r[8];
        for (int l = 0; l < 8; ++l) r[l] = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p[l] + 32 * half));
        const __m256i t0 = _mm256_unpacklo_epi32(r[0], r[1]), t1 = _mm256_unpackhi_epi32(r[0], r[1]);
        const __m256i t2 = _mm256_unpacklo_epi32(r[2], r[3]), t3 = _mm256_unpackhi_epi32(r[2], r[3]);
        const __m256i t4 = _mm256_unpacklo_epi32(r[4], r[5]), t5 = _mm256_unpackhi_epi32(r[4], r[5]);
        const __m256i t6 = _mm256_unpacklo_epi32(r[6], r[7]), t7 = _mm256_unpackhi_epi32(r[6], r[7]);
        const __m256i u0 = _mm256_unpacklo_epi64(t0, t2), u1 = _mm256_unpackhi_epi64(t0, t2);
        const __m256i u2 = _mm256_unpacklo_epi64(t1, t3), u3 = _mm256_unpackhi_epi64(t1, t3);
        const __m256i u4 = _mm256_unpacklo_epi64(t4, t6), u5 = _mm256_unpackhi_epi64(t4, t6);
        const __m256i u6 = _mm256_unpacklo_epi64(t5, t7), u7 = _mm256_unpackhi_epi64(t5, t7);
        __m256i* o = M + 8 * half;
        o[0] = _mm256_permute2x128_si256(u0, u4, 0x20);
        o[4] = _mm256_permute2x128_si256(u0, u4, 0x31);
        o[1] = _mm256_permute2x128_si256(u1, u5, 0x20);
        o[5] = _mm256_permute2x128_si256(u1, u5, 0x31);
        o[2] = _mm256_permute2x128_si256(u2, u6, 0x20);
        o[6] = _mm256_permute2x128_si256(u2, u6, 0x31);
        o[3] = _mm256_permute2x128_si256(u3, u7, 0x20);
        o[7] = _mm256_permute2x128_si256(u3, u7, 0x31);
    }
}

#ifdef ARC_MD5_ASM
extern "C" void arc_md5x8_avx2(std::uint32_t (*S)[8], const void* M); // simd/md5_x8_avx2.S
#define ARC_MD5_COMPRESS_ASM(S, M) arc_md5x8_avx2((S), (M))
#endif
#include "md5_multi.inc"

ARC_TARGET void md5_many_avx2(const std::string_view* in, std::array<std::uint8_t, 16>* out, std::size_t count) {
    arc_md5_many_impl(in, out, count);
}

} // namespace

const Kernels kKernelsAvx2 = {b64_encode_avx2, b64_decode_avx2, hex_avx2, sanitize_avx2, md5_many_avx2, nullptr, nullptr};

} // namespace arc::detail

#else // not x86-64 / not GCC-compatible: nothing compiled in

namespace arc::detail {
bool avx2_compiled() { return false; }
const Kernels kKernelsAvx2 = {};
} // namespace arc::detail

#endif
