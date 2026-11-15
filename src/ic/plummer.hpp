// src/ic/plummer.hpp
#pragma once
#include <cstddef>
#include "data/particle_system.hpp"
#include "utils/rng.hpp"

namespace nbody {

// Genereaza N particule distribuite dupa modelul Plummer 2D: M(r) = M * r^2 / (r^2 + a^2).
// Vitezele sunt virializate (2K ~ |U|) si impulsul total este adus la zero.
ParticleSystem generate_plummer(
    RNG &rng,
    std::size_t n,
    double scale_radius = 1.0,
    double eps = 0.05,
    double G = 1.0
);

} // namespace nbody
