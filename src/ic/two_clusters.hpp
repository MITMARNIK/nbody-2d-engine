// src/ic/two_clusters.hpp
#pragma once
#include <cstddef>
#include "data/particle_system.hpp"
#include "utils/rng.hpp"

namespace nbody {

// Genereaza N particule impartite in doua roiuri separate pe axa X.
// Util pentru testarea echilibrarii incarcarii (load balancing) in etapele paralele.
// Vitezele includ dispersia interna, miscare orbitala si virializare (P = 0).
ParticleSystem generate_two_clusters(
    RNG &rng,
    std::size_t n,
    double separation = 4.0,
    double sigma = 0.4,
    double eps = 0.05,
    double G = 1.0
);

} // namespace nbody
