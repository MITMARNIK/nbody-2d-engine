# src/CMakeLists.txt

add_library(nbody_lib STATIC
    data/particle_system.hpp
    data/particle_system.cpp
    utils/rng.hpp
    utils/rng.cpp
    utils/fnv_hash.hpp
    utils/fnv_hash.cpp
    utils/format.hpp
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
    physics/brute_force_omp.hpp
    physics/brute_force_omp.cpp
    physics/integrator.hpp
    physics/integrator.cpp
    pdes/pdes_types.hpp
    pdes/pdes_engine.hpp
    pdes/pdes_engine.cpp
    storage/benchmark_db.hpp
    storage/benchmark_db.cpp
    storage/preset_io.hpp
    storage/preset_io.cpp
)

target_include_directories(nbody_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nbody_lib PUBLIC sqlite3_lib nlohmann_json::nlohmann_json)

if(OpenMP_CXX_FOUND)
    target_link_libraries(nbody_lib PUBLIC OpenMP::OpenMP_CXX)
    target_compile_definitions(nbody_lib PUBLIC NBODY_HAS_OPENMP=1)
endif()

set_target_properties(nbody_lib PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
