// src/utils/rng.hpp
#pragma once
#include <cstdint>
#include <random>
#include <utility>
#include <cmath>

namespace nbody {

// Generator pseudo-aleator determinist (PRNG) bazat pe std::mt19937_64.
// Transformarile uniforme si Gaussiene sunt scrise manual (fara distributiile STL)
// pentru rezultate identice pe orice compilator (MSVC, GCC, Clang).
class RNG {
public:
    explicit RNG(uint64_t seed = 0) noexcept;
    void seed(uint64_t s) noexcept;
    uint64_t next_uint64() noexcept;

    // Numar real uniform in [0, 1) cu precizie de 53 biti
    double next_double() noexcept;

    // Transformare Box-Muller pentru doua valori normale independente N(0, 1)
    std::pair<double, double> next_gaussian() noexcept;

private:
    std::mt19937_64 engine_;
};

} // namespace nbody
