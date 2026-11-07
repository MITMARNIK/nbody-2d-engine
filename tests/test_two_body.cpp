// tests/test_two_body.cpp
#include <gtest/gtest.h>
#include <cmath>
#include "data/particle_system.hpp"
#include "physics/brute_force.hpp"
#include "physics/integrator.hpp"

using nbody::ParticleSystem;
using nbody::BruteForceForce;
using nbody::VelocityVerlet;

TEST(PhysicsValidation, TwoBodyCircularOrbitEnergyConservation) {
    ParticleSystem ps(2);
    ps.id[0] = 0; ps.mass[0] = 1.0;
    ps.x[0] = -0.5; ps.y[0] = 0.0;

    ps.id[1] = 1; ps.mass[1] = 1.0;
    ps.x[1] = 0.5;  ps.y[1] = 0.0;

    // Circular orbit: v = sqrt(G * m / (2 * r)) = sqrt(1 * 1 / (2 * 1)) = sqrt(0.5)
    const double v_circ = std::sqrt(0.5);
    ps.vx[0] = 0.0; ps.vy[0] = -v_circ;
    ps.vx[1] = 0.0; ps.vy[1] =  v_circ;

    const double G   = 1.0;
    const double eps = 0.0;
    const double dt  = 0.001;

    BruteForceForce force_calc;
    VelocityVerlet  integrator(force_calc, eps, G);
    integrator.initialize(ps);

    const double e0 = VelocityVerlet::total_energy(ps, eps, G);
    // Exact analytic total energy = -G*m1*m2/(2*r) = -0.5
    ASSERT_NEAR(e0, -0.5, 1e-12);

    // Run for 10 complete orbital periods
    constexpr double PI     = 3.14159265358979323846;
    const double period     = PI * std::sqrt(2.0); // T = 2*pi*R/v, R=0.5, v=sqrt(0.5)
    const int    orbits     = 10;
    const double total_time = orbits * period;
    const auto   nsteps     = static_cast<std::size_t>(std::round(total_time / dt));

    double max_rel_drift = 0.0;
    for (std::size_t step = 0; step < nsteps; ++step) {
        integrator.step(ps, dt);
        const double e_now    = VelocityVerlet::total_energy(ps, eps, G);
        const double rel_drift = std::abs(e_now - e0) / std::abs(e0);
        if (rel_drift > max_rel_drift) max_rel_drift = rel_drift;
    }

    // VV is 2nd-order symplectic: energy oscillates, no secular drift. Threshold 1e-4.
    EXPECT_LT(max_rel_drift, 1.0e-4);

    // After 10 full orbits, particles should return near starting positions
    EXPECT_NEAR(ps.x[0], -0.5, 1.0e-3);
    EXPECT_NEAR(ps.y[0],  0.0, 1.0e-3);
    EXPECT_NEAR(ps.x[1],  0.5, 1.0e-3);
    EXPECT_NEAR(ps.y[1],  0.0, 1.0e-3);
}
