// tests/test_energy_drift.cpp
#include <gtest/gtest.h>
#include <cmath>
#include "data/particle_system.hpp"
#include "physics/brute_force.hpp"
#include "physics/integrator.hpp"
#include "ic/plummer.hpp"
#include "utils/rng.hpp"

using nbody::RNG;
using nbody::BruteForceForce;
using nbody::VelocityVerlet;

/**
 * Energy conservation test: N=1000, 1000 steps.
 *
 * Threshold justification (1e-4):
 * - Total system mass is normalized to M = 1.0 (each particle mass = 1/N) with scale radius a = 1.0
 *   and G = 1.0 (standard N-body units), so characteristic velocity v ~ 1 and dynamical time t_dyn ~ 1.
 * - Velocity Verlet is a 2nd-order symplectic integrator; global energy error scales as O(dt^2)
 *   and oscillates without secular drift.
 * - With dt = 0.001 and softening eps = 0.05 (so v * dt = 0.001 << eps), close encounters are
 *   smoothly resolved and relative energy drift |E(t) - E0| / |E0| stays well below 1e-4 (0.01%).
 */
TEST(EnergyConservation, N1000Steps1000BelowThreshold) {
    RNG rng(314159);
    const std::size_t N     = 1000;
    const std::size_t steps = 1000;
    const double      dt    = 0.001;
    const double      eps   = 0.05;
    const double      G     = 1.0;

    nbody::ParticleSystem ps = nbody::generate_plummer(rng, N, 1.0, eps, G);

    BruteForceForce force_calc;
    VelocityVerlet  integrator(force_calc, eps, G);
    integrator.initialize(ps);

    const double E0 = VelocityVerlet::total_energy(ps, eps, G);
    ASSERT_NE(E0, 0.0);

    double max_rel_drift = 0.0;
    for (std::size_t step = 1; step <= steps; ++step) {
        integrator.step(ps, dt);
        if (step % 50 == 0 || step == steps) {
            const double E_now     = VelocityVerlet::total_energy(ps, eps, G);
            const double rel_drift = std::abs(E_now - E0) / std::abs(E0);
            if (rel_drift > max_rel_drift) max_rel_drift = rel_drift;
        }
    }

    // Threshold: 1e-4 (0.01%) for N=1000, 1000 steps, dt=0.001, eps=0.05
    EXPECT_LT(max_rel_drift, 1.0e-4);
}

TEST(EnergyConservation, N100Steps500BelowThreshold) {
    RNG rng(999);
    const std::size_t N     = 100;
    const std::size_t steps = 500;
    const double      dt    = 0.001;
    const double      eps   = 0.05;
    const double      G     = 1.0;

    nbody::ParticleSystem ps = nbody::generate_plummer(rng, N, 1.0, eps, G);

    BruteForceForce force_calc;
    VelocityVerlet  integrator(force_calc, eps, G);
    integrator.initialize(ps);

    const double E0 = VelocityVerlet::total_energy(ps, eps, G);
    double max_rel_drift = 0.0;

    for (std::size_t step = 1; step <= steps; ++step) {
        integrator.step(ps, dt);
        const double E_now     = VelocityVerlet::total_energy(ps, eps, G);
        const double rel_drift = std::abs(E_now - E0) / std::abs(E0);
        if (rel_drift > max_rel_drift) max_rel_drift = rel_drift;
    }

    // Threshold: 1e-4 (0.01%)
    EXPECT_LT(max_rel_drift, 1.0e-4);
}
