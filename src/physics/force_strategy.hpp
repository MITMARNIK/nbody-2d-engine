// src/physics/force_strategy.hpp
#pragma once
#include "data/particle_system.hpp"

namespace nbody {

/**
 * Abstract interface for N-body gravitational force computation.
 * Encapsulating force evaluation behind this strategy enables future
 * integration of Barnes-Hut, parallel, and PDES implementations
 * without altering the integrator or particle data structures.
 */
class ForceStrategy {
public:
    virtual ~ForceStrategy() = default;

    /**
     * Compute gravitational accelerations for all particles.
     * Updates ps.ax and ps.ay in-place.
     */
    virtual void compute_forces(ParticleSystem &ps, double eps, double G) const = 0;
};

} // namespace nbody
