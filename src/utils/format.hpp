// src/utils/format.hpp
#pragma once

#include <cmath>
#include <cstdio>
#include <string>

namespace nbody {

// Formateaza rate mari (ex: interactiuni/s) in unitati prietenoase: K/s, M/s, G/s.
inline std::string format_rate(double value) {
    char buf[64];
    const double av = std::abs(value);
    if (av >= 1e9) {
        std::snprintf(buf, sizeof(buf), "%.2f G/s", value / 1e9);
    } else if (av >= 1e6) {
        std::snprintf(buf, sizeof(buf), "%.2f M/s", value / 1e6);
    } else if (av >= 1e3) {
        std::snprintf(buf, sizeof(buf), "%.2f K/s", value / 1e3);
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f /s", value);
    }
    return buf;
}

// Formateaza driftul relativ in procente (%) fara notatie stiintifica (e-07).
inline std::string format_drift_percent(double rel_drift) {
    char buf[64];
    const double av = std::abs(rel_drift);
    if (av == 0.0) {
        return "0.000000 %";
    }
    if (av < 1e-12) {
        return "< 0.0000000001 % (exact)";
    }
    const double pct = av * 100.0;
    if (pct >= 0.01) {
        std::snprintf(buf, sizeof(buf), "%.4f %%", pct);
    } else if (pct >= 0.0001) {
        std::snprintf(buf, sizeof(buf), "%.6f %%", pct);
    } else {
        std::snprintf(buf, sizeof(buf), "%.7f %%", pct);
    }
    return buf;
}

} // namespace nbody
