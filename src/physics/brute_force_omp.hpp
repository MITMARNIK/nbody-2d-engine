// src/physics/brute_force_omp.hpp
#pragma once
#include "physics/force_strategy.hpp"

namespace nbody {

// Calcul paralel O(N^2) al gravitatiei cu atenuare Plummer folosind OpenMP.
// Pastreaza determinismul la nivel de bit: fiecare particula i acumuleaza
// fortele in ordinea strict crescatoare a indicilor j (0..N-1), identic
// cu BruteForceForce, dar particulele i sunt procesate in paralel pe thread-uri.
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
