/* multi-buffer MD5 compression of 16 independent messages (AVX-512): the 64 steps over the 16 lanes of zmm registers,
   with vpternlogd for the four round functions and vprold for the rotate.
   void arc_md5x16_avx512(uint32_t (*S)[16], const void* M): rdi = S (4 vectors), rsi = M (16 vectors).
   Same arithmetic as arc_md5_compress with the AVX-512 macros of x86_avx512.cc. */
.intel_syntax noprefix
.section .rodata
.balign 64
.Lmd5k16:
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
.macro PRE16 a, g, i
    vpaddd  \a, \a, [rsi + 64*\g]
    vpaddd  \a, \a, dword ptr [rip + .Lmd5k16 + 4*\i]{1to16}
.endm
.macro POST16 a, b, s
    vpaddd  \a, \a, zmm4
    vprold  \a, \a, \s
    vpaddd  \a, \a, \b
.endm
.macro STEP_F a, b, c, d, g, i, s
    PRE16   \a, \g, \i
    vmovdqa32 zmm4, \b
    vpternlogd zmm4, \c, \d, 0xCA
    POST16  \a, \b, \s
.endm
.macro STEP_G a, b, c, d, g, i, s
    PRE16   \a, \g, \i
    vmovdqa32 zmm4, \d
    vpternlogd zmm4, \b, \c, 0xCA
    POST16  \a, \b, \s
.endm
.macro STEP_H a, b, c, d, g, i, s
    PRE16   \a, \g, \i
    vmovdqa32 zmm4, \b
    vpternlogd zmm4, \c, \d, 0x96
    POST16  \a, \b, \s
.endm
.macro STEP_I a, b, c, d, g, i, s
    PRE16   \a, \g, \i
    vmovdqa32 zmm4, \b
    vpternlogd zmm4, \c, \d, 0x39
    POST16  \a, \b, \s
