# 2D N-Body Gravitational Simulation Engine — Parallel & PDES Edition

A high-performance 2D N-body gravitational simulation engine built in **C++20**, designed with **strict bit-level deterministic reproducibility** across sequential, shared-memory parallel (**OpenMP**), and **Parallel Discrete Event Simulation (PDES)** execution strategies (**Conservative / Chandy–Misra–Bryant**, **Optimistic / Time Warp**, and **Hybrid Bounded/Adaptive**).

Includes a native GPU-accelerated interactive visualization and benchmark suite built with **OpenGL 3.3 Core (GLSL Shaders)**, **GLFW**, **Dear ImGui**, **ImPlot**, **SQLite3**, and **JSON (`nlohmann/json`)**.

---

## Key Features & Technologies

### Core Physics & Determinism (Baseline)
- **Structure of Arrays (SoA)** memory layout (`ParticleSystem`) for cache efficiency
- **Velocity Verlet** 2nd-order symplectic integrator with Plummer gravitational softening
- **Bit-exact reproducibility** enforced via strict IEEE-754 (`/fp:precise` / `-fno-fast-math`), deterministic `std::mt19937_64` with custom real transforms, and **64-bit FNV-1a** state hashing
- **Initial condition generators**: `plummer`, `two_clusters`, `uniform` (disk/square), plus custom **CSV loader**

### Parallelism & PDES Synchronization Strategies
All 5 execution backends produce **bit-exact identical 64-bit FNV-1a final state hashes** on identical seeds:
1. **`seq`** — Sequential $O(N^2)$ reference baseline (`BruteForceForce`)
2. **`omp`** — **OpenMP** shared-memory parallel force kernel (`BruteForceOpenMP`)
3. **`cmb`** — **PDES Conservative (Chandy–Misra–Bryant)**: 2D spatial partitioning into $P_x \times P_y$ Logical Processes (LPs), channel clocks, lookahead, and **Null Messages**
4. **`timewarp`** — **PDES Optimistic (Jefferson Time Warp)**: speculative execution via trajectory extrapolation, **State Saving**, straggler detection, **Rollback**, **Lazy Cancellation**, **Anti-messages**, **GVT**, and **Fossil Collection**
5. **`hybrid`** — **PDES Hybrid (Bounded / Adaptive Time Warp)**: optimistic execution bounded by an adaptive window ($\text{LVT} \le \text{GVT} + W$)

### Modern GPU GUI, Persistence & Telemetry
- **OpenGL 3.3 Core + GLSL Shaders** (`nbody_gui.exe`): hardware-accelerated particle rendering with additive glow, velocity color palette, interactive pan/zoom, and live **PDES LP Spatial Partition Overlay** (highlighting Rollbacks and throttled/waiting LPs)
- **Dear ImGui + ImPlot**: live strategy switching, real-time energy conservation & step-time plots, and an integrated **5-Strategy Benchmark Comparison Dashboard**
- **SQLite3 (`results/benchmarks.db`)**: embedded relational database persisting all CLI & GUI benchmark runs and PDES synchronization metrics
- **JSON (`nlohmann/json`)**: simulation scenario presets (`presets/*.json`) and structured benchmark report export (`results/benchmark_report.json`)
- **24 GoogleTest unit tests** covering physics invariants, bit-exact determinism, OpenMP, all 3 PDES modes, SQLite, and JSON I/O

---

## Directory Layout

```text
.
├── CMakeLists.txt                Root CMake build (C++20, OpenMP, FetchContent)
├── Start_New_GUI.bat             One-click launcher for OpenGL + ImGui GUI
├── Start_Simulator_UI.bat        Legacy Stage 1 Tkinter launcher
├── presets/
│   ├── plummer_benchmark.json    Ready-to-load Plummer PDES preset
│   └── two_clusters_collision.json
├── src/
│   ├── data/                     ParticleSystem (SoA)
│   ├── ic/                       plummer, two_clusters, uniform, csv_loader
│   ├── physics/                  ForceStrategy, BruteForce, BruteForceOpenMP, VelocityVerlet
│   ├── pdes/                     PDESEngine (CMB, Time Warp, Hybrid), LP partitioning
│   ├── storage/                  SQLite3 BenchmarkDB, JSON PresetIO
│   └── utils/                    Deterministic RNG, FNV-1a hash, human-friendly formatting
├── app/
│   └── nbody_main.cpp            CLI runner & benchmark tool (nbody.exe)
├── gui/
│   ├── CMakeLists.txt            GLFW 3.4, Dear ImGui v1.91.5, ImPlot v0.16
│   ├── gl_loader.hpp             OpenGL 3.3 Core loader
│   ├── particle_renderer.{hpp,cpp} GLSL particle + grid + PDES LP overlay renderer
│   └── main_gui.cpp              Interactive GUI & 5-Strategy Benchmark Dashboard
├── tests/                        24 GoogleTest unit tests (Physics, OpenMP, PDES, Storage)
├── scripts/                      Stage 1 Python plotting & Tkinter viewer
└── results/                      (gitignored) SQLite DB, CSV, JSON reports
```

---

## Build Instructions

