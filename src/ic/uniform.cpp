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
            // Equal area probability: r = radius * sqrt(u1)
            const double r = radius * std::sqrt(rng.next_double());
            const double theta = TWO_PI * rng.next_double();
            ps.x[i] = r * std::cos(theta);
            ps.y[i] = r * std::sin(theta);
        } else {
            // Square in [-radius, radius] x [-radius, radius]
            ps.x[i] = (2.0 * rng.next_double() - 1.0) * radius;
            ps.y[i] = (2.0 * rng.next_double() - 1.0) * radius;
        }

        // Draw initial velocity components from standard normal distribution
        const auto [vx, vy] = rng.next_gaussian();
        ps.vx[i] = vx;
        ps.vy[i] = vy;
    }

    if (n > 1) {
        // First ensure zero momentum before energy calculation
        ps.remove_center_of_mass_motion();

        const double pe = VelocityVerlet::potential_energy(ps, eps, G);
        const double ke = VelocityVerlet::kinetic_energy(ps);

        // Virial equilibrium condition: 2 * <K> + <U> = 0 => K_target = 0.5 * |U|
        if (ke > 0.0 && pe < 0.0) {
            const double scale = std::sqrt((0.5 * std::abs(pe)) / ke);
            for (std::size_t i = 0; i < n; ++i) {
                ps.vx[i] *= scale;
                ps.vy[i] *= scale;
            }
        }
    }

    // Final momentum zeroing
    ps.remove_center_of_mass_motion();
    return ps;
}

} // namespace nbody
