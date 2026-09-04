#!/usr/bin/env python3
import argparse
import subprocess
import tempfile
from collections import defaultdict
from pathlib import Path

import numpy as np
import pandas as pd


TARGET_ALGOS = {"A3C", "A3C-S", "A3D-e100", "A3D-S", "A3D-e100-pilot"}


def norm_algo(name: str) -> str:
    if name == "A3D-e100-pilot":
        return "A3D-S"
    return name


def safe_mean(xs):
    return float(np.mean(xs)) if xs else np.nan


def safe_median(xs):
    return float(np.median(xs)) if xs else np.nan


def load_summary(summary_path: Path) -> pd.DataFrame:
    df = pd.read_csv(summary_path)
    df["algorithm_norm"] = df["algoritmo"].astype(str).map(norm_algo)
    return df


def instance_pair_deltas(summary: pd.DataFrame) -> pd.DataFrame:
    agg = (
        summary.groupby(["instancia", "algorithm_norm"], as_index=False)
        .agg(
            mean_cost=("costo_final", "mean"),
            best_cost=("costo_final", "min"),
            mean_gap=("gap_bks_pct", "mean"),
            median_gap=("gap_bks_pct", "median"),
        )
    )
    piv = agg.pivot(index="instancia", columns="algorithm_norm", values="mean_gap")
    for col in ["A3C", "A3C-S", "A3D-e100", "A3D-S"]:
        if col not in piv.columns:
            piv[col] = np.nan
    out = piv.reset_index()
    out["A3C-S_minus_A3C"] = out["A3C-S"] - out["A3C"]
    out["A3D-S_minus_A3D-e100"] = out["A3D-S"] - out["A3D-e100"]
    return out.sort_values("instancia")


def _slim_events_via_awk(events_path: Path, needed_cols: list) -> Path:
    """Extract only needed columns from events CSV using awk (fast for large files)."""
    with open(events_path, "r") as f:
        header = f.readline().strip().split(",")
    col_idx = {c: i + 1 for i, c in enumerate(header)}  # 1-indexed for awk
    event_type_idx = col_idx.get("event_type", 9)
    present = [c for c in needed_cols if c in col_idx]
    awk_fields = ",".join(f"${col_idx[c]}" for c in present)
    awk_prog = (
        f'BEGIN{{OFS=","}} NR==1 || ${event_type_idx}=="iteration" '
        f"{{print {awk_fields}}}"
    )
    slim_path = Path(tempfile.mktemp(suffix="_events_slim.csv"))
    # Write header with correct column names
    with open(slim_path, "w") as out_f:
        out_f.write(",".join(present) + "\n")
    with open(slim_path, "a") as out_f:
        subprocess.run(
            ["awk", "-F,", f'BEGIN{{OFS=","}} NR>1 && ${event_type_idx}=="iteration" {{print {awk_fields}}}', str(events_path)],
            stdout=out_f,
            check=True,
        )
    return slim_path