### Prerequisites
- **CMake** ≥ 3.20
- **C/C++20 compiler** with OpenMP support (MSVC 19+ / Visual Studio, GCC 11+, or Clang 13+)
- All third-party libraries (`cxxopts`, `googletest`, `glfw`, `imgui`, `implot`, `sqlite3`, `nlohmann_json`) are fetched automatically via CMake `FetchContent`.

### Configure, Build & Test
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
ctest --test-dir build -C Release --output-on-failure
```

To build headless (without GUI): pass `-DNBODY_BUILD_GUI=OFF`.

---

## Running the Applications

### 1. Native OpenGL + Dear ImGui + ImPlot GUI
Launch via `Start_New_GUI.bat` or directly:
```bash
./build/gui/nbody_gui.exe
```
- **Scroll** to zoom, **Left-Drag** to pan.
- Switch live between `Sequential`, `OpenMP`, `Chandy-Misra`, `Time Warp`, and `Hybrid`.
- Open **„Open 5-Strategy Benchmark Dashboard”** to run all 5 strategies side-by-side, verify bit-exact hash equivalence, view **ImPlot** speedup bar charts, and export JSON reports from SQLite.

### 2. CLI Runner (`nbody.exe`)
```bash
# Sequential baseline
./build/app/nbody --n 1500 --steps 60 --dt 0.001 --seed 42 --ic plummer --backend seq

# OpenMP parallel (4 threads)
./build/app/nbody --n 1500 --steps 60 --dt 0.001 --seed 42 --ic plummer --backend omp --threads 4

# PDES Conservative (Chandy-Misra-Bryant, 2x2 LP grid)
./build/app/nbody --n 1500 --steps 60 --dt 0.001 --seed 42 --ic plummer --backend cmb --lp-x 2 --lp-y 2

# PDES Optimistic (Time Warp, 2x2 LP grid)
./build/app/nbody --n 1500 --steps 60 --dt 0.001 --seed 42 --ic plummer --backend timewarp --lp-x 2 --lp-y 2

# PDES Hybrid (Bounded/Adaptive Window W=3, 2x2 LP grid)
./build/app/nbody --n 1500 --steps 60 --dt 0.001 --seed 42 --ic plummer --backend hybrid --lp-x 2 --lp-y 2 --window 3
```

### CLI Options
| Flag | Default | Description |
|---|---|---|
| `--backend` | `seq` | Execution strategy: `seq`, `omp`, `cmb`, `timewarp`, `hybrid` |
| `--threads` | `0` | Thread count for `omp` (`0` = auto/max) |
| `--lp-x`, `--lp-y` | `2`, `2` | PDES 2D spatial partition grid ($P_x \times P_y$ Logical Processes) |
| `--window` | `3` | Initial optimism window $W$ for `hybrid` PDES mode |
| `--n` | `1000` | Number of particles |
| `--steps` | `1000` | Number of integration steps |
| `--dt` | `0.001` | Time step |
| `--eps` | `0.025` | Plummer gravitational softening length |
| `--seed` | `42` | Deterministic RNG seed |
| `--ic` | `plummer` | Initial condition: `plummer`, `two_clusters`, `uniform`, `file` |
| `--file` | — | Input CSV path (when `--ic file`) |
| `--db` | `results/benchmarks.db` | SQLite database path for automatic benchmark persistence |
| `--out` | `results/run.csv` | Output summary CSV |

---

## Sample Comparative Results (`N=1500`, `60` steps, `plummer`, `seed=42`, 4 threads / 2×2 LPs)

| Strategy | Wall Time | Speedup | Null Msgs | Rollbacks | Anti-Msgs | Final FNV-1a Hash |
|---|---:|---:|---:|---:|---:|---|
| `seq` (1 thread) | `0.657 s` | `1.00×` | — | — | — | `0xdd5c6bffa4ed404e` |
| `omp` (4 threads) | `0.270 s` | `2.43×` | — | — | — | `0xdd5c6bffa4ed404e` |
| `cmb` (4 LPs) | `0.270 s` | `2.43×` | `720` | `0` | `0` | `0xdd5c6bffa4ed404e` |
| `timewarp` (4 LPs) | `0.413 s` | `1.59×` | `0` | `220` | `30` | `0xdd5c6bffa4ed404e` |
| `hybrid` (4 LPs, adaptive) | `0.461 s` | `1.43×` | `0` | `232` | `33` | `0xdd5c6bffa4ed404e` |

All 5 strategies converge to the **exact same 64-bit state hash** (`0xdd5c6bffa4ed404e`) with identical relative energy drift (`0.0000135 %`).

---

## Validation Test Suite (24 GoogleTest Unit Tests)
- **Two-body circular orbit** energy conservation (`< 1e-4` over 10 orbits)
- **Total linear momentum** conservation (`< 1e-12`)
- **Bit-exact determinism** across repeated runs (`plummer`, `uniform`, `two_clusters`)
- **Initial condition generators** particle count and zero-momentum invariants
- **Multi-body energy drift** bounds ($N=100$, $N=1000$)
- **OpenMP validation**: bit-exact hash equivalence with sequential across 1, 2, 4, 8 threads + energy/momentum conservation
- **PDES validation**: bit-exact hash equivalence with sequential for **Chandy–Misra**, **Time Warp**, and **Hybrid** + GVT convergence & protocol invariants
- **Storage validation**: SQLite3 insert/query/JSON export + JSON preset save/load round-trip
