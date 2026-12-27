/* multi-buffer MD5 compression of 8 independent messages (AVX2): the 64 steps over the 8 lanes of ymm registers.
   void arc_md5x8_avx2(uint32_t (*S)[8], const void* M): rdi = S (4 vectors, a b c d), rsi = M (16 vectors,
   message word g of every lane). Same arithmetic as arc_md5_compress with the AVX2 macros of x86_avx2.cc. */
.intel_syntax noprefix
.section .rodata
.balign 32
.Lmd5k8:
    .long 0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee
    .long 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501
    .long 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be
    .long 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821
    .long 0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa
    .long 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8
    .long 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed
    .long 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a
    .long 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c
    .long 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70
    .long 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05
    .long 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665
    .long 0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039
    .long 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1
    .long 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1
    .long 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
.text
/* a = b + rol(a + FN(b,c,d) + M[g] + K[i], s); xmm4 = scratch, ymm14 = M[g] + K[i], ymm15 = all ones */
.macro PRE8 a, g, i
    vpbroadcastd ymm14, [rip + .Lmd5k8 + 4*\i]
    vpaddd  ymm14, ymm14, [rsi + 32*\g]
    vpaddd  \a, \a, ymm14
.endm
.macro POST8 a, b, s
    vpaddd  \a, \a, ymm4
    vpslld  ymm4, \a, \s
    vpsrld  \a, \a, 32 - \s
    vpor    \a, \a, ymm4
    vpaddd  \a, \a, \b
.endm
.macro STEP_F a, b, c, d, g, i, s
    PRE8    \a, \g, \i
    vpxor   ymm4, \c, \d
    vpand   ymm4, ymm4, \b
    vpxor   ymm4, ymm4, \d
    POST8   \a, \b, \s
.endm
.macro STEP_G a, b, c, d, g, i, s
    PRE8    \a, \g, \i
    vpxor   ymm4, \b, \c
    vpand   ymm4, ymm4, \d
    vpxor   ymm4, ymm4, \c
    POST8   \a, \b, \s
.endm
.macro STEP_H a, b, c, d, g, i, s
    PRE8    \a, \g, \i
    vpxor   ymm4, \b, \c
    vpxor   ymm4, ymm4, \d
    POST8   \a, \b, \s
.endm
.macro STEP_I a, b, c, d, g, i, s
    PRE8    \a, \g, \i
    vpxor   ymm4, \d, ymm15
    vpor    ymm4, ymm4, \b
    vpxor   ymm4, ymm4, \c
    POST8   \a, \b, \s
