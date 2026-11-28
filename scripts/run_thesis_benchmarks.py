#!/usr/bin/env python3
"""
scripts/run_thesis_benchmarks.py
Ruleaza suita completa de experimente pe nbody.exe, salveaza datele in docs/benchmark_data.json
si genereaza graficele HD (300 DPI) + diagramele de arhitectura pentru lucrarea de licenta.
"""

import json
import os
import re
import subprocess
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.patches as patches
import numpy as np

REPO_ROOT = Path(__file__).resolve().parent.parent
NBODY_EXE = REPO_ROOT / "build" / "app" / "nbody.exe"
DOCS_DIR = REPO_ROOT / "docs"
FIG_DIR = DOCS_DIR / "figures"
FIG_DIR.mkdir(parents=True, exist_ok=True)

plt.rcParams.update({
    "font.family": "DejaVu Serif",
    "font.size": 10,
    "axes.titlesize": 11,
    "axes.labelsize": 10,
    "legend.fontsize": 9,
    "axes.grid": True,
    "grid.alpha": 0.3,
    "figure.dpi": 300,
})


def run_nbody(args: list[str]) -> dict:
    cmd = [str(NBODY_EXE)] + args + ["--db", "results/benchmarks.db", "--out", "results/thesis_tmp.csv"]
    proc = subprocess.run(cmd, cwd=str(REPO_ROOT), capture_output=True, text=True, check=True)
    out = proc.stdout

    def grab(pattern: str, default: str = "0") -> str:
        m = re.search(pattern, out)
        return m.group(1).strip() if m else default

    return {
        "wall_time_s": float(grab(r"Wall time:\s+([0-9.eE+-]+)")),
        "steps_per_s": float(grab(r"Steps/s:\s+([0-9.eE+-]+)")),
        "final_hash": grab(r"Final state hash:\s+(0x[0-9a-fA-F]+)", "0x0"),
        "events": int(grab(r"Events processed:\s+(\d+)", "0")),
        "speculative": int(grab(r"speculative:\s+(\d+)", "0")),
        "state_msgs": int(grab(r"State messages:\s+(\d+)", "0")),
        "null_msgs": int(grab(r"Null messages \(CMB\):\s+(\d+)", "0")),
        "rollbacks": int(grab(r"Rollbacks \(TW/Hybrid\):\s+(\d+)", "0")),
        "rollback_steps": int(grab(r"steps rolled back:\s+(\d+)", "0")),
        "anti_msgs": int(grab(r"Anti-messages:\s+(\d+)", "0")),
        "snapshots": int(grab(r"Snapshots / Fossil:\s+(\d+)", "0")),
        "fossil": int(grab(r"Snapshots / Fossil:\s+\d+\s*/\s*(\d+)", "0")),
        "throttles": int(grab(r"Window throttles / W:\s+(\d+)", "0")),
    }


