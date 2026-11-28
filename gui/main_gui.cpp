// gui/main_gui.cpp
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <implot.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "data/particle_system.hpp"
#include "ic/plummer.hpp"
#include "ic/two_clusters.hpp"
#include "ic/uniform.hpp"
#include "particle_renderer.hpp"
#include "physics/brute_force.hpp"
#include "physics/brute_force_omp.hpp"
#include "physics/integrator.hpp"
#include "pdes/pdes_engine.hpp"
#include "storage/benchmark_db.hpp"
#include "storage/preset_io.hpp"
#include "utils/fnv_hash.hpp"
#include "utils/format.hpp"
#include "utils/rng.hpp"

namespace {

enum class ICType : int {
    Plummer = 0,
    TwoClusters = 1,
    UniformDisk = 2
};

enum class BackendType : int {
    Sequential = 0,
    OpenMP = 1,
    PDES_CMB = 2,
    PDES_TimeWarp = 3,
    PDES_Hybrid = 4
};

inline bool is_pdes_backend(BackendType b) noexcept {
    return b == BackendType::PDES_CMB || b == BackendType::PDES_TimeWarp || b == BackendType::PDES_Hybrid;
}

// Ruleaza asincron suita completa de benchmark pe toate cele 5 strategii si salveaza in SQLite.
struct BenchmarkSuiteRunner {
    std::atomic<bool> running{false};
    std::atomic<int> completed_count{0};
    std::mutex mtx;
    std::string status_msg = "Idle — click 'Run 5-Strategy Benchmark' to compare all modes.";
    bool all_hashes_match = false;
    std::vector<nbody::storage::BenchmarkRecord> last_batch;
    std::vector<nbody::storage::BenchmarkRecord> db_history;
    std::thread worker;

    ~BenchmarkSuiteRunner() {
        if (worker.joinable()) worker.join();
    }

    void refresh_history(const std::string &db_path = "results/benchmarks.db") {
        nbody::storage::BenchmarkDB db(db_path);
        auto rows = db.load_recent(40);
        std::lock_guard<std::mutex> lock(mtx);
        db_history = std::move(rows);
    }

