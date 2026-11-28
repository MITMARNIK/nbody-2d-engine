// src/storage/preset_io.cpp
#include "storage/preset_io.hpp"

#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>

namespace nbody::storage {

bool save_preset_json(const SimPreset &p, const std::string &path) {
    nlohmann::json j = {
        {"name", p.name},
        {"ic_type", p.ic_type},
        {"backend", p.backend},
        {"n", p.n},
        {"dt", p.dt},
        {"eps", p.eps},
        {"G", p.G},
        {"seed", p.seed},
        {"threads", p.threads},
        {"lp_x", p.lp_x},
        {"lp_y", p.lp_y},
        {"hybrid_window", p.hybrid_window},
        {"adaptive_window", p.adaptive_window}
    };

    try {
        std::filesystem::path fp(path);
        if (fp.has_parent_path()) {
            std::filesystem::create_directories(fp.parent_path());
        }
        std::ofstream out(path);
        if (!out.is_open()) return false;
        out << j.dump(2) << '\n';
        return true;
    } catch (...) {
        return false;
    }
}

std::optional<SimPreset> load_preset_json(const std::string &path) {
    try {
        std::ifstream in(path);
        if (!in.is_open()) return std::nullopt;
        nlohmann::json j;
        in >> j;

        SimPreset p;
        p.name = j.value("name", p.name);
        p.ic_type = j.value("ic_type", p.ic_type);
        p.backend = j.value("backend", p.backend);
        p.n = j.value("n", p.n);
        p.dt = j.value("dt", p.dt);
        p.eps = j.value("eps", p.eps);
        p.G = j.value("G", p.G);
        p.seed = j.value("seed", p.seed);
        p.threads = j.value("threads", p.threads);
        p.lp_x = j.value("lp_x", p.lp_x);
        p.lp_y = j.value("lp_y", p.lp_y);
        p.hybrid_window = j.value("hybrid_window", p.hybrid_window);
        p.adaptive_window = j.value("adaptive_window", p.adaptive_window);
        return p;
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace nbody::storage