def draw_architecture_diagram() -> None:
    fig, ax = plt.subplots(figsize=(10, 6.2))
    ax.set_xlim(0, 10)
    ax.set_ylim(0, 6.8)
    ax.axis("off")
    ax.set_title("Arhitectura Modulara a Motorului de Simulare N-Body 2D", fontsize=13, fontweight="bold", pad=12)

    def box(x, y, w, h, title, body, fc, ec="#1f2937"):
        rect = patches.FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.08,rounding_size=0.12",
                                      facecolor=fc, edgecolor=ec, linewidth=1.4)
        ax.add_patch(rect)
        ax.text(x + w / 2, y + h - 0.28, title, ha="center", va="top", fontsize=9.5, fontweight="bold", color="#0f172a")
        ax.text(x + w / 2, y + h / 2 - 0.16, body, ha="center", va="center", fontsize=8.0, color="#1e293b")

    # Layer 1: Presentation
    box(0.4, 5.2, 4.3, 1.25, "Interfata Grafica GPU (nbody_gui.exe)",
        "OpenGL 3.3 Core + GLSL Shaders + GLFW\nDear ImGui + ImPlot (Telemetry & Benchmark Dashboard)\nOverlay live LP / LVT / Rollback", "#dbeafe", "#2563eb")
    box(5.3, 5.2, 4.3, 1.25, "Interfata CLI & Validare (nbody.exe)",
        "cxxopts CLI (--backend, --threads, --lp-x/y, --window)\nSuita GoogleTest (24 teste unitare automate)\nScripturi Python (baseline & grafice)", "#e0e7ff", "#4f46e5")

    # Layer 2: Execution / Parallelism
    box(0.4, 3.3, 2.8, 1.4, "Motor Secvential & OpenMP",
        "ForceStrategy (Polimorfic)\nBruteForceForce (Baseline)\nBruteForceOpenMP (Shared-Mem)\nVelocityVerlet Integrator", "#dcfce7", "#16a34a")
    box(3.6, 3.3, 3.1, 1.4, "Motor PDES (Multi-Threaded)",
        "Partitionare Spatiala 2D (Px x Py LPs)\nConservativ (Chandy-Misra + Null Msgs)\nOptimist (Time Warp + Lazy Cancel + GVT)\nHibrid (Fereastra Adaptiva W)", "#fef3c7", "#d97706")
    box(7.1, 3.3, 2.5, 1.4, "Persistenta & Config",
        "SQLite3 (benchmarks.db)\nJSON (nlohmann/json)\nPreset-uri Scenarii\nExport Rapoarte JSON", "#fce7f3", "#db2777")

    # Layer 3: Core Data & Utilities
    box(0.4, 1.5, 4.4, 1.3, "Structura de Date SoA & Conditii Initiale",
        "ParticleSystem (vectori contigui x, y, vx, vy, ax, ay, mass, id)\nGeneratoare: Plummer, Two Clusters, Uniform Disk + CSV Loader\nEchilibru virial & impuls total zero", "#f1f5f9", "#475569")
    box(5.2, 1.5, 4.4, 1.3, "Determinism Numeric & Utilitare",
        "IEEE-754 Strict (/fp:precise, -fno-fast-math)\nPRNG Determinist (mt19937_64 + Box-Muller manual)\nHash FNV-1a 64-bit pentru verificare bit-exacta", "#f1f5f9", "#475569")

    # Layer 4: Foundation
    box(0.4, 0.25, 9.2, 0.85, "Infrastructura Build & Platforma",
        "C++20 / C  |  CMake (>= 3.20) + FetchContent  |  MSVC / GCC / Clang  |  OpenMP  |  Git & GitHub", "#e2e8f0", "#334155")

    # Arrows
    arrow_kw = dict(arrowstyle="->", color="#475569", lw=1.3, mutation_scale=12)
    ax.annotate("", xy=(1.8, 4.72), xytext=(2.2, 5.18), arrowprops=arrow_kw)
    ax.annotate("", xy=(5.1, 4.72), xytext=(3.3, 5.18), arrowprops=arrow_kw)
    ax.annotate("", xy=(8.2, 4.72), xytext=(4.2, 5.18), arrowprops=arrow_kw)
    ax.annotate("", xy=(5.2, 4.72), xytext=(6.8, 5.18), arrowprops=arrow_kw)
    ax.annotate("", xy=(8.3, 4.72), xytext=(8.0, 5.18), arrowprops=arrow_kw)
    ax.annotate("", xy=(2.4, 2.82), xytext=(1.8, 3.28), arrowprops=arrow_kw)
    ax.annotate("", xy=(3.4, 2.82), xytext=(4.8, 3.28), arrowprops=arrow_kw)
    ax.annotate("", xy=(6.8, 2.82), xytext=(5.5, 3.28), arrowprops=arrow_kw)

    fig.tight_layout()
    fig.savefig(FIG_DIR / "fig0_architecture.png", dpi=300)
    plt.close(fig)


