// src/physics/brute_force.cpp
#include "physics/brute_force.hpp"
#include <cmath>

namespace nbody {

void BruteForceForce::compute_forces(ParticleSystem &ps, double eps, double G) const {
    const std::size_t n = ps.size();
    ps.clear_accelerations();
    const double eps2 = eps * eps;

    // Parcurgere stricta in ordinea indecsilor (corespunde ordinii crescatoare a ID-urilor)
    for (std::size_t i = 0; i < n; ++i) {
        const double xi = ps.x[i];
        const double yi = ps.y[i];
        double axi = 0.0;
        double ayi = 0.0;

        for (std::size_t j = 0; j < n; ++j) {
            if (i == j) {
                continue;
            }
            const double dx = ps.x[j] - xi;
            const double dy = ps.y[j] - yi;
            const double dist_sq = dx * dx + dy * dy + eps2;
            const double inv_dist = 1.0 / std::sqrt(dist_sq);
            const double inv_dist3 = inv_dist * inv_dist * inv_dist;
            const double factor = G * ps.mass[j] * inv_dist3;

            axi += factor * dx;
            ayi += factor * dy;
        }

        ps.ax[i] = axi;
        ps.ay[i] = ayi;
    }
}

} // namespace nbody
