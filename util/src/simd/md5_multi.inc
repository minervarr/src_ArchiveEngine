// Shared body of the multi-buffer MD5 (included by the AVX2 and AVX-512 translation units, which define the
// ARC_* vector macros first). Each vector lane is an independent message; lanes that finish pick the next input.
// Not a header: no include guard on purpose, it is included once per translation unit.
//
// Required macros: ARC_TARGET, ARC_LANES, ARC_VEC, ARC_ADD(a,b), ARC_SET1(u32), ARC_LOADV(ptr), ARC_STOREV(ptr,v),
// ARC_ROL(x,imm), ARC_F/G/H/I(b,c,d) and the function arc_md5_load_block(ptrs, M).

#define ARC_STEP(FN, a, b, c, d, g, k, s) \
    a = ARC_ADD(b, ARC_ROL(ARC_ADD(ARC_ADD(a, FN(b, c, d)), ARC_ADD(M[g], ARC_SET1(k))), s))

__attribute__((unused)) ARC_TARGET static void arc_md5_compress(std::uint32_t (*S)[ARC_LANES], const ARC_VEC* M) {
    ARC_VEC a = ARC_LOADV(S[0]), b = ARC_LOADV(S[1]), c = ARC_LOADV(S[2]), d = ARC_LOADV(S[3]);
    const ARC_VEC a0 = a, b0 = b, c0 = c, d0 = d;
    ARC_STEP(ARC_F, a, b, c, d, 0, 0xd76aa478u, 7);
    ARC_STEP(ARC_F, d, a, b, c, 1, 0xe8c7b756u, 12);
    ARC_STEP(ARC_F, c, d, a, b, 2, 0x242070dbu, 17);
    ARC_STEP(ARC_F, b, c, d, a, 3, 0xc1bdceeeu, 22);
    ARC_STEP(ARC_F, a, b, c, d, 4, 0xf57c0fafu, 7);
    ARC_STEP(ARC_F, d, a, b, c, 5, 0x4787c62au, 12);
    ARC_STEP(ARC_F, c, d, a, b, 6, 0xa8304613u, 17);
    ARC_STEP(ARC_F, b, c, d, a, 7, 0xfd469501u, 22);
    ARC_STEP(ARC_F, a, b, c, d, 8, 0x698098d8u, 7);
    ARC_STEP(ARC_F, d, a, b, c, 9, 0x8b44f7afu, 12);
    ARC_STEP(ARC_F, c, d, a, b, 10, 0xffff5bb1u, 17);
    ARC_STEP(ARC_F, b, c, d, a, 11, 0x895cd7beu, 22);
    ARC_STEP(ARC_F, a, b, c, d, 12, 0x6b901122u, 7);
    ARC_STEP(ARC_F, d, a, b, c, 13, 0xfd987193u, 12);
    ARC_STEP(ARC_F, c, d, a, b, 14, 0xa679438eu, 17);
    ARC_STEP(ARC_F, b, c, d, a, 15, 0x49b40821u, 22);
    ARC_STEP(ARC_G, a, b, c, d, 1, 0xf61e2562u, 5);
    ARC_STEP(ARC_G, d, a, b, c, 6, 0xc040b340u, 9);
    ARC_STEP(ARC_G, c, d, a, b, 11, 0x265e5a51u, 14);
    ARC_STEP(ARC_G, b, c, d, a, 0, 0xe9b6c7aau, 20);
    ARC_STEP(ARC_G, a, b, c, d, 5, 0xd62f105du, 5);
    ARC_STEP(ARC_G, d, a, b, c, 10, 0x02441453u, 9);
    ARC_STEP(ARC_G, c, d, a, b, 15, 0xd8a1e681u, 14);
    ARC_STEP(ARC_G, b, c, d, a, 4, 0xe7d3fbc8u, 20);
    ARC_STEP(ARC_G, a, b, c, d, 9, 0x21e1cde6u, 5);
    ARC_STEP(ARC_G, d, a, b, c, 14, 0xc33707d6u, 9);
    ARC_STEP(ARC_G, c, d, a, b, 3, 0xf4d50d87u, 14);
    ARC_STEP(ARC_G, b, c, d, a, 8, 0x455a14edu, 20);
    ARC_STEP(ARC_G, a, b, c, d, 13, 0xa9e3e905u, 5);
    ARC_STEP(ARC_G, d, a, b, c, 2, 0xfcefa3f8u, 9);
    ARC_STEP(ARC_G, c, d, a, b, 7, 0x676f02d9u, 14);
    ARC_STEP(ARC_G, b, c, d, a, 12, 0x8d2a4c8au, 20);
    ARC_STEP(ARC_H, a, b, c, d, 5, 0xfffa3942u, 4);
    ARC_STEP(ARC_H, d, a, b, c, 8, 0x8771f681u, 11);
    ARC_STEP(ARC_H, c, d, a, b, 11, 0x6d9d6122u, 16);
    ARC_STEP(ARC_H, b, c, d, a, 14, 0xfde5380cu, 23);
    ARC_STEP(ARC_H, a, b, c, d, 1, 0xa4beea44u, 4);
    ARC_STEP(ARC_H, d, a, b, c, 4, 0x4bdecfa9u, 11);
    ARC_STEP(ARC_H, c, d, a, b, 7, 0xf6bb4b60u, 16);
    ARC_STEP(ARC_H, b, c, d, a, 10, 0xbebfbc70u, 23);
    ARC_STEP(ARC_H, a, b, c, d, 13, 0x289b7ec6u, 4);
    ARC_STEP(ARC_H, d, a, b, c, 0, 0xeaa127fau, 11);
    ARC_STEP(ARC_H, c, d, a, b, 3, 0xd4ef3085u, 16);
    ARC_STEP(ARC_H, b, c, d, a, 6, 0x04881d05u, 23);
    ARC_STEP(ARC_H, a, b, c, d, 9, 0xd9d4d039u, 4);
    ARC_STEP(ARC_H, d, a, b, c, 12, 0xe6db99e5u, 11);
    ARC_STEP(ARC_H, c, d, a, b, 15, 0x1fa27cf8u, 16);
    ARC_STEP(ARC_H, b, c, d, a, 2, 0xc4ac5665u, 23);
    ARC_STEP(ARC_I, a, b, c, d, 0, 0xf4292244u, 6);
    ARC_STEP(ARC_I, d, a, b, c, 7, 0x432aff97u, 10);
    ARC_STEP(ARC_I, c, d, a, b, 14, 0xab9423a7u, 15);
    ARC_STEP(ARC_I, b, c, d, a, 5, 0xfc93a039u, 21);
    ARC_STEP(ARC_I, a, b, c, d, 12, 0x655b59c3u, 6);
    ARC_STEP(ARC_I, d, a, b, c, 3, 0x8f0ccc92u, 10);
    ARC_STEP(ARC_I, c, d, a, b, 10, 0xffeff47du, 15);
    ARC_STEP(ARC_I, b, c, d, a, 1, 0x85845dd1u, 21);
    ARC_STEP(ARC_I, a, b, c, d, 8, 0x6fa87e4fu, 6);
    ARC_STEP(ARC_I, d, a, b, c, 15, 0xfe2ce6e0u, 10);
    ARC_STEP(ARC_I, c, d, a, b, 6, 0xa3014314u, 15);
    ARC_STEP(ARC_I, b, c, d, a, 13, 0x4e0811a1u, 21);
    ARC_STEP(ARC_I, a, b, c, d, 4, 0xf7537e82u, 6);
    ARC_STEP(ARC_I, d, a, b, c, 11, 0xbd3af235u, 10);
    ARC_STEP(ARC_I, c, d, a, b, 2, 0x2ad7d2bbu, 15);
    ARC_STEP(ARC_I, b, c, d, a, 9, 0xeb86d391u, 21);
    ARC_STOREV(S[0], ARC_ADD(a, a0));
    ARC_STOREV(S[1], ARC_ADD(b, b0));
    ARC_STOREV(S[2], ARC_ADD(c, c0));
    ARC_STOREV(S[3], ARC_ADD(d, d0));
}
#undef ARC_STEP

