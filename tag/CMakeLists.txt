# arc_tag - writes the tags of FLAC and MP3 files with no third-party library: Vorbis comments + PICTURE for
# FLAC, ID3v2.4 for MP3 (see src/tag.cc). Portable C++17, nothing to fetch or cross-compile on any platform.
add_library(arc_tag STATIC src/tag.cc src/tag_io.cc src/flac_tag.cc src/id3_tag.cc)
target_include_directories(arc_tag PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(arc_tag PUBLIC cxx_std_17)
target_link_libraries(arc_tag PUBLIC arc_util)
