// src/physics/brute_force.hpp
#pragma once
#include "physics/force_strategy.hpp"

namespace nbody {

// Calcul direct secvential O(N^2) al gravitatiei cu atenuare Plummer.
// Acumuleaza fortele in ordinea strict crescatoare a ID-urilor.
class BruteForceForce : public ForceStrategy {
public:
    void compute_forces(ParticleSystem &ps, double eps, double G) const override;
};

} // namespace nbody