    void start(ICType ic, int n, int steps, int lp_x, int lp_y, double dt, double eps, double G, uint64_t seed) {
        if (running.load()) return;
        if (worker.joinable()) worker.join();

        running.store(true);
        completed_count.store(0);
        {
            std::lock_guard<std::mutex> lock(mtx);
            last_batch.clear();
            all_hashes_match = false;
            status_msg = "Initializing particles...";
        }

        worker = std::thread([this, ic, n, steps, lp_x, lp_y, dt, eps, G, seed]() {
            nbody::RNG rng(seed);
            nbody::ParticleSystem init;
            std::string ic_str = "plummer";
            if (ic == ICType::Plummer) {
                init = nbody::generate_plummer(rng, static_cast<std::size_t>(n), 1.0, eps, G);
                ic_str = "plummer";
            } else if (ic == ICType::TwoClusters) {
                init = nbody::generate_two_clusters(rng, static_cast<std::size_t>(n), 4.0, 0.4, eps, G);
                ic_str = "two_clusters";
            } else {
                init = nbody::generate_uniform(rng, static_cast<std::size_t>(n), nbody::UniformShape::Disk, 1.0, eps, G);
                ic_str = "uniform";
            }

            nbody::BruteForceForce init_force;
            nbody::VelocityVerlet init_vv(init_force, eps, G);
            init_vv.initialize(init);
            const double e0 = nbody::VelocityVerlet::total_energy(init, eps, G);

            const int par_threads = std::max(1, lp_x * lp_y);
            const char *names[5] = {"seq", "omp", "cmb", "timewarp", "hybrid"};
            std::vector<nbody::storage::BenchmarkRecord> results;
            results.reserve(5);

            double seq_wall = 1.0;
            std::string seq_hash;
            bool match = true;

            for (int idx = 0; idx < 5; ++idx) {
                {
                    std::lock_guard<std::mutex> lock(mtx);
                    status_msg = std::string("Running [") + std::to_string(idx + 1) + "/5]: " + names[idx] + "...";
                }

                nbody::ParticleSystem ps = init;
                double wall_s = 0.0;
                nbody::pdes::PDESMetrics pm{};

                if (idx == 0) {
                    nbody::BruteForceForce f;
                    nbody::VelocityVerlet vv(f, eps, G);
                    const auto t0 = std::chrono::steady_clock::now();
                    for (int s = 0; s < steps; ++s) vv.step(ps, dt);
                    const auto t1 = std::chrono::steady_clock::now();
                    wall_s = std::chrono::duration<double>(t1 - t0).count();
                } else if (idx == 1) {
                    nbody::BruteForceOpenMP f(par_threads);
                    nbody::VelocityVerlet vv(f, eps, G);
                    const auto t0 = std::chrono::steady_clock::now();
                    for (int s = 0; s < steps; ++s) vv.step(ps, dt);
                    const auto t1 = std::chrono::steady_clock::now();
                    wall_s = std::chrono::duration<double>(t1 - t0).count();
                } else {
                    nbody::pdes::PDESConfig cfg;
                    cfg.grid_x = lp_x;
                    cfg.grid_y = lp_y;
                    cfg.hybrid_window = 3;
                    cfg.adaptive_window = true;
                    if (idx == 2) cfg.mode = nbody::pdes::SyncMode::ConservativeCMB;
                    else if (idx == 3) cfg.mode = nbody::pdes::SyncMode::OptimisticTimeWarp;
                    else cfg.mode = nbody::pdes::SyncMode::HybridBounded;
                    nbody::pdes::PDESEngine eng(cfg);
                    pm = eng.run_steps(ps, static_cast<std::size_t>(steps), dt, eps, G);
                    wall_s = pm.wall_time_s;
                }

                const double ef = nbody::VelocityVerlet::total_energy(ps, eps, G);
                const double drift = (std::abs(e0) > 0.0) ? std::abs(ef - e0) / std::abs(e0) : 0.0;
                const uint64_t h = nbody::fnv1a_hash(ps);
                std::ostringstream hss;
                hss << "0x" << std::hex << std::setw(16) << std::setfill('0') << h;

                if (idx == 0) {
                    seq_wall = std::max(wall_s, 1e-9);
                    seq_hash = hss.str();
                } else if (hss.str() != seq_hash) {
                    match = false;
                }

                nbody::storage::BenchmarkRecord rec;
                rec.backend = names[idx];
                rec.ic_type = ic_str;
                rec.n = static_cast<std::size_t>(n);
                rec.steps = static_cast<std::size_t>(steps);
                rec.threads = (idx == 0) ? 1 : par_threads;
                rec.dt = dt;
                rec.eps = eps;
                rec.seed = seed;
                rec.wall_time_s = wall_s;
                rec.speedup = (wall_s > 0.0) ? (seq_wall / wall_s) : 1.0;
                rec.steps_per_s = (wall_s > 0.0) ? (static_cast<double>(steps) / wall_s) : 0.0;
                rec.interactions_per_s = rec.steps_per_s * static_cast<double>(n) * static_cast<double>(n - 1);
                rec.rel_energy_drift = drift;
                rec.final_hash = hss.str();
                rec.null_messages = pm.null_messages_sent;
                rec.rollbacks = pm.rollbacks;
                rec.anti_messages = pm.anti_messages_sent;
                rec.speculative_events = pm.speculative_events;
                rec.snapshots_saved = pm.state_snapshots_saved;
                rec.fossil_collected = pm.fossil_collected;
                results.push_back(std::move(rec));
                completed_count.store(idx + 1);
            }

            // Persist all 5 runs to SQLite
            nbody::storage::BenchmarkDB db("results/benchmarks.db");
            if (db.is_open()) {
                for (const auto &r : results) {
                    db.insert_record(r);
                }
            }
            auto updated_hist = db.load_recent(40);

            {
                std::lock_guard<std::mutex> lock(mtx);
                last_batch = std::move(results);
                db_history = std::move(updated_hist);
                all_hashes_match = match;
                status_msg = match
                    ? "Completed! All 5 strategies saved to SQLite — BIT-EXACT HASH MATCH!"
                    : "Completed & saved to SQLite (hash mismatch detected).";
            }
            running.store(false);
        });
    }
};

struct TelemetryHistory {
    static constexpr std::size_t kMaxPoints = 400;
    std::vector<double> steps;
    std::vector<double> ke;
    std::vector<double> pe;
    std::vector<double> total_e;
    std::vector<double> step_ms;

    void clear() {
        steps.clear();
        ke.clear();
        pe.clear();
        total_e.clear();
        step_ms.clear();
    }

    void push(double step, double k, double p, double ms) {
        if (steps.size() >= kMaxPoints) {
            steps.erase(steps.begin());
            ke.erase(ke.begin());
            pe.erase(pe.begin());
            total_e.erase(total_e.begin());
            step_ms.erase(step_ms.begin());
        }
        steps.push_back(step);
        ke.push_back(k);
        pe.push_back(p);
        total_e.push_back(k + p);
        step_ms.push_back(ms);
    }
};

void apply_modern_dark_theme() {
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.FrameRounding = 5.0f;
    style.GrabRounding = 5.0f;
    style.ScrollbarRounding = 6.0f;
    style.TabRounding = 5.0f;
    style.WindowPadding = ImVec2(12.0f, 10.0f);
    style.FramePadding = ImVec2(8.0f, 5.0f);
    style.ItemSpacing = ImVec2(8.0f, 7.0f);

    ImVec4 *colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.090f, 0.125f, 0.94f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.095f, 0.115f, 0.155f, 0.90f);
    colors[ImGuiCol_Header] = ImVec4(0.18f, 0.34f, 0.58f, 0.70f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.24f, 0.44f, 0.74f, 0.85f);
    colors[ImGuiCol_Button] = ImVec4(0.16f, 0.32f, 0.56f, 0.85f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.44f, 0.75f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.12f, 0.26f, 0.48f, 1.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.13f, 0.16f, 0.22f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.18f, 0.22f, 0.30f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.32f, 0.62f, 0.96f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.45f, 0.74f, 1.00f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.06f, 0.075f, 0.105f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.10f, 0.14f, 0.22f, 1.00f);
}

