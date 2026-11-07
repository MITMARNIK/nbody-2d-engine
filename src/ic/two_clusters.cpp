// src/ic/two_clusters.cpp
#include "ic/two_clusters.hpp"
#include "physics/integrator.hpp"
#include <cmath>

namespace nbody {

ParticleSystem generate_two_clusters(
    RNG &rng,
    std::size_t n,
    double separation,
    double sigma,
    double eps,
    double G
) {
    ParticleSystem ps(n);
    if (n == 0) {
        return ps;
    }

    const std::size_t n1 = n / 2 + n % 2;
    const std::size_t n2 = n - n1;
    const double half_d = 0.5 * separation;
    const double particle_mass = 1.0 / static_cast<double>(n);

    // Cluster 1 centered at (-half_d, 0)
    for (std::size_t i = 0; i < n1; ++i) {
        ps.id[i] = static_cast<uint32_t>(i);
        ps.mass[i] = particle_mass;
        const auto [gx, gy] = rng.next_gaussian();
        ps.x[i] = -half_d + sigma * gx;
        ps.y[i] = sigma * gy;

        const auto [vx, vy] = rng.next_gaussian();
        ps.vx[i] = vx;
        ps.vy[i] = vy;
    }

    // Cluster 2 centered at (+half_d, 0)
    for (std::size_t i = 0; i < n2; ++i) {
        const std::size_t idx = n1 + i;
        ps.id[idx] = static_cast<uint32_t>(idx);
        ps.mass[idx] = particle_mass;
        const auto [gx, gy] = rng.next_gaussian();
        ps.x[idx] = half_d + sigma * gx;
        ps.y[idx] = sigma * gy;

        const auto [vx, vy] = rng.next_gaussian();
        ps.vx[idx] = vx;
        ps.vy[idx] = vy;
    }

    if (n > 1) {
        // Approximate mutual orbital velocity around common barycenter (total_mass = 1.0)
        const double total_mass = 1.0;
        const double v_orbit = std::sqrt(std::max(0.0, G * total_mass / (4.0 * separation)));
        for (std::size_t i = 0; i < n1; ++i) {
            ps.vy[i] += v_orbit;
        }
        for (std::size_t i = n1; i < n; ++i) {
            ps.vy[i] -= v_orbit;
        }

        ps.remove_center_of_mass_motion();

        const double pe = VelocityVerlet::potential_energy(ps, eps, G);
        const double ke = VelocityVerlet::kinetic_energy(ps);

        // Virial scaling: 2K ≈ |U|
        if (ke > 0.0 && pe < 0.0) {
            const double scale = std::sqrt((0.5 * std::abs(pe)) / ke);
            for (std::size_t i = 0; i < n; ++i) {
                ps.vx[i] *= scale;
                ps.vy[i] *= scale;
            }
        }
    }

    ps.remove_center_of_mass_motion();
    return ps;
}

} // namespace nbody
