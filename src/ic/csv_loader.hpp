// src/ic/csv_loader.hpp
#pragma once
#include <string>
#include "data/particle_system.hpp"

namespace nbody {

// Incarca starea initiala a particulelor dintr-un fisier CSV (id,mass,x,y,vx,vy).
// Sorteaza particulele dupa id si optional aduce impulsul total la zero.
ParticleSystem load_from_csv(const std::string &filename, bool zero_momentum = false);

} // namespace nbody
