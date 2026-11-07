// src/ic/csv_loader.hpp
#pragma once
#include <string>
#include "data/particle_system.hpp"

namespace nbody {

/**
 * Loads particle initial state from a CSV file.
 * Expected columns (header optional):
 *   id,mass,x,y,vx,vy
 * Ensures the system is sorted by particle id for determinism.
 * Optionally shifts net momentum to zero if zero_momentum is true.
 */
ParticleSystem load_from_csv(const std::string &filename, bool zero_momentum = false);

} // namespace nbody
