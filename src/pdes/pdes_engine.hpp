// src/pdes/pdes_engine.hpp
#pragma once

#include <cstddef>
#include <vector>
#include "data/particle_system.hpp"
#include "pdes/pdes_types.hpp"

namespace nbody::pdes {

// Motor PDES (Parallel Discrete Event Simulation) multi-threaded pentru N-Body 2D.
// Partitioneaza spatial domeniul 2D in Px x Py Logical Processes (LP), fiecare
// ruland pe propriul thread cu ceas virtual local (LVT), canale de mesaje si
// sincronizare Conservativa (Chandy-Misra-Bryant), Optimista (Time Warp) sau Hibrida.
//
// La convergenta GVT == target_step, toate cele 3 strategii garanteaza rezultate
// deterministe bit-exacte (hash FNV-1a identic cu motorul secvential).
class PDESEngine {
public:
    explicit PDESEngine(PDESConfig config = {}) noexcept : config_(config) {}

    void set_config(const PDESConfig &config) noexcept { config_ = config; }
    [[nodiscard]] const PDESConfig &config() const noexcept { return config_; }

    // Executa `steps` pasi discreti de integrare Velocity Verlet in arhitectura PDES.
    // Presupune ca `ps` are acceleratiile initiale deja calculate (integrator.initialize).
    PDESMetrics run_steps(ParticleSystem &ps,
                          std::size_t steps,
                          double dt,
                          double eps,
                          double G);

    // Returneaza starea vizuala a fiecarui LP dupa ultima rulare (pentru overlay OpenGL).
    [[nodiscard]] const std::vector<LPVisualState> &last_lp_states() const noexcept {
        return last_lp_states_;
    }

private:
    PDESConfig config_;
    std::vector<LPVisualState> last_lp_states_;
};

} // namespace nbody::pdes
