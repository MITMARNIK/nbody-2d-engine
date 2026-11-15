// src/ic/uniform.cpp
#include "ic/uniform.hpp"
#include "physics/integrator.hpp"
#include <cmath>

namespace nbody {

ParticleSystem generate_uniform(
    RNG &rng,
    std::size_t n,
    UniformShape shape,
    double radius,
    double eps,
    double G
) {
    ParticleSystem ps(n);
    constexpr double TWO_PI = 6.283185307179586476925286766559;

    const double particle_mass = (n > 0) ? (1.0 / static_cast<double>(n)) : 1.0;

    for (std::size_t i = 0; i < n; ++i) {
        ps.id[i] = static_cast<uint32_t>(i);
        ps.mass[i] = particle_mass;

        if (shape == UniformShape::Disk) {
            // Probabilitate uniforma pe arie: r = radius * sqrt(u)
            const double r = radius * std::sqrt(rng.next_double());
            const double theta = TWO_PI * rng.next_double();
            ps.x[i] = r * std::cos(theta);
            ps.y[i] = r * std::sin(theta);
        } else {
            // Patrat in [-radius, radius] x [-radius, radius]
            ps.x[i] = (2.0 * rng.next_double() - 1.0) * radius;
            ps.y[i] = (2.0 * rng.next_double() - 1.0) * radius;
        }

        // Viteze initiale din distributia normala standard
        const auto [vx, vy] = rng.next_gaussian();
        ps.vx[i] = vx;
        ps.vy[i] = vy;
    }

    if (n > 1) {
        // Eliminam impulsul total inainte de calculul energiei
        ps.remove_center_of_mass_motion();

        const double pe = VelocityVerlet::potential_energy(ps, eps, G);
        const double ke = VelocityVerlet::kinetic_energy(ps);

        // Conditia de virializare: 2K + U = 0 => K_target = 0.5 * |U|
        if (ke > 0.0 && pe < 0.0) {
            const double scale = std::sqrt((0.5 * std::abs(pe)) / ke);
            for (std::size_t i = 0; i < n; ++i) {
                ps.vx[i] *= scale;
                ps.vy[i] *= scale;
            }
        }
    }

    // Eliminare finala a miscarii centrului de masa
    ps.remove_center_of_mass_motion();
    return ps;
}

} // namespace nbody
