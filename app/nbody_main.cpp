// app/nbody_main.cpp
#include <iostream>
#include <fstream>
#include <chrono>
#include <string>
#include <vector>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <memory>
#include <sstream>

#include "cxxopts.hpp"
#include "data/particle_system.hpp"
#include "utils/rng.hpp"
#include "utils/fnv_hash.hpp"
#include "utils/format.hpp"
#include "ic/uniform.hpp"
#include "ic/plummer.hpp"
#include "ic/two_clusters.hpp"
#include "ic/csv_loader.hpp"
#include "physics/brute_force.hpp"
#include "physics/brute_force_omp.hpp"
#include "physics/integrator.hpp"
#include "pdes/pdes_engine.hpp"
#include "storage/benchmark_db.hpp"

namespace {

// Trimite un cadru cu pozitiile si energiile curente catre stdout pentru interfata live
void emit_stream_frame(std::size_t step, const nbody::ParticleSystem &ps, double eps, double G) {
    const double ke = nbody::VelocityVerlet::kinetic_energy(ps);
    const double pe = nbody::VelocityVerlet::potential_energy(ps, eps, G);
    std::cout << "FRAME " << step << ' '
              << std::setprecision(12) << ke << ' ' << pe << ' '
              << ps.size() << ' ' << std::setprecision(7);
    for (std::size_t i = 0; i < ps.size(); ++i) {
        if (i > 0) std::cout << ';';
        std::cout << ps.x[i] << ',' << ps.y[i];
    }
    std::cout << '\n' << std::flush;
}

} // namespace

