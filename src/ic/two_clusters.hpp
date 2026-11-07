// src/ic/two_clusters.hpp
#pragma once
#include <cstddef>
#include "data/particle_system.hpp"
#include "utils/rng.hpp"

namespace nbody {

/**
 * Generates N particles split into two clusters with an offset on the x-axis.
 * Useful for benchmarking spatial load balancing in later parallel stages.
 * Velocities include internal dispersion and orbital motion around mutual center of mass,
 * roughly virialized, with net momentum zeroed.
 */
ParticleSystem generate_two_clusters(
    RNG &rng,
    std::size_t n,
    double separation = 4.0,
    double sigma = 0.4,
    double eps = 0.05,
    double G = 1.0
);

} // namespace nbody
