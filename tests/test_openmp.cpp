// tests/test_openmp.cpp
#include <gtest/gtest.h>
#include <cmath>
#include <cstdint>
#include "data/particle_system.hpp"
#include "physics/brute_force.hpp"
#include "physics/brute_force_omp.hpp"
#include "physics/integrator.hpp"
#include "ic/plummer.hpp"
#include "ic/uniform.hpp"
#include "ic/two_clusters.hpp"
#include "utils/rng.hpp"
#include "utils/fnv_hash.hpp"

using nbody::BruteForceForce;
using nbody::BruteForceOpenMP;
using nbody::ParticleSystem;
using nbody::RNG;
using nbody::VelocityVerlet;

namespace {

uint64_t run_sim(ParticleSystem ps, const nbody::ForceStrategy &strategy,
                 std::size_t steps, double dt, double eps, double G) {
    VelocityVerlet integrator(strategy, eps, G);
    integrator.initialize(ps);
    for (std::size_t s = 0; s < steps; ++s) {
        integrator.step(ps, dt);
    }
    return nbody::fnv1a_hash(ps);
}

} // namespace

TEST(OpenMPValidation, OpenMPIsEnabledInBuild) {
    EXPECT_TRUE(BruteForceOpenMP::is_openmp_enabled());
    EXPECT_GE(BruteForceOpenMP::max_threads(), 1);
}

TEST(OpenMPValidation, BitExactEquivalenceWithSequentialPlummer) {
    constexpr uint64_t seed = 424242;
    constexpr std::size_t N = 256;
    constexpr std::size_t steps = 50;
    constexpr double dt = 0.002;
    constexpr double eps = 0.05;
    constexpr double G = 1.0;

    RNG rng(seed);
    const ParticleSystem init = nbody::generate_plummer(rng, N, 1.0, eps, G);

    BruteForceForce seq;
    const uint64_t hash_seq = run_sim(init, seq, steps, dt, eps, G);

    for (int threads : {1, 2, 4, 8}) {
        BruteForceOpenMP omp(threads);
        const uint64_t hash_omp = run_sim(init, omp, steps, dt, eps, G);
        EXPECT_EQ(hash_omp, hash_seq) << "Mismatch for threads=" << threads;
    }
}

TEST(OpenMPValidation, BitExactEquivalenceWithSequentialTwoClusters) {
    constexpr uint64_t seed = 98765;
    constexpr std::size_t N = 160;
    constexpr std::size_t steps = 40;
    constexpr double dt = 0.001;
    constexpr double eps = 0.05;
    constexpr double G = 1.0;

    RNG rng(seed);
    const ParticleSystem init = nbody::generate_two_clusters(rng, N, 3.0, 0.3, eps, G);

    BruteForceForce seq;
    BruteForceOpenMP omp(4);

    EXPECT_EQ(run_sim(init, omp, steps, dt, eps, G),
              run_sim(init, seq, steps, dt, eps, G));
}

TEST(OpenMPValidation, BitExactEquivalenceWithSequentialUniform) {
    constexpr uint64_t seed = 777;
    constexpr std::size_t N = 128;
    constexpr std::size_t steps = 40;
    constexpr double dt = 0.001;
    constexpr double eps = 0.02;
    constexpr double G = 1.0;

    RNG rng(seed);
    const ParticleSystem init = nbody::generate_uniform(rng, N, nbody::UniformShape::Disk, 1.0, eps, G);

    BruteForceForce seq;
    BruteForceOpenMP omp(4);

    EXPECT_EQ(run_sim(init, omp, steps, dt, eps, G),
              run_sim(init, seq, steps, dt, eps, G));
}

TEST(OpenMPValidation, EnergyAndMomentumConservation) {
    constexpr uint64_t seed = 1337;
    constexpr std::size_t N = 200;
    constexpr std::size_t steps = 200;
    constexpr double dt = 0.001;
    constexpr double eps = 0.05;
    constexpr double G = 1.0;

    RNG rng(seed);
    ParticleSystem ps = nbody::generate_plummer(rng, N, 1.0, eps, G);

    BruteForceOpenMP omp(4);
    VelocityVerlet integrator(omp, eps, G);
    integrator.initialize(ps);

    const double e0 = VelocityVerlet::total_energy(ps, eps, G);
    const auto [px0, py0] = VelocityVerlet::total_momentum(ps);

    for (std::size_t s = 0; s < steps; ++s) {
        integrator.step(ps, dt);
    }

    const double ef = VelocityVerlet::total_energy(ps, eps, G);
    const auto [pxf, pyf] = VelocityVerlet::total_momentum(ps);

    const double rel_energy_drift = std::abs(ef - e0) / std::abs(e0);
    EXPECT_LT(rel_energy_drift, 1e-4);
    EXPECT_NEAR(pxf, px0, 1e-12);
    EXPECT_NEAR(pyf, py0, 1e-12);
}
