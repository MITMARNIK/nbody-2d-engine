# src/CMakeLists.txt

add_library(nbody_lib STATIC
    data/particle_system.hpp
    data/particle_system.cpp
    utils/rng.hpp
    utils/rng.cpp
    utils/fnv_hash.hpp
    utils/fnv_hash.cpp
    ic/uniform.hpp
    ic/uniform.cpp
    ic/plummer.hpp
    ic/plummer.cpp
    ic/two_clusters.hpp
    ic/two_clusters.cpp
    ic/csv_loader.hpp
    ic/csv_loader.cpp
    physics/force_strategy.hpp
    physics/brute_force.hpp
    physics/brute_force.cpp
    physics/integrator.hpp
    physics/integrator.cpp
)

target_include_directories(nbody_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

set_target_properties(nbody_lib PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