def draw_pdes_protocols_diagram() -> None:
    fig, axes = plt.subplots(1, 3, figsize=(11, 3.8))
    titles = [
        "1. Conservativ (Chandy-Misra)",
        "2. Optimist (Time Warp)",
        "3. Hibrid (Bounded Window W)"
    ]
    for ax, title in zip(axes, titles):
        ax.set_xlim(0, 10)
        ax.set_ylim(0, 5)
        ax.set_yticks([1.5, 3.5])
        ax.set_yticklabels(["LP 1", "LP 0"], fontweight="bold")
        ax.set_xlabel("Timp Virtual (LVT)")
        ax.set_title(title, fontsize=10, fontweight="bold")
        ax.grid(False)
        ax.axhline(3.5, color="#94a3b8", lw=1.2)
        ax.axhline(1.5, color="#94a3b8", lw=1.2)

    # 1. CMB
    ax = axes[0]
    for t in [2, 5, 8]:
        ax.plot([t, t], [1.5, 3.5], ls="--", color="#f59e0b", lw=1.2)
        ax.scatter([t, t], [3.5, 1.5], color="#2563eb", s=45, zorder=4)
    ax.text(5.0, 4.2, "Asteptare + Null Messages\n(Lookahead L=1, 0 Rollbacks)", ha="center", fontsize=8, color="#b45309")

    # 2. Time Warp
    ax = axes[1]
    ax.scatter([2, 4.5, 7, 9], [3.5, 3.5, 3.5, 3.5], color="#2563eb", s=45, zorder=4)
    ax.scatter([2, 4], [1.5, 1.5], color="#16a34a", s=45, zorder=4)
    # Straggler arrow from LP1 (t=4) to LP0 (at t=7)
    ax.annotate("", xy=(7.0, 3.4), xytext=(4.0, 1.6),
                arrowprops=dict(arrowstyle="->", color="#dc2626", lw=1.6))
    ax.annotate("", xy=(4.5, 3.75), xytext=(7.0, 3.75),
                arrowprops=dict(arrowstyle="->", color="#dc2626", lw=1.6, ls="--"))
    ax.text(5.7, 4.15, "Rollback + Anti-Msg", ha="center", fontsize=8, color="#dc2626", fontweight="bold")
    ax.text(5.5, 0.55, "Straggler (t_msg < LVT)", ha="center", fontsize=8, color="#dc2626")

    # 3. Hybrid
    ax = axes[2]
    ax.axvspan(3.0, 6.5, color="#dbeafe", alpha=0.6)
    ax.axvline(3.0, color="#0f766e", lw=1.6, ls="-")
    ax.axvline(6.5, color="#0284c7", lw=1.6, ls="--")
    ax.text(3.0, 4.45, "GVT", ha="center", fontsize=8, color="#0f766e", fontweight="bold")
    ax.text(6.5, 4.45, "GVT + W", ha="center", fontsize=8, color="#0284c7", fontweight="bold")
    ax.scatter([3.0, 4.8, 6.3], [3.5, 3.5, 3.5], color="#2563eb", s=45, zorder=4)
    ax.scatter([3.0, 4.2], [1.5, 1.5], color="#16a34a", s=45, zorder=4)
    ax.text(4.75, 0.55, "Fereastra adaptiva W\n(limiteaza speculatia)", ha="center", fontsize=8, color="#0369a1")

    fig.tight_layout()
    fig.savefig(FIG_DIR / "fig0_pdes_sync.png", dpi=300)
    plt.close(fig)


