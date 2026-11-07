// src/utils/fnv_hash.hpp
#pragma once
#include <cstdint>
#include "data/particle_system.hpp"

namespace nbody {

/**
 * Computes a 64-bit FNV-1a hash over the raw bytes of particle positions and velocities.
 * Particles are visited strictly in ascending id order to guarantee bit-level determinism.
 */
uint64_t fnv1a_hash(const ParticleSystem &ps) noexcept;

} // namespace nbody
