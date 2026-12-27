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

# Hand-written x86-64 assembly for the multi-buffer MD5 (1.12-1.14x faster end to end than the intrinsics, measured; every other
# assembly twin tried was at parity or slower and was left out). GNU assembler syntax, System V ABI: Linux, Android and the BSDs.
# Elsewhere (Windows, macOS, non-x86) the intrinsic code is used and nothing changes.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64" AND CMAKE_SYSTEM_NAME MATCHES "Linux|Android|FreeBSD|NetBSD|OpenBSD"
   AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    include(CheckLanguage)
    check_language(ASM)
    if(CMAKE_ASM_COMPILER)
        enable_language(ASM)
        target_sources(arc_util PRIVATE src/simd/md5_x8_avx2.S src/simd/md5_x16_avx512.S)
        target_compile_definitions(arc_util PRIVATE ARC_MD5_ASM=1)
    endif()
endif()

# log.hh writes to logcat on Android, so every module that includes it needs liblog; linking it here once, PUBLIC,
# replaces a copy in each module.
if(ANDROID)
    find_library(ARC_ANDROID_LOG_LIB log)
    target_link_libraries(arc_util PUBLIC ${ARC_ANDROID_LOG_LIB})
endif()
