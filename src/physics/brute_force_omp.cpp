// src/physics/brute_force_omp.cpp
#include "physics/brute_force_omp.hpp"
#include <cmath>
#include <cstddef>

#ifdef NBODY_HAS_OPENMP
#include <omp.h>
#endif

namespace nbody {

BruteForceOpenMP::BruteForceOpenMP(int num_threads) noexcept
    : num_threads_(num_threads) {}

int BruteForceOpenMP::max_threads() noexcept {
#ifdef NBODY_HAS_OPENMP
    return omp_get_max_threads();
#else
    return 1;
#endif
}

bool BruteForceOpenMP::is_openmp_enabled() noexcept {
#ifdef NBODY_HAS_OPENMP
    return true;
#else
    return false;
#endif
}

int BruteForceOpenMP::effective_threads() const noexcept {
#ifdef NBODY_HAS_OPENMP
    return (num_threads_ > 0) ? num_threads_ : omp_get_max_threads();
#else
    return 1;
#endif
}

void BruteForceOpenMP::compute_forces(ParticleSystem &ps, double eps, double G) const {
    const std::ptrdiff_t n = static_cast<std::ptrdiff_t>(ps.size());
    const double eps2 = eps * eps;

    const double * __restrict x = ps.x.data();
    const double * __restrict y = ps.y.data();
    const double * __restrict mass = ps.mass.data();
    double * __restrict ax = ps.ax.data();
    double * __restrict ay = ps.ay.data();

#ifdef NBODY_HAS_OPENMP
    const int threads = effective_threads();
    #pragma omp parallel for schedule(static) num_threads(threads)
#endif
    for (std::ptrdiff_t i = 0; i < n; ++i) {
        const double xi = x[i];
        const double yi = y[i];
        double axi = 0.0;
        double ayi = 0.0;

        // Ordine strict crescatoare a lui j pentru echivalenta bit-exacta cu varianta secventiala
        for (std::ptrdiff_t j = 0; j < n; ++j) {
            if (i == j) {
                continue;
            }
            const double dx = x[j] - xi;
            const double dy = y[j] - yi;
            const double dist_sq = dx * dx + dy * dy + eps2;
            const double inv_dist = 1.0 / std::sqrt(dist_sq);
            const double inv_dist3 = inv_dist * inv_dist * inv_dist;
            const double factor = G * mass[j] * inv_dist3;

            axi += factor * dx;
            ayi += factor * dy;
        }

        ax[i] = axi;
        ay[i] = ayi;
    }
}

} // namespace nbody
