// src/physics/force_strategy.hpp
#pragma once
#include "data/particle_system.hpp"

namespace nbody {

// Interfata abstracta pentru calculul fortelor gravitationale.
// Permite adaugarea ulterioara a Barnes-Hut, paralelizare si PDES
// fara modificarea integratorului sau a structurii ParticleSystem.
class ForceStrategy {
public:
    virtual ~ForceStrategy() = default;

    // Calculeaza acceleratiile pentru toate particulele (actualizeaza ps.ax si ps.ay).
    virtual void compute_forces(ParticleSystem &ps, double eps, double G) const = 0;
};

} // namespace nbody
