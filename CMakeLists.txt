cmake_minimum_required(VERSION 3.16)
project(snipfit LANGUAGES CXX)
add_executable(snipfit main.cpp)
target_compile_features(snipfit PRIVATE cxx_std_20)
install(TARGETS snipfit RUNTIME DESTINATION bin)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/fixture.inc"
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/bundle.sh" > "${CMAKE_CURRENT_BINARY_DIR}/fixture.inc"
    DEPENDS bundle.sh demo.fit demo.cpp demo.ld build.sh lookup.cpp vectors.cpp VERBATIM)
target_sources(snipfit PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/fixture.inc")
target_include_directories(snipfit PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
