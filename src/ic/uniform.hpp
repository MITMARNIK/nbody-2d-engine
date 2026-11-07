// src/ic/uniform.hpp
#pragma once
#include <cstddef>
#include "data/particle_system.hpp"
#include "utils/rng.hpp"

namespace nbody {

enum class UniformShape {
    Disk,
    Square
};

/**
 * Generates N particles uniformly distributed within a unit disk or square.
 * Deterministic via raw RNG bits and manual transforms.
 * Velocities are assigned and scaled to roughly virialize the cluster (2K ≈ |U|),
 * and the center-of-mass motion is removed (total momentum = 0).
 */
ParticleSystem generate_uniform(
    RNG &rng,
    std::size_t n,
    UniformShape shape = UniformShape::Disk,
    double radius = 1.0,
    double eps = 0.05,
    double G = 1.0
);

} // namespace nbody
