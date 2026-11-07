// src/ic/plummer.hpp
#pragma once
#include <cstddef>
#include "data/particle_system.hpp"
#include "utils/rng.hpp"

namespace nbody {

/**
 * Generates N particles distributed according to a 2D Plummer model.
 * Spatial distribution: M(r) = M * r^2 / (r^2 + a^2).
 * Velocities are assigned and scaled to roughly virialize the cluster (2K ≈ |U|),
 * and the center-of-mass motion is removed (total momentum = 0).
 */
ParticleSystem generate_plummer(
    RNG &rng,
    std::size_t n,
    double scale_radius = 1.0,
    double eps = 0.05,
    double G = 1.0
);

} // namespace nbody
