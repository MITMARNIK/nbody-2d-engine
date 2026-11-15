// src/data/particle_system.hpp
#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <utility>

namespace nbody {

// Layout Structure of Arrays (SoA) pentru simularea N-body 2D.
// Toti vectorii au aceeasi dimensiune (numarul de particule), cu ID unic si stabil.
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

    // Sorteaza toti vectorii crescator dupa id pentru ordine determinista.
    void sort_by_id();

    // Calculeaza impulsul total (px, py) in ordinea ID-urilor.
    [[nodiscard]] std::pair<double, double> total_momentum() const noexcept;

    // Scade viteza centrului de masa astfel incat impulsul total sa fie zero.
    void remove_center_of_mass_motion() noexcept;
};

} // namespace nbody
