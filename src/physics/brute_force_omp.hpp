// src/physics/brute_force_omp.hpp
#pragma once
#include "physics/force_strategy.hpp"

namespace nbody {

// Calcul paralel O(N^2) cu OpenMP, echivalent bit-exact cu BruteForceForce.
class BruteForceOpenMP : public ForceStrategy {
public:
    // num_threads <= 0 foloseste numarul implicit OpenMP (omp_get_max_threads()).
    explicit BruteForceOpenMP(int num_threads = 0) noexcept;

    void compute_forces(ParticleSystem &ps, double eps, double G) const override;

    [[nodiscard]] int num_threads() const noexcept { return num_threads_; }
    void set_num_threads(int threads) noexcept { num_threads_ = threads; }

    // Returneaza numarul efectiv de thread-uri utilizate la rulare.
    [[nodiscard]] int effective_threads() const noexcept;

    // Returneaza numarul maxim de thread-uri raportat de OpenMP (sau 1 fara OpenMP).
    [[nodiscard]] static int max_threads() noexcept;

    // Indica daca executabilul a fost compilat cu suport OpenMP activ.
    [[nodiscard]] static bool is_openmp_enabled() noexcept;

private:
    int num_threads_;
};

} // namespace nbody
