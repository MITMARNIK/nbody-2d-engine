// src/pdes/pdes_engine.cpp
#include "pdes/pdes_engine.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <limits>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace nbody::pdes {

namespace {

enum class MessageKind : uint8_t {
    State = 0,       // Real particle positions/velocities at timestamp
    NullMessage = 1, // Chandy-Misra-Bryant lookahead guarantee
    AntiMessage = 2  // Time Warp cancellation of a previously sent State message
};

struct LPMessage {
    MessageKind kind = MessageKind::State;
    int sender_lp = 0;
    std::size_t timestamp = 0;
    uint64_t version = 0; // Distinguishes re-sent messages after rollback
    // Payload for State messages (positions after drift at `timestamp`, plus half-kick vel for extrapolation)
    std::vector<double> x;
    std::vector<double> y;
    std::vector<double> vx_half;
    std::vector<double> vy_half;
};

struct LocalParticleState {
    std::vector<double> x;
    std::vector<double> y;
    std::vector<double> vx;
    std::vector<double> vy;
    std::vector<double> ax;
    std::vector<double> ay;
};

struct SentRecord {
    std::size_t timestamp = 0;
    uint64_t version = 0;
};

struct ReceivedState {
    uint64_t version = 0;
    std::vector<double> x;
    std::vector<double> y;
    std::vector<double> vx_half;
    std::vector<double> vy_half;
};

struct ChannelInbox {
    std::mutex mtx;
    std::condition_variable cv;
    std::deque<LPMessage> queue;
    std::atomic<std::size_t> min_pending_ts{std::numeric_limits<std::size_t>::max()};

    void push(LPMessage msg) {
        std::lock_guard<std::mutex> lock(mtx);
        if (msg.timestamp < min_pending_ts.load(std::memory_order_relaxed)) {
            min_pending_ts.store(msg.timestamp, std::memory_order_release);
        }
        queue.push_back(std::move(msg));
        cv.notify_one();
    }

    void drain_all(std::vector<LPMessage> &out) {
        std::lock_guard<std::mutex> lock(mtx);
        while (!queue.empty()) {
            out.push_back(std::move(queue.front()));
            queue.pop_front();
        }
        min_pending_ts.store(std::numeric_limits<std::size_t>::max(), std::memory_order_release);
    }

