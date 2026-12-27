# arc_net - curl-based HTTP/download module. The source (src/http.cc) is fully portable; the only thing a platform
# supplies is libcurl, as a CURL::libcurl target defined BEFORE this directory is added:
#   Desktop: a curl the consumer already set up (e.g. a vendored curl submodule), or the system one via find_package().
#   Android: no system curl/TLS. test_ArchiveEngine/android_example/cmake/ArcAndroidCurl.cmake cross-compiles curl + mbedTLS and
#            defines CURL::libcurl; the Android application includes it first.

add_library(arc_net STATIC src/http.cc)
target_include_directories(arc_net PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(arc_net PUBLIC cxx_std_17)
target_link_libraries(arc_net PUBLIC arc_util)

if(NOT TARGET CURL::libcurl AND NOT ANDROID)
    find_package(CURL QUIET)
endif()
if(NOT TARGET CURL::libcurl)
    message(FATAL_ERROR
        "arc_net: no CURL::libcurl target. Provide one before add_subdirectory(): a curl build or the system libcurl "
        "(desktop), or include test_ArchiveEngine/android_example/cmake/ArcAndroidCurl.cmake (Android).")
endif()
target_link_libraries(arc_net PRIVATE CURL::libcurl)
