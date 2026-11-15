// src/physics/integrator.cpp
#include "physics/integrator.hpp"
#include <cmath>

namespace nbody {

void VelocityVerlet::initialize(ParticleSystem &ps) const {
    force_.compute_forces(ps, eps_, G_);
}

void VelocityVerlet::step(ParticleSystem &ps, double dt) const {
    const std::size_t n = ps.size();
    const double half_dt = 0.5 * dt;

    // 1. Half-kick 1: actualizare viteza pe jumatate de pas
    for (std::size_t i = 0; i < n; ++i) {
        ps.vx[i] += half_dt * ps.ax[i];
        ps.vy[i] += half_dt * ps.ay[i];
    }

    // 2. Drift: actualizare pozitii pe pas intreg
    for (std::size_t i = 0; i < n; ++i) {
        ps.x[i] += dt * ps.vx[i];
        ps.y[i] += dt * ps.vy[i];
    }

    // 3. Recalculare acceleratii in noile pozitii
    force_.compute_forces(ps, eps_, G_);

    // 4. Half-kick 2: finalizare viteza pe a doua jumatate de pas
    for (std::size_t i = 0; i < n; ++i) {
        ps.vx[i] += half_dt * ps.ax[i];
        ps.vy[i] += half_dt * ps.ay[i];
    }
}

double VelocityVerlet::kinetic_energy(const ParticleSystem &ps) noexcept {
    double ke = 0.0;
    const std::size_t n = ps.size();
    for (std::size_t i = 0; i < n; ++i) {
        const double v_sq = ps.vx[i] * ps.vx[i] + ps.vy[i] * ps.vy[i];
        ke += 0.5 * ps.mass[i] * v_sq;
    }
    return ke;
}

double VelocityVerlet::potential_energy(const ParticleSystem &ps, double eps, double G) noexcept {
    const std::size_t n = ps.size();
    const double eps2 = eps * eps;
    double pe = 0.0;

    // Ordine stricta de insumare i < j pentru determinism
    for (std::size_t i = 0; i < n; ++i) {
        const double xi = ps.x[i];
        const double yi = ps.y[i];
        const double mi = ps.mass[i];

        for (std::size_t j = i + 1; j < n; ++j) {
            const double dx = ps.x[j] - xi;
            const double dy = ps.y[j] - yi;
            const double dist = std::sqrt(dx * dx + dy * dy + eps2);
            pe -= (G * mi * ps.mass[j]) / dist;
        }
    }
    return pe;
}

double VelocityVerlet::total_energy(const ParticleSystem &ps, double eps, double G) noexcept {
    return kinetic_energy(ps) + potential_energy(ps, eps, G);
}

std::pair<double, double> VelocityVerlet::total_momentum(const ParticleSystem &ps) noexcept {
    return ps.total_momentum();
}

} // namespace nbody
