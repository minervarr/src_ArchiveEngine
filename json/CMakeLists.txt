# arc_json - a small JSON DOM (parse + dump) with no third-party code. Portable C++17.
add_library(arc_json STATIC src/json.cc)
target_include_directories(arc_json PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(arc_json PUBLIC cxx_std_17)
