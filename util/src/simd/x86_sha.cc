// SHA-NI kernels (SHA-1 and SHA-256), x86-64. Selected at run time only when the CPU reports sha + sse4.1 + ssse3.
#include "kernels.hh"

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))

#include <immintrin.h>

#define ARC_TARGET __attribute__((target("sha,sse4.1,ssse3")))
#if defined(__clang__)
#define ARC_UNROLL _Pragma("clang loop unroll(full)")
#else
#define ARC_UNROLL _Pragma("GCC unroll 20")
#endif

namespace arc::detail {

bool x86_sha_compiled() { return true; }

namespace {

ARC_TARGET void sha256_blocks_ni(std::uint32_t state[8], const std::uint8_t* data, std::size_t nblocks) {
    const std::uint32_t* K = sha256_k();
    const __m128i kMask = _mm_set_epi64x(0x0c0d0e0f08090a0bULL, 0x0405060700010203ULL);
    __m128i tmp = _mm_loadu_si128(reinterpret_cast<const __m128i*>(&state[0]));    // DCBA
    __m128i state1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(&state[4])); // HGFE
    tmp = _mm_shuffle_epi32(tmp, 0xB1);                                            // CDAB
    state1 = _mm_shuffle_epi32(state1, 0x1B);                                      // EFGH
    __m128i state0 = _mm_alignr_epi8(tmp, state1, 8);                              // ABEF
    state1 = _mm_blend_epi16(state1, tmp, 0xF0);                                   // CDGH

    for (; nblocks; --nblocks, data += 64) {
        const __m128i abef_save = state0, cdgh_save = state1;
        __m128i m[4];
        ARC_UNROLL
        for (int i = 0; i < 16; ++i) {
            if (i < 4) m[i] = _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(data + 16 * i)), kMask);
            const __m128i cur = m[i & 3];
            __m128i msg = _mm_add_epi32(cur, _mm_loadu_si128(reinterpret_cast<const __m128i*>(K + 4 * i)));
            state1 = _mm_sha256rnds2_epu32(state1, state0, msg);
            if (i >= 3 && i < 15) { // message schedule for group i+1
                __m128i nx = _mm_add_epi32(m[(i + 1) & 3], _mm_alignr_epi8(cur, m[(i + 3) & 3], 4));
                m[(i + 1) & 3] = _mm_sha256msg2_epu32(nx, cur);
            }
            msg = _mm_shuffle_epi32(msg, 0x0E);
            state0 = _mm_sha256rnds2_epu32(state0, state1, msg);
            if (i >= 1 && i < 13) m[(i + 3) & 3] = _mm_sha256msg1_epu32(m[(i + 3) & 3], cur);
        }
        state0 = _mm_add_epi32(state0, abef_save);
        state1 = _mm_add_epi32(state1, cdgh_save);
    }

    tmp = _mm_shuffle_epi32(state0, 0x1B);       // FEBA
    state1 = _mm_shuffle_epi32(state1, 0xB1);    // DCHG
    state0 = _mm_blend_epi16(tmp, state1, 0xF0); // DCBA
    state1 = _mm_alignr_epi8(state1, tmp, 8);    // HGFE
    _mm_storeu_si128(reinterpret_cast<__m128i*>(&state[0]), state0);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(&state[4]), state1);
}

ARC_TARGET void sha1_blocks_ni(std::uint32_t state[5], const std::uint8_t* data, std::size_t nblocks) {
    const __m128i kMask = _mm_set_epi64x(0x0001020304050607ULL, 0x08090a0b0c0d0e0fULL);
    __m128i abcd = _mm_shuffle_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(state)), 0x1B);
    __m128i e0 = _mm_set_epi32(static_cast<int>(state[4]), 0, 0, 0);

    for (; nblocks; --nblocks, data += 64) {
        const __m128i abcd_save = abcd, e0_save = e0;
        __m128i m[4], e[2] = {e0, _mm_setzero_si128()};
        ARC_UNROLL
        for (int i = 0; i < 20; ++i) {
            const int cur = i & 1, oth = cur ^ 1;
            if (i < 4) m[i] = _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(data + 16 * i)), kMask);
            if (i == 0) e[0] = _mm_add_epi32(e[0], m[0]);
            else e[cur] = _mm_sha1nexte_epu32(e[cur], m[i & 3]);
            e[oth] = abcd;
            if (i >= 3 && i <= 18) m[(i + 1) & 3] = _mm_sha1msg2_epu32(m[(i + 1) & 3], m[i & 3]);
            // the immediate must be a constant: i/5 is folded by the unroll
            switch (i / 5) {
            case 0: abcd = _mm_sha1rnds4_epu32(abcd, e[cur], 0); break;
            case 1: abcd = _mm_sha1rnds4_epu32(abcd, e[cur], 1); break;
            case 2: abcd = _mm_sha1rnds4_epu32(abcd, e[cur], 2); break;
            default: abcd = _mm_sha1rnds4_epu32(abcd, e[cur], 3); break;
            }
            if (i >= 1 && i <= 16) m[(i + 3) & 3] = _mm_sha1msg1_epu32(m[(i + 3) & 3], m[i & 3]);
            if (i >= 2 && i <= 17) m[(i + 2) & 3] = _mm_xor_si128(m[(i + 2) & 3], m[i & 3]);
        }
        e0 = _mm_sha1nexte_epu32(e[0], e0_save); // e[0] = ABCD before the last group
        abcd = _mm_add_epi32(abcd, abcd_save);
    }
    _mm_storeu_si128(reinterpret_cast<__m128i*>(state), _mm_shuffle_epi32(abcd, 0x1B));
    state[4] = static_cast<std::uint32_t>(_mm_extract_epi32(e0, 3));
}

} // namespace

const Kernels kKernelsX86Sha = {nullptr, nullptr, nullptr, nullptr, nullptr, sha256_blocks_ni, sha1_blocks_ni};

} // namespace arc::detail

#else

namespace arc::detail {
bool x86_sha_compiled() { return false; }
const Kernels kKernelsX86Sha = {};
} // namespace arc::detail

#endif
