#include "arc/cpu.hh"

#include <atomic>

#if defined(__aarch64__) && defined(__linux__)
#include <sys/auxv.h>
#endif

#include "simd/kernels.hh"

namespace arc {

namespace {

std::atomic<int> g_forced{-1};

bool cpu_has(Isa isa) {
    switch (isa) {
    case Isa::Scalar:
        return true;
    case Isa::Avx2:
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
        return detail::avx2_compiled() && __builtin_cpu_supports("avx2") && __builtin_cpu_supports("bmi2");
#else
        return false;
#endif
    case Isa::Avx512:
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
        return detail::avx512_compiled() && __builtin_cpu_supports("avx2") && __builtin_cpu_supports("avx512f") &&
               __builtin_cpu_supports("avx512bw") && __builtin_cpu_supports("avx512vl") &&
               __builtin_cpu_supports("avx512vbmi");
#else
        return false;
#endif
    case Isa::Neon:
#if defined(__aarch64__)
        return detail::neon_compiled(); // Advanced SIMD is mandatory on AArch64
#else
        return false;
#endif
    }
    return false;
}

bool x86_sha_ok() {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
    return detail::x86_sha_compiled() && __builtin_cpu_supports("sha") && __builtin_cpu_supports("sse4.1") &&
           __builtin_cpu_supports("ssse3");
#else
    return false;
#endif
}

bool neon_sha_ok() {
#if defined(__aarch64__) && defined(__linux__)
    constexpr unsigned long kHwcapSha1 = 1ul << 5, kHwcapSha2 = 1ul << 6; // asm/hwcap.h
    const unsigned long hw = getauxval(AT_HWCAP);
    return detail::neon_sha_compiled() && (hw & kHwcapSha1) && (hw & kHwcapSha2);
#else
    return false;
#endif
}

Isa detect_best() {
    if (cpu_has(Isa::Avx512)) return Isa::Avx512;
    if (cpu_has(Isa::Avx2)) return Isa::Avx2;
    if (cpu_has(Isa::Neon)) return Isa::Neon;
    return Isa::Scalar;
}

} // namespace

const char* isa_name(Isa isa) {
    switch (isa) {
    case Isa::Scalar: return "scalar";
    case Isa::Avx2: return "avx2";
    case Isa::Avx512: return "avx512";
    case Isa::Neon: return "neon";
    }
    return "?";
}

bool isa_available(Isa isa) { return cpu_has(isa); }

bool isa_has_sha(Isa isa) {
    switch (isa) {
    case Isa::Avx2:
    case Isa::Avx512: return cpu_has(isa) && x86_sha_ok();
    case Isa::Neon: return cpu_has(isa) && neon_sha_ok();
    case Isa::Scalar: break;
    }
    return false;
}

Isa isa_active() {
    const int f = g_forced.load(std::memory_order_relaxed);
    if (f >= 0) return static_cast<Isa>(f);
    static const Isa best = detect_best();
    return best;
}

bool isa_force(Isa isa) {
    if (!cpu_has(isa)) return false;
    g_forced.store(static_cast<int>(isa), std::memory_order_relaxed);
    return true;
}

void isa_reset() { g_forced.store(-1, std::memory_order_relaxed); }

namespace detail {

namespace {

// Overlay `top` over `base`: non-null entries of `top` win.
Kernels overlay(Kernels base, const Kernels& top) {
    if (top.b64_encode) base.b64_encode = top.b64_encode;
    if (top.b64_decode) base.b64_decode = top.b64_decode;
    if (top.hex_encode) base.hex_encode = top.hex_encode;
    if (top.sanitize) base.sanitize = top.sanitize;
    if (top.md5_many) base.md5_many = top.md5_many;
    if (top.sha256_blocks) base.sha256_blocks = top.sha256_blocks;
    if (top.sha1_blocks) base.sha1_blocks = top.sha1_blocks;
    return base;
}

struct Tables {
    Kernels scalar{}, avx2{}, avx512{}, neon{};
    Tables() {
        avx2 = overlay(scalar, kKernelsAvx2);
        if (x86_sha_ok()) avx2 = overlay(avx2, kKernelsX86Sha);
        avx512 = overlay(avx2, kKernelsAvx512);
        neon = overlay(scalar, kKernelsNeon);
        if (neon_sha_ok()) neon = overlay(neon, kKernelsNeonSha);
    }
};

} // namespace

const Kernels& kernels() {
    static const Tables t;
    switch (isa_active()) {
    case Isa::Avx2: return t.avx2;
    case Isa::Avx512: return t.avx512;
    case Isa::Neon: return t.neon;
    case Isa::Scalar: break;
    }
    return t.scalar;
}

} // namespace detail

} // namespace arc
