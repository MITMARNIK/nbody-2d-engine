# src/CMakeLists.txt

add_library(nbody_lib STATIC
    data/particle_system.cpp
    utils/rng.cpp
    utils/fnv_hash.cpp
    ic/uniform.cpp
    ic/plummer.cpp
    ic/two_clusters.cpp
    ic/csv_loader.cpp
    physics/brute_force.cpp
    physics/integrator.cpp
)

target_include_directories(nbody_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

set_target_properties(nbody_lib PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
