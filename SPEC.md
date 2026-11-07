# 2D N-Body Simulation Engine — Full Specification

## Overview
High-performance 2D N-body gravitational simulation engine in C++20, designed with strict bit-level determinism and modular extensibility for future parallel time-stepped, Barnes-Hut, and PDES variants.

## Stage 1 Scope: Sequential Baseline + Validation
- **Included**: Structure of Arrays (SoA) data layout, reproducible IC generators, softened O(N²) brute-force gravity behind a strategy interface, Velocity Verlet symplectic integrator, CLI benchmark runner, FNV-1a 64-bit state hashing, unit test suite, and Python plotting scripts.
- **Deferred to later stages**: Barnes-Hut quadtree, shared-memory multithreading, PDES, dynamic load balancing, real-time rendering.

## Requirements

### 1. Project Setup
- C++20, CMake (>= 3.20), warnings enabled (`-Wall -Wextra -Wpedantic` on GCC/Clang, `/W4 /permissive-` on MSVC).
- Release flags: `-O3 -march=native` (or `/O2`), **never** `-ffast-math` or `-funsafe-math-optimizations` (`/fp:precise` enforced).
- Directory layout: `src/`, `app/`, `tests/`, `scripts/`, `results/` (gitignored).

### 2. Data Layout
- Structure of Arrays (`ParticleSystem`): contiguous `std::vector<double>` for `x, y, vx, vy, ax, ay, mass`, and `std::vector<uint32_t>` for `id`.
- Stable particle IDs; all floating-point reductions iterate in ascending ID order.

### 3. Initial Conditions (`src/ic`)
- Generators: `uniform` (disk/square), `plummer` (2D Plummer profile), `two_clusters`.
- Reproducible from seed via `std::mt19937_64` raw bits and custom real-number transforms (no `std::uniform_real_distribution` or `std::normal_distribution`).
- CSV loader (`id,mass,x,y,vx,vy`).
- Velocities scaled to approximate virial equilibrium ($2K \approx |U|$) with zero total momentum.

### 4. Physics (`src/physics`)
- Softened gravity:
  $$\mathbf{a}_i = G \sum_{j \neq i} m_j \frac{\mathbf{r}_j - \mathbf{r}_i}{(|\mathbf{r}_{ij}|^2 + \epsilon^2)^{3/2}}, \quad U = -G \sum_{i < j} \frac{m_i m_j}{\sqrt{|\mathbf{r}_{ij}|^2 + \epsilon^2}}$$
- Brute-force $O(N^2)$ force calculation in fixed ID order behind `ForceStrategy`.
- Velocity Verlet integrator with fixed timestep `dt`.
- Deterministic total kinetic energy, potential energy, total energy, and total momentum functions.

### 5. CLI Application (`app/`)
- Flags: `--n`, `--steps`, `--dt`, `--eps`, `--seed`, `--ic {uniform,plummer,two_clusters,file}`, `--out results/run.csv`, `--log-every K`.
- Outputs summary metrics and 64-bit FNV-1a state hash; times only the simulation loop (excluding setup and I/O).

### 6. Validation Tests (`tests/`)
- Two-body circular orbit energy conservation over 10 orbits.
- Total linear momentum conservation to $< 10^{-12}$ relative drift.
- Bit-level determinism across runs with identical seed and parameters.
- Initial condition generator invariants ($N$, zero momentum, virial ratio).
- Multi-body energy drift bound for $N=1000$, $1000$ steps.