struct SimAppState {
    // Configuration
    ICType ic_type = ICType::Plummer;
    BackendType backend = BackendType::OpenMP;
    int num_particles = 1000;
    int num_threads = nbody::BruteForceOpenMP::max_threads();
    int lp_grid_preset = 1; // 0: 2x1, 1: 2x2, 2: 4x2, 3: 3x3
    int hybrid_window = 3;
    bool hybrid_adaptive = true;
    float dt = 0.002f;
    float eps = 0.03f;
    float G = 1.0f;
    int seed = 42;
    int steps_per_frame = 2;

    // Runtime
    bool running = false;
    std::size_t current_step = 0;
    double sim_time = 0.0;
    double initial_energy = 0.0;
    double current_energy = 0.0;
    double rel_energy_drift = 0.0;
    double last_step_ms = 0.0;
    double avg_step_ms = 0.0;
    uint64_t last_hash = 0;

    // Cumulative PDES Telemetry
    uint64_t pdes_rollbacks_total = 0;
    uint64_t pdes_anti_msgs_total = 0;
    uint64_t pdes_null_msgs_total = 0;
    uint64_t pdes_speculative_total = 0;
    uint64_t pdes_throttles_total = 0;
    std::size_t pdes_last_window = 3;

    nbody::ParticleSystem ps;
    nbody::BruteForceForce seq_force;
    nbody::BruteForceOpenMP omp_force;
    nbody::pdes::PDESEngine pdes_engine;
    nbody::gui::Camera2D camera;
    nbody::gui::RenderOptions render_opts;
    TelemetryHistory history;

    std::pair<int, int> current_lp_grid() const noexcept {
        switch (lp_grid_preset) {
            case 0: return {2, 1};
            case 1: return {2, 2};
            case 2: return {4, 2};
            case 3: return {3, 3};
            default: return {2, 2};
        }
    }

    const nbody::ForceStrategy &active_force() {
        if (backend == BackendType::OpenMP) {
            omp_force.set_num_threads(num_threads);
            return omp_force;
        }
        return seq_force;
    }

    void reset_camera() {
        camera.center_x = 0.0f;
        camera.center_y = 0.0f;
        switch (ic_type) {
            case ICType::Plummer: camera.half_extent = 3.2f; break;
            case ICType::TwoClusters: camera.half_extent = 5.5f; break;
            case ICType::UniformDisk: camera.half_extent = 1.8f; break;
        }
    }

    void reset_simulation() {
        nbody::RNG rng(static_cast<uint64_t>(seed));
        const std::size_t n = static_cast<std::size_t>(std::max(num_particles, 2));
        switch (ic_type) {
            case ICType::Plummer:
                ps = nbody::generate_plummer(rng, n, 1.0, eps, G);
                break;
            case ICType::TwoClusters:
                ps = nbody::generate_two_clusters(rng, n, 4.0, 0.4, eps, G);
                break;
            case ICType::UniformDisk:
                ps = nbody::generate_uniform(rng, n, nbody::UniformShape::Disk, 1.0, eps, G);
                break;
        }

        nbody::VelocityVerlet integrator(active_force(), eps, G);
        integrator.initialize(ps);

        current_step = 0;
        sim_time = 0.0;
        last_step_ms = 0.0;
        avg_step_ms = 0.0;
        pdes_rollbacks_total = 0;
        pdes_anti_msgs_total = 0;
        pdes_null_msgs_total = 0;
        pdes_speculative_total = 0;
        pdes_throttles_total = 0;
        pdes_last_window = static_cast<std::size_t>(hybrid_window);

        const double ke = nbody::VelocityVerlet::kinetic_energy(ps);
        const double pe = nbody::VelocityVerlet::potential_energy(ps, eps, G);
        initial_energy = ke + pe;
        current_energy = initial_energy;
        rel_energy_drift = 0.0;
        last_hash = nbody::fnv1a_hash(ps);

        history.clear();
        history.push(0.0, ke, pe, 0.0);
        reset_camera();
    }

