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

// Genereaza N particule distribuite uniform intr-un disc sau patrat.
// Vitezele sunt virializate (2K ~ |U|) si impulsul total este adus la zero.
ParticleSystem generate_uniform(
    RNG &rng,
    std::size_t n,
    UniformShape shape = UniformShape::Disk,
    double radius = 1.0,
    double eps = 0.05,
    double G = 1.0
);

} // namespace nbody
