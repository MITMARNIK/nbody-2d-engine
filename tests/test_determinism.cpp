// tests/test_determinism.cpp
#include <gtest/gtest.h>
#include <cstdint>
#include "data/particle_system.hpp"
#include "physics/brute_force.hpp"
#include "physics/integrator.hpp"
#include "ic/plummer.hpp"
#include "ic/uniform.hpp"
#include "ic/two_clusters.hpp"
#include "utils/rng.hpp"
#include "utils/fnv_hash.hpp"

using nbody::RNG;
using nbody::BruteForceForce;
using nbody::VelocityVerlet;

// Helper: run N-body from seed for given steps, return FNV hash of final state
static uint64_t run_plummer(uint64_t seed, std::size_t N, std::size_t steps) {
    RNG rng(seed);
    const double eps = 0.05;
    const double G   = 1.0;
    const double dt  = 0.002;

    nbody::ParticleSystem ps = nbody::generate_plummer(rng, N, 1.0, eps, G);
    BruteForceForce force_calc;
    VelocityVerlet  integrator(force_calc, eps, G);
    integrator.initialize(ps);
    for (std::size_t s = 0; s < steps; ++s) { integrator.step(ps, dt); }
    return nbody::fnv1a_hash(ps);
}

static uint64_t run_uniform(uint64_t seed, std::size_t N, std::size_t steps) {
    RNG rng(seed);
    const double eps = 0.02;
    const double G   = 1.0;
    const double dt  = 0.001;

    nbody::ParticleSystem ps = nbody::generate_uniform(rng, N, nbody::UniformShape::Disk, 1.0, eps, G);
    BruteForceForce force_calc;
    VelocityVerlet  integrator(force_calc, eps, G);
    integrator.initialize(ps);
    for (std::size_t s = 0; s < steps; ++s) { integrator.step(ps, dt); }
    return nbody::fnv1a_hash(ps);
}

static uint64_t run_two_clusters(uint64_t seed, std::size_t N, std::size_t steps) {
    RNG rng(seed);
    const double eps = 0.05;
    const double G   = 1.0;
    const double dt  = 0.001;

    nbody::ParticleSystem ps = nbody::generate_two_clusters(rng, N, 3.0, 0.3, eps, G);
    BruteForceForce force_calc;
    VelocityVerlet  integrator(force_calc, eps, G);
    integrator.initialize(ps);
    for (std::size_t s = 0; s < steps; ++s) { integrator.step(ps, dt); }
    return nbody::fnv1a_hash(ps);
}

TEST(DeterminismValidation, IdenticalSeedYieldsIdenticalHashPlummer) {
    const uint64_t seed = 424242;
    const uint64_t h1 = run_plummer(seed, 128, 100);
    const uint64_t h2 = run_plummer(seed, 128, 100);
    const uint64_t h3 = run_plummer(seed + 1, 128, 100);

    EXPECT_EQ(h1, h2);
    EXPECT_NE(h1, h3);
}

TEST(DeterminismValidation, IdenticalSeedYieldsIdenticalHashUniform) {
    const uint64_t seed = 777;
    const uint64_t h1 = run_uniform(seed, 64, 50);
    const uint64_t h2 = run_uniform(seed, 64, 50);
    const uint64_t h3 = run_uniform(seed + 100, 64, 50);

    EXPECT_EQ(h1, h2);
    EXPECT_NE(h1, h3);
}

TEST(DeterminismValidation, IdenticalSeedYieldsIdenticalHashTwoClusters) {
    const uint64_t seed = 98765;
    const uint64_t h1 = run_two_clusters(seed, 80, 40);
    const uint64_t h2 = run_two_clusters(seed, 80, 40);
    const uint64_t h3 = run_two_clusters(seed + 1, 80, 40);

    EXPECT_EQ(h1, h2);
    EXPECT_NE(h1, h3);
}