def main() -> None:
    print("[1/5] Generating architecture & PDES conceptual diagrams...")
    draw_architecture_diagram()
    draw_pdes_protocols_diagram()

    data = {"omp_scaling": [], "five_strategies": {}, "energy_summary": {}}

    # Experiment 1: OpenMP Strong Scaling (N=2000, steps=80)
    print("[2/5] Running Experiment 1: OpenMP Strong Scaling (N=2000, steps=80)...")
    omp_threads = [1, 2, 4, 8, 16]
    seq_base = run_nbody(["--n", "2000", "--steps", "80", "--dt", "0.001", "--seed", "42", "--ic", "plummer", "--backend", "seq"])
    t1 = seq_base["wall_time_s"]
    for th in omp_threads:
        if th == 1:
            res = dict(seq_base)
        else:
            res = run_nbody(["--n", "2000", "--steps", "80", "--dt", "0.001", "--seed", "42", "--ic", "plummer",
                             "--backend", "omp", "--threads", str(th)])
        res["threads"] = th
        res["speedup"] = t1 / res["wall_time_s"]
        res["efficiency_pct"] = (res["speedup"] / th) * 100.0
        data["omp_scaling"].append(res)
        print(f"    threads={th:2d}: {res['wall_time_s']:.4f}s | speedup={res['speedup']:.2f}x | hash={res['final_hash']}")

    # Plot Fig 1: OpenMP Scaling
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(9.5, 4.0))
    ths = [r["threads"] for r in data["omp_scaling"]]
    spds = [r["speedup"] for r in data["omp_scaling"]]
    effs = [r["efficiency_pct"] for r in data["omp_scaling"]]

    ax1.plot(ths, spds, "o-", color="#2563eb", lw=2, markersize=6, label="Speedup masurat (OpenMP)")
    ax1.plot(ths, ths, "--", color="#94a3b8", lw=1.2, label="Speedup ideal (liniar)")
    ax1.set_title("Scalabilitate Puternica OpenMP (N=2000, 80 pasi)")
    ax1.set_xlabel("Numar de thread-uri")
    ax1.set_ylabel("Speedup (x)")
    ax1.set_xticks(ths)
    ax1.legend()

    ax2.bar([str(t) for t in ths], effs, color="#0ea5e9", edgecolor="#0369a1", width=0.55)
    ax2.set_title("Eficienta Paralela OpenMP (%)")
    ax2.set_xlabel("Numar de thread-uri")
    ax2.set_ylabel("Eficienta (%)")
    ax2.set_ylim(0, 115)
    for i, v in enumerate(effs):
        ax2.text(i, v + 2.5, f"{v:.1f}%", ha="center", fontsize=8.5)

    fig.tight_layout()
    fig.savefig(FIG_DIR / "fig1_omp_scaling.png", dpi=300)
    plt.close(fig)

    # Experiment 2 & 3: All 5 strategies across N = [500, 1000, 1500, 2000] (steps=50, 4 threads / 2x2 LPs)
    print("[3/5] Running Experiment 2 & 3: 5-Strategy Comparison across N=[500, 1000, 1500, 2000]...")
    n_values = [500, 1000, 1500, 2000]
    strategies = [
        ("seq", ["--backend", "seq"]),
        ("omp", ["--backend", "omp", "--threads", "4"]),
        ("cmb", ["--backend", "cmb", "--lp-x", "2", "--lp-y", "2"]),
        ("timewarp", ["--backend", "timewarp", "--lp-x", "2", "--lp-y", "2"]),
        ("hybrid", ["--backend", "hybrid", "--lp-x", "2", "--lp-y", "2", "--window", "3"]),
    ]

    for n_val in n_values:
        entry = {}
        seq_t = 1.0
        for name, extra_args in strategies:
            res = run_nbody(["--n", str(n_val), "--steps", "50", "--dt", "0.001", "--seed", "42", "--ic", "plummer"] + extra_args)
            if name == "seq":
                seq_t = res["wall_time_s"]
            res["speedup"] = seq_t / res["wall_time_s"]
            entry[name] = res
            print(f"    N={n_val:4d} | {name:8s}: {res['wall_time_s']:.4f}s | speedup={res['speedup']:.2f}x | null={res['null_msgs']} | rb={res['rollbacks']} | hash={res['final_hash']}")
        data["five_strategies"][str(n_val)] = entry

    # Plot Fig 2: Wall time vs N for all 5 strategies
    fig, ax = plt.subplots(figsize=(8.2, 4.3))
    colors = {"seq": "#64748b", "omp": "#2563eb", "cmb": "#16a34a", "timewarp": "#dc2626", "hybrid": "#d97706"}
    labels = {"seq": "Secvential (1 thr)", "omp": "OpenMP (4 thr)", "cmb": "PDES Chandy-Misra (2x2)",
              "timewarp": "PDES Time Warp (2x2)", "hybrid": "PDES Hibrid (2x2)"}
    markers = {"seq": "s", "omp": "o", "cmb": "^", "timewarp": "D", "hybrid": "v"}

    for name, _ in strategies:
        ys = [data["five_strategies"][str(nv)][name]["wall_time_s"] * 1000.0 for nv in n_values]
        ax.plot(n_values, ys, marker=markers[name], lw=2, color=colors[name], label=labels[name])

    ax.set_title("Timpul de Executie in Functie de Numarul de Particule N (50 pasi, 4 thread-uri / LPs)")
    ax.set_xlabel("Numar de particule (N)")
    ax.set_ylabel("Timp de executie (ms)")
    ax.set_xticks(n_values)
    ax.legend()
    fig.tight_layout()
    fig.savefig(FIG_DIR / "fig2_five_strategies_walltime.png", dpi=300)
    plt.close(fig)

    # Plot Fig 3: Speedup bar chart across N
    fig, ax = plt.subplots(figsize=(8.6, 4.3))
    x = np.arange(len(n_values))
    width = 0.19
    par_names = ["omp", "cmb", "timewarp", "hybrid"]
    for idx, name in enumerate(par_names):
        sp = [data["five_strategies"][str(nv)][name]["speedup"] for nv in n_values]
        bars = ax.bar(x + (idx - 1.5) * width, sp, width, label=labels[name], color=colors[name], alpha=0.9)
        for b, val in zip(bars, sp):
            ax.text(b.get_x() + b.get_width() / 2, val + 0.04, f"{val:.2f}x", ha="center", va="bottom", fontsize=7.5)

    ax.axhline(1.0, color="#64748b", ls="--", lw=1.1, label="Baseline Secvential (1.0x)")
    ax.set_title("Comparatie Speedup fata de Varianta Secventiala (4 thread-uri / 2x2 LPs)")
    ax.set_xlabel("Numar de particule (N)")
    ax.set_ylabel("Speedup (x)")
    ax.set_xticks(x)
    ax.set_xticklabels([f"N = {nv}" for nv in n_values])
    ax.set_ylim(0, max(3.2, max(data["five_strategies"][str(nv)]["omp"]["speedup"] for nv in n_values) + 0.5))
    ax.legend(ncol=2)
    fig.tight_layout()
    fig.savefig(FIG_DIR / "fig3_five_strategies_speedup.png", dpi=300)
    plt.close(fig)

    # Plot Fig 4: PDES Overhead (Rollbacks & Anti-Messages vs Null Messages)
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(9.5, 4.0))
    tw_rb = [data["five_strategies"][str(nv)]["timewarp"]["rollbacks"] for nv in n_values]
    hy_rb = [data["five_strategies"][str(nv)]["hybrid"]["rollbacks"] for nv in n_values]
    tw_am = [data["five_strategies"][str(nv)]["timewarp"]["anti_msgs"] for nv in n_values]
    hy_am = [data["five_strategies"][str(nv)]["hybrid"]["anti_msgs"] for nv in n_values]

    w2 = 0.32
    ax1.bar(x - w2 / 2, tw_rb, w2, label="Time Warp Rollbacks", color="#dc2626")
    ax1.bar(x + w2 / 2, hy_rb, w2, label="Hybrid Rollbacks", color="#d97706")
    ax1.set_title("Numar de Rollback-uri (Time Warp vs Hibrid)")
    ax1.set_xticks(x)
    ax1.set_xticklabels([str(nv) for nv in n_values])
    ax1.set_xlabel("N particule")
    ax1.set_ylabel("Rollback-uri")
    ax1.legend()

    ax2.bar(x - w2 / 2, tw_am, w2, label="Time Warp Anti-Msge", color="#991b1b")
    ax2.bar(x + w2 / 2, hy_am, w2, label="Hybrid Anti-Msge", color="#b45309")
    ax2.set_title("Anti-Mesaje Emise (cu Lazy Cancellation)")
    ax2.set_xticks(x)
    ax2.set_xticklabels([str(nv) for nv in n_values])
    ax2.set_xlabel("N particule")
    ax2.set_ylabel("Anti-mesaje")
    ax2.legend()

    fig.tight_layout()
    fig.savefig(FIG_DIR / "fig4_pdes_overhead.png", dpi=300)
    plt.close(fig)

    # Experiment 4: Energy Conservation Trajectory (N=400, steps=400, log-every=5)
    print("[4/5] Running Experiment 4: Energy Conservation Trajectory (N=400, steps=400)...")
    traj_csv = REPO_ROOT / "results" / "thesis_energy_traj.csv"
    run_nbody(["--n", "400", "--steps", "400", "--dt", "0.001", "--eps", "0.05", "--seed", "42",
               "--ic", "plummer", "--backend", "omp", "--threads", "4",
               "--log-every", "5", "--traj-out", str(traj_csv)])

    steps_t, ke_t, pe_t, et_t = [], [], [], []
    with open(traj_csv, "r", encoding="utf-8") as f:
        next(f)
        for line in f:
            parts = line.strip().split(",")
            if len(parts) >= 4:
                steps_t.append(int(parts[0]))
                ke_t.append(float(parts[1]))
                pe_t.append(float(parts[2]))
                et_t.append(float(parts[3]))

    e0 = et_t[0]
    drift_pct = [abs(e - e0) / abs(e0) * 100.0 for e in et_t]
    data["energy_summary"] = {
        "n": 400, "steps": 400, "e0": e0,
        "max_rel_drift_pct": max(drift_pct),
        "final_rel_drift_pct": drift_pct[-1]
    }

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(8.2, 5.2), sharex=True)
    ax1.plot(steps_t, ke_t, label="Energie Cinetica (K)", color="#2563eb", lw=1.6)
    ax1.plot(steps_t, pe_t, label="Energie Potentiala (U)", color="#dc2626", lw=1.6)
    ax1.plot(steps_t, et_t, label="Energie Totala (E = K + U)", color="#16a34a", lw=2.0)
    ax1.set_title("Conservarea Energiei cu Integratorul Simplectic Velocity Verlet (N=400, Plummer)")
    ax1.set_ylabel("Energie")
    ax1.legend()

    ax2.plot(steps_t, drift_pct, color="#7c3aed", lw=1.6)
    ax2.set_title("Drift Relativ al Energiei Totale (%)")
    ax2.set_xlabel("Pas de integrare")
    ax2.set_ylabel("Drift relativ (%)")

    fig.tight_layout()
    fig.savefig(FIG_DIR / "fig5_energy_conservation.png", dpi=300)
    plt.close(fig)

    # Cleanup temporary files
    for tmp in [REPO_ROOT / "results" / "thesis_tmp.csv", traj_csv]:
        if tmp.exists():
            tmp.unlink()

    print("[5/5] Saving docs/benchmark_data.json...")
    with open(DOCS_DIR / "benchmark_data.json", "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
    print("DONE! All 7 high-res figures and benchmark data generated in docs/figures/.")


if __name__ == "__main__":
    main()