int main(int argc, char *argv[]) {
    cxxopts::Options options("nbody", "2D N-Body Gravitational Simulation Engine (Sequential, OpenMP, PDES)");
    options.add_options()
        ("n,num", "Number of particles", cxxopts::value<std::size_t>()->default_value("1000"))
        ("steps", "Number of time steps", cxxopts::value<std::size_t>()->default_value("1000"))
        ("dt", "Time step dt", cxxopts::value<double>()->default_value("0.001"))
        ("eps", "Softening length eps", cxxopts::value<double>()->default_value("0.025"))
        ("seed", "Random seed", cxxopts::value<uint64_t>()->default_value("42"))
        ("ic", "Initial condition {uniform, plummer, two_clusters, file}", cxxopts::value<std::string>()->default_value("plummer"))
        ("file", "Input CSV file path (for ic=file)", cxxopts::value<std::string>()->default_value(""))
        ("ic-file", "Alias for --file", cxxopts::value<std::string>()->default_value(""))
        ("out", "Output CSV file path for summary metrics", cxxopts::value<std::string>()->default_value("results/run.csv"))
        ("log-every", "Log state every K steps (0 = disabled)", cxxopts::value<std::size_t>()->default_value("0"))
        ("stream-every", "Stream positions to stdout every K steps (0 = disabled)", cxxopts::value<std::size_t>()->default_value("0"))
        ("traj-out", "Output file for trajectory log", cxxopts::value<std::string>()->default_value(""))
        ("G,grav", "Gravitational constant G", cxxopts::value<double>()->default_value("1.0"))
        ("backend", "Execution backend {seq, omp, cmb, timewarp, hybrid}", cxxopts::value<std::string>()->default_value("seq"))
        ("threads", "Number of threads for OpenMP backend (0 = auto)", cxxopts::value<int>()->default_value("0"))
        ("lp-x", "PDES spatial partition grid X", cxxopts::value<int>()->default_value("2"))
        ("lp-y", "PDES spatial partition grid Y", cxxopts::value<int>()->default_value("2"))
        ("window", "Hybrid PDES optimism window W", cxxopts::value<std::size_t>()->default_value("3"))
        ("db", "SQLite database path for benchmark logging", cxxopts::value<std::string>()->default_value("results/benchmarks.db"))
        ("h,help", "Print usage help");

    // Normalizeaza flag-urile de un singur caracter ("--n" -> "-n", "--G" -> "-G")
    // deoarece cxxopts le trateaza strict ca optiuni scurte.
    std::vector<std::string> norm_args(argc);
    std::vector<char *> norm_argv(argc);
    for (int i = 0; i < argc; ++i) {
        norm_args[i] = argv[i];
        if (norm_args[i] == "--n") norm_args[i] = "-n";
        else if (norm_args[i].rfind("--n=", 0) == 0) norm_args[i].erase(0, 1);
        else if (norm_args[i] == "--G") norm_args[i] = "-G";
        else if (norm_args[i].rfind("--G=", 0) == 0) norm_args[i].erase(0, 1);
        norm_argv[i] = norm_args[i].data();
    }

    cxxopts::ParseResult result;
    try {
        int norm_argc = argc;
        char **norm_argv_ptr = norm_argv.data();
        result = options.parse(norm_argc, norm_argv_ptr);
    } catch (const cxxopts::exceptions::exception &e) {
        std::cerr << "Command line error: " << e.what() << "\n";
        return 1;
    }

    if (result.count("help")) {
        std::cout << options.help() << "\n";
        return 0;
    }

    std::size_t n = result["n"].as<std::size_t>();
    const std::size_t steps = result["steps"].as<std::size_t>();
    const double dt = result["dt"].as<double>();
    const double eps = result["eps"].as<double>();
    const uint64_t seed = result["seed"].as<uint64_t>();
    const std::string ic_type = result["ic"].as<std::string>();
    std::string ic_file = result["file"].as<std::string>();
    if (ic_file.empty()) {
        ic_file = result["ic-file"].as<std::string>();
    }
    const std::string out_path = result["out"].as<std::string>();
    const std::size_t log_every = result["log-every"].as<std::size_t>();
    const std::size_t stream_every = result["stream-every"].as<std::size_t>();
    std::string traj_path = result["traj-out"].as<std::string>();
    const double G = result["G"].as<double>();
    const std::string backend = result["backend"].as<std::string>();
    const int req_threads = result["threads"].as<int>();
    const int lp_x = result["lp-x"].as<int>();
    const int lp_y = result["lp-y"].as<int>();
    const std::size_t hybrid_window = result["window"].as<std::size_t>();
    const std::string db_path = result["db"].as<std::string>();

    // Initializare conditii de start (IC)
    nbody::RNG rng(seed);
    nbody::ParticleSystem ps;

    if (ic_type == "uniform") {
        ps = nbody::generate_uniform(rng, n, nbody::UniformShape::Disk, 1.0, eps, G);
    } else if (ic_type == "plummer") {
        ps = nbody::generate_plummer(rng, n, 1.0, eps, G);
    } else if (ic_type == "two_clusters") {
        ps = nbody::generate_two_clusters(rng, n, 4.0, 0.4, eps, G);
    } else if (ic_type == "file") {
        if (ic_file.empty()) {
            std::cerr << "Error: --file must be specified when --ic file is chosen.\n";
            return 1;
        }
        try {
            ps = nbody::load_from_csv(ic_file, false);
            n = ps.size();
        } catch (const std::exception &e) {
            std::cerr << "Error loading CSV: " << e.what() << "\n";
            return 1;
        }
    } else {
        std::cerr << "Error: Unknown initial condition '" << ic_type << "'.\n";
        return 1;
    }

    // Configurare strategie de calcul al fortelor / PDES
    const bool is_pdes = (backend == "cmb" || backend == "timewarp" || backend == "hybrid");
    std::unique_ptr<nbody::ForceStrategy> force_calc;
    int effective_threads = 1;
    nbody::pdes::PDESConfig pdes_cfg;

    if (backend == "seq") {
        force_calc = std::make_unique<nbody::BruteForceForce>();
    } else if (backend == "omp") {
        auto omp_force = std::make_unique<nbody::BruteForceOpenMP>(req_threads);
        effective_threads = omp_force->effective_threads();
        force_calc = std::move(omp_force);
    } else if (is_pdes) {
        force_calc = std::make_unique<nbody::BruteForceForce>();
        pdes_cfg.grid_x = std::max(1, lp_x);
        pdes_cfg.grid_y = std::max(1, lp_y);
        pdes_cfg.hybrid_window = std::max<std::size_t>(1, hybrid_window);
        if (backend == "cmb") pdes_cfg.mode = nbody::pdes::SyncMode::ConservativeCMB;
        else if (backend == "timewarp") pdes_cfg.mode = nbody::pdes::SyncMode::OptimisticTimeWarp;
        else pdes_cfg.mode = nbody::pdes::SyncMode::HybridBounded;
        effective_threads = pdes_cfg.grid_x * pdes_cfg.grid_y;
    } else {
        std::cerr << "Error: Unknown backend '" << backend
                  << "'. Supported: seq, omp, cmb, timewarp, hybrid.\n";
        return 1;
    }

    nbody::VelocityVerlet integrator(*force_calc, eps, G);

    // Calcul acceleratii initiale la t=0
    integrator.initialize(ps);

    // Diagnostice initiale
    const double e0 = nbody::VelocityVerlet::total_energy(ps, eps, G);
    const auto [px0, py0] = nbody::VelocityVerlet::total_momentum(ps);

    // Impulsul absolut total folosit la normalizarea driftului relativ de impuls
    double total_abs_momentum = 0.0;
    for (std::size_t i = 0; i < ps.size(); ++i) {
        total_abs_momentum += ps.mass[i] * std::sqrt(ps.vx[i] * ps.vx[i] + ps.vy[i] * ps.vy[i]);
    }
    if (total_abs_momentum == 0.0) {
        total_abs_momentum = 1.0;
    }

    // Deschidere fisier traiectorie (daca --log-every > 0)
    std::ofstream traj_file;
    if (log_every > 0) {
        if (traj_path.empty()) {
            std::filesystem::path p(out_path);
            traj_path = (p.parent_path() / (p.stem().string() + "_trajectory.csv")).string();
        }
        std::filesystem::create_directories(std::filesystem::path(traj_path).parent_path());
        traj_file.open(traj_path);
        if (traj_file.is_open()) {
            traj_file << std::setprecision(15);
            traj_file << "step,ke,pe,total_energy,px,py,hash\n";
        }
    }

    // Cronometrare stricta a buclei de simulare (fara setup si I/O)
    std::chrono::duration<double> sim_wall_time(0.0);
    nbody::pdes::PDESMetrics pdes_metrics{};

    if (is_pdes) {
        nbody::pdes::PDESEngine engine(pdes_cfg);
        pdes_metrics = engine.run_steps(ps, steps, dt, eps, G);
        sim_wall_time = std::chrono::duration<double>(pdes_metrics.wall_time_s);
    } else {
        for (std::size_t step = 0; step < steps; ++step) {
            if (stream_every > 0 && (step % stream_every == 0)) {
                emit_stream_frame(step, ps, eps, G);
            }
            if (log_every > 0 && (step % log_every == 0)) {
                const double ke = nbody::VelocityVerlet::kinetic_energy(ps);
                const double pe = nbody::VelocityVerlet::potential_energy(ps, eps, G);
                const auto [px, py] = nbody::VelocityVerlet::total_momentum(ps);
                const uint64_t h = nbody::fnv1a_hash(ps);
                if (traj_file.is_open()) {
                    traj_file << step << ',' << ke << ',' << pe << ',' << (ke + pe) << ','
                              << px << ',' << py << ',' << h << '\n';
                }
            }

            // Masoara exclusiv durata pasului de integrare
            const auto t_start = std::chrono::steady_clock::now();
            integrator.step(ps, dt);
            const auto t_end = std::chrono::steady_clock::now();
            sim_wall_time += (t_end - t_start);
        }
    }

    if (stream_every > 0) {
        emit_stream_frame(steps, ps, eps, G);
    }

    if (log_every > 0 && traj_file.is_open()) {
        const double ke = nbody::VelocityVerlet::kinetic_energy(ps);
        const double pe = nbody::VelocityVerlet::potential_energy(ps, eps, G);
        const auto [px, py] = nbody::VelocityVerlet::total_momentum(ps);
        const uint64_t h = nbody::fnv1a_hash(ps);
        traj_file << steps << ',' << ke << ',' << pe << ',' << (ke + pe) << ','
                  << px << ',' << py << ',' << h << '\n';
        traj_file.close();
    }

    // Diagnostice finale si hash FNV-1a
    const double e_final = nbody::VelocityVerlet::total_energy(ps, eps, G);
    const auto [px_f, py_f] = nbody::VelocityVerlet::total_momentum(ps);
    const uint64_t final_hash = nbody::fnv1a_hash(ps);

    const double rel_energy_drift = (std::abs(e0) > 0.0)
        ? std::abs(e_final - e0) / std::abs(e0)
        : std::abs(e_final - e0);

    const double dpx = px_f - px0;
    const double dpy = py_f - py0;
    const double momentum_drift = std::sqrt(dpx * dpx + dpy * dpy) / total_abs_momentum;

    const double wall_sec = sim_wall_time.count();
    const double steps_per_sec = (wall_sec > 0.0) ? static_cast<double>(steps) / wall_sec : 0.0;
    const double pair_interactions = static_cast<double>(n) * static_cast<double>(n - 1);
    const double interactions_per_sec = pair_interactions * steps_per_sec;

    // Afisare sumar in consola
    std::cout << "\n=== N-Body Simulation Summary ===\n";
    std::cout << "Backend:                " << backend << " (" << effective_threads << " thread"
              << (effective_threads == 1 ? "" : "s") << ")\n";
    std::cout << "Particles (N):          " << n << "\n";
    std::cout << "Steps:                  " << steps << "\n";
    std::cout << "Time step (dt):         " << dt << "\n";
    std::cout << "Softening (eps):        " << eps << "\n";
    std::cout << "Wall time:              " << std::fixed << std::setprecision(4) << wall_sec << " s\n";
    std::cout << "Steps/s:                " << std::fixed << std::setprecision(2) << steps_per_sec << "\n";
    std::cout << "Pair-interactions/s:    " << nbody::format_rate(interactions_per_sec) << "\n";
    std::cout << "Relative energy drift:  " << nbody::format_drift_percent(rel_energy_drift) << "\n";
    std::cout << "Relative momentum drift:" << nbody::format_drift_percent(momentum_drift) << "\n";
    std::cout << "Final state hash:       0x" << std::hex << std::setw(16) << std::setfill('0')
              << final_hash << std::dec << "\n";
    if (is_pdes) {
        std::cout << "--- PDES Synchronization Metrics ---\n";
        std::cout << "Logical Processes:      " << pdes_metrics.num_lps << " (" << pdes_cfg.grid_x << "x" << pdes_cfg.grid_y << ")\n";
        std::cout << "Final GVT:              " << pdes_metrics.gvt << "\n";
        std::cout << "Events processed:       " << pdes_metrics.events_processed
                  << " (speculative: " << pdes_metrics.speculative_events << ")\n";
        std::cout << "State messages:         " << pdes_metrics.state_messages_sent << "\n";
        std::cout << "Null messages (CMB):    " << pdes_metrics.null_messages_sent << "\n";
        std::cout << "Rollbacks (TW/Hybrid):  " << pdes_metrics.rollbacks
                  << " (steps rolled back: " << pdes_metrics.rollback_steps_total << ")\n";
        std::cout << "Anti-messages:          " << pdes_metrics.anti_messages_sent << "\n";
        std::cout << "Snapshots / Fossil:     " << pdes_metrics.state_snapshots_saved
                  << " / " << pdes_metrics.fossil_collected << "\n";
        if (pdes_cfg.mode == nbody::pdes::SyncMode::HybridBounded) {
            std::cout << "Window throttles / W:   " << pdes_metrics.window_throttles
                      << " (final W=" << pdes_metrics.final_window << ")\n";
        }
    }

    // Salvare sumar in fisierul CSV (daca este specificat; omis automat in modul --stream-every)
    if (!out_path.empty() && !(stream_every > 0 && result.count("out") == 0)) {
    try {
        std::filesystem::path out_file_path(out_path);
        if (out_file_path.has_parent_path()) {
            std::filesystem::create_directories(out_file_path.parent_path());
        }
        const bool file_exists = std::filesystem::exists(out_file_path);
        std::ofstream csv_out(out_path, std::ios::app);
        if (csv_out.is_open()) {
            if (!file_exists) {
                csv_out << "n,steps,dt,eps,seed,ic,wall_time_s,steps_per_s,interactions_per_s,rel_energy_drift,momentum_drift,final_hash\n";
            }
            csv_out << n << ','
                    << steps << ','
                    << dt << ','
                    << eps << ','
                    << seed << ','
                    << ic_type << ','
                    << std::fixed << std::setprecision(6) << wall_sec << ','
                    << std::scientific << std::setprecision(6) << steps_per_sec << ','
                    << interactions_per_sec << ','
                    << rel_energy_drift << ','
                    << momentum_drift << ','
                    << "0x" << std::hex << final_hash << std::dec << '\n';
        }
    } catch (const std::exception &e) {
        std::cerr << "Warning: Could not write output CSV: " << e.what() << "\n";
    }
    }

    // Salvare automata in baza de date SQLite (omis in modul --stream-every)
    if (!db_path.empty() && stream_every == 0) {
        nbody::storage::BenchmarkDB db(db_path);
        if (db.is_open()) {
            std::ostringstream hash_ss;
            hash_ss << "0x" << std::hex << std::setw(16) << std::setfill('0') << final_hash;
            nbody::storage::BenchmarkRecord rec;
            rec.backend = backend;
            rec.ic_type = ic_type;
            rec.n = n;
            rec.steps = steps;
            rec.threads = effective_threads;
            rec.dt = dt;
            rec.eps = eps;
            rec.seed = seed;
            rec.wall_time_s = wall_sec;
            rec.speedup = 1.0;
            rec.steps_per_s = steps_per_sec;
            rec.interactions_per_s = interactions_per_sec;
            rec.rel_energy_drift = rel_energy_drift;
            rec.momentum_drift = momentum_drift;
            rec.final_hash = hash_ss.str();
            if (is_pdes) {
                rec.null_messages = pdes_metrics.null_messages_sent;
                rec.rollbacks = pdes_metrics.rollbacks;
                rec.anti_messages = pdes_metrics.anti_messages_sent;
                rec.speculative_events = pdes_metrics.speculative_events;
                rec.snapshots_saved = pdes_metrics.state_snapshots_saved;
                rec.fossil_collected = pdes_metrics.fossil_collected;
            }
            db.insert_record(rec);
        }
    }

    return 0;
}
