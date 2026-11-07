#!/usr/bin/env python3
"""
scripts/plot_energy.py
Plots total energy, kinetic energy and potential energy over time steps
from a trajectory CSV file produced with --log-every.

Usage:
    python scripts/plot_energy.py results/run_trajectory.csv
"""

import sys
import pandas as pd
import matplotlib.pyplot as plt


def main():
    if len(sys.argv) < 2:
        print("Usage: python plot_energy.py <trajectory_csv>")
        sys.exit(1)

    path = sys.argv[1]
    df = pd.read_csv(path)

    if "step" not in df.columns or "total_energy" not in df.columns:
        print("Expected columns: step, ke, pe, total_energy, px, py, hash")
        sys.exit(1)

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(12, 8), sharex=True)

    ax1.plot(df["step"], df["ke"], label="Kinetic energy", color="steelblue")
    ax1.plot(df["step"], df["pe"], label="Potential energy", color="tomato")
    ax1.plot(df["step"], df["total_energy"], label="Total energy", color="green", linewidth=2)
    ax1.set_ylabel("Energy")
    ax1.legend()
    ax1.set_title("Energy over time")
    ax1.grid(True, alpha=0.3)

    e0 = df["total_energy"].iloc[0]
    if abs(e0) > 0:
        rel_drift = (df["total_energy"] - e0) / abs(e0)
    else:
        rel_drift = df["total_energy"] - e0

    ax2.semilogy(df["step"], rel_drift.abs(), color="purple", label="|ΔE/E0|")
    ax2.set_ylabel("Relative energy drift |ΔE/E0|")
    ax2.set_xlabel("Step")
    ax2.legend()
    ax2.grid(True, alpha=0.3)

    plt.tight_layout()
    out_path = path.replace(".csv", "_energy_plot.png")
    plt.savefig(out_path, dpi=150, bbox_inches="tight")
    print(f"Plot saved to {out_path}")
    plt.show()


if __name__ == "__main__":
    main()

