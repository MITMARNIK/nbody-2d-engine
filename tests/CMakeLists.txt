# tests/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

include(FetchContent)

# Fetch GoogleTest
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
# For Windows MSVC: Prevent overriding the parent project's runtime library settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(nbody_tests
    test_two_body.cpp
    test_momentum.cpp
    test_determinism.cpp
    test_ic_generators.cpp
    test_energy_drift.cpp
    test_openmp.cpp
    test_pdes.cpp
    test_storage.cpp
)

target_link_libraries(nbody_tests PRIVATE nbody_lib GTest::gtest_main)
target_include_directories(nbody_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)

set_target_properties(nbody_tests PROPERTIES 
    CXX_STANDARD 20 
    CXX_STANDARD_REQUIRED YES 
    CXX_EXTENSIONS NO
)

add_test(NAME nbody_unit_tests COMMAND nbody_tests)
