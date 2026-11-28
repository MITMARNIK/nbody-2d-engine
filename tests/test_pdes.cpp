// tests/test_pdes.cpp
#include <gtest/gtest.h>
#include <cmath>
#include <cstdint>
#include "data/particle_system.hpp"
#include "physics/brute_force.hpp"
#include "physics/integrator.hpp"
#include "pdes/pdes_engine.hpp"
#include "ic/plummer.hpp"
#include "ic/two_clusters.hpp"
#include "utils/rng.hpp"
#include "utils/fnv_hash.hpp"

using nbody::BruteForceForce;
using nbody::ParticleSystem;
using nbody::RNG;
using nbody::VelocityVerlet;
using nbody::pdes::PDESConfig;
using nbody::pdes::PDESEngine;
using nbody::pdes::PDESMetrics;
using nbody::pdes::SyncMode;

namespace {

uint64_t run_sequential(ParticleSystem ps, std::size_t steps, double dt, double eps, double G) {
    BruteForceForce force;
    VelocityVerlet integrator(force, eps, G);
    integrator.initialize(ps);
    for (std::size_t s = 0; s < steps; ++s) {
        integrator.step(ps, dt);
    }
    return nbody::fnv1a_hash(ps);
}

std::pair<uint64_t, PDESMetrics> run_pdes(ParticleSystem ps, const PDESConfig &cfg,
                                          std::size_t steps, double dt, double eps, double G) {
    BruteForceForce force;
    VelocityVerlet integrator(force, eps, G);
    integrator.initialize(ps);

    PDESEngine engine(cfg);
    PDESMetrics metrics = engine.run_steps(ps, steps, dt, eps, G);
    return {nbody::fnv1a_hash(ps), metrics};
}

} // namespace

TEST(PDESValidation, ConservativeCMB_BitExactWithSequential) {
    constexpr uint64_t seed = 4242;
    constexpr std::size_t N = 128;
    constexpr std::size_t steps = 25;
    constexpr double dt = 0.002;
    constexpr double eps = 0.05;
    constexpr double G = 1.0;

    RNG rng(seed);
    const ParticleSystem init = nbody::generate_plummer(rng, N, 1.0, eps, G);
    const uint64_t hash_seq = run_sequential(init, steps, dt, eps, G);

    PDESConfig cfg;
    cfg.mode = SyncMode::ConservativeCMB;
    cfg.grid_x = 2;
    cfg.grid_y = 2;
    cfg.lookahead = 1;

    const auto [hash_cmb, metrics] = run_pdes(init, cfg, steps, dt, eps, G);
    EXPECT_EQ(hash_cmb, hash_seq);
    EXPECT_EQ(metrics.gvt, steps);
    EXPECT_EQ(metrics.rollbacks, 0u);
    EXPECT_GT(metrics.null_messages_sent, 0u);
    EXPECT_GT(metrics.state_messages_sent, 0u);
}

TEST(PDESValidation, OptimisticTimeWarp_BitExactWithSequential) {
    constexpr uint64_t seed = 4242;
    constexpr std::size_t N = 128;
    constexpr std::size_t steps = 25;
    constexpr double dt = 0.002;
    constexpr double eps = 0.05;
    constexpr double G = 1.0;

    RNG rng(seed);
    const ParticleSystem init = nbody::generate_plummer(rng, N, 1.0, eps, G);
    const uint64_t hash_seq = run_sequential(init, steps, dt, eps, G);

    PDESConfig cfg;
    cfg.mode = SyncMode::OptimisticTimeWarp;
    cfg.grid_x = 2;
    cfg.grid_y = 2;

    const auto [hash_tw, metrics] = run_pdes(init, cfg, steps, dt, eps, G);
    EXPECT_EQ(hash_tw, hash_seq);
    EXPECT_EQ(metrics.gvt, steps);
    EXPECT_GT(metrics.state_snapshots_saved, 0u);
    EXPECT_GT(metrics.fossil_collected, 0u);
}

TEST(PDESValidation, HybridBounded_BitExactWithSequential) {
    constexpr uint64_t seed = 4242;
    constexpr std::size_t N = 128;
    constexpr std::size_t steps = 25;
    constexpr double dt = 0.002;
    constexpr double eps = 0.05;
    constexpr double G = 1.0;

    RNG rng(seed);
    const ParticleSystem init = nbody::generate_plummer(rng, N, 1.0, eps, G);
    const uint64_t hash_seq = run_sequential(init, steps, dt, eps, G);

    PDESConfig cfg;
    cfg.mode = SyncMode::HybridBounded;
    cfg.grid_x = 2;
    cfg.grid_y = 2;
    cfg.hybrid_window = 3;
    cfg.adaptive_window = true;

    const auto [hash_hybrid, metrics] = run_pdes(init, cfg, steps, dt, eps, G);
    EXPECT_EQ(hash_hybrid, hash_seq);
    EXPECT_EQ(metrics.gvt, steps);
    EXPECT_GT(metrics.state_snapshots_saved, 0u);
}

TEST(PDESValidation, AllThreeModesMatchSequentialOnTwoClusters) {
    constexpr uint64_t seed = 7777;
    constexpr std::size_t N = 96;
    constexpr std::size_t steps = 20;
    constexpr double dt = 0.001;
    constexpr double eps = 0.05;
    constexpr double G = 1.0;

    RNG rng(seed);
    const ParticleSystem init = nbody::generate_two_clusters(rng, N, 3.0, 0.3, eps, G);
    const uint64_t hash_seq = run_sequential(init, steps, dt, eps, G);

    for (SyncMode mode : {SyncMode::ConservativeCMB, SyncMode::OptimisticTimeWarp, SyncMode::HybridBounded}) {
        PDESConfig cfg;
        cfg.mode = mode;
        cfg.grid_x = 2;
        cfg.grid_y = 2;
        cfg.hybrid_window = 2;
        const auto [hash_pdes, metrics] = run_pdes(init, cfg, steps, dt, eps, G);
        EXPECT_EQ(hash_pdes, hash_seq) << "Mismatch for PDES mode=" << nbody::pdes::sync_mode_name(mode);
        EXPECT_EQ(metrics.gvt, steps);
    }
}