def stream_event_metrics(events_path: Path):
    needed_cols = [
        "algorithm",
        "event_type",
        "dual_guided_selected",
        "gain_after_repair_pct",
        "dual_gate_applicable",
        "dual_gate_passed",
        "dual_gate_density",
        "dual_gate_jaccard",
        "dual_gate_cosine",
        "dual_gate_failure_reason",
    ]

    print(f"  Pre-filtering {events_path.name} via awk ...", flush=True)
    slim_path = _slim_events_via_awk(events_path, needed_cols)
    print(f"  Slim CSV: {slim_path} ({slim_path.stat().st_size // 1024 // 1024} MB)", flush=True)

    stats = defaultdict(
        lambda: {
            "guided_calls": 0,
            "guided_improvements": 0,
            "guided_gains": [],
            "conventional_calls": 0,
            "conventional_improvements": 0,
            "conventional_gains": [],
            "gate_applicable_calls": 0,
            "gate_pass_calls": 0,
            "gate_fail_calls": 0,
            "gate_density_vals": [],
            "gate_jaccard_vals": [],
            "gate_cosine_vals": [],
        }
    )

    failure_counts = defaultdict(int)

    try:
      for chunk in pd.read_csv(slim_path, chunksize=200_000):
        chunk = chunk[chunk["event_type"] == "iteration"]
        chunk = chunk[chunk["algorithm"].isin(TARGET_ALGOS)]
        if chunk.empty:
            continue

        chunk["algorithm_norm"] = chunk["algorithm"].astype(str).map(norm_algo)

        for _, row in chunk.iterrows():
            algo = row["algorithm_norm"]
            s = stats[algo]

            dg = pd.to_numeric(row["dual_guided_selected"], errors="coerce")
            gain = pd.to_numeric(row["gain_after_repair_pct"], errors="coerce")

            if pd.notna(dg):
                if dg == 1:
                    s["guided_calls"] += 1
                    if pd.notna(gain):
                        s["guided_gains"].append(float(gain))
                        if gain > 0:
                            s["guided_improvements"] += 1
                else:
                    s["conventional_calls"] += 1
                    if pd.notna(gain):
                        s["conventional_gains"].append(float(gain))
                        if gain > 0:
                            s["conventional_improvements"] += 1

            gate_app = pd.to_numeric(row["dual_gate_applicable"], errors="coerce")
            gate_pass = pd.to_numeric(row["dual_gate_passed"], errors="coerce")

            if pd.notna(gate_app) and gate_app == 1:
                s["gate_applicable_calls"] += 1
                if pd.notna(gate_pass):
                    if gate_pass == 1:
                        s["gate_pass_calls"] += 1
                    else:
                        s["gate_fail_calls"] += 1

                for col, key in [
                    ("dual_gate_density", "gate_density_vals"),
                    ("dual_gate_jaccard", "gate_jaccard_vals"),
                    ("dual_gate_cosine", "gate_cosine_vals"),
                ]:
                    val = pd.to_numeric(row[col], errors="coerce")
                    if pd.notna(val) and val >= 0:
                        s[key].append(float(val))

                reason = row.get("dual_gate_failure_reason", "")
                if pd.notna(reason) and str(reason):
                    failure_counts[(algo, str(reason))] += 1

    finally:
        slim_path.unlink(missing_ok=True)

    rows = []
    for algo, s in stats.items():
        rows.append(
            {
                "algorithm": algo,
                "guided_calls": s["guided_calls"],
                "guided_improvement_rate": (
                    s["guided_improvements"] / s["guided_calls"] if s["guided_calls"] else np.nan
                ),
                "guided_mean_gain": safe_mean(s["guided_gains"]),
                "guided_median_gain": safe_median(s["guided_gains"]),
                "conventional_calls": s["conventional_calls"],
                "conventional_improvement_rate": (
                    s["conventional_improvements"] / s["conventional_calls"]
                    if s["conventional_calls"] else np.nan
                ),
                "conventional_mean_gain": safe_mean(s["conventional_gains"]),
                "conventional_median_gain": safe_median(s["conventional_gains"]),
                "gate_applicable_calls": s["gate_applicable_calls"],
                "gate_pass_rate": (
                    s["gate_pass_calls"] / s["gate_applicable_calls"]
                    if s["gate_applicable_calls"] else np.nan
                ),
                "fallback_rate": (
                    s["gate_fail_calls"] / s["gate_applicable_calls"]
                    if s["gate_applicable_calls"] else np.nan
                ),
                "gate_density_mean": safe_mean(s["gate_density_vals"]),
                "gate_jaccard_mean": safe_mean(s["gate_jaccard_vals"]),
                "gate_cosine_mean": safe_mean(s["gate_cosine_vals"]),
            }
        )

    fail_rows = []
    algo_totals = defaultdict(int)
    for (algo, _), cnt in failure_counts.items():
        algo_totals[algo] += cnt
    for (algo, reason), cnt in failure_counts.items():
        fail_rows.append(
            {
                "algorithm": algo,
                "failure_reason": reason,
                "count": cnt,
                "pct_within_algorithm": 100.0 * cnt / algo_totals[algo] if algo_totals[algo] else np.nan,
            }
        )

    algo_df = pd.DataFrame(rows).sort_values("algorithm")
    fail_df = pd.DataFrame(fail_rows)
    if not fail_df.empty:
        fail_df = fail_df.sort_values(["algorithm", "count"], ascending=[True, False])
    return algo_df, fail_df


def main():
    ap = argparse.ArgumentParser(description="Analyze reliability-aware variants from a results run")
    ap.add_argument("--dir", required=True, help="results/<run_id> directory")
    args = ap.parse_args()

    run_dir = Path(args.dir)
    analysis_dir = run_dir / "analysis"
    analysis_dir.mkdir(exist_ok=True)

    summary = load_summary(run_dir / "summary.csv")
    events_path = run_dir / "events.csv"

    pair_df = instance_pair_deltas(summary)
    algo_df, fail_df = stream_event_metrics(events_path)

    pair_path = analysis_dir / "reliability_variant_pair_deltas.csv"
    algo_path = analysis_dir / "reliability_variant_metrics.csv"
    fail_path = analysis_dir / "reliability_variant_gate_failures.csv"

    pair_df.to_csv(pair_path, index=False)
    algo_df.to_csv(algo_path, index=False)
    if not fail_df.empty:
        fail_df.to_csv(fail_path, index=False)

    print(f"Written: {pair_path} ({len(pair_df)} rows)")
    print(f"Written: {algo_path} ({len(algo_df)} rows)")
    if not fail_df.empty:
        print(f"Written: {fail_path} ({len(fail_df)} rows)")

    print("\nAlgorithm metrics:")
    print(algo_df.to_string(index=False))

    print("\nPair deltas by instance:")
    print(pair_df.to_string(index=False))


if __name__ == "__main__":
    main()
