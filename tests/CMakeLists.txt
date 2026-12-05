cmake_minimum_required(VERSION 3.20)
project(OpenBerryMapsHostTests LANGUAGES CXX)

enable_testing()

add_executable(polyline_tests polyline_tests.cpp)
target_compile_features(polyline_tests PRIVATE cxx_std_11)
target_include_directories(polyline_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/qt_shim"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME polyline_tests COMMAND polyline_tests)
