# 2D N-Body Simulation Engine — Stage 1: Sequential Baseline

A high-performance 2D N-body gravitational simulation engine built in C++20 with
deterministic reproducibility as a first-class design constraint.

---

## Features (Stage 1)

- **Structure of Arrays (SoA)** data layout for cache efficiency
- **Brute-force O(N²)** force computation with softened gravity
- **Velocity Verlet** symplectic integrator (no secular energy drift)
- **Deterministic reproducibility**: identical seed → identical hash every run
- **Three initial condition generators**: uniform disk/square, Plummer cluster, two clusters
- **CSV loader** for custom initial states
- **FNV-1a 64-bit hash** of final state for quick determinism checks
- **Pluggable force strategy interface** ready for future Barnes-Hut / parallel backends
- **GoogleTest** unit tests for all physics invariants

---

## Directory Layout

```
.
├── CMakeLists.txt              Root build script
├── README.md
├── app/
│   ├── CMakeLists.txt
│   └── nbody_main.cpp          CLI executable
├── src/
│   ├── CMakeLists.txt
│   ├── data/
│   │   ├── particle_system.hpp SoA container + helpers
│   │   └── particle_system.cpp
│   ├── ic/
│   │   ├── uniform.{hpp,cpp}   Uniform disk / square IC generator
│   │   ├── plummer.{hpp,cpp}   Plummer-like cluster generator
│   │   ├── two_clusters.{hpp,cpp}
│   │   └── csv_loader.{hpp,cpp}
│   ├── physics/
│   │   ├── force_strategy.hpp  Abstract strategy interface
│   │   ├── brute_force.{hpp,cpp}
│   │   └── integrator.{hpp,cpp}
│   └── utils/
│       ├── rng.{hpp,cpp}       Deterministic PRNG (mt19937_64 + manual transforms)
│       └── fnv_hash.{hpp,cpp}  FNV-1a 64-bit state hash
├── tests/
│   ├── CMakeLists.txt
│   ├── test_two_body.cpp       Two-body circular orbit energy conservation
│   ├── test_momentum.cpp       Linear momentum conservation
│   ├── test_determinism.cpp    Bit-exact reproducibility checks
│   ├── test_ic_generators.cpp  Generator particle count + zero-momentum checks
│   └── test_energy_drift.cpp   N=1000, 1000-step energy drift bound
├── scripts/
│   ├── plot_energy.py          Plot trajectory energy over time
│   └── plot_positions.py       Scatter-plot particle positions
└── results/                    (gitignored) run CSV outputs
```

---

## Build Instructions

### Prerequisites

| Tool | Minimum version |
|------|----------------|
| CMake | 3.20 |
| C++ compiler | MSVC 19+ / GCC 11+ / Clang 13+ |
| Python 3 (optional) | 3.8+ for plotting scripts |

### Quick build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

> On Windows with Visual Studio, use the VS Developer Command Prompt or the
> bundled CMake from the VS installation.

---

## Running the Simulation

```bash
# Basic Plummer cluster (N=2000, 1000 steps)
./build/app/Release/nbody --n 2000 --steps 1000 --dt 0.001 --seed 42 --ic plummer

# Uniform disk with log every 10 steps
./build/app/Release/nbody --n 500 --steps 500 --dt 0.001 --seed 7 --ic uniform --log-every 10

# Two-cluster scenario
./build/app/Release/nbody --n 1000 --steps 2000 --dt 0.001 --seed 42 --ic two_clusters

# Load from CSV
./build/app/Release/nbody --steps 500 --dt 0.001 --ic file --file my_particles.csv
```

### CLI options

| Flag | Default | Description |
|------|---------|-------------|
| `--n` | 1000 | Number of particles |
| `--steps` | 1000 | Number of integration steps |
| `--dt` | 0.001 | Time step |
| `--eps` | 0.025 | Gravitational softening length |
| `--seed` | 42 | Random seed |
| `--ic` | plummer | IC type: `uniform`, `plummer`, `two_clusters`, `file` |
| `--file` | — | CSV path (required when `--ic file`) |
| `--out` | results/run.csv | Output summary CSV |
| `--log-every` | 0 | Trajectory logging interval (0 = off) |
| `--G` | 1.0 | Gravitational constant |

### Output

The binary prints to stdout:
```
=== N-Body Simulation Summary ===
Particles (N):          2000
Steps:                  1000
Time step (dt):         0.001
Softening (eps):        0.025
Wall time:              ...
Steps/s:                ...
Pair-interactions/s:    ...
Relative energy drift:  ...
Relative momentum drift:...
Final state hash:       0x...
```

---

## Running Tests

```bash
ctest --test-dir build --output-on-failure
# or directly:
./build/tests/Release/nbody_tests
```

### Test list and thresholds

| Test | Threshold | Justification |
|------|-----------|---------------|
| `TwoBodyCircularOrbitEnergyConservation` | `< 1e-4` | VV is 2nd-order symplectic; for dt=0.001 over 10 orbits (~44k steps), (dt)² oscillation ≪ 1e-4 |
| `TotalMomentumConservationMultiBody` | `< 1e-12` | VV conserves P analytically; only FP rounding accumulates |
| `TotalMomentumZeroRemainsZero` | `< 1e-12` | Same as above |
| `IdenticalSeedYieldsIdenticalHash*` | `hash_A == hash_B` | Bit-exact determinism requirement |
| `UniformDiskProducesCorrectNAndZeroMomentum` | `< 1e-12` | Momentum removed algebraically |
| `PlummerProducesCorrectNAndZeroMomentum` | `< 1e-12` | Same |
| `TwoClustersProducesCorrectNAndZeroMomentum` | `< 1e-12` | Same |
| `N1000Steps1000BelowThreshold` | `< 1e-4` | VV bounded oscillation over 1000 steps, dt=0.001, eps=0.05, total mass M=1.0 |
| `N100Steps500BelowThreshold` | `< 1e-4` | Smaller N converges accurately |

---

## Floating-Point Determinism Policy

The build system **explicitly forbids** `-ffast-math`, `-funsafe-math-optimizations`,
and MSVC `/fp:fast`. The flag `/fp:precise` (MSVC) or `-fno-fast-math` (GCC/Clang)
is enforced in `CMakeLists.txt`.

RNG uses `std::mt19937_64` for bit generation, but all real-number transforms
(uniform, Gaussian via Box-Muller) are implemented manually — `std::uniform_real_distribution`
and `std::normal_distribution` are **not** used because their output is not standardized
across compilers.

---

## Extending the Engine (Future Stages)

| Stage | Extension |
|-------|-----------|
| 2 | Shared-memory parallelism via OpenMP or TBB (replace `BruteForceForce`) |
| 3 | Barnes-Hut tree O(N log N) (new `ForceStrategy` subclass) |
| 4 | PDES / speculative parallelism (new integrator wrapper) |
| 5 | Rendering / visualization (read-only access to `ParticleSystem`) |

No existing code needs to be rewritten for any of these stages.

