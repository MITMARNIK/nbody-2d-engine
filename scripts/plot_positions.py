#!/usr/bin/env python3
"""
scripts/plot_positions.py
Scatter-plots particle positions from a trajectory snapshot row or from
the final state in a CSV file (using the last step's energy row for metadata).

Primarily useful for debugging or visualizing the initial conditions.
Reads positions from a simple CSV with columns: id,mass,x,y,vx,vy (produced
by an IC dump or by modifying the CLI to export a particle state CSV).

Usage:
    python scripts/plot_positions.py <positions_csv>
"""

import sys
import pandas as pd
import matplotlib.pyplot as plt


def main():
    if len(sys.argv) < 2:
        print("Usage: python plot_positions.py <positions_csv>")
        sys.exit(1)

    path = sys.argv[1]
    df = pd.read_csv(path)

    if "x" not in df.columns or "y" not in df.columns:
        print("Expected columns: x, y (and optionally id, mass, vx, vy)")
        sys.exit(1)

    fig, ax = plt.subplots(figsize=(8, 8))
    ax.scatter(df["x"], df["y"], s=2, alpha=0.5, color="steelblue")
    ax.set_aspect("equal")
    ax.set_xlabel("x")
    ax.set_ylabel("y")
    ax.set_title(f"Particle positions (N={len(df)})")
    ax.grid(True, alpha=0.3)
    plt.tight_layout()

    out_path = path.replace(".csv", "_positions.png")
    plt.savefig(out_path, dpi=150, bbox_inches="tight")
    print(f"Plot saved to {out_path}")
    plt.show()


if __name__ == "__main__":
    main()

