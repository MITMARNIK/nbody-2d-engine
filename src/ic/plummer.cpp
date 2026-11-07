// src/ic/plummer.cpp
#include "ic/plummer.hpp"
#include "physics/integrator.hpp"
#include <cmath>

namespace nbody {

ParticleSystem generate_plummer(
    RNG &rng,
    std::size_t n,
    double scale_radius,
    double eps,
    double G
) {
    ParticleSystem ps(n);
    constexpr double TWO_PI = 6.283185307179586476925286766559;

    const double particle_mass = (n > 0) ? (1.0 / static_cast<double>(n)) : 1.0;

    for (std::size_t i = 0; i < n; ++i) {
        ps.id[i] = static_cast<uint32_t>(i);
        ps.mass[i] = particle_mass;

        // Cumulative mass fraction u in [0, 1): r = a * sqrt(u / (1 - u))
        double u = rng.next_double();
        // Guard against division by zero if u == 1.0 (though next_double is [0, 1))
        if (u >= 0.999999) {
            u = 0.999999;
        }

        const double r = scale_radius * std::sqrt(u / (1.0 - u));
        const double theta = TWO_PI * rng.next_double();
        ps.x[i] = r * std::cos(theta);
        ps.y[i] = r * std::sin(theta);

        // Draw initial velocity components from normal distribution
        const auto [vx, vy] = rng.next_gaussian();
        ps.vx[i] = vx;
        ps.vy[i] = vy;
    }

    if (n > 1) {
        // Zero momentum before energy calculation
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
