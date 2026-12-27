// AVX-512 kernels of arc_util (F/BW/VL + VBMI). Same rules as x86_avx2.cc: per-function target attributes, called only
// after arc::isa_available(Isa::Avx512). Kernels not listed in the table are inherited from the AVX2 level.
#include "kernels.hh"

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))

#include <immintrin.h>

#include <cstring>

#define ARC_TARGET __attribute__((target("avx2,bmi2,avx512f,avx512bw,avx512vl,avx512vbmi")))

namespace arc::detail {

bool avx512_compiled() { return true; }

namespace {

// ---- base64 encode: 48 input bytes -> 64 characters per step (vpermb + vpmultishiftqb + vpermb) --------------------
ARC_TARGET std::size_t b64_encode_avx512(const std::uint8_t* in, std::size_t n, char* out) {
    alignas(64) static const char kAlphabet[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    alignas(64) std::uint8_t perm_bytes[64];
    for (int g = 0; g < 16; ++g) { // dword g = bytes [b1 b0 b2 b1] of input group g
        perm_bytes[4 * g + 0] = static_cast<std::uint8_t>(3 * g + 1);
        perm_bytes[4 * g + 1] = static_cast<std::uint8_t>(3 * g + 0);
        perm_bytes[4 * g + 2] = static_cast<std::uint8_t>(3 * g + 2);
        perm_bytes[4 * g + 3] = static_cast<std::uint8_t>(3 * g + 1);
    }
    const __m512i perm = _mm512_load_si512(perm_bytes);
    const __m512i alphabet = _mm512_load_si512(kAlphabet);
    const __m512i ctrl = _mm512_set1_epi64(0x3036242A1016040ALL); // bit offsets 10,4,22,16 | 42,36,54,48
    std::size_t used = 0;
    while (n - used >= 48) {
        __m512i v = _mm512_maskz_loadu_epi8(0x0000FFFFFFFFFFFFULL, in + used);
        v = _mm512_permutexvar_epi8(perm, v);
        const __m512i idx = _mm512_multishift_epi64_epi8(ctrl, v); // vpermb below only looks at the low 6 bits
        _mm512_storeu_si512(out, _mm512_permutexvar_epi8(idx, alphabet));
        out += 64;
        used += 48;
    }
    return used;
}

// ---- base64 decode: 64 characters -> 48 bytes per step -------------------------------------------------------------
ARC_TARGET std::size_t b64_decode_avx512(const std::uint8_t* in, std::size_t n, std::uint8_t* out) {
    // ASCII -> 6-bit value, 0x80 for anything that is not in the alphabet (also catches whitespace and '=').
    alignas(64) static std::uint8_t tab[128];
    static const bool init = [] {
        for (int c = 0; c < 128; ++c) tab[c] = 0x80;
        for (int c = 'A'; c <= 'Z'; ++c) tab[c] = static_cast<std::uint8_t>(c - 'A');
        for (int c = 'a'; c <= 'z'; ++c) tab[c] = static_cast<std::uint8_t>(c - 'a' + 26);
        for (int c = '0'; c <= '9'; ++c) tab[c] = static_cast<std::uint8_t>(c - '0' + 52);
        tab['+'] = 62;
        tab['/'] = 63;
        return true;
    }();
    (void)init;
    alignas(64) std::uint8_t compact_bytes[64] = {0};
    for (int k = 0; k < 16; ++k) {
        compact_bytes[3 * k + 0] = static_cast<std::uint8_t>(4 * k + 2);
        compact_bytes[3 * k + 1] = static_cast<std::uint8_t>(4 * k + 1);
        compact_bytes[3 * k + 2] = static_cast<std::uint8_t>(4 * k + 0);
    }
    const __m512i t0 = _mm512_load_si512(tab), t1 = _mm512_load_si512(tab + 64);
    const __m512i compact = _mm512_load_si512(compact_bytes);
    const __m512i pack1 = _mm512_set1_epi32(0x01400140), pack2 = _mm512_set1_epi32(0x00011000);
    std::size_t used = 0;
    while (n - used >= 64) {
        const __m512i v = _mm512_loadu_si512(in + used);
        __m512i r = _mm512_permutex2var_epi8(t0, v, t1);
        if (_mm512_movepi8_mask(_mm512_or_si512(r, v))) break; // a non-alphabet byte (value >= 0x80 or byte >= 0x80)
        r = _mm512_madd_epi16(_mm512_maddubs_epi16(r, pack1), pack2);
        r = _mm512_permutexvar_epi8(compact, r);
        _mm512_mask_storeu_epi8(out, 0x0000FFFFFFFFFFFFULL, r);
        out += 48;
        used += 64;
    }
    return used;
}

// ---- md5_many: 16 independent messages per vector ------------------------------------------------------------------
#define ARC_LANES 16
#define ARC_VEC __m512i
#define ARC_ADD(a, b) _mm512_add_epi32((a), (b))
#define ARC_SET1(k) _mm512_set1_epi32(static_cast<int>(k))
#define ARC_LOADV(p) _mm512_load_si512(p)
#define ARC_STOREV(p, v) _mm512_store_si512(p, (v))
#define ARC_ROL(x, s) _mm512_rol_epi32((x), (s))
#define ARC_F(b, c, d) _mm512_ternarylogic_epi32((b), (c), (d), 0xCA) /* b ? c : d */
#define ARC_G(b, c, d) _mm512_ternarylogic_epi32((d), (b), (c), 0xCA) /* d ? b : c */
#define ARC_H(b, c, d) _mm512_ternarylogic_epi32((b), (c), (d), 0x96)
#define ARC_I(b, c, d) _mm512_ternarylogic_epi32((b), (c), (d), 0x39) /* c ^ (b | ~d) */

// 16x16 transpose of 32-bit words: M[w] lane l = word w of lane l's block.
ARC_TARGET static void arc_md5_load_block(const std::uint8_t* const* p, __m512i* M) {
    __m512i r[16], t[16], u[16];
    for (int l = 0; l < 16; ++l) r[l] = _mm512_loadu_si512(p[l]);
    for (int k = 0; k < 8; ++k) {
        t[2 * k] = _mm512_unpacklo_epi32(r[2 * k], r[2 * k + 1]);
        t[2 * k + 1] = _mm512_unpackhi_epi32(r[2 * k], r[2 * k + 1]);
    }
    for (int j = 0; j < 4; ++j) {
        u[4 * j + 0] = _mm512_unpacklo_epi64(t[4 * j + 0], t[4 * j + 2]);
        u[4 * j + 1] = _mm512_unpackhi_epi64(t[4 * j + 0], t[4 * j + 2]);
        u[4 * j + 2] = _mm512_unpacklo_epi64(t[4 * j + 1], t[4 * j + 3]);
        u[4 * j + 3] = _mm512_unpackhi_epi64(t[4 * j + 1], t[4 * j + 3]);
    }
    // u[4j+q], 128-bit lane L = word (4L+q) of rows 4j..4j+3.
#define ARC_GATHER(L)                                                                                  \
    for (int q = 0; q < 4; ++q) {                                                                      \
        const __m512i p01 = _mm512_shuffle_i32x4(u[q], u[4 + q], _MM_SHUFFLE(L, L, L, L));             \
        const __m512i p23 = _mm512_shuffle_i32x4(u[8 + q], u[12 + q], _MM_SHUFFLE(L, L, L, L));        \
        M[4 * (L) + q] = _mm512_shuffle_i32x4(p01, p23, _MM_SHUFFLE(2, 0, 2, 0));                      \
    }
    ARC_GATHER(0)
    ARC_GATHER(1)
    ARC_GATHER(2)
    ARC_GATHER(3)
#undef ARC_GATHER
}

#ifdef ARC_MD5_ASM
extern "C" void arc_md5x16_avx512(std::uint32_t (*S)[16], const void* M); // simd/md5_x16_avx512.S
#define ARC_MD5_COMPRESS_ASM(S, M) arc_md5x16_avx512((S), (M))
#endif
#include "md5_multi.inc"

ARC_TARGET void md5_many_avx512(const std::string_view* in, std::array<std::uint8_t, 16>* out, std::size_t count) {
    arc_md5_many_impl(in, out, count);
}

} // namespace

const Kernels kKernelsAvx512 = {b64_encode_avx512, b64_decode_avx512, nullptr, nullptr, md5_many_avx512, nullptr, nullptr};

} // namespace arc::detail

#else

namespace arc::detail {
bool avx512_compiled() { return false; }
const Kernels kKernelsAvx512 = {};
} // namespace arc::detail

#endif
