// src/data/particle_system.cpp
#include "data/particle_system.hpp"
#include <algorithm>
#include <numeric>
#include <type_traits>

namespace nbody {

ParticleSystem::ParticleSystem(std::size_t n) {
    resize(n);
}

void ParticleSystem::resize(std::size_t n) {
    id.resize(n);
    mass.resize(n, 1.0);
    x.resize(n, 0.0);
    y.resize(n, 0.0);
    vx.resize(n, 0.0);
    vy.resize(n, 0.0);
    ax.resize(n, 0.0);
    ay.resize(n, 0.0);
}

void ParticleSystem::clear_accelerations() noexcept {
    std::fill(ax.begin(), ax.end(), 0.0);
    std::fill(ay.begin(), ay.end(), 0.0);
}

void ParticleSystem::sort_by_id() {
    if (std::is_sorted(id.begin(), id.end())) {
        return;
    }

    std::vector<std::size_t> perm(id.size());
    std::iota(perm.begin(), perm.end(), 0);
    std::stable_sort(perm.begin(), perm.end(), [&](std::size_t a, std::size_t b) {
        return id[a] < id[b];
    });

    auto apply_perm = [&](auto &vec) {
        using T = typename std::decay_t<decltype(vec)>::value_type;
        std::vector<T> temp(vec.size());
        for (std::size_t i = 0; i < perm.size(); ++i) {
            temp[i] = vec[perm[i]];
        }
        vec.swap(temp);
    };

    apply_perm(id);
    apply_perm(mass);
    apply_perm(x);
    apply_perm(y);
    apply_perm(vx);
    apply_perm(vy);
    apply_perm(ax);
    apply_perm(ay);
}

std::pair<double, double> ParticleSystem::total_momentum() const noexcept {
    double px = 0.0;
    double py = 0.0;
    const std::size_t n = size();
    for (std::size_t i = 0; i < n; ++i) {
        px += mass[i] * vx[i];
        py += mass[i] * vy[i];
    }
    return {px, py};
}

void ParticleSystem::remove_center_of_mass_motion() noexcept {
    const auto [px, py] = total_momentum();
    double total_mass = 0.0;
    for (double m : mass) {
        total_mass += m;
    }
    if (total_mass <= 0.0) {
        return;
    }
    const double v_cm_x = px / total_mass;
    const double v_cm_y = py / total_mass;
    const std::size_t n = size();
    for (std::size_t i = 0; i < n; ++i) {
        vx[i] -= v_cm_x;
        vy[i] -= v_cm_y;
    }
}

} // namespace nbody
