// src/physics/brute_force.hpp
#pragma once
#include "physics/force_strategy.hpp"

namespace nbody {

/**
 * Sequential brute-force O(N^2) gravitational force calculator.
 * Accumulates pairwise forces in strictly deterministic ascending ID order.
 */
class BruteForceForce : public ForceStrategy {
public:
    void compute_forces(ParticleSystem &ps, double eps, double G) const override;
};

} // namespace nbody
