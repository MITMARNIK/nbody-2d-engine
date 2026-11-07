// src/ic/csv_loader.cpp
#include "ic/csv_loader.hpp"
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace nbody {

ParticleSystem load_from_csv(const std::string &filename, bool zero_momentum) {
    std::ifstream infile(filename);
    if (!infile.is_open()) {
        throw std::runtime_error("Could not open CSV file: " + filename);
    }

    std::vector<uint32_t> ids;
    std::vector<double> masses;
    std::vector<double> xs;
    std::vector<double> ys;
    std::vector<double> vxs;
    std::vector<double> vys;

    std::string line;
    bool is_first_line = true;

    while (std::getline(infile, line)) {
        // Skip empty lines and comments
        if (line.empty() || line[0] == '#') {
            continue;
        }

        std::stringstream ss(line);
        std::string token;

        // Try reading first token
        if (!std::getline(ss, token, ',')) {
            continue;
        }

        // Check if header line
        if (is_first_line) {
            is_first_line = false;
            try {
                // If this throws, it is a text header
                [[maybe_unused]] auto test_val = std::stoul(token);
            } catch (...) {
                // Header detected, skip this line
                continue;
            }
        }

        uint32_t id = static_cast<uint32_t>(std::stoul(token));

        std::getline(ss, token, ',');
        double mass = std::stod(token);

        std::getline(ss, token, ',');
        double x = std::stod(token);

        std::getline(ss, token, ',');
        double y = std::stod(token);

        std::getline(ss, token, ',');
        double vx = std::stod(token);

        std::getline(ss, token, ',');
        double vy = std::stod(token);

        ids.push_back(id);
        masses.push_back(mass);
        xs.push_back(x);
        ys.push_back(y);
        vxs.push_back(vx);
        vys.push_back(vy);
    }

    const std::size_t n = ids.size();
    ParticleSystem ps(n);
    ps.id = std::move(ids);
    ps.mass = std::move(masses);
    ps.x = std::move(xs);
    ps.y = std::move(ys);
    ps.vx = std::move(vxs);
    ps.vy = std::move(vys);
    ps.clear_accelerations();

    // Enforce canonical ID ordering for reproducibility
    ps.sort_by_id();

    if (zero_momentum) {
        ps.remove_center_of_mass_motion();
    }

    return ps;
}

} // namespace nbody
