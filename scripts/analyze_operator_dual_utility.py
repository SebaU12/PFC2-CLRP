#!/usr/bin/env python3
"""
Operator utility analysis: dual-guided vs conventional operators in ALNS-SPL.

Reads:
  results/<run_id>/events.csv  (filters to adaptation_block events with segment stats,
                                and iteration events with dual_guided_selected)

Produces:
  analysis/operator_utility.csv          -- per-(algorithm) dual-guided vs conventional summary
  analysis/operator_utility_instance.csv -- per-(algorithm, instance) breakdown
  analysis/operator_utility_progress.csv -- per-(algorithm, call_bin) over run progress
"""
import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd

ANALYSIS_FAMILIES = {
    "legacy_ablation": ["A3C", "A3D", "A3CD"],
    "main_ablation": ["A3C", "A3C-S", "A3D-e100", "A3D-S", "A3D-e100-pilot"],
    "dual_repair": ["A2-DR-01", "A2-DR-03", "A2-DR-05", "A2-DR-07"],
    "reduced_cost_destroy": ["A3C", "A3X-RC", "A3X-RC2"],
    "depot_dual": ["A3D", "A3D*", "A3D-dec", "A3D-e75", "A3D-e100"],
    "eta_sweep": ["A3D-dec", "A3D-e25", "A3D-e50", "A3D-e75", "A3D-e100"],
}
DEFAULT_FAMILY = "legacy_ablation"

SEG_COLS = [
    "seg_dual_guided_calls",
    "seg_dual_guided_improvements",
    "seg_dual_guided_mean_gain",
    "seg_conventional_calls",
    "seg_conventional_improvements",
    "seg_conventional_mean_gain",
]

ITER_COLS = [
    "dual_guided_selected",
    "objective_before_destroy",
    "objective_after_repair",
    "gain_after_repair_pct",
]


def load_events(path: Path) -> tuple[pd.DataFrame, pd.DataFrame]:
    """Return (adaptation_block_df, iteration_df) filtered from events.csv."""
    if not path.exists():
        sys.exit(f"ERROR: events file not found at {path}")

    usecols = [
        "instance", "algorithm", "seed", "replication", "elapsed_sec", "event_type",
        "seg_dual_guided_calls", "seg_dual_guided_improvements", "seg_dual_guided_mean_gain",
        "seg_conventional_calls", "seg_conventional_improvements", "seg_conventional_mean_gain",
        "dual_guided_selected", "objective_before_destroy", "objective_after_repair",
        "gain_after_repair_pct",
    ]
    adapt_chunks, iter_chunks = [], []
    interesting = {"adaptation_block", "iteration"}
    for chunk in pd.read_csv(path, chunksize=250_000, usecols=usecols, low_memory=False):
        if "event_type" not in chunk.columns:
            continue
        chunk = chunk[chunk["event_type"].isin(interesting)]
        if chunk.empty:
            continue
        adapt = chunk[chunk["event_type"] == "adaptation_block"].copy()
        iters = chunk[chunk["event_type"] == "iteration"].copy()
        if not adapt.empty:
            adapt_chunks.append(adapt)
        if not iters.empty:
            iter_chunks.append(iters)

    adapt = pd.concat(adapt_chunks, ignore_index=True) if adapt_chunks else pd.DataFrame()
    iters = pd.concat(iter_chunks, ignore_index=True) if iter_chunks else pd.DataFrame()
    return adapt, iters


def infer_family(adapt: pd.DataFrame, iters: pd.DataFrame) -> str:
    frames = [df for df in (adapt, iters) if not df.empty and "algorithm" in df.columns]
    if not frames:
        return DEFAULT_FAMILY
    present = set()
    for df in frames:
        present |= set(df["algorithm"].astype(str).unique())
    scored = []
    for name, variants in ANALYSIS_FAMILIES.items():
        overlap = len(present & set(variants))
        if overlap > 0:
            scored.append((overlap, len(variants), name))
    if not scored:
        return DEFAULT_FAMILY
    scored.sort(key=lambda item: (item[0], -item[1]), reverse=True)
    return scored[0][2]


def family_variants(name: str) -> list[str]:
    if name not in ANALYSIS_FAMILIES:
        valid = ", ".join(sorted(ANALYSIS_FAMILIES.keys()))
        sys.exit(f"ERROR: unknown family '{name}'. Valid values: {valid}")
    return ANALYSIS_FAMILIES[name]


def coerce_numeric(df: pd.DataFrame, cols: list) -> pd.DataFrame:
    for c in cols:
        if c in df.columns:
            df[c] = pd.to_numeric(df[c], errors="coerce")
    return df


def compute_improvement_rate(calls, improvements):
    """Safe improvement rate."""
    total_calls = calls.sum()
    if total_calls == 0:
        return np.nan
    return improvements.sum() / total_calls


def segment_summary(adapt: pd.DataFrame, group_cols: list) -> pd.DataFrame:
    """Aggregate dual-guided vs conventional per group."""
    present = [c for c in group_cols if c in adapt.columns]
    if not present:
        return pd.DataFrame()

    rows = []
    for keys, grp in adapt.groupby(present):
        key_dict = dict(zip(present, keys if isinstance(keys, tuple) else [keys]))

        dg_calls = grp["seg_dual_guided_calls"].sum()
        dg_impr = grp["seg_dual_guided_improvements"].sum()
        dg_gain = grp["seg_dual_guided_mean_gain"].mean()

        cv_calls = grp["seg_conventional_calls"].sum()
        cv_impr = grp["seg_conventional_improvements"].sum()
        cv_gain = grp["seg_conventional_mean_gain"].mean()

        total_calls = dg_calls + cv_calls
        dg_rate = dg_impr / dg_calls if dg_calls > 0 else np.nan
        cv_rate = cv_impr / cv_calls if cv_calls > 0 else np.nan
        dg_selection_pct = dg_calls / total_calls * 100 if total_calls > 0 else np.nan

        row = {**key_dict,
               "dg_calls": dg_calls,
               "dg_improvement_rate": dg_rate,
               "dg_mean_gain": dg_gain,
               "cv_calls": cv_calls,
               "cv_improvement_rate": cv_rate,
               "cv_mean_gain": cv_gain,
               "dg_selection_pct": dg_selection_pct,
               "gain_ratio_dg_vs_cv": dg_gain / cv_gain if (cv_gain and cv_gain != 0) else np.nan,
               "improvement_ratio_dg_vs_cv": dg_rate / cv_rate if (cv_rate and cv_rate != 0) else np.nan}
        rows.append(row)

    return pd.DataFrame(rows)