namespace {

struct Md5Lane {
    const std::uint8_t* cur = nullptr; // next full block of the input
    const std::uint8_t* tp = nullptr;  // next padded tail block
    std::size_t full = 0;              // full 64-byte blocks left in the input
    int tail_left = 0;                 // padded tail blocks left (1 or 2)
    std::size_t job = 0;
    bool active = false;
    alignas(16) std::uint8_t tail[128];
};

} // namespace

ARC_TARGET static void arc_md5_many_impl(const std::string_view* in, std::array<std::uint8_t, 16>* out,
                                         std::size_t count) {
    alignas(64) static const std::uint8_t kZero[64] = {0};
    Md5Lane lanes[ARC_LANES];
    alignas(64) std::uint32_t S[4][ARC_LANES];
    std::size_t next = 0;
    int nactive = 0;

    auto start = [&](int l) {
        if (next >= count) return;
        Md5Lane& L = lanes[l];
        const std::string_view s = in[next];
        L.job = next++;
        const auto* data = reinterpret_cast<const std::uint8_t*>(s.data());
        L.full = s.size() / 64;
        L.cur = data;
        const std::size_t rem = s.size() - L.full * 64;
        std::memset(L.tail, 0, sizeof L.tail);
        if (rem) std::memcpy(L.tail, data + L.full * 64, rem);
        L.tail[rem] = 0x80;
        const std::size_t tail_len = (rem < 56) ? 64 : 128;
        const std::uint64_t bits = static_cast<std::uint64_t>(s.size()) * 8;
        std::memcpy(L.tail + tail_len - 8, &bits, 8); // little-endian host (x86-64, AArch64)
        L.tp = L.tail;
        L.tail_left = static_cast<int>(tail_len / 64);
        L.active = true;
        ++nactive;
        S[0][l] = 0x67452301u;
        S[1][l] = 0xefcdab89u;
        S[2][l] = 0x98badcfeu;
        S[3][l] = 0x10325476u;
    };

    for (int l = 0; l < ARC_LANES; ++l) start(l);

    while (nactive > 0) {
        const std::uint8_t* ptr[ARC_LANES];
        for (int l = 0; l < ARC_LANES; ++l) ptr[l] = !lanes[l].active ? kZero : (lanes[l].full ? lanes[l].cur : lanes[l].tp);
        ARC_VEC M[16];
        arc_md5_load_block(ptr, M);
#ifdef ARC_MD5_COMPRESS_ASM
        ARC_MD5_COMPRESS_ASM(S, M); // hand-written assembly (md5_x8_avx2.S / md5_x16_avx512.S), 1.12-1.14x faster end to end
#else
        arc_md5_compress(S, M);
#endif
        for (int l = 0; l < ARC_LANES; ++l) {
            Md5Lane& L = lanes[l];
            if (!L.active) continue;
            if (L.full) {
                L.cur += 64;
                --L.full;
            } else {
                L.tp += 64;
                --L.tail_left;
            }
            if (L.full == 0 && L.tail_left == 0) {
                const std::uint32_t d[4] = {S[0][l], S[1][l], S[2][l], S[3][l]};
                std::memcpy(out[L.job].data(), d, 16);
                L.active = false;
                --nactive;
                start(l);
            }
        }
    }
}