.endm
.globl arc_md5x16_avx512
.type arc_md5x16_avx512, @function
arc_md5x16_avx512:
    vmovdqu32 zmm0, [rdi]
    vmovdqu32 zmm1, [rdi + 64]
    vmovdqu32 zmm2, [rdi + 128]
    vmovdqu32 zmm3, [rdi + 192]
    vmovdqa32 zmm8, zmm0
    vmovdqa32 zmm9, zmm1
    vmovdqa32 zmm10, zmm2
    vmovdqa32 zmm11, zmm3
    STEP_F zmm0, zmm1, zmm2, zmm3, 0, 0, 7
    STEP_F zmm3, zmm0, zmm1, zmm2, 1, 1, 12
    STEP_F zmm2, zmm3, zmm0, zmm1, 2, 2, 17
    STEP_F zmm1, zmm2, zmm3, zmm0, 3, 3, 22
    STEP_F zmm0, zmm1, zmm2, zmm3, 4, 4, 7
    STEP_F zmm3, zmm0, zmm1, zmm2, 5, 5, 12
    STEP_F zmm2, zmm3, zmm0, zmm1, 6, 6, 17
    STEP_F zmm1, zmm2, zmm3, zmm0, 7, 7, 22
    STEP_F zmm0, zmm1, zmm2, zmm3, 8, 8, 7
    STEP_F zmm3, zmm0, zmm1, zmm2, 9, 9, 12
    STEP_F zmm2, zmm3, zmm0, zmm1, 10, 10, 17
    STEP_F zmm1, zmm2, zmm3, zmm0, 11, 11, 22
    STEP_F zmm0, zmm1, zmm2, zmm3, 12, 12, 7
    STEP_F zmm3, zmm0, zmm1, zmm2, 13, 13, 12
    STEP_F zmm2, zmm3, zmm0, zmm1, 14, 14, 17
    STEP_F zmm1, zmm2, zmm3, zmm0, 15, 15, 22
    STEP_G zmm0, zmm1, zmm2, zmm3, 1, 16, 5
    STEP_G zmm3, zmm0, zmm1, zmm2, 6, 17, 9
    STEP_G zmm2, zmm3, zmm0, zmm1, 11, 18, 14
    STEP_G zmm1, zmm2, zmm3, zmm0, 0, 19, 20
    STEP_G zmm0, zmm1, zmm2, zmm3, 5, 20, 5
    STEP_G zmm3, zmm0, zmm1, zmm2, 10, 21, 9
    STEP_G zmm2, zmm3, zmm0, zmm1, 15, 22, 14
    STEP_G zmm1, zmm2, zmm3, zmm0, 4, 23, 20
    STEP_G zmm0, zmm1, zmm2, zmm3, 9, 24, 5
    STEP_G zmm3, zmm0, zmm1, zmm2, 14, 25, 9
    STEP_G zmm2, zmm3, zmm0, zmm1, 3, 26, 14
    STEP_G zmm1, zmm2, zmm3, zmm0, 8, 27, 20
    STEP_G zmm0, zmm1, zmm2, zmm3, 13, 28, 5
    STEP_G zmm3, zmm0, zmm1, zmm2, 2, 29, 9
    STEP_G zmm2, zmm3, zmm0, zmm1, 7, 30, 14
    STEP_G zmm1, zmm2, zmm3, zmm0, 12, 31, 20
    STEP_H zmm0, zmm1, zmm2, zmm3, 5, 32, 4
    STEP_H zmm3, zmm0, zmm1, zmm2, 8, 33, 11
    STEP_H zmm2, zmm3, zmm0, zmm1, 11, 34, 16
    STEP_H zmm1, zmm2, zmm3, zmm0, 14, 35, 23
    STEP_H zmm0, zmm1, zmm2, zmm3, 1, 36, 4
    STEP_H zmm3, zmm0, zmm1, zmm2, 4, 37, 11
    STEP_H zmm2, zmm3, zmm0, zmm1, 7, 38, 16
    STEP_H zmm1, zmm2, zmm3, zmm0, 10, 39, 23
    STEP_H zmm0, zmm1, zmm2, zmm3, 13, 40, 4
    STEP_H zmm3, zmm0, zmm1, zmm2, 0, 41, 11
    STEP_H zmm2, zmm3, zmm0, zmm1, 3, 42, 16
    STEP_H zmm1, zmm2, zmm3, zmm0, 6, 43, 23
    STEP_H zmm0, zmm1, zmm2, zmm3, 9, 44, 4
    STEP_H zmm3, zmm0, zmm1, zmm2, 12, 45, 11
    STEP_H zmm2, zmm3, zmm0, zmm1, 15, 46, 16
    STEP_H zmm1, zmm2, zmm3, zmm0, 2, 47, 23
    STEP_I zmm0, zmm1, zmm2, zmm3, 0, 48, 6
    STEP_I zmm3, zmm0, zmm1, zmm2, 7, 49, 10
    STEP_I zmm2, zmm3, zmm0, zmm1, 14, 50, 15
    STEP_I zmm1, zmm2, zmm3, zmm0, 5, 51, 21
    STEP_I zmm0, zmm1, zmm2, zmm3, 12, 52, 6
    STEP_I zmm3, zmm0, zmm1, zmm2, 3, 53, 10
    STEP_I zmm2, zmm3, zmm0, zmm1, 10, 54, 15
    STEP_I zmm1, zmm2, zmm3, zmm0, 1, 55, 21
    STEP_I zmm0, zmm1, zmm2, zmm3, 8, 56, 6
    STEP_I zmm3, zmm0, zmm1, zmm2, 15, 57, 10
    STEP_I zmm2, zmm3, zmm0, zmm1, 6, 58, 15
    STEP_I zmm1, zmm2, zmm3, zmm0, 13, 59, 21
    STEP_I zmm0, zmm1, zmm2, zmm3, 4, 60, 6
    STEP_I zmm3, zmm0, zmm1, zmm2, 11, 61, 10
    STEP_I zmm2, zmm3, zmm0, zmm1, 2, 62, 15
    STEP_I zmm1, zmm2, zmm3, zmm0, 9, 63, 21
    vpaddd  zmm0, zmm0, zmm8
    vpaddd  zmm1, zmm1, zmm9
    vpaddd  zmm2, zmm2, zmm10
    vpaddd  zmm3, zmm3, zmm11
    vmovdqu32 [rdi], zmm0
    vmovdqu32 [rdi + 64], zmm1
    vmovdqu32 [rdi + 128], zmm2
    vmovdqu32 [rdi + 192], zmm3
    vzeroupper
    ret
.size arc_md5x16_avx512, .-arc_md5x16_avx512
.section .note.GNU-stack,"",@progbits
