// src/utils/fnv_hash.hpp
#pragma once
#include <cstdint>
#include "data/particle_system.hpp"

namespace nbody {

// Calculeaza hash FNV-1a pe 64 biti peste pozitiile si vitezele particulelor.
// Parcurgerea se face in ordine crescatoare a ID-urilor pentru determinism.
uint64_t fnv1a_hash(const ParticleSystem &ps) noexcept;

} // namespace nbody
