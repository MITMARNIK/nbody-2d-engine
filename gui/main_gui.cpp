// gui/main_gui.cpp
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <implot.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <memory>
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

        ImGui::End();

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