    bool wait_and_drain(std::vector<LPMessage> &out, std::chrono::microseconds timeout) {
        std::unique_lock<std::mutex> lock(mtx);
        if (queue.empty()) {
            cv.wait_for(lock, timeout, [&]() { return !queue.empty(); });
        }
        bool got_any = !queue.empty();
        while (!queue.empty()) {
            out.push_back(std::move(queue.front()));
            queue.pop_front();
        }
        min_pending_ts.store(std::numeric_limits<std::size_t>::max(), std::memory_order_release);
        return got_any;
    }
};

struct Partition {
    int lp_id = 0;
    float min_x = 0.0f, max_x = 0.0f;
    float min_y = 0.0f, max_y = 0.0f;
    std::vector<std::size_t> global_indices; // Sorted ascending by global ID
};

// Partitioneaza spatial particulele intr-o grila Px x Py (cuantila pe X, apoi pe Y)
// pentru a obtine atat regiuni 2D reale (vizualizabile in OpenGL) cat si echilibrare de sarcina.
std::vector<Partition> build_spatial_partitions(const ParticleSystem &ps, int grid_x, int grid_y) {
    const std::size_t n = ps.size();
    const int gx = std::max(1, grid_x);
    const int gy = std::max(1, grid_y);
    const int total_lps = gx * gy;

    std::vector<Partition> parts(static_cast<std::size_t>(total_lps));
    for (int p = 0; p < total_lps; ++p) {
        parts[static_cast<std::size_t>(p)].lp_id = p;
    }

    if (n == 0) {
        return parts;
    }

    // Bounding box global cu o mica margine
    double g_min_x = ps.x[0], g_max_x = ps.x[0];
    double g_min_y = ps.y[0], g_max_y = ps.y[0];
    for (std::size_t i = 1; i < n; ++i) {
        g_min_x = std::min(g_min_x, ps.x[i]);
        g_max_x = std::max(g_max_x, ps.x[i]);
        g_min_y = std::min(g_min_y, ps.y[i]);
        g_max_y = std::max(g_max_y, ps.y[i]);
    }
    const double pad_x = std::max(0.15, (g_max_x - g_min_x) * 0.05);
    const double pad_y = std::max(0.15, (g_max_y - g_min_y) * 0.05);
    g_min_x -= pad_x; g_max_x += pad_x;
    g_min_y -= pad_y; g_max_y += pad_y;

    // Sortare dupa X pentru impartire echilibrata in gx benzi verticale
    std::vector<std::size_t> all_idx(n);
    for (std::size_t i = 0; i < n; ++i) all_idx[i] = i;
    std::sort(all_idx.begin(), all_idx.end(), [&](std::size_t a, std::size_t b) {
        return ps.x[a] < ps.x[b];
    });

    for (int cx = 0; cx < gx; ++cx) {
        const std::size_t x_begin = (n * static_cast<std::size_t>(cx)) / static_cast<std::size_t>(gx);
        const std::size_t x_end = (n * static_cast<std::size_t>(cx + 1)) / static_cast<std::size_t>(gx);

        const double cell_min_x = (cx == 0) ? g_min_x
            : 0.5 * (ps.x[all_idx[x_begin - 1]] + ps.x[all_idx[x_begin]]);
        const double cell_max_x = (cx == gx - 1) ? g_max_x
            : 0.5 * (ps.x[all_idx[x_end - 1]] + ps.x[all_idx[x_end]]);

        // Sortare in interiorul benzii dupa Y pentru impartire in gy celule
        std::sort(all_idx.begin() + static_cast<std::ptrdiff_t>(x_begin),
                  all_idx.begin() + static_cast<std::ptrdiff_t>(x_end),
                  [&](std::size_t a, std::size_t b) { return ps.y[a] < ps.y[b]; });

        const std::size_t band_n = x_end - x_begin;
        for (int cy = 0; cy < gy; ++cy) {
            const std::size_t y_begin = x_begin + (band_n * static_cast<std::size_t>(cy)) / static_cast<std::size_t>(gy);
            const std::size_t y_end = x_begin + (band_n * static_cast<std::size_t>(cy + 1)) / static_cast<std::size_t>(gy);

            const double cell_min_y = (cy == 0 || y_begin == x_begin) ? g_min_y
                : 0.5 * (ps.y[all_idx[y_begin - 1]] + ps.y[all_idx[y_begin]]);
            const double cell_max_y = (cy == gy - 1 || y_end == x_end) ? g_max_y
                : 0.5 * (ps.y[all_idx[y_end - 1]] + ps.y[all_idx[y_end]]);

            Partition &part = parts[static_cast<std::size_t>(cy * gx + cx)];
            part.min_x = static_cast<float>(cell_min_x);
            part.max_x = static_cast<float>(cell_max_x);
            part.min_y = static_cast<float>(cell_min_y);
            part.max_y = static_cast<float>(cell_max_y);
            part.global_indices.assign(all_idx.begin() + static_cast<std::ptrdiff_t>(y_begin),
                                       all_idx.begin() + static_cast<std::ptrdiff_t>(y_end));
            // Sortam crescator dupa ID global pentru consistenta
            std::sort(part.global_indices.begin(), part.global_indices.end());
        }
    }

    return parts;
}

// Calculeaza acceleratiile exacte ale particulelor proprii unui LP folosind
// vectorii globali temporari (x_all, y_all, mass_all) in ordinea strict crescatoare a ID-urilor j = 0..N-1.
void compute_lp_forces_bit_exact(const Partition &part,
                                 const std::vector<double> &x_all,
                                 const std::vector<double> &y_all,
                                 const std::vector<double> &mass_all,
                                 double eps2,
                                 double G,
                                 std::vector<double> &out_ax,
                                 std::vector<double> &out_ay) {
    const std::size_t n = x_all.size();
    const std::size_t local_n = part.global_indices.size();
    out_ax.resize(local_n);
    out_ay.resize(local_n);

    for (std::size_t li = 0; li < local_n; ++li) {
        const std::size_t gi = part.global_indices[li];
        const double xi = x_all[gi];
        const double yi = y_all[gi];
        double axi = 0.0;
        double ayi = 0.0;

        for (std::size_t j = 0; j < n; ++j) {
            if (gi == j) continue;
            const double dx = x_all[j] - xi;
            const double dy = y_all[j] - yi;
            const double dist_sq = dx * dx + dy * dy + eps2;
            const double inv_dist = 1.0 / std::sqrt(dist_sq);
            const double inv_dist3 = inv_dist * inv_dist * inv_dist;
            const double factor = G * mass_all[j] * inv_dist3;
            axi += factor * dx;
            ayi += factor * dy;
        }

        out_ax[li] = axi;
        out_ay[li] = ayi;
    }
}

} // namespace

