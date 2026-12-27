# arc_archive - extract/compress through libarchive. The platform may provide a LibArchive::LibArchive target before
# this directory is added (Android: test_ArchiveEngine/android_example/cmake/ArcAndroidLibarchive.cmake cross-compiles it).
# Without one, a desktop build fetches and builds libarchive 3.7.4 itself so the repository configures standalone.
if(NOT TARGET LibArchive::LibArchive)
    if(ANDROID)
        message(FATAL_ERROR
            "arc_archive: no LibArchive::LibArchive target. Include "
            "test_ArchiveEngine/android_example/cmake/ArcAndroidLibarchive.cmake before add_subdirectory().")
    endif()
    include(ExternalProject)

    set(LIBARCHIVE_VERSION "3.7.4")
    set(LIBARCHIVE_URL "https://github.com/libarchive/libarchive/releases/download/v${LIBARCHIVE_VERSION}/libarchive-${LIBARCHIVE_VERSION}.tar.gz")
    set(LIBARCHIVE_INSTALL_DIR "${CMAKE_CURRENT_BINARY_DIR}/libarchive-install")

    ExternalProject_Add(
        libarchive_ext
        URL               ${LIBARCHIVE_URL}
        CMAKE_ARGS
            -DCMAKE_BUILD_TYPE=Release
            -DCMAKE_INSTALL_PREFIX=${LIBARCHIVE_INSTALL_DIR}
            -DCMAKE_POLICY_DEFAULT_CMP0057=NEW
            # libarchive 3.7.4 still declares cmake_minimum_required(VERSION 2.8.12), and CMake 4.x refuses to
            # configure a project that old; this is the escape hatch CMake's own error names (unused on 3.x).
            -DCMAKE_POLICY_VERSION_MINIMUM=3.5
            -DENABLE_TEST=OFF
            -DENABLE_TAR=OFF
            -DENABLE_CAT=OFF
            -DENABLE_CPIO=OFF
            -DENABLE_XATTR=OFF
            -DENABLE_ACL=OFF
            -DENABLE_ICONV=OFF
            -DENABLE_EXPAT=OFF
            -DENABLE_OPENSSL=OFF
            -DENABLE_MBEDTLS=OFF
            -DENABLE_NETTLE=OFF
            -DENABLE_LIBXML2=OFF
            -DENABLE_LZMA=ON
            -DENABLE_ZLIB=ON
            -DENABLE_BZ2=ON
            -DENABLE_ZSTD=OFF
            -DBUILD_SHARED_LIBS=OFF
        BUILD_BYPRODUCTS ${LIBARCHIVE_INSTALL_DIR}/lib/libarchive.a
        LOG_DOWNLOAD ON
        LOG_CONFIGURE ON
        LOG_BUILD ON
    )

    file(MAKE_DIRECTORY ${LIBARCHIVE_INSTALL_DIR}/include)
    file(MAKE_DIRECTORY ${LIBARCHIVE_INSTALL_DIR}/lib)

    add_library(LibArchive::LibArchive STATIC IMPORTED GLOBAL)
    add_dependencies(LibArchive::LibArchive libarchive_ext)
    set_target_properties(LibArchive::LibArchive PROPERTIES
        IMPORTED_LOCATION ${LIBARCHIVE_INSTALL_DIR}/lib/libarchive.a
        INTERFACE_INCLUDE_DIRECTORIES ${LIBARCHIVE_INSTALL_DIR}/include
    )
endif()

find_library(z-lib z)

add_library(
    arc_archive
    STATIC
    src/archive.cc
)

target_include_directories(arc_archive PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(arc_archive PUBLIC cxx_std_17)
target_link_libraries(arc_archive PUBLIC arc_util LibArchive::LibArchive ${z-lib})
