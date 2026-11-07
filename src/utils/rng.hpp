// src/utils/rng.hpp
#pragma once
#include <cstdint>
#include <random>
#include <utility>
#include <cmath>

namespace nbody {

/**
 * Deterministic PRNG wrapper.
 * Uses std::mt19937_64 for 64-bit pseudo-random bit generation.
 * All real-number transformations (uniform, normal/Gaussian) are implemented
 * manually rather than via std::uniform_real_distribution or std::normal_distribution,
 * because the C++ standard does not specify exact algorithms for those distributions,
 * leading to divergent results across different compilers and standard library implementations.
 */
class RNG {
public:
    explicit RNG(uint64_t seed = 0) noexcept;
    void seed(uint64_t s) noexcept;
    uint64_t next_uint64() noexcept;

    // Uniform real number in [0, 1) using 53-bit precision
    double next_double() noexcept;

    // Box-Muller transform producing two independent N(0, 1) standard normal variates
    std::pair<double, double> next_gaussian() noexcept;

private:
    std::mt19937_64 engine_;
};

} // namespace nbody