def progress_bins(df: pd.DataFrame, elapsed_col: str = "elapsed_sec", n_bins: int = 10) -> pd.DataFrame:
    """Add a normalised progress bin based on elapsed time per run."""
    grp_cols = ["instance", "algorithm", "seed", "replication"]
    present = [c for c in grp_cols if c in df.columns]
    df = df.copy()
    if elapsed_col in df.columns:
        df["_max_t"] = df.groupby(present)[elapsed_col].transform("max")
        df["time_bin"] = (df[elapsed_col] / df["_max_t"].clip(lower=1e-9) * n_bins).clip(upper=n_bins - 1).astype(int)
    else:
        df["time_bin"] = 0
    return df


def main():
    parser = argparse.ArgumentParser(description="Operator dual-utility analysis for ALNS-SPL")
    parser.add_argument("--dir", required=True, help="results/<run_id> directory")
    parser.add_argument("--bins", type=int, default=10, help="Number of time-progress bins")
    parser.add_argument(
        "--family",
        default=None,
        help="Analysis family preset. If omitted, inferred from events.csv algorithms.",
    )
    args = parser.parse_args()

    run_dir = Path(args.dir)
    events_path = run_dir / "events.csv"
    analysis_dir = run_dir / "analysis"
    analysis_dir.mkdir(exist_ok=True)

    print(f"Loading events from {events_path}...")
    adapt, iters = load_events(events_path)
    family_name = args.family or infer_family(adapt, iters)
    allowed_variants = family_variants(family_name)
    print(f"  Analysis family: {family_name}")

    if adapt.empty:
        print("WARN: no adaptation_block events found")
    else:
        adapt = coerce_numeric(adapt, SEG_COLS)

        # Filter to variants in the selected family
        if "algorithm" in adapt.columns:
            adapt = adapt[adapt["algorithm"].isin(allowed_variants)]

        print(f"  {len(adapt)} adaptation_block events")

        # 1. Overall per-algorithm summary
        summary = segment_summary(adapt, ["algorithm"])
        if not summary.empty:
            out = analysis_dir / "operator_utility.csv"
            summary.to_csv(out, index=False)
            print(f"Written: {out} ({len(summary)} rows)")

        # 2. Per (algorithm, instance)
        summary_inst = segment_summary(adapt, ["algorithm", "instance"])
        if not summary_inst.empty:
            out2 = analysis_dir / "operator_utility_instance.csv"
            summary_inst.to_csv(out2, index=False)
            print(f"Written: {out2} ({len(summary_inst)} rows)")

        # 3. Over time progress per algorithm
        adapt_prog = progress_bins(adapt, n_bins=args.bins)
        summary_prog = segment_summary(adapt_prog, ["algorithm", "time_bin"])
        if not summary_prog.empty:
            out3 = analysis_dir / "operator_utility_progress.csv"
            summary_prog.to_csv(out3, index=False)
            print(f"Written: {out3} ({len(summary_prog)} rows)")

    # 4. Per-iteration gain analysis (dual_guided_selected flag)
    if not iters.empty:
        iters = coerce_numeric(iters, ITER_COLS)
        if "algorithm" in iters.columns:
            iters = iters[iters["algorithm"].isin(allowed_variants)]
        if "dual_guided_selected" in iters.columns:
            iters["dual_guided_selected"] = iters["dual_guided_selected"].astype(float)
            iters_valid = iters[iters["gain_after_repair_pct"].notna()] if "gain_after_repair_pct" in iters.columns else iters

            grp_cols = [c for c in ["algorithm", "instance"] if c in iters_valid.columns]
            if grp_cols and not iters_valid.empty:
                gain_rows = []
                for keys, grp in iters_valid.groupby(grp_cols):
                    key_dict = dict(zip(grp_cols, keys if isinstance(keys, tuple) else [keys]))
                    dg = grp[grp["dual_guided_selected"] == 1.0]
                    cv = grp[grp["dual_guided_selected"] == 0.0]
                    gain_rows.append({
                        **key_dict,
                        "dg_n": len(dg),
                        "dg_mean_gain_pct": dg["gain_after_repair_pct"].mean() if len(dg) > 0 else np.nan,
                        "dg_median_gain_pct": dg["gain_after_repair_pct"].median() if len(dg) > 0 else np.nan,
                        "cv_n": len(cv),
                        "cv_mean_gain_pct": cv["gain_after_repair_pct"].mean() if len(cv) > 0 else np.nan,
                        "cv_median_gain_pct": cv["gain_after_repair_pct"].median() if len(cv) > 0 else np.nan,
                    })
                gain_df = pd.DataFrame(gain_rows)
                out4 = analysis_dir / "operator_gain_breakdown.csv"
                gain_df.to_csv(out4, index=False)
                print(f"Written: {out4} ({len(gain_df)} rows)")

    print("Done.")


if __name__ == "__main__":
    main()