    void advance_steps(int count) {
        const int n_steps = std::max(count, 1);
        double total_ms = 0.0;

        if (is_pdes_backend(backend)) {
            nbody::pdes::PDESConfig cfg;
            const auto [gx, gy] = current_lp_grid();
            cfg.grid_x = gx;
            cfg.grid_y = gy;
            cfg.hybrid_window = static_cast<std::size_t>(std::max(1, hybrid_window));
            cfg.adaptive_window = hybrid_adaptive;
            if (backend == BackendType::PDES_CMB) cfg.mode = nbody::pdes::SyncMode::ConservativeCMB;
            else if (backend == BackendType::PDES_TimeWarp) cfg.mode = nbody::pdes::SyncMode::OptimisticTimeWarp;
            else cfg.mode = nbody::pdes::SyncMode::HybridBounded;

            pdes_engine.set_config(cfg);
            const auto pm = pdes_engine.run_steps(ps, static_cast<std::size_t>(n_steps),
                                                  static_cast<double>(dt), static_cast<double>(eps),
                                                  static_cast<double>(G));
            total_ms = pm.wall_time_s * 1000.0;
            current_step += static_cast<std::size_t>(n_steps);
            sim_time += static_cast<double>(dt) * static_cast<double>(n_steps);

            pdes_rollbacks_total += pm.rollbacks;
            pdes_anti_msgs_total += pm.anti_messages_sent;
            pdes_null_msgs_total += pm.null_messages_sent;
            pdes_speculative_total += pm.speculative_events;
            pdes_throttles_total += pm.window_throttles;
            pdes_last_window = pm.final_window;
        } else {
            nbody::VelocityVerlet integrator(active_force(), eps, G);
            for (int s = 0; s < n_steps; ++s) {
                const auto t0 = std::chrono::steady_clock::now();
                integrator.step(ps, static_cast<double>(dt));
                const auto t1 = std::chrono::steady_clock::now();
                const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
                total_ms += ms;
                ++current_step;
                sim_time += static_cast<double>(dt);
            }
        }

        last_step_ms = total_ms / static_cast<double>(n_steps);
        avg_step_ms = (avg_step_ms == 0.0) ? last_step_ms : (0.85 * avg_step_ms + 0.15 * last_step_ms);

        // Compute energy diagnostics periodically (every frame when N <= 1500, or every 5 steps for large N)
        const std::size_t diag_interval = (ps.size() > 1500) ? 5 : 1;
        if (current_step % diag_interval == 0) {
            const double ke = nbody::VelocityVerlet::kinetic_energy(ps);
            const double pe = nbody::VelocityVerlet::potential_energy(ps, eps, G);
            current_energy = ke + pe;
            rel_energy_drift = (std::abs(initial_energy) > 0.0)
                ? std::abs(current_energy - initial_energy) / std::abs(initial_energy)
                : 0.0;
            history.push(static_cast<double>(current_step), ke, pe, last_step_ms);
        }
    }
};

} // namespace

