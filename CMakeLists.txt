cmake_minimum_required(VERSION 3.20)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

project(NBody2D LANGUAGES C CXX)

# Enforce C++20
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ==============================================================================
# Compiler Warnings & Floating-Point Determinism Flags
# NOTE: Bit-level determinism is a hard requirement.
# NEVER enable -ffast-math, -funsafe-math-optimizations, or MSVC /fp:fast.
# We explicitly mandate strict/precise IEEE-754 semantics.
# ==============================================================================
if(MSVC)
    add_compile_options(/W4 /permissive-)
    # Precise floating-point model (forbids aggressive fp reordering)
    add_compile_options(/fp:precise)
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        add_compile_options(/O2)
    endif()
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
    # Ensure standard-compliant floating-point behavior without fast-math
    add_compile_options(-fno-fast-math)
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        # Optimise for speed while strictly preserving deterministic fp behaviour
        add_compile_options(-O3 -march=native)
    endif()
endif()

# Ensure results directory exists
file(MAKE_DIRECTORY "${CMAKE_SOURCE_DIR}/results")

# ---- External dependencies -------------------------------------------------
find_package(OpenMP)

include(FetchContent)

# cxxopts – header-only command line parser (used by CLI)
FetchContent_Declare(
    cxxopts
    URL https://github.com/jarro2783/cxxopts/archive/refs/tags/v3.2.0.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# nlohmann/json – modern C++ JSON library (for presets & benchmark reports)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/archive/refs/tags/v3.11.3.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# SQLite3 amalgamation – embedded relational database for benchmark persistence
FetchContent_Declare(
    sqlite3_amalgamation
    URL https://www.sqlite.org/2024/sqlite-amalgamation-3470200.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(cxxopts nlohmann_json sqlite3_amalgamation)

add_library(sqlite3_lib STATIC
    ${sqlite3_amalgamation_SOURCE_DIR}/sqlite3.c
    ${sqlite3_amalgamation_SOURCE_DIR}/sqlite3.h
)
target_include_directories(sqlite3_lib PUBLIC ${sqlite3_amalgamation_SOURCE_DIR})
if(MSVC)
    target_compile_options(sqlite3_lib PRIVATE /W0)
else()
    target_compile_options(sqlite3_lib PRIVATE -w)
endif()

# ---- Testing ---------------------------------------------------------------
enable_testing()

# ---- Options ---------------------------------------------------------------
option(NBODY_BUILD_GUI "Build the OpenGL + Dear ImGui + ImPlot interactive GUI" ON)

# ---- Sub-directories -------------------------------------------------------
add_subdirectory(src)
add_subdirectory(app)
add_subdirectory(tests)
if(NBODY_BUILD_GUI)
    add_subdirectory(gui)
endif()

# Make cxxopts headers visible to the library and targets
target_include_directories(nbody_lib PUBLIC ${cxxopts_SOURCE_DIR}/include)
