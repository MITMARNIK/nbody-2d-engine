// src/utils/fnv_hash.cpp
#include "utils/fnv_hash.hpp"

namespace nbody {

uint64_t fnv1a_hash(const ParticleSystem &ps) noexcept {
    constexpr uint64_t FNV_OFFSET_BASIS = 14695981039346656037ULL;
    constexpr uint64_t FNV_PRIME = 1099511628211ULL;

    uint64_t hash = FNV_OFFSET_BASIS;

    auto mix_bytes = [&](const void *data, std::size_t size) {
        const auto *bytes = static_cast<const unsigned char *>(data);
        for (std::size_t i = 0; i < size; ++i) {
            hash ^= static_cast<uint64_t>(bytes[i]);
            hash *= FNV_PRIME;
        }
    };

    // Presupune ca vectorii sunt sortati crescator dupa id
    const std::size_t n = ps.size();
    for (std::size_t i = 0; i < n; ++i) {
        mix_bytes(&ps.x[i], sizeof(double));
        mix_bytes(&ps.y[i], sizeof(double));
        mix_bytes(&ps.vx[i], sizeof(double));
        mix_bytes(&ps.vy[i], sizeof(double));
    }

    return hash;
}

} // namespace nbody

