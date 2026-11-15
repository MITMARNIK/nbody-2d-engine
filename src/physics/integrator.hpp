// src/physics/integrator.hpp
#pragma once
#include <utility>
#include "physics/force_strategy.hpp"

namespace nbody {

// Integrator simplectic Velocity Verlet (ordinul 2).
// Conserva energia pe termen lung fara drift secular.
class VelocityVerlet {
public:
    VelocityVerlet(const ForceStrategy &force, double eps, double G) noexcept
        : force_(force), eps_(eps), G_(G) {}

    // Pre-calculeaza acceleratiile initiale la t=0 pentru primul half-kick.
    void initialize(ParticleSystem &ps) const;

    // Avanseaza sistemul cu un pas dt (Kick-Drift-Kick).
    void step(ParticleSystem &ps, double dt) const;

    // Functii deterministe de diagnostic pentru energie si impuls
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
