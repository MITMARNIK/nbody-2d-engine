// src/physics/integrator.hpp
#pragma once
#include <utility>
#include "physics/force_strategy.hpp"

namespace nbody {

/**
 * Velocity Verlet symplectic time integrator.
 * Preserves phase space volume and exhibits no long-term secular energy drift
 * for Hamiltonian gravitational dynamics.
 */
class VelocityVerlet {
public:
    VelocityVerlet(const ForceStrategy &force, double eps, double G) noexcept
        : force_(force), eps_(eps), G_(G) {}

    /**
     * Pre-computes initial accelerations at t=0 so that the first half-kick
     * uses consistent initial forces.
     */
    void initialize(ParticleSystem &ps) const;

    /**
     * Advances the system by one timestep dt using Velocity Verlet:
     * 1. v(t + dt/2) = v(t) + (dt/2) * a(t)
     * 2. x(t + dt)   = x(t) + dt * v(t + dt/2)
     * 3. a(t + dt)   = compute_forces(x(t + dt))
     * 4. v(t + dt)   = v(t + dt/2) + (dt/2) * a(t + dt)
     */
    void step(ParticleSystem &ps, double dt) const;

    // Deterministic energy and momentum diagnostic functions
    static double kinetic_energy(const ParticleSystem &ps) noexcept;
    static double potential_energy(const ParticleSystem &ps, double eps, double G) noexcept;
    static double total_energy(const ParticleSystem &ps, double eps, double G) noexcept;
    static std::pair<double, double> total_momentum(const ParticleSystem &ps) noexcept;

private:
    const ForceStrategy &force_;
    double eps_;
    double G_;
};

} // namespace nbody
