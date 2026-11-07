// src/data/particle_system.hpp
#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <utility>

namespace nbody {

/**
 * Structure of Arrays (SoA) layout for high-performance 2D N-body simulation.
 * All vectors maintain identical size equal to the number of particles.
 * Particle identities are preserved via unique, stable IDs.
 */
struct ParticleSystem {
    std::vector<uint32_t> id;
    std::vector<double> mass;
    std::vector<double> x;
    std::vector<double> y;
    std::vector<double> vx;
    std::vector<double> vy;
    std::vector<double> ax;
    std::vector<double> ay;

    explicit ParticleSystem(std::size_t n = 0);

    void resize(std::size_t n);

    [[nodiscard]] std::size_t size() const noexcept {
        return id.size();
    }

    [[nodiscard]] bool empty() const noexcept {
        return id.empty();
    }

    void clear_accelerations() noexcept;

    /**
     * Enforce deterministic ordering across all vectors by sorting particles
     * in ascending order of their IDs.
     */
    void sort_by_id();

    /**
     * Computes total momentum (px, py) in strict ID order.
     */
    [[nodiscard]] std::pair<double, double> total_momentum() const noexcept;

    /**
     * Subtracts center-of-mass velocity so that total momentum is zero.
     */
    void remove_center_of_mass_motion() noexcept;
};

} // namespace nbody