.endm
.globl arc_md5x8_avx2
.type arc_md5x8_avx2, @function
arc_md5x8_avx2:
    vpcmpeqd ymm15, ymm15, ymm15
    vmovdqu ymm0, [rdi]
    vmovdqu ymm1, [rdi + 32]
    vmovdqu ymm2, [rdi + 64]
    vmovdqu ymm3, [rdi + 96]
    vmovdqa ymm8, ymm0
    vmovdqa ymm9, ymm1
    vmovdqa ymm10, ymm2
    vmovdqa ymm11, ymm3
    STEP_F ymm0, ymm1, ymm2, ymm3, 0, 0, 7
    STEP_F ymm3, ymm0, ymm1, ymm2, 1, 1, 12
    STEP_F ymm2, ymm3, ymm0, ymm1, 2, 2, 17
    STEP_F ymm1, ymm2, ymm3, ymm0, 3, 3, 22
    STEP_F ymm0, ymm1, ymm2, ymm3, 4, 4, 7
    STEP_F ymm3, ymm0, ymm1, ymm2, 5, 5, 12
    STEP_F ymm2, ymm3, ymm0, ymm1, 6, 6, 17
    STEP_F ymm1, ymm2, ymm3, ymm0, 7, 7, 22
    STEP_F ymm0, ymm1, ymm2, ymm3, 8, 8, 7
    STEP_F ymm3, ymm0, ymm1, ymm2, 9, 9, 12
    STEP_F ymm2, ymm3, ymm0, ymm1, 10, 10, 17
    STEP_F ymm1, ymm2, ymm3, ymm0, 11, 11, 22
    STEP_F ymm0, ymm1, ymm2, ymm3, 12, 12, 7
    STEP_F ymm3, ymm0, ymm1, ymm2, 13, 13, 12
    STEP_F ymm2, ymm3, ymm0, ymm1, 14, 14, 17
    STEP_F ymm1, ymm2, ymm3, ymm0, 15, 15, 22
    STEP_G ymm0, ymm1, ymm2, ymm3, 1, 16, 5
    STEP_G ymm3, ymm0, ymm1, ymm2, 6, 17, 9
    STEP_G ymm2, ymm3, ymm0, ymm1, 11, 18, 14
    STEP_G ymm1, ymm2, ymm3, ymm0, 0, 19, 20
    STEP_G ymm0, ymm1, ymm2, ymm3, 5, 20, 5
    STEP_G ymm3, ymm0, ymm1, ymm2, 10, 21, 9
    STEP_G ymm2, ymm3, ymm0, ymm1, 15, 22, 14
    STEP_G ymm1, ymm2, ymm3, ymm0, 4, 23, 20
    STEP_G ymm0, ymm1, ymm2, ymm3, 9, 24, 5
    STEP_G ymm3, ymm0, ymm1, ymm2, 14, 25, 9
    STEP_G ymm2, ymm3, ymm0, ymm1, 3, 26, 14
    STEP_G ymm1, ymm2, ymm3, ymm0, 8, 27, 20
    STEP_G ymm0, ymm1, ymm2, ymm3, 13, 28, 5
    STEP_G ymm3, ymm0, ymm1, ymm2, 2, 29, 9
    STEP_G ymm2, ymm3, ymm0, ymm1, 7, 30, 14
    STEP_G ymm1, ymm2, ymm3, ymm0, 12, 31, 20
    STEP_H ymm0, ymm1, ymm2, ymm3, 5, 32, 4
    STEP_H ymm3, ymm0, ymm1, ymm2, 8, 33, 11
    STEP_H ymm2, ymm3, ymm0, ymm1, 11, 34, 16
    STEP_H ymm1, ymm2, ymm3, ymm0, 14, 35, 23
    STEP_H ymm0, ymm1, ymm2, ymm3, 1, 36, 4
    STEP_H ymm3, ymm0, ymm1, ymm2, 4, 37, 11
    STEP_H ymm2, ymm3, ymm0, ymm1, 7, 38, 16
    STEP_H ymm1, ymm2, ymm3, ymm0, 10, 39, 23
    STEP_H ymm0, ymm1, ymm2, ymm3, 13, 40, 4
    STEP_H ymm3, ymm0, ymm1, ymm2, 0, 41, 11
    STEP_H ymm2, ymm3, ymm0, ymm1, 3, 42, 16
    STEP_H ymm1, ymm2, ymm3, ymm0, 6, 43, 23
    STEP_H ymm0, ymm1, ymm2, ymm3, 9, 44, 4
    STEP_H ymm3, ymm0, ymm1, ymm2, 12, 45, 11
    STEP_H ymm2, ymm3, ymm0, ymm1, 15, 46, 16
    STEP_H ymm1, ymm2, ymm3, ymm0, 2, 47, 23
    STEP_I ymm0, ymm1, ymm2, ymm3, 0, 48, 6
    STEP_I ymm3, ymm0, ymm1, ymm2, 7, 49, 10
    STEP_I ymm2, ymm3, ymm0, ymm1, 14, 50, 15
    STEP_I ymm1, ymm2, ymm3, ymm0, 5, 51, 21
    STEP_I ymm0, ymm1, ymm2, ymm3, 12, 52, 6
    STEP_I ymm3, ymm0, ymm1, ymm2, 3, 53, 10
    STEP_I ymm2, ymm3, ymm0, ymm1, 10, 54, 15
    STEP_I ymm1, ymm2, ymm3, ymm0, 1, 55, 21
    STEP_I ymm0, ymm1, ymm2, ymm3, 8, 56, 6
    STEP_I ymm3, ymm0, ymm1, ymm2, 15, 57, 10
    STEP_I ymm2, ymm3, ymm0, ymm1, 6, 58, 15
    STEP_I ymm1, ymm2, ymm3, ymm0, 13, 59, 21
    STEP_I ymm0, ymm1, ymm2, ymm3, 4, 60, 6
    STEP_I ymm3, ymm0, ymm1, ymm2, 11, 61, 10
    STEP_I ymm2, ymm3, ymm0, ymm1, 2, 62, 15
    STEP_I ymm1, ymm2, ymm3, ymm0, 9, 63, 21
    vpaddd  ymm0, ymm0, ymm8
    vpaddd  ymm1, ymm1, ymm9
    vpaddd  ymm2, ymm2, ymm10
    vpaddd  ymm3, ymm3, ymm11
    vmovdqu [rdi], ymm0
    vmovdqu [rdi + 32], ymm1
    vmovdqu [rdi + 64], ymm2
    vmovdqu [rdi + 96], ymm3
    vzeroupper
    ret
.size arc_md5x8_avx2, .-arc_md5x8_avx2
.section .note.GNU-stack,"",@progbits