PDESMetrics PDESEngine::run_steps(ParticleSystem &ps,
                                  std::size_t steps,
                                  double dt,
                                  double eps,
                                  double G) {
    PDESMetrics total_metrics{};
    const std::size_t n = ps.size();
    if (n == 0 || steps == 0) {
        return total_metrics;
    }

    auto partitions = build_spatial_partitions(ps, config_.grid_x, config_.grid_y);
    const std::size_t num_lps = partitions.size();
    total_metrics.num_lps = num_lps;

    const double eps2 = eps * eps;
    const double half_dt = 0.5 * dt;

    // Canale de intrare per LP
    std::vector<ChannelInbox> inboxes(num_lps);

    // Ceasuri LVT si Safe-LVT atomice pentru calculul GVT in timp real
    std::vector<std::atomic<std::size_t>> lp_lvts(num_lps);
    std::vector<std::atomic<std::size_t>> lp_safe_lvts(num_lps);
    for (std::size_t p = 0; p < num_lps; ++p) {
        lp_lvts[p].store(0, std::memory_order_relaxed);
        lp_safe_lvts[p].store(0, std::memory_order_relaxed);
    }

    // Fereastra hibrida adaptiva partajata
    std::atomic<std::size_t> shared_window{std::max<std::size_t>(1, config_.hybrid_window)};

    // Functie helper pentru calculul GVT = min_p(min(SafeLVT_p, min_pending_ts_p))
    // SafeLVT_p este cel mai mare timestamp <= LVT_p executat exclusiv cu mesaje exacte (non-speculative).
    auto compute_gvt = [&]() -> std::size_t {
        std::size_t g = steps;
        for (std::size_t p = 0; p < num_lps; ++p) {
            const std::size_t l = lp_safe_lvts[p].load(std::memory_order_acquire);
            const std::size_t q = inboxes[p].min_pending_ts.load(std::memory_order_acquire);
            g = std::min(g, std::min(l, q));
        }
        return g;
    };

    // Stari finale si metrici locale per LP
    std::vector<LocalParticleState> final_states(num_lps);
    std::vector<PDESMetrics> lp_metrics(num_lps);
    last_lp_states_.resize(num_lps);

    // Snapshot read-only al maselor globale (constante pe durata simularii)
    const std::vector<double> mass_all = ps.mass;
    const std::vector<double> init_x = ps.x;
    const std::vector<double> init_y = ps.y;
    const std::vector<double> init_vx = ps.vx;
    const std::vector<double> init_vy = ps.vy;
    const std::vector<double> init_ax = ps.ax;
    const std::vector<double> init_ay = ps.ay;

    const auto t_start = std::chrono::steady_clock::now();

    std::vector<std::thread> workers;
    workers.reserve(num_lps);

    for (std::size_t lp_idx = 0; lp_idx < num_lps; ++lp_idx) {
        workers.emplace_back([&, lp_idx]() {
            const Partition &part = partitions[lp_idx];
            const std::size_t local_n = part.global_indices.size();
            PDESMetrics &m = lp_metrics[lp_idx];

            // Initializare stare locala la t = 0
            LocalParticleState cur;
            cur.x.resize(local_n);
            cur.y.resize(local_n);
            cur.vx.resize(local_n);
            cur.vy.resize(local_n);
            cur.ax.resize(local_n);
            cur.ay.resize(local_n);
            for (std::size_t li = 0; li < local_n; ++li) {
                const std::size_t gi = part.global_indices[li];
                cur.x[li] = init_x[gi];
                cur.y[li] = init_y[gi];
                cur.vx[li] = init_vx[gi];
                cur.vy[li] = init_vy[gi];
                cur.ax[li] = init_ax[gi];
                cur.ay[li] = init_ay[gi];
            }

            // Tabel cu mesajele State primite de la ceilalti LP: received[sender][timestamp]
            std::vector<std::map<std::size_t, ReceivedState>> received(num_lps);
            // Populam t = 0 cu starea initiala cunoscuta de toti
            for (std::size_t q = 0; q < num_lps; ++q) {
                ReceivedState st0;
                st0.version = 0;
                const auto &q_idx = partitions[q].global_indices;
                st0.x.resize(q_idx.size());
                st0.y.resize(q_idx.size());
                st0.vx_half.resize(q_idx.size());
                st0.vy_half.resize(q_idx.size());
                for (std::size_t k = 0; k < q_idx.size(); ++k) {
                    const std::size_t g = q_idx[k];
                    st0.x[k] = init_x[g];
                    st0.y[k] = init_y[g];
                    st0.vx_half[k] = init_vx[g];
                    st0.vy_half[k] = init_vy[g];
                }
                received[q][0] = std::move(st0);
            }

            // Buffere temporare globale pentru calculul fortelor
            std::vector<double> x_all(n, 0.0);
            std::vector<double> y_all(n, 0.0);

            std::vector<LPMessage> incoming;
            incoming.reserve(64);

            if (config_.mode == SyncMode::ConservativeCMB) {
                // =============================================================
                // STRATEGIA 1: CONSERVATIVA (Chandy-Misra-Bryant / CMB)
                // =============================================================
                std::vector<std::size_t> channel_clock(num_lps, 0);
                channel_clock[lp_idx] = steps + 1;
                std::size_t lvt = 0;

                for (std::size_t step = 1; step <= steps; ++step) {
                    // 1. Half-kick 1 + Drift pe particulele proprii -> pozitii la timestamp = step
                    std::vector<double> vx_half(local_n);
                    std::vector<double> vy_half(local_n);
                    for (std::size_t li = 0; li < local_n; ++li) {
                        vx_half[li] = cur.vx[li] + half_dt * cur.ax[li];
                        vy_half[li] = cur.vy[li] + half_dt * cur.ay[li];
                        cur.x[li] += dt * vx_half[li];
                        cur.y[li] += dt * vy_half[li];
                    }

                    // 2. Trimite State Message (timestamp = step) catre toti ceilalti LP
                    for (std::size_t dst = 0; dst < num_lps; ++dst) {
                        if (dst == lp_idx) continue;
                        LPMessage msg;
                        msg.kind = MessageKind::State;
                        msg.sender_lp = static_cast<int>(lp_idx);
                        msg.timestamp = step;
                        msg.x = cur.x;
                        msg.y = cur.y;
                        inboxes[dst].push(std::move(msg));
                        ++m.state_messages_sent;
                    }

                    // 3. Regula Chandy-Misra: asteapta pana cand toate canalele au timestamp >= step
                    //    (emite Null Messages cu timestamp = step + lookahead pentru evitarea deadlock-ului)
                    auto all_channels_safe = [&]() -> bool {
                        for (std::size_t q = 0; q < num_lps; ++q) {
                            if (q == lp_idx) continue;
                            if (channel_clock[q] < step || received[q].find(step) == received[q].end()) {
                                return false;
                            }
                        }
                        return true;
                    };

                    // Emite Null Message de lookahead la fiecare pas pentru propagarea sigurantei
                    if (config_.lookahead > 0) {
                        for (std::size_t dst = 0; dst < num_lps; ++dst) {
                            if (dst == lp_idx) continue;
                            LPMessage null_msg;
                            null_msg.kind = MessageKind::NullMessage;
                            null_msg.sender_lp = static_cast<int>(lp_idx);
                            null_msg.timestamp = step + config_.lookahead;
                            inboxes[dst].push(std::move(null_msg));
                            ++m.null_messages_sent;
                        }
                    }

                    while (!all_channels_safe()) {
                        incoming.clear();
                        if (!inboxes[lp_idx].wait_and_drain(incoming, std::chrono::microseconds(200))) {
                            ++m.conservative_waits;
                        }
                        for (auto &msg : incoming) {
                            const std::size_t src = static_cast<std::size_t>(msg.sender_lp);
                            if (msg.timestamp > channel_clock[src]) {
                                channel_clock[src] = msg.timestamp;
                            }
                            if (msg.kind == MessageKind::State) {
                                ReceivedState rs;
                                rs.x = std::move(msg.x);
                                rs.y = std::move(msg.y);
                                received[src][msg.timestamp] = std::move(rs);
                            }
                        }
                    }

                    // 4. Asambleaza pozitiile globale la timestamp = step si calculeaza fortele exacte
                    for (std::size_t li = 0; li < local_n; ++li) {
                        const std::size_t gi = part.global_indices[li];
                        x_all[gi] = cur.x[li];
                        y_all[gi] = cur.y[li];
                    }
                    for (std::size_t q = 0; q < num_lps; ++q) {
                        if (q == lp_idx) continue;
                        const auto &rs = received[q].at(step);
                        const auto &q_idx = partitions[q].global_indices;
                        for (std::size_t k = 0; k < q_idx.size(); ++k) {
                            x_all[q_idx[k]] = rs.x[k];
                            y_all[q_idx[k]] = rs.y[k];
                        }
                        // Putem elibera mesajele vechi imediat in modul conservativ
                        received[q].erase(step - 1);
                    }

                    compute_lp_forces_bit_exact(part, x_all, y_all, mass_all, eps2, G, cur.ax, cur.ay);

                    // 5. Half-kick 2
                    for (std::size_t li = 0; li < local_n; ++li) {
                        cur.vx[li] = vx_half[li] + half_dt * cur.ax[li];
                        cur.vy[li] = vy_half[li] + half_dt * cur.ay[li];
                    }

                    lvt = step;
                    lp_lvts[lp_idx].store(lvt, std::memory_order_release);
                    lp_safe_lvts[lp_idx].store(lvt, std::memory_order_release);
                    ++m.events_processed;
                }
            } else {
                // =============================================================
                // STRATEGIA 2 & 3: OPTIMISTA (Time Warp) & HIBRIDA (Bounded/Adaptive)
                // =============================================================
                const bool is_hybrid = (config_.mode == SyncMode::HybridBounded);

                // Istoric de snapshot-uri (State Saving): history[t] = starea locala DUPA terminarea pasului t
                std::map<std::size_t, LocalParticleState> history;
                history[0] = cur;
                ++m.state_snapshots_saved;

                // Output Queue: inregistreaza mesajele trimise pentru a putea emite Anti-mesaje la Rollback
                std::vector<SentRecord> output_queue;
                // Evidenta versiunilor folosite la fiecare pas executat (pentru detectia straggler-ilor)
                // used_remote[step][q] = {was_exact, version}
                std::map<std::size_t, std::vector<std::pair<bool, uint64_t>>> used_remote;

                std::size_t lvt = 0;
                uint64_t msg_version = 1;
                std::size_t last_gvt = 0;

                // Calculeaza cel mai mare pas t <= lvt la care toate starile folosite au fost exacte
                auto update_safe_lvt = [&]() {
                    std::size_t safe = last_gvt;
                    for (std::size_t s = last_gvt + 1; s <= lvt; ++s) {
                        auto u_it = used_remote.find(s);
                        if (u_it == used_remote.end()) break;
                        bool all_exact = true;
                        for (std::size_t q = 0; q < num_lps; ++q) {
                            if (q == lp_idx) continue;
                            if (!u_it->second[q].first) {
                                all_exact = false;
                                break;
                            }
                        }
                        if (!all_exact) break;
                        safe = s;
                    }
                    lp_safe_lvts[lp_idx].store(safe, std::memory_order_release);
                };

                // Helper pentru Rollback la starea de dinaintea lui `rollback_to_step` (adica lvt = rollback_to_step - 1)
                auto perform_rollback = [&](std::size_t target_lvt) {
                    if (target_lvt >= lvt) return;

                    ++m.rollbacks;
                    m.rollback_steps_total += (lvt - target_lvt);

                    // 1. Restaurare snapshot la target_lvt
                    auto it = history.find(target_lvt);
                    if (it != history.end()) {
                        cur = it->second;
                    }
                    // Stergem snapshot-urile speculative > target_lvt
                    for (auto h_it = history.upper_bound(target_lvt); h_it != history.end(); ) {
                        h_it = history.erase(h_it);
                    }
                    for (auto u_it = used_remote.upper_bound(target_lvt); u_it != used_remote.end(); ) {
                        u_it = used_remote.erase(u_it);
                    }

                    // 2. Lazy Cancellation (Time Warp):
                    // Pozitiile x(target_lvt + 1) depind doar de starea la target_lvt (care nu s-a schimbat),
                    // deci emitem Anti-mesaje DOAR pentru mesajele cu timestamp > target_lvt + 1!
                    // Asta elimina ping-pong-ul la acelasi timestamp si garanteaza avansul strict al GVT.
                    std::vector<SentRecord> kept;
                    kept.reserve(output_queue.size());
                    for (const auto &rec : output_queue) {
                        if (rec.timestamp > target_lvt + 1) {
                            for (std::size_t dst = 0; dst < num_lps; ++dst) {
                                if (dst == lp_idx) continue;
                                LPMessage anti;
                                anti.kind = MessageKind::AntiMessage;
                                anti.sender_lp = static_cast<int>(lp_idx);
                                anti.timestamp = rec.timestamp;
                                anti.version = rec.version;
                                inboxes[dst].push(std::move(anti));
                                ++m.anti_messages_sent;
                            }
                        } else {
                            kept.push_back(rec);
                        }
                    }
                    output_queue.swap(kept);

                    lvt = target_lvt;
                    lp_lvts[lp_idx].store(lvt, std::memory_order_release);
                    update_safe_lvt();

                    // Ajustare adaptiva a ferestrei in modul Hibrid (reducere la rollback)
                    if (is_hybrid && config_.adaptive_window) {
                        std::size_t w = shared_window.load(std::memory_order_relaxed);
                        if (w > 1) {
                            shared_window.store(w - 1, std::memory_order_relaxed);
                        }
                    }
                };

                // Procesare mesaje primite (pozitive & anti-mesaje) + detectie straggler
                auto process_incoming = [&]() {
                    incoming.clear();
                    inboxes[lp_idx].drain_all(incoming);
                    if (incoming.empty()) return;

                    std::size_t earliest_rollback = lvt + 1;

                    for (auto &msg : incoming) {
                        const std::size_t src = static_cast<std::size_t>(msg.sender_lp);
                        const std::size_t ts = msg.timestamp;

                        if (msg.kind == MessageKind::AntiMessage) {
                            auto it = received[src].find(ts);
                            if (it != received[src].end() && it->second.version == msg.version) {
                                received[src].erase(it);
                                if (ts <= lvt) {
                                    earliest_rollback = std::min(earliest_rollback, ts - 1);
                                }
                            }
                        } else if (msg.kind == MessageKind::State) {
                            auto it = received[src].find(ts);
                            const bool newer = (it == received[src].end() || msg.version > it->second.version);
                            if (newer) {
                                ReceivedState rs;
                                rs.version = msg.version;
                                rs.x = std::move(msg.x);
                                rs.y = std::move(msg.y);
                                rs.vx_half = std::move(msg.vx_half);
                                rs.vy_half = std::move(msg.vy_half);
                                received[src][ts] = std::move(rs);

                                // Daca am executat deja pasul `ts` (ts <= lvt) cu date extrapolate sau versiune veche -> STRAGGLER!
                                if (ts <= lvt) {
                                    auto u_it = used_remote.find(ts);
                                    if (u_it != used_remote.end()) {
                                        const auto &[was_exact, used_ver] = u_it->second[src];
                                        if (!was_exact || used_ver != msg.version) {
                                            earliest_rollback = std::min(earliest_rollback, ts - 1);
                                        }
                                    }
                                }
                            }
                        }
                    }

                    if (earliest_rollback < lvt) {
                        perform_rollback(earliest_rollback);
                    }
                };

                // Bucla principala Time Warp / Hybrid: ruleaza pana cand GVT ajunge la `steps`
                while (true) {
                    process_incoming();

                    // Calcul GVT si Fossil Collection
                    const std::size_t gvt = compute_gvt();
                    if (gvt > last_gvt) {
                        last_gvt = gvt;
                        // Fossil collection: eliberam snapshot-urile si mesajele strict < gvt
                        for (auto it = history.begin(); it != history.end() && it->first < gvt; ) {
                            it = history.erase(it);
                            ++m.fossil_collected;
                        }
                        for (auto it = used_remote.begin(); it != used_remote.end() && it->first < gvt; ) {
                            it = used_remote.erase(it);
                        }
                        for (std::size_t q = 0; q < num_lps; ++q) {
                            if (q == lp_idx) continue;
                            auto &rmap = received[q];
                            // Pastram cel putin ultimul mesaj <= gvt pentru extrapolare
                            while (rmap.size() > 1) {
                                auto first = rmap.begin();
                                auto second = std::next(first);
                                if (second->first <= gvt) {
                                    rmap.erase(first);
                                } else {
                                    break;
                                }
                            }
                        }
                        // Curatam output_queue pentru timestamp <= gvt
                        output_queue.erase(
                            std::remove_if(output_queue.begin(), output_queue.end(),
                                           [&](const SentRecord &r) { return r.timestamp <= gvt; }),
                            output_queue.end());

                        // In modul Hibrid adaptiv, daca GVT avanseaza curat, putem mari usor fereastra
                        if (is_hybrid && config_.adaptive_window) {
                            std::size_t w = shared_window.load(std::memory_order_relaxed);
                            const std::size_t max_w = std::max<std::size_t>(2, config_.hybrid_window * 2);
                            if (w < max_w) {
                                shared_window.store(w + 1, std::memory_order_relaxed);
                            }
                        }
                    }

                    // Conditie de terminare: toti LP-ii au executat exact toti pasii pana la `steps`
                    if (gvt >= steps && lvt >= steps) {
                        break;
                    }

                    // Daca am ajuns deja la `steps`, asteptam eventuale straggler-e pana cand GVT == steps
                    if (lvt >= steps) {
                        std::this_thread::sleep_for(std::chrono::microseconds(50));
                        continue;
                    }

                    // In modul Hibrid: limitam avansul speculativ la LVT < GVT + W
                    if (is_hybrid) {
                        const std::size_t win = std::max<std::size_t>(1, shared_window.load(std::memory_order_relaxed));
                        if (lvt >= gvt + win) {
                            ++m.window_throttles;
                            std::this_thread::yield();
                            continue;
                        }
                    }

                    // Avansam cu un pas: next_step = lvt + 1
                    const std::size_t next_step = lvt + 1;

                    // 1. Half-kick 1 + Drift pe particulele proprii
                    std::vector<double> vx_half(local_n);
                    std::vector<double> vy_half(local_n);
                    for (std::size_t li = 0; li < local_n; ++li) {
                        vx_half[li] = cur.vx[li] + half_dt * cur.ax[li];
                        vy_half[li] = cur.vy[li] + half_dt * cur.ay[li];
                        cur.x[li] += dt * vx_half[li];
                        cur.y[li] += dt * vy_half[li];
                    }

                    // 2. Trimite State Message (timestamp = next_step) doar daca nu a fost deja pastrat prin Lazy Cancellation
                    bool already_sent = false;
                    for (const auto &rec : output_queue) {
                        if (rec.timestamp == next_step) {
                            already_sent = true;
                            break;
                        }
                    }
                    if (!already_sent) {
                        const uint64_t ver = msg_version++;
                        output_queue.push_back({next_step, ver});
                        for (std::size_t dst = 0; dst < num_lps; ++dst) {
                            if (dst == lp_idx) continue;
                            LPMessage msg;
                            msg.kind = MessageKind::State;
                            msg.sender_lp = static_cast<int>(lp_idx);
                            msg.timestamp = next_step;
                            msg.version = ver;
                            msg.x = cur.x;
                            msg.y = cur.y;
                            msg.vx_half = vx_half;
                            msg.vy_half = vy_half;
                            inboxes[dst].push(std::move(msg));
                            ++m.state_messages_sent;
                        }
                    }

                    // 3. Asamblare pozitii globale: folosim date exacte daca au sosit, altfel extrapolam speculativ!
                    for (std::size_t li = 0; li < local_n; ++li) {
                        const std::size_t gi = part.global_indices[li];
                        x_all[gi] = cur.x[li];
                        y_all[gi] = cur.y[li];
                    }

                    bool step_is_speculative = false;
                    std::vector<std::pair<bool, uint64_t>> remote_meta(num_lps, {true, 0});

                    for (std::size_t q = 0; q < num_lps; ++q) {
                        if (q == lp_idx) continue;
                        const auto &q_idx = partitions[q].global_indices;
                        auto it = received[q].find(next_step);
                        if (it != received[q].end()) {
                            // Mesajul real pentru next_step este deja prezent!
                            const auto &rs = it->second;
                            remote_meta[q] = {true, rs.version};
                            for (std::size_t k = 0; k < q_idx.size(); ++k) {
                                x_all[q_idx[k]] = rs.x[k];
                                y_all[q_idx[k]] = rs.y[k];
                            }
                        } else {
                            // Executie SPECULATIVA: extrapolam din ultima stare cunoscuta a LP-ului q
                            step_is_speculative = true;
                            remote_meta[q] = {false, 0};
                            auto prev_it = received[q].upper_bound(next_step);
                            if (prev_it != received[q].begin()) {
                                --prev_it;
                                const double delta_t = static_cast<double>(next_step - prev_it->first) * dt;
                                const auto &rs = prev_it->second;
                                for (std::size_t k = 0; k < q_idx.size(); ++k) {
                                    x_all[q_idx[k]] = rs.x[k] + delta_t * rs.vx_half[k];
                                    y_all[q_idx[k]] = rs.y[k] + delta_t * rs.vy_half[k];
                                }
                            }
                        }
                    }

                    // 4. Calcul forte & Half-kick 2
                    compute_lp_forces_bit_exact(part, x_all, y_all, mass_all, eps2, G, cur.ax, cur.ay);
                    for (std::size_t li = 0; li < local_n; ++li) {
                        cur.vx[li] = vx_half[li] + half_dt * cur.ax[li];
                        cur.vy[li] = vy_half[li] + half_dt * cur.ay[li];
                    }

                    // 5. State Saving + actualizare LVT
                    lvt = next_step;
                    history[lvt] = cur;
                    used_remote[lvt] = std::move(remote_meta);
                    ++m.state_snapshots_saved;
                    ++m.events_processed;
                    if (step_is_speculative) {
                        ++m.speculative_events;
                    }
                    lp_lvts[lp_idx].store(lvt, std::memory_order_release);
                    update_safe_lvt();
                }
            }

            final_states[lp_idx] = std::move(cur);

            // Salvare stare vizuala pentru overlay OpenGL
            LPVisualState vis;
            vis.lp_id = part.lp_id;
            vis.min_x = part.min_x;
            vis.max_x = part.max_x;
            vis.min_y = part.min_y;
            vis.max_y = part.max_y;
            vis.particle_count = local_n;
            vis.lvt = lp_lvts[lp_idx].load(std::memory_order_relaxed);
            vis.rollbacks = m.rollbacks;
            vis.null_messages = m.null_messages_sent;
            vis.had_rollback_recently = (m.rollbacks > 0);
            vis.was_waiting = (m.conservative_waits > 0 || m.window_throttles > 0);
            last_lp_states_[lp_idx] = vis;
        });
    }

    for (auto &t : workers) {
        t.join();
    }

    const auto t_end = std::chrono::steady_clock::now();

    // Scrie starea finala a tuturor LP-urilor inapoi in ParticleSystem (pastrand ordinea ID-urilor)
    for (std::size_t p = 0; p < num_lps; ++p) {
        const auto &part = partitions[p];
        const auto &st = final_states[p];
        for (std::size_t li = 0; li < part.global_indices.size(); ++li) {
            const std::size_t gi = part.global_indices[li];
            ps.x[gi] = st.x[li];
            ps.y[gi] = st.y[li];
            ps.vx[gi] = st.vx[li];
            ps.vy[gi] = st.vy[li];
            ps.ax[gi] = st.ax[li];
            ps.ay[gi] = st.ay[li];
        }

        const auto &m = lp_metrics[p];
        total_metrics.events_processed += m.events_processed;
        total_metrics.speculative_events += m.speculative_events;
        total_metrics.state_messages_sent += m.state_messages_sent;
        total_metrics.null_messages_sent += m.null_messages_sent;
        total_metrics.anti_messages_sent += m.anti_messages_sent;
        total_metrics.rollbacks += m.rollbacks;
        total_metrics.rollback_steps_total += m.rollback_steps_total;
        total_metrics.state_snapshots_saved += m.state_snapshots_saved;
        total_metrics.fossil_collected += m.fossil_collected;
        total_metrics.conservative_waits += m.conservative_waits;
        total_metrics.window_throttles += m.window_throttles;
    }

    total_metrics.steps_completed = steps;
    total_metrics.gvt = compute_gvt();
    total_metrics.final_window = shared_window.load(std::memory_order_relaxed);
    total_metrics.wall_time_s = std::chrono::duration<double>(t_end - t_start).count();
    return total_metrics;
}

} // namespace nbody::pdes
