// src/storage/preset_io.hpp
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace nbody::storage {

struct SimPreset {
    std::string name = "Default Plummer";
    std::string ic_type = "plummer"; // plummer, two_clusters, uniform
    std::string backend = "omp";     // seq, omp, cmb, timewarp, hybrid
    int n = 1000;
    double dt = 0.002;
    double eps = 0.03;
    double G = 1.0;
    uint64_t seed = 42;
    int threads = 4;
    int lp_x = 2;
    int lp_y = 2;
    int hybrid_window = 3;
    bool adaptive_window = true;
};

bool save_preset_json(const SimPreset &preset, const std::string &path);
std::optional<SimPreset> load_preset_json(const std::string &path);

} // namespace nbody::storage
