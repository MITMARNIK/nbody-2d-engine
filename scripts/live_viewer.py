#!/usr/bin/env python3
"""
scripts/live_viewer.py
Interfata grafica desktop (Tkinter) pentru vizualizarea in timp real
a simularii secventiale N-Body 2D rulate de motorul C++ (nbody.exe).
"""

import os
import queue
import subprocess
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import messagebox, ttk


REPO_ROOT = Path(__file__).resolve().parent.parent
NBODY_EXE = REPO_ROOT / "build" / "app" / "nbody.exe"

DEFAULT_HALF_EXTENT = {
    "plummer": 3.0,
    "two_clusters": 5.5,
    "uniform": 1.6,
}


class LiveNBodyViewer:
    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        self.root.title("Simulator N-Body 2D — Vizualizare Secvențială Live")
        self.root.geometry("980x760")
        self.root.minsize(780, 600)
        self.root.configure(bg="#111827")

        self.proc: subprocess.Popen[str] | None = None
        self.reader_thread: threading.Thread | None = None
        self.frame_queue: queue.Queue[tuple] = queue.Queue(maxsize=20)
        self.stop_event = threading.Event()
        self.pause_event = threading.Event()
        self.pause_event.set()  # set = nu este in pauza

        self.dot_ids: list[int] = []
        self.total_steps = 2000
        self.last_positions: list[tuple[float, float]] = []

        self._build_ui()
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)
        self.root.after(16, self._poll_frames)

    def _build_ui(self) -> None:
        style = ttk.Style()
        style.theme_use("clam")

        controls = tk.Frame(self.root, bg="#1f2937", padx=12, pady=10)
        controls.pack(fill=tk.X)

        def add_label(text: str) -> None:
            tk.Label(
                controls, text=text, bg="#1f2937", fg="#e5e7eb", font=("Segoe UI", 9, "bold")
            ).pack(side=tk.LEFT, padx=(8, 4))

        add_label("Distribuție:")
        self.ic_var = tk.StringVar(value="plummer")
        ic_combo = ttk.Combobox(
            controls,
            textvariable=self.ic_var,
            values=["plummer", "two_clusters", "uniform"],
            state="readonly",
            width=13,
        )
        ic_combo.pack(side=tk.LEFT, padx=(0, 6))
        ic_combo.bind("<<ComboboxSelected>>", self._on_ic_change)

        add_label("Particule (N):")
        self.n_var = tk.StringVar(value="300")
        tk.Entry(controls, textvariable=self.n_var, width=6, justify="center").pack(side=tk.LEFT)

        add_label("Pași:")
        self.steps_var = tk.StringVar(value="2000")
        tk.Entry(controls, textvariable=self.steps_var, width=7, justify="center").pack(side=tk.LEFT)

        add_label("dt:")
        self.dt_var = tk.StringVar(value="0.002")
        tk.Entry(controls, textvariable=self.dt_var, width=7, justify="center").pack(side=tk.LEFT)

        add_label("Zoom:")
        self.zoom_var = tk.DoubleVar(value=1.0)
        zoom_scale = tk.Scale(
            controls,
            from_=0.3,
            to=4.0,
            resolution=0.1,
            orient=tk.HORIZONTAL,
            variable=self.zoom_var,
            bg="#1f2937",
            fg="#e5e7eb",
            highlightthickness=0,
            troughcolor="#374151",
            length=100,
            showvalue=False,
            command=lambda _v: self._redraw_last(),
        )
        zoom_scale.pack(side=tk.LEFT, padx=(0, 8))

        btn_frame = tk.Frame(controls, bg="#1f2937")
        btn_frame.pack(side=tk.RIGHT)

        self.start_btn = tk.Button(
            btn_frame,
            text="▶ Start",
            command=self.start_simulation,
            bg="#10b981",
            fg="#ffffff",
            activebackground="#059669",
            relief=tk.FLAT,
            padx=12,
            pady=4,
            font=("Segoe UI", 9, "bold"),
            cursor="hand2",
        )
        self.start_btn.pack(side=tk.LEFT, padx=4)

        self.pause_btn = tk.Button(
            btn_frame,
            text="⏸ Pauză",
            command=self.toggle_pause,
            bg="#f59e0b",
            fg="#ffffff",
            activebackground="#d97706",
            relief=tk.FLAT,
            padx=12,
            pady=4,
            font=("Segoe UI", 9, "bold"),
            state=tk.DISABLED,
            cursor="hand2",
        )
        self.pause_btn.pack(side=tk.LEFT, padx=4)

        self.stop_btn = tk.Button(
            btn_frame,
            text="⏹ Stop",
            command=self.stop_simulation,
            bg="#ef4444",
            fg="#ffffff",
            activebackground="#dc2626",
            relief=tk.FLAT,
            padx=12,
            pady=4,
            font=("Segoe UI", 9, "bold"),
            state=tk.DISABLED,
            cursor="hand2",
        )
        self.stop_btn.pack(side=tk.LEFT, padx=4)

        self.canvas = tk.Canvas(self.root, bg="#0b0f19", highlightthickness=0)
        self.canvas.pack(fill=tk.BOTH, expand=True, padx=10, pady=10)
        self.canvas.bind("<Configure>", lambda _e: self._draw_axes())

        status_bar = tk.Frame(self.root, bg="#1f2937", padx=12, pady=8)
        status_bar.pack(fill=tk.X)

        self.status_var = tk.StringVar(value="Stare: Pregătit — apasă ▶ Start pentru a porni simularea")
        self.metrics_var = tk.StringVar(value="Pas: 0 / 0   |   Energie totală: —")

        tk.Label(
            status_bar, textvariable=self.status_var, bg="#1f2937", fg="#93c5fd", font=("Segoe UI", 9, "bold")
        ).pack(side=tk.LEFT)
        tk.Label(
            status_bar, textvariable=self.metrics_var, bg="#1f2937", fg="#e5e7eb", font=("Consolas", 9)
        ).pack(side=tk.RIGHT)

    def _on_ic_change(self, _event=None) -> None:
        self._draw_axes()

    def _draw_axes(self) -> None:
        self.canvas.delete("axes")
        w = max(self.canvas.winfo_width(), 1)
        h = max(self.canvas.winfo_height(), 1)
        cx, cy = w / 2.0, h / 2.0
        self.canvas.create_line(0, cy, w, cy, fill="#1f2937", dash=(4, 4), tags="axes")
        self.canvas.create_line(cx, 0, cx, h, fill="#1f2937", dash=(4, 4), tags="axes")
        self.canvas.tag_lower("axes")
        if self.last_positions:
            self._render_positions(self.last_positions)

    def start_simulation(self) -> None:
        if not NBODY_EXE.exists():
            messagebox.showerror(
                "Executabil lipsă",
                f"Nu am găsit motorul C++ la:\n{NBODY_EXE}\n\nCompilează proiectul în modul Release.",
            )
            return

        try:
            n = int(self.n_var.get())
            steps = int(self.steps_var.get())
            dt = float(self.dt_var.get())
            if n <= 0 or steps <= 0 or dt <= 0:
                raise ValueError
        except ValueError:
            messagebox.showerror("Date invalide", "N, Pași și dt trebuie să fie numere pozitive.")
            return

        self.stop_simulation()

        self.total_steps = steps
        self.stop_event.clear()
        self.pause_event.set()
        self.last_positions = []

        while not self.frame_queue.empty():
            try:
                self.frame_queue.get_nowait()
            except queue.Empty:
                break

        self._prepare_dots(n)

        cmd = [
            str(NBODY_EXE),
            "--n",
            str(n),
            "--steps",
            str(steps),
            "--dt",
            str(dt),
            "--ic",
            self.ic_var.get(),
            "--stream-every",
            "2",
        ]

        creationflags = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0
        self.proc = subprocess.Popen(
            cmd,
            cwd=str(REPO_ROOT),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
            creationflags=creationflags,
        )

        self.reader_thread = threading.Thread(target=self._read_process_output, daemon=True)
        self.reader_thread.start()

        self.start_btn.config(state=tk.DISABLED)
        self.pause_btn.config(state=tk.NORMAL, text="⏸ Pauză")
        self.stop_btn.config(state=tk.NORMAL)
        self.status_var.set(f"Stare: Rulează ({self.ic_var.get()}, N={n})")

    def _prepare_dots(self, n: int) -> None:
        self.canvas.delete("particle")
        self.dot_ids.clear()
        r = 2.0 if n <= 500 else 1.5
        for i in range(n):
            color = "#38bdf8" if i % 5 != 0 else "#fbbf24"
            dot = self.canvas.create_oval(-10, -10, -10 + 2 * r, -10 + 2 * r, fill=color, outline="", tags="particle")
            self.dot_ids.append(dot)

    def _read_process_output(self) -> None:
        assert self.proc is not None and self.proc.stdout is not None
        try:
            for line in self.proc.stdout:
                if self.stop_event.is_set():
                    break
                self.pause_event.wait()
                if self.stop_event.is_set():
                    break
                if not line.startswith("FRAME "):
                    continue
                parts = line.strip().split(" ", 5)
                if len(parts) < 6:
                    continue
                step = int(parts[1])
                ke = float(parts[2])
                pe = float(parts[3])
                coords_raw = parts[5].split(";")
                positions = []
                for item in coords_raw:
                    x_s, y_s = item.split(",")
                    positions.append((float(x_s), float(y_s)))

                while not self.stop_event.is_set():
                    try:
                        self.frame_queue.put(("frame", step, ke, pe, positions), timeout=0.05)
                        break
                    except queue.Full:
                        continue
        finally:
            if not self.stop_event.is_set():
                try:
                    self.frame_queue.put(("done",), timeout=0.2)
                except queue.Full:
                    pass

    def _poll_frames(self) -> None:
        latest_frame = None
        done = False
        while True:
            try:
                msg = self.frame_queue.get_nowait()
            except queue.Empty:
                break
            if msg[0] == "frame":
                latest_frame = msg
            elif msg[0] == "done":
                done = True

        if latest_frame is not None:
            _, step, ke, pe, positions = latest_frame
            self.last_positions = positions
            self._render_positions(positions)
            total_e = ke + pe
            self.metrics_var.set(
                f"Pas: {step} / {self.total_steps}   |   E_total: {total_e:.6f}  (K={ke:.4f}, U={pe:.4f})"
            )

        if done and self.proc is not None:
            self._finish_run("Stare: Simularea s-a terminat")

        self.root.after(16, self._poll_frames)

    def _render_positions(self, positions: list[tuple[float, float]]) -> None:
        w = max(self.canvas.winfo_width(), 1)
        h = max(self.canvas.winfo_height(), 1)
        cx, cy = w / 2.0, h / 2.0
        half_extent = DEFAULT_HALF_EXTENT.get(self.ic_var.get(), 3.0) / max(self.zoom_var.get(), 0.1)
        scale = min(w, h) * 0.45 / half_extent
        r = 2.0 if len(positions) <= 500 else 1.5

        for dot_id, (x, y) in zip(self.dot_ids, positions):
            px = cx + x * scale
            py = cy - y * scale
            self.canvas.coords(dot_id, px - r, py - r, px + r, py + r)

    def _redraw_last(self) -> None:
        if self.last_positions:
            self._render_positions(self.last_positions)

    def toggle_pause(self) -> None:
        if self.proc is None:
            return
        if self.pause_event.is_set():
            self.pause_event.clear()
            self.pause_btn.config(text="▶ Continuă")
            self.status_var.set("Stare: În pauză")
        else:
            self.pause_event.set()
            self.pause_btn.config(text="⏸ Pauză")
            self.status_var.set(f"Stare: Rulează ({self.ic_var.get()})")

    def stop_simulation(self) -> None:
        self.stop_event.set()
        self.pause_event.set()
        if self.proc is not None:
            try:
                self.proc.terminate()
                self.proc.wait(timeout=1.0)
            except Exception:
                try:
                    self.proc.kill()
                except Exception:
                    pass
            self.proc = None
        self._finish_run("Stare: Oprit")

    def _finish_run(self, status_text: str) -> None:
        self.proc = None
        self.start_btn.config(state=tk.NORMAL)
        self.pause_btn.config(state=tk.DISABLED, text="⏸ Pauză")
        self.stop_btn.config(state=tk.DISABLED)
        self.status_var.set(status_text)

    def _on_close(self) -> None:
        self.stop_simulation()
        self.root.destroy()


def main() -> None:
    root = tk.Tk()
    LiveNBodyViewer(root)
    root.mainloop()


if __name__ == "__main__":
    main()
