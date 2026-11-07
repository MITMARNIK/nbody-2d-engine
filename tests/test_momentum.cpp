// tests/test_momentum.cpp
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
 * Total linear momentum is conserved to ~1e-12 relative precision.
 * Velocity Verlet preserves P analytically (Newton's 3rd law pairs cancel).
 * Only IEEE-754 rounding accumulates any drift.
 */
TEST(PhysicsValidation, TotalMomentumConservationMultiBody) {
    RNG rng(12345);
    const std::size_t N     = 100;
    const double      eps   = 0.05;
    const double      G     = 1.0;
    const double      dt    = 0.002;
    const std::size_t steps = 1000;

    nbody::ParticleSystem ps = nbody::generate_plummer(rng, N, 1.0, eps, G);

    // Give the system an intentional COM boost to test relative conservation
    for (std::size_t i = 0; i < N; ++i) { ps.vx[i] += 0.75; ps.vy[i] -= 0.42; }

    BruteForceForce force_calc;
    VelocityVerlet  integrator(force_calc, eps, G);
    integrator.initialize(ps);

    const auto [px0, py0] = ps.total_momentum();
    const double p0_mag = std::sqrt(px0 * px0 + py0 * py0);
    ASSERT_GT(p0_mag, 0.0);

    for (std::size_t step = 0; step < steps; ++step) {
        integrator.step(ps, dt);
    }

    const auto [px_f, py_f] = ps.total_momentum();
    const double dp_mag        = std::sqrt((px_f - px0) * (px_f - px0) + (py_f - py0) * (py_f - py0));
    const double rel_drift     = dp_mag / p0_mag;

    EXPECT_LT(rel_drift, 1.0e-12);
}

TEST(PhysicsValidation, TotalMomentumZeroRemainsZero) {
    RNG rng(99999);
    const std::size_t N     = 50;
    const double      eps   = 0.05;
    const double      G     = 1.0;
    const double      dt    = 0.001;
    const std::size_t steps = 500;

    nbody::ParticleSystem ps = nbody::generate_plummer(rng, N, 1.0, eps, G);

    const auto [px0, py0] = ps.total_momentum();
    EXPECT_NEAR(px0, 0.0, 1e-14);
    EXPECT_NEAR(py0, 0.0, 1e-14);

    double total_char_p = 0.0;
    for (std::size_t i = 0; i < N; ++i) {
        total_char_p += ps.mass[i] * std::sqrt(ps.vx[i] * ps.vx[i] + ps.vy[i] * ps.vy[i]);
    }

    BruteForceForce force_calc;
    VelocityVerlet  integrator(force_calc, eps, G);
    integrator.initialize(ps);

    for (std::size_t step = 0; step < steps; ++step) {
        integrator.step(ps, dt);
    }

    const auto [px_f, py_f] = ps.total_momentum();
    const double pf_mag     = std::sqrt(px_f * px_f + py_f * py_f);
    const double rel_drift  = pf_mag / total_char_p;

    EXPECT_LT(rel_drift, 1.0e-12);
}
