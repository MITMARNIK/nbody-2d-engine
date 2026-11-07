// src/utils/rng.cpp
#include "utils/rng.hpp"

namespace nbody {

RNG::RNG(uint64_t seed) noexcept : engine_(seed) {}

void RNG::seed(uint64_t s) noexcept {
    engine_.seed(s);
}

uint64_t RNG::next_uint64() noexcept {
    return engine_();
}

double RNG::next_double() noexcept {
    // 53 bits of randomness mapped into [0.0, 1.0)
    return static_cast<double>(engine_() >> 11) * (1.0 / static_cast<double>(1ULL << 53));
}

std::pair<double, double> RNG::next_gaussian() noexcept {
    // Standard Box-Muller transform
    double u1 = next_double();
    while (u1 <= 0.0) {
        // Prevent undefined log(0)
        u1 = next_double();
    }
    double u2 = next_double();
    constexpr double TWO_PI = 6.283185307179586476925286766559;
    double radius = std::sqrt(-2.0 * std::log(u1));
    double theta = TWO_PI * u2;
    return {radius * std::cos(theta), radius * std::sin(theta)};
}

} // namespace nbody
