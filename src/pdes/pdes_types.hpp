// src/pdes/pdes_types.hpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nbody::pdes {

enum class SyncMode : int {
    ConservativeCMB = 0,   // Chandy-Misra-Bryant (lookahead + null messages)
    OptimisticTimeWarp = 1,// Jefferson Time Warp (speculative + rollback + anti-messages + GVT)
    HybridBounded = 2      // Bounded / Adaptive Time Warp (LVT <= GVT + W)
};

inline const char *sync_mode_name(SyncMode mode) noexcept {
    switch (mode) {
        case SyncMode::ConservativeCMB: return "cmb";
        case SyncMode::OptimisticTimeWarp: return "timewarp";
        case SyncMode::HybridBounded: return "hybrid";
    }
    return "unknown";
}

struct PDESConfig {
    SyncMode mode = SyncMode::ConservativeCMB;
    int grid_x = 2;              // Spatial partition columns (LP grid Px)
    int grid_y = 2;              // Spatial partition rows (LP grid Py)
    std::size_t lookahead = 1;   // Conservative lookahead in discrete steps
    std::size_t hybrid_window = 3; // Initial optimism window W for Hybrid mode
    bool adaptive_window = true; // Dynamically adapt W based on rollback rate
};

struct PDESMetrics {
    std::size_t num_lps = 0;
    std::size_t steps_completed = 0;
    std::size_t gvt = 0;

    // Event & messaging counters
    uint64_t events_processed = 0;
    uint64_t speculative_events = 0;
    uint64_t state_messages_sent = 0;
    uint64_t null_messages_sent = 0;
    uint64_t anti_messages_sent = 0;

    // Synchronization overhead counters
    uint64_t rollbacks = 0;
    uint64_t rollback_steps_total = 0;
    uint64_t state_snapshots_saved = 0;
    uint64_t fossil_collected = 0;
    uint64_t conservative_waits = 0;
    uint64_t window_throttles = 0;
    std::size_t final_window = 0;

    double wall_time_s = 0.0;
};

// Stare vizuala a unui Logical Process pentru overlay-ul OpenGL live
struct LPVisualState {
    int lp_id = 0;
    float min_x = 0.0f;
    float max_x = 0.0f;
    float min_y = 0.0f;
    float max_y = 0.0f;
    std::size_t particle_count = 0;
    std::size_t lvt = 0;
    uint64_t rollbacks = 0;
    uint64_t null_messages = 0;
    bool had_rollback_recently = false;
    bool was_waiting = false;
};

} // namespace nbody::pdes