int main() {
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW.\n";
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow *window = glfwCreateWindow(1440, 900,
        "N-Body 2D Parallel Simulation Engine — OpenGL + OpenMP + PDES", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create GLFW window.\n";
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // VSync

    // Initialize OpenGL 3.3 Particle Renderer
    nbody::gui::ParticleRenderer renderer;
    if (!renderer.init()) {
        std::cerr << "Failed to initialize OpenGL particle renderer.\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    // Initialize Dear ImGui + ImPlot
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    apply_modern_dark_theme();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    SimAppState app;
    app.reset_simulation();

    const int max_threads = std::max(1, nbody::BruteForceOpenMP::max_threads());
    bool show_telemetry = true;
    bool show_benchmark_window = false;
    int bench_n = 1000;
    int bench_steps = 40;
    std::string preset_status;

    BenchmarkSuiteRunner bench_runner;
    bench_runner.refresh_history();

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        if (app.running) {
            app.advance_steps(app.steps_per_frame);
        }

        int fb_w = 0, fb_h = 0;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);

        // Start ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // Sidebar dimensions
        constexpr float kSidebarWidth = 340.0f;
        const float telemetry_height = show_telemetry ? 235.0f : 0.0f;

        // Interactive mouse pan & zoom on the OpenGL viewport (when ImGui doesn't capture mouse)
        ImGuiIO &io = ImGui::GetIO();
        if (!io.WantCaptureMouse && fb_w > static_cast<int>(kSidebarWidth) && fb_h > 0) {
            const float vp_w = static_cast<float>(fb_w) - kSidebarWidth;
            const float vp_h = std::max(1.0f, static_cast<float>(fb_h) - telemetry_height);
            const float aspect = vp_w / vp_h;

            if (io.MouseWheel != 0.0f) {
                const float zoom_factor = std::pow(0.88f, io.MouseWheel);
                app.camera.half_extent = std::clamp(app.camera.half_extent * zoom_factor, 0.15f, 40.0f);
            }
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const ImVec2 delta = io.MouseDelta;
                const float world_per_px_y = (2.0f * app.camera.half_extent) / vp_h;
                const float world_per_px_x = (2.0f * app.camera.half_extent * aspect) / vp_w;
                app.camera.center_x -= delta.x * world_per_px_x;
                app.camera.center_y += delta.y * world_per_px_y;
            }
        }

        // ---- Left Control Panel ----
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(kSidebarWidth, static_cast<float>(fb_h)), ImGuiCond_Always);
        ImGui::Begin("Control Panel", nullptr,
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);

        ImGui::TextColored(ImVec4(0.42f, 0.78f, 1.0f, 1.0f), "N-BODY 2D SIMULATION ENGINE");
        ImGui::TextDisabled("OpenGL 3.3 + OpenMP | Deterministic SoA");
        ImGui::Separator();

        // Play / Pause / Step / Reset
        if (app.running) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.80f, 0.50f, 0.12f, 1.0f));
            if (ImGui::Button("Pause", ImVec2(95, 32))) {
                app.running = false;
                app.last_hash = nbody::fnv1a_hash(app.ps);
            }
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.62f, 0.36f, 1.0f));
            if (ImGui::Button("Start", ImVec2(95, 32))) {
                app.running = true;
            }
            ImGui::PopStyleColor();
        }
        ImGui::SameLine();
        if (ImGui::Button("Step +1", ImVec2(95, 32))) {
            app.running = false;
            app.advance_steps(1);
            app.last_hash = nbody::fnv1a_hash(app.ps);
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.22f, 1.0f));
        if (ImGui::Button("Reset", ImVec2(95, 32))) {
            app.running = false;
            app.reset_simulation();
        }
        ImGui::PopStyleColor();

        ImGui::Spacing();
        if (ImGui::CollapsingHeader("Execution Backend (Live Switch)", ImGuiTreeNodeFlags_DefaultOpen)) {
            int backend_idx = static_cast<int>(app.backend);
            const char *backends[] = {
                "Sequential (Brute-Force O(N^2))",
                "OpenMP Parallel (Bit-Exact)",
                "PDES: Chandy-Misra (Conservative)",
                "PDES: Time Warp (Optimistic)",
                "PDES: Hybrid (Bounded/Adaptive)"
            };
            if (ImGui::Combo("Strategy", &backend_idx, backends, IM_ARRAYSIZE(backends))) {
                app.backend = static_cast<BackendType>(backend_idx);
                if (is_pdes_backend(app.backend) && app.steps_per_frame < 4) {
                    app.steps_per_frame = 4; // Batch >= 4 steps lets Time Warp/Hybrid speculate across steps
                }
            }

            if (app.backend == BackendType::OpenMP) {
                ImGui::SliderInt("Threads", &app.num_threads, 1, max_threads);
                ImGui::TextDisabled("OpenMP active (max %d hardware threads)", max_threads);
            } else if (is_pdes_backend(app.backend)) {
                const char *grids[] = {"2 x 1 (2 LPs)", "2 x 2 (4 LPs)", "4 x 2 (8 LPs)", "3 x 3 (9 LPs)"};
                ImGui::Combo("LP Partition Grid", &app.lp_grid_preset, grids, IM_ARRAYSIZE(grids));
                if (app.backend == BackendType::PDES_Hybrid) {
                    ImGui::SliderInt("Hybrid Window (W)", &app.hybrid_window, 1, 10);
                    ImGui::Checkbox("Adaptive Window", &app.hybrid_adaptive);
                }
            } else {
                ImGui::TextDisabled("Running on 1 thread (baseline)");
            }
            ImGui::SliderInt("Steps / Frame", &app.steps_per_frame, 1, 12);
        }

        ImGui::Spacing();
        if (ImGui::CollapsingHeader("Initial Conditions (Reset Required)", ImGuiTreeNodeFlags_DefaultOpen)) {
            int ic_idx = static_cast<int>(app.ic_type);
            const char *ics[] = {"Plummer Cluster", "Two Clusters Collision", "Uniform Disk"};
            if (ImGui::Combo("Scenario", &ic_idx, ics, IM_ARRAYSIZE(ics))) {
                app.ic_type = static_cast<ICType>(ic_idx);
                app.running = false;
                app.reset_simulation();
            }

            ImGui::SliderInt("Particles (N)", &app.num_particles, 50, 5000);
            ImGui::InputFloat("dt", &app.dt, 0.0005f, 0.002f, "%.4f");
            app.dt = std::clamp(app.dt, 0.0001f, 0.05f);
            ImGui::InputFloat("Softening (eps)", &app.eps, 0.005f, 0.01f, "%.4f");
            app.eps = std::clamp(app.eps, 0.001f, 0.5f);
            ImGui::InputInt("Random Seed", &app.seed);

            if (ImGui::Button("Apply & Regenerate", ImVec2(-1, 28))) {
                app.running = false;
                app.reset_simulation();
            }
        }

        ImGui::Spacing();
        if (ImGui::CollapsingHeader("Visualization (OpenGL)", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Point Size", &app.render_opts.point_size, 2.0f, 18.0f, "%.1f px");
            ImGui::Checkbox("Additive Glow Shader", &app.render_opts.additive_glow);
            ImGui::Checkbox("Color by Velocity", &app.render_opts.color_by_speed);
            ImGui::Checkbox("Coordinate Grid", &app.render_opts.show_grid);
            ImGui::Checkbox("PDES LP Partition Overlay", &app.render_opts.show_lp_overlay);
            ImGui::Checkbox("Live Telemetry Plots (ImPlot)", &show_telemetry);
            if (ImGui::Button("Reset Camera (Scroll=Zoom, Drag=Pan)", ImVec2(-1, 26))) {
                app.reset_camera();
            }
        }

        ImGui::Spacing();
        if (ImGui::CollapsingHeader("Live Physics & Performance", ImGuiTreeNodeFlags_DefaultOpen)) {
            const double pairs = static_cast<double>(app.ps.size()) * static_cast<double>(app.ps.size() - 1);
            const double pairs_per_sec = (app.avg_step_ms > 0.0) ? (pairs / (app.avg_step_ms * 1e-3)) : 0.0;

            ImGui::Text("Step: %zu   (t = %.4f)", app.current_step, app.sim_time);
            ImGui::Text("UI FPS: %.1f", io.Framerate);
            ImGui::TextColored(ImVec4(0.35f, 0.92f, 0.60f, 1.0f), "Step Time: %.3f ms", app.avg_step_ms);
            ImGui::Text("Pair-Interactions: %s", nbody::format_rate(pairs_per_sec).c_str());
            ImGui::Separator();
            ImGui::Text("Total Energy: %.6f", app.current_energy);
            ImGui::Text("Energy Drift: %s", nbody::format_drift_percent(app.rel_energy_drift).c_str());
            ImGui::Text("FNV-1a Hash: 0x%016llx", static_cast<unsigned long long>(app.last_hash));
            if (is_pdes_backend(app.backend)) {
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "PDES Sync Telemetry:");
                ImGui::Text("Null Messages (CMB): %llu", static_cast<unsigned long long>(app.pdes_null_msgs_total));
                ImGui::Text("Speculative Events:  %llu", static_cast<unsigned long long>(app.pdes_speculative_total));
                ImGui::Text("Rollbacks / AntiMsg: %llu / %llu",
                            static_cast<unsigned long long>(app.pdes_rollbacks_total),
                            static_cast<unsigned long long>(app.pdes_anti_msgs_total));
                if (app.backend == BackendType::PDES_Hybrid) {
                    ImGui::Text("Throttles / Final W: %llu / %zu",
                                static_cast<unsigned long long>(app.pdes_throttles_total),
                                app.pdes_last_window);
                }
            }
            if (ImGui::Button("Compute Current Hash", ImVec2(-1, 24))) {
                app.last_hash = nbody::fnv1a_hash(app.ps);
            }
        }

        ImGui::Spacing();
        if (ImGui::CollapsingHeader("JSON Presets & SQLite Benchmark", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto apply_preset = [&](const std::string &path) {
                const auto opt = nbody::storage::load_preset_json(path);
                if (!opt) {
                    preset_status = "Failed to load: " + path;
                    return;
                }
                const auto &p = *opt;
                if (p.ic_type == "two_clusters") app.ic_type = ICType::TwoClusters;
                else if (p.ic_type == "uniform") app.ic_type = ICType::UniformDisk;
                else app.ic_type = ICType::Plummer;

                if (p.backend == "seq") app.backend = BackendType::Sequential;
                else if (p.backend == "cmb") app.backend = BackendType::PDES_CMB;
                else if (p.backend == "timewarp") app.backend = BackendType::PDES_TimeWarp;
                else if (p.backend == "hybrid") app.backend = BackendType::PDES_Hybrid;
                else app.backend = BackendType::OpenMP;

                app.num_particles = p.n;
                app.dt = static_cast<float>(p.dt);
                app.eps = static_cast<float>(p.eps);
                app.G = static_cast<float>(p.G);
                app.seed = static_cast<int>(p.seed);
                app.num_threads = std::clamp(p.threads, 1, max_threads);
                app.hybrid_window = std::clamp(p.hybrid_window, 1, 10);
                app.hybrid_adaptive = p.adaptive_window;
                if (p.lp_x == 2 && p.lp_y == 1) app.lp_grid_preset = 0;
                else if (p.lp_x == 4 && p.lp_y == 2) app.lp_grid_preset = 2;
                else if (p.lp_x == 3 && p.lp_y == 3) app.lp_grid_preset = 3;
                else app.lp_grid_preset = 1;

                app.running = false;
                app.reset_simulation();
                preset_status = "Loaded: " + p.name;
            };

            if (ImGui::Button("Load Plummer JSON", ImVec2(150, 24))) {
                apply_preset("presets/plummer_benchmark.json");
            }
            ImGui::SameLine();
            if (ImGui::Button("Load 2-Clusters JSON", ImVec2(150, 24))) {
                apply_preset("presets/two_clusters_collision.json");
            }
            if (ImGui::Button("Save Current Config to JSON", ImVec2(-1, 24))) {
                nbody::storage::SimPreset sp;
                sp.name = "Custom GUI Preset";
                sp.ic_type = (app.ic_type == ICType::TwoClusters) ? "two_clusters"
                           : (app.ic_type == ICType::UniformDisk) ? "uniform" : "plummer";
                sp.backend = (app.backend == BackendType::Sequential) ? "seq"
                           : (app.backend == BackendType::OpenMP) ? "omp"
                           : (app.backend == BackendType::PDES_CMB) ? "cmb"
                           : (app.backend == BackendType::PDES_TimeWarp) ? "timewarp" : "hybrid";
                sp.n = app.num_particles;
                sp.dt = app.dt;
                sp.eps = app.eps;
                sp.G = app.G;
                sp.seed = static_cast<uint64_t>(app.seed);
                sp.threads = app.num_threads;
                const auto [gx, gy] = app.current_lp_grid();
                sp.lp_x = gx;
                sp.lp_y = gy;
                sp.hybrid_window = app.hybrid_window;
                sp.adaptive_window = app.hybrid_adaptive;
                if (nbody::storage::save_preset_json(sp, "presets/custom_preset.json")) {
                    preset_status = "Saved to presets/custom_preset.json";
                }
            }
            if (!preset_status.empty()) {
                ImGui::TextWrapped("%s", preset_status.c_str());
            }

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.32f, 0.24f, 0.68f, 1.0f));
            if (ImGui::Button("Open 5-Strategy Benchmark Dashboard", ImVec2(-1, 30))) {
                show_benchmark_window = !show_benchmark_window;
                if (show_benchmark_window) bench_runner.refresh_history();
            }
            ImGui::PopStyleColor();
        }

        ImGui::End();

        // ---- Floating 5-Strategy Benchmark & SQLite Dashboard ----
        if (show_benchmark_window) {
            ImGui::SetNextWindowSize(ImVec2(860.0f, 620.0f), ImGuiCond_FirstUseEver);
            if (ImGui::Begin("Benchmark Suite & SQLite History (5 Strategies)", &show_benchmark_window)) {
                ImGui::PushItemWidth(110.0f);
                ImGui::InputInt("Benchmark N", &bench_n, 100, 500);
                bench_n = std::clamp(bench_n, 100, 4000);
                ImGui::SameLine();
                ImGui::InputInt("Steps", &bench_steps, 10, 50);
                bench_steps = std::clamp(bench_steps, 10, 200);
                ImGui::PopItemWidth();
                ImGui::SameLine();

                const bool is_busy = bench_runner.running.load();
                if (is_busy) ImGui::BeginDisabled();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.58f, 0.34f, 1.0f));
                if (ImGui::Button("Run 5-Strategy Benchmark", ImVec2(210, 26))) {
                    const auto [gx, gy] = app.current_lp_grid();
                    bench_runner.start(app.ic_type, bench_n, bench_steps, gx, gy,
                                       static_cast<double>(app.dt), static_cast<double>(app.eps),
                                       static_cast<double>(app.G), static_cast<uint64_t>(app.seed));
                }
                ImGui::PopStyleColor();
                if (is_busy) ImGui::EndDisabled();

                ImGui::SameLine();
                if (ImGui::Button("Export JSON Report", ImVec2(150, 26))) {
                    nbody::storage::BenchmarkDB db("results/benchmarks.db");
                    if (db.export_json("results/benchmark_report.json")) {
                        std::lock_guard<std::mutex> lock(bench_runner.mtx);
                        bench_runner.status_msg = "Exported SQLite history to results/benchmark_report.json";
                    }
                }

                // Progress & status
                std::string status_copy;
                bool hash_ok = false;
                std::vector<nbody::storage::BenchmarkRecord> batch_copy;
                std::vector<nbody::storage::BenchmarkRecord> hist_copy;
                {
                    std::lock_guard<std::mutex> lock(bench_runner.mtx);
                    status_copy = bench_runner.status_msg;
                    hash_ok = bench_runner.all_hashes_match;
                    batch_copy = bench_runner.last_batch;
                    hist_copy = bench_runner.db_history;
                }

                if (is_busy) {
                    const float prog = static_cast<float>(bench_runner.completed_count.load()) / 5.0f;
                    ImGui::ProgressBar(prog, ImVec2(-1, 18));
                }
                ImGui::TextColored(hash_ok ? ImVec4(0.30f, 0.95f, 0.55f, 1.0f) : ImVec4(0.85f, 0.85f, 0.90f, 1.0f),
                                   "%s", status_copy.c_str());

                // ImPlot Bar Charts for latest 5-strategy batch
                if (batch_copy.size() == 5) {
                    const char *labels[5] = {"Seq", "OpenMP", "CMB", "TimeWarp", "Hybrid"};
                    const double positions[5] = {0, 1, 2, 3, 4};
                    double speedups[5]{};
                    double times_ms[5]{};
                    for (int i = 0; i < 5; ++i) {
                        speedups[i] = batch_copy[static_cast<std::size_t>(i)].speedup;
                        times_ms[i] = batch_copy[static_cast<std::size_t>(i)].wall_time_s * 1000.0;
                    }

                    const float chart_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;
                    if (ImPlot::BeginPlot("Speedup vs Sequential (Higher = Better)", ImVec2(chart_w, 220))) {
                        ImPlot::SetupAxes("Strategy", "Speedup (x)", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
                        ImPlot::SetupAxisTicks(ImAxis_X1, positions, 5, labels);
                        ImPlot::PlotBars("Speedup", positions, speedups, 5, 0.55);
                        ImPlot::EndPlot();
                    }
                    ImGui::SameLine();
                    if (ImPlot::BeginPlot("Wall Time (ms) (Lower = Better)", ImVec2(chart_w, 220))) {
                        ImPlot::SetupAxes("Strategy", "Time (ms)", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
                        ImPlot::SetupAxisTicks(ImAxis_X1, positions, 5, labels);
                        ImPlot::PlotBars("Wall ms", positions, times_ms, 5, 0.55);
                        ImPlot::EndPlot();
                    }
                }

                ImGui::Separator();
                ImGui::Text("SQLite Persisted History (results/benchmarks.db) — %zu recent runs:", hist_copy.size());
                if (ImGui::BeginTable("BenchHistoryTable", 9,
                                      ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                                      ImVec2(0.0f, 0.0f))) {
                    ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 34.0f);
                    ImGui::TableSetupColumn("Backend");
                    ImGui::TableSetupColumn("N");
                    ImGui::TableSetupColumn("Steps");
                    ImGui::TableSetupColumn("Thr/LP");
                    ImGui::TableSetupColumn("Wall (s)");
                    ImGui::TableSetupColumn("Speedup");
                    ImGui::TableSetupColumn("Null/RB");
                    ImGui::TableSetupColumn("Hash");
                    ImGui::TableHeadersRow();

                    for (const auto &r : hist_copy) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn(); ImGui::Text("%lld", static_cast<long long>(r.id));
                        ImGui::TableNextColumn(); ImGui::Text("%s", r.backend.c_str());
                        ImGui::TableNextColumn(); ImGui::Text("%zu", r.n);
                        ImGui::TableNextColumn(); ImGui::Text("%zu", r.steps);
                        ImGui::TableNextColumn(); ImGui::Text("%d", r.threads);
                        ImGui::TableNextColumn(); ImGui::Text("%.4f", r.wall_time_s);
                        ImGui::TableNextColumn(); ImGui::Text("%.2fx", r.speedup);
                        ImGui::TableNextColumn(); ImGui::Text("%llu / %llu",
                                                              static_cast<unsigned long long>(r.null_messages),
                                                              static_cast<unsigned long long>(r.rollbacks));
                        ImGui::TableNextColumn(); ImGui::Text("%s", r.final_hash.c_str());
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::End();
        }

        // ---- Bottom Telemetry Panel (ImPlot) ----
        if (show_telemetry && fb_w > static_cast<int>(kSidebarWidth)) {
            ImGui::SetNextWindowPos(ImVec2(kSidebarWidth, static_cast<float>(fb_h) - telemetry_height), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(static_cast<float>(fb_w) - kSidebarWidth, telemetry_height), ImGuiCond_Always);
            ImGui::Begin("Live Telemetry (ImPlot)", nullptr,
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);

            const float plot_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;
            const float plot_h = ImGui::GetContentRegionAvail().y;

            if (ImPlot::BeginPlot("Energy Conservation (K, U, E)", ImVec2(plot_w, plot_h))) {
                ImPlot::SetupAxes("Step", "Energy", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
                if (!app.history.steps.empty()) {
                    const int count = static_cast<int>(app.history.steps.size());
                    ImPlot::PlotLine("Total E", app.history.steps.data(), app.history.total_e.data(), count);
                    ImPlot::PlotLine("Kinetic K", app.history.steps.data(), app.history.ke.data(), count);
                    ImPlot::PlotLine("Potential U", app.history.steps.data(), app.history.pe.data(), count);
                }
                ImPlot::EndPlot();
            }

            ImGui::SameLine();

            if (ImPlot::BeginPlot("Step Execution Time (ms)", ImVec2(plot_w, plot_h))) {
                ImPlot::SetupAxes("Step", "ms / step", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
                if (!app.history.steps.empty()) {
                    const int count = static_cast<int>(app.history.steps.size());
                    ImPlot::PlotLine("Step ms", app.history.steps.data(), app.history.step_ms.data(), count);
                }
                ImPlot::EndPlot();
            }

            ImGui::End();
        }

        // ---- Render OpenGL Viewport + ImGui Overlay ----
        glViewport(0, 0, fb_w, fb_h);
        glClearColor(0.035f, 0.045f, 0.072f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        const int vp_x = static_cast<int>(kSidebarWidth);
        const int vp_y = static_cast<int>(telemetry_height);
        const int vp_w = std::max(0, fb_w - vp_x);
        const int vp_h = std::max(0, fb_h - vp_y);
        const auto *lp_overlay = is_pdes_backend(app.backend) ? &app.pdes_engine.last_lp_states() : nullptr;
        renderer.render(app.ps, app.camera, app.render_opts, vp_x, vp_y, vp_w, vp_h, lp_overlay);

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    renderer.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImPlot::DestroyContext();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
