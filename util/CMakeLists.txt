add_library(
    arc_util
    STATIC
    src/md5.cc
    src/base64.cc
    src/sanitize.cc
    src/sha256.cc
    src/sha1.cc
    src/cpu.cc
    src/simd/x86_sha.cc
    src/simd/x86_avx2.cc
    src/simd/x86_avx512.cc
    src/simd/arm_neon.cc
)

target_include_directories(arc_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_include_directories(arc_util PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(arc_util PUBLIC cxx_std_17)
