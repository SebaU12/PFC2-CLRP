#!/usr/bin/env python3
"""
Time decomposition analysis: fraction of wall-clock time per module timer.

Reads:
  results/<run_id>/summary.csv

Produces:
  analysis/time_decomposition.csv         -- per-(instance, algorithm, seed) timer percentages
  analysis/time_decomposition_summary.csv -- per-algorithm mean percentages
"""
import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd

TIMER_COLS = [
    "time_destroy",
    "time_repair",
    "time_local_search",
    "time_acceptance",
    "time_pool_insert",
    "time_pool_prune",
    "time_dual_scoring",
    "time_master_build",
    "time_master_incremental",
    "time_master_model_io",
    "time_master_parse",
    "time_master_lp",
    "time_master_mip",
    "time_master_decode",
    "time_validation",
    "time_master_guidance_update",
    "time_master_objective",
    "time_state_copy",
    "time_event_logging",
]

RENAME_MAP = {
    "instancia": "instance",
    "algoritmo": "algorithm",
    "semilla": "seed",
}


def load_summary(path: Path) -> pd.DataFrame:
    if not path.exists():
        sys.exit(f"ERROR: summary file not found at {path}")
    df = pd.read_csv(path)
    df = df.rename(columns={k: v for k, v in RENAME_MAP.items() if k in df.columns})
    required = {"instance", "algorithm"}
    missing = required - set(df.columns)
    if missing:
        sys.exit(f"ERROR: summary.csv missing columns: {missing}")
    return df


def compute_decomposition(df: pd.DataFrame):
    present = [c for c in TIMER_COLS if c in df.columns]
    absent = [c for c in TIMER_COLS if c not in df.columns]
    if absent:
        print(f"WARN: timer columns missing (will be treated as 0): {absent}")
    if not present:
        sys.exit("ERROR: no timer columns found in summary.csv")

    id_cols = [c for c in ("instance", "algorithm", "seed") if c in df.columns]
    out = df[id_cols].copy()

    for col in present:
        out[col] = pd.to_numeric(df[col], errors="coerce").fillna(0.0)

    out["total_measured_time"] = out[present].sum(axis=1)
    if "cpu_seg" in df.columns:
        out["wall_clock_time"] = pd.to_numeric(df["cpu_seg"], errors="coerce")
    else:
        out["wall_clock_time"] = out["total_measured_time"]

    pct_cols = []
    for col in present:
        pct_col = col + "_pct"
        out[pct_col] = np.where(
            out["wall_clock_time"] > 0,
            out[col] / out["wall_clock_time"] * 100.0,
            0.0,
        )
        pct_cols.append(pct_col)

    out["other_pct"] = np.where(
        out["wall_clock_time"] > 0,
        np.maximum(0.0, out["wall_clock_time"] - out["total_measured_time"]) / out["wall_clock_time"] * 100.0,
        0.0,
    )
    out["closure_error_pct"] = np.where(
        out["wall_clock_time"] > 0,
        (out["wall_clock_time"] - out["total_measured_time"]).abs() / out["wall_clock_time"] * 100.0,
        np.nan,
    )
    return out, pct_cols, present


def main():
    parser = argparse.ArgumentParser(description="Time decomposition from summary.csv")
    parser.add_argument("--summary", required=True, help="Path to summary.csv")
    parser.add_argument("--out-dir", default="analysis")
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    print(f"Loading summary from: {args.summary}")
    df = load_summary(Path(args.summary))
    print(f"  Rows: {len(df)}, algorithms: {sorted(df['algorithm'].unique())}")

    out, pct_cols, present = compute_decomposition(df)

    out_path = out_dir / "time_decomposition.csv"
    out.to_csv(out_path, index=False, float_format="%.4f")
    print(f"Written: {out_path} ({len(out)} rows)")

    audit_cols = [c for c in ["instance", "algorithm", "seed", "wall_clock_time", "total_measured_time", "closure_error_pct"] + present if c in out.columns]
    audit_path = out_dir / "time_decomposition_audit.csv"
    out[audit_cols].to_csv(audit_path, index=False, float_format="%.6f")
    print(f"Written: {audit_path} ({len(out)} rows)")

    summary_cols = pct_cols + ["other_pct"]
    if "closure_error_pct" in out.columns:
        summary_cols.append("closure_error_pct")
    summary = out.groupby("algorithm")[summary_cols].mean().reset_index()
    out_summary = out_dir / "time_decomposition_summary.csv"
    summary.to_csv(out_summary, index=False, float_format="%.4f")
    print(f"Written: {out_summary} ({len(summary)} rows)")

    # Sanity check: rows sum to ~100%
    row_sums = out[pct_cols + ["other_pct"]].sum(axis=1)
    bad = (row_sums - 100.0).abs() > 1.0
    if bad.any():
        print(f"WARN: {bad.sum()} rows have timer percentages not summing to 100% ± 1%")
    else:
        print("CHECK: all rows sum to ≈ 100% ✓")
    if "closure_error_pct" in out.columns:
        print(f"CHECK: mean closure error = {out['closure_error_pct'].mean():.3f}%")


if __name__ == "__main__":
    main()
