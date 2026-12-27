cmake_minimum_required(VERSION 3.22.1)
project(archive_engine LANGUAGES C CXX)

# Configure once per CMake project. Two libraries of the same application may each bundle this repository (for example an
# audio engine and a music renderer); the first inclusion wins and its module options (ARC_BUILD_*) apply to both.
get_property(_arc_configured GLOBAL PROPERTY ARC_ENGINE_CONFIGURED)
if(_arc_configured)
    message(STATUS "archive_engine already configured by another subdirectory: reusing it")
    return()
endif()
set_property(GLOBAL PROPERTY ARC_ENGINE_CONFIGURED TRUE)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Platform-agnostic modules only — no platform SDK includes, no JNI. Modules
# are opt-in so consumers via add_subdirectory() build only what they use.
# The Android example (test_ArchiveEngine/android_example) keeps these defaults.
option(ARC_BUILD_ARCHIVE "Build the libarchive-based archive module" ON)
option(ARC_BUILD_NET "Build the curl-based HTTP/download module" OFF)
option(ARC_BUILD_JSON "Build the JSON DOM (no third-party code)" ON)
option(ARC_BUILD_TAG "Build the FLAC/MP3 tag writer (no third-party code)" ON)
# ON by default, unlike the three above: fs depends on nothing but the standard
# library, so a consumer never has to supply anything for it to build.
option(ARC_BUILD_FS "Build the storage/paths/enumeration module" ON)

add_subdirectory(util)

if(ARC_BUILD_FS)
    add_subdirectory(fs)
endif()

if(ARC_BUILD_ARCHIVE)
    add_subdirectory(archive)
endif()

if(ARC_BUILD_NET)
    add_subdirectory(net)
endif()

if(ARC_BUILD_JSON)
    add_subdirectory(json)
endif()

if(ARC_BUILD_TAG)
    add_subdirectory(tag)
endif()
