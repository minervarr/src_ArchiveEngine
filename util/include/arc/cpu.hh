#pragma once
// Run-time selection of the instruction-set paths used by arc_util (base64, hex, filename sanitising, md5_many).
// Every accelerated path has a scalar twin that gives byte-identical results; the scalar code is always available.

namespace arc {

enum class Isa : int {
    Scalar = 0, // portable C++17, the reference
    Avx2 = 1,   // x86-64: AVX2 (+BMI2/SSSE3 implied)
    Avx512 = 2, // x86-64: AVX-512 F/BW/VL (+VBMI where a kernel needs it)
    Neon = 3,   // AArch64 Advanced SIMD
};

const char* isa_name(Isa isa);

// True if this build contains the path AND the running CPU/OS can execute it. Scalar is always true.
bool isa_available(Isa isa);

// The ISA used by the next call (the best available one unless isa_force() was called).
Isa isa_active();

// Pin the path (tests, benchmarks, bug reports). Returns false, and changes nothing, if the ISA is not available.
// Thread-safe; affects every thread.
bool isa_force(Isa isa);

// True if, at this ISA level, sha1/sha256 run on the hardware SHA instructions (SHA-NI on x86-64, the ARMv8 crypto
// extension on AArch64). That is a CPU feature of its own, so an AVX2 level may or may not have it. Scalar: false.
bool isa_has_sha(Isa isa);

// Back to automatic selection.
void isa_reset();

} // namespace arc
