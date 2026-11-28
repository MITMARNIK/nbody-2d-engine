// tests/test_ic_generators.cpp
#include <gtest/gtest.h>
#include <cmath>
#include <fstream>
#include <filesystem>
#include "ic/uniform.hpp"
#include "ic/plummer.hpp"
#include "ic/two_clusters.hpp"
#include "ic/csv_loader.hpp"
#include "physics/integrator.hpp"
#include "utils/rng.hpp"

using nbody::RNG;
using nbody::VelocityVerlet;

TEST(ICGeneratorsValidation, UniformDiskProducesCorrectNAndZeroMomentum) {
    RNG rng(42);
    const std::size_t N      = 500;
    const double      radius = 2.0;
    const double      eps    = 0.05;
    const double      G      = 1.0;

    nbody::ParticleSystem ps = nbody::generate_uniform(rng, N, nbody::UniformShape::Disk, radius, eps, G);

    ASSERT_EQ(ps.size(), N);
    for (std::size_t i = 0; i < N; ++i) {
        EXPECT_EQ(ps.id[i], static_cast<uint32_t>(i));
        const double r = std::sqrt(ps.x[i] * ps.x[i] + ps.y[i] * ps.y[i]);
        EXPECT_LE(r, radius * (1.0 + 1e-9));
        EXPECT_FALSE(std::isnan(ps.vx[i]));
        EXPECT_FALSE(std::isnan(ps.vy[i]));
    }

    const auto [px, py] = ps.total_momentum();
    EXPECT_NEAR(px, 0.0, 1.0e-12);
    EXPECT_NEAR(py, 0.0, 1.0e-12);

    // Check virialization: 2K ~= |U|
    const double ke = VelocityVerlet::kinetic_energy(ps);
    const double pe = VelocityVerlet::potential_energy(ps, eps, G);
    EXPECT_GT(ke, 0.0);
    EXPECT_LT(pe, 0.0);
    const double virial_ratio = 2.0 * ke / std::abs(pe);
    EXPECT_NEAR(virial_ratio, 1.0, 0.05);
}

TEST(ICGeneratorsValidation, UniformSquareProducesCorrectNAndZeroMomentum) {
    RNG rng(101);
    const std::size_t N         = 300;
    const double      half_side = 1.5;
    const double      eps       = 0.05;
    const double      G         = 1.0;

    nbody::ParticleSystem ps = nbody::generate_uniform(rng, N, nbody::UniformShape::Square, half_side, eps, G);

    ASSERT_EQ(ps.size(), N);
    for (std::size_t i = 0; i < N; ++i) {
        EXPECT_LE(std::abs(ps.x[i]), half_side * (1.0 + 1e-9));
        EXPECT_LE(std::abs(ps.y[i]), half_side * (1.0 + 1e-9));
    }

    const auto [px, py] = ps.total_momentum();
    EXPECT_NEAR(px, 0.0, 1.0e-12);
    EXPECT_NEAR(py, 0.0, 1.0e-12);
}

TEST(ICGeneratorsValidation, PlummerProducesCorrectNAndZeroMomentum) {
    RNG rng(2024);
    const std::size_t N   = 1000;
    const double      eps = 0.05;
    const double      G   = 1.0;

    nbody::ParticleSystem ps = nbody::generate_plummer(rng, N, 1.0, eps, G);

    ASSERT_EQ(ps.size(), N);
    for (std::size_t i = 0; i < N; ++i) {
        EXPECT_EQ(ps.id[i], static_cast<uint32_t>(i));
        EXPECT_FALSE(std::isnan(ps.x[i]));
        EXPECT_FALSE(std::isnan(ps.y[i]));
    }

    const auto [px, py] = ps.total_momentum();
    EXPECT_NEAR(px, 0.0, 1.0e-12);
    EXPECT_NEAR(py, 0.0, 1.0e-12);

    const double ke = VelocityVerlet::kinetic_energy(ps);
    const double pe = VelocityVerlet::potential_energy(ps, eps, G);
    EXPECT_GT(ke, 0.0);
    EXPECT_LT(pe, 0.0);
    const double virial_ratio = 2.0 * ke / std::abs(pe);
    EXPECT_NEAR(virial_ratio, 1.0, 0.05);
}

TEST(ICGeneratorsValidation, TwoClustersProducesCorrectNAndZeroMomentum) {
    RNG rng(555);
    const std::size_t N   = 250;
    const double      eps = 0.05;
    const double      G   = 1.0;

    nbody::ParticleSystem ps = nbody::generate_two_clusters(rng, N, 4.0, 0.5, eps, G);

    ASSERT_EQ(ps.size(), N);

    const auto [px, py] = ps.total_momentum();
    EXPECT_NEAR(px, 0.0, 1.0e-12);
    EXPECT_NEAR(py, 0.0, 1.0e-12);
}

TEST(ICGeneratorsValidation, CSVLoaderParsesAndSortsByID) {
    const std::string test_csv = "test_particles_temp.csv";
    {
        std::ofstream out(test_csv);
        out << "id,mass,x,y,vx,vy\n";
        out << "2,1.5,1.0,2.0,0.1,-0.1\n";
        out << "0,2.0,-1.0,0.5,-0.2,0.3\n";
        out << "1,0.5,0.0,-1.0,0.0,0.2\n";
    }

    nbody::ParticleSystem ps = nbody::load_from_csv(test_csv, false);
    std::filesystem::remove(test_csv);

    ASSERT_EQ(ps.size(), 3u);

    // Should be sorted by id: 0, 1, 2
    EXPECT_EQ(ps.id[0], 0u);
    EXPECT_DOUBLE_EQ(ps.mass[0], 2.0);
    EXPECT_DOUBLE_EQ(ps.x[0], -1.0);

    EXPECT_EQ(ps.id[1], 1u);
    EXPECT_DOUBLE_EQ(ps.mass[1], 0.5);

    EXPECT_EQ(ps.id[2], 2u);
    EXPECT_DOUBLE_EQ(ps.mass[2], 1.5);
}
