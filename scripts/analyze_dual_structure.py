#!/usr/bin/env python3
"""
Dual variable structure analysis for ALNS-SPL variants with LP master.

Reads:
  results/<run_id>/events.csv  (filters to master_lp events with dual stats)

Produces:
  analysis/dual_evolution.csv        -- per-(algorithm, instance, call rank) mean dual stats
  analysis/dual_stability.csv        -- per-(algorithm, instance) stability metrics summary
  analysis/dual_concentration.csv    -- per-(algorithm, instance, call rank) concentration metrics
"""
import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd

ANALYSIS_FAMILIES = {
    "legacy_ablation": ["A2", "A2R", "A3C", "A3D", "A3CD"],
    "main_ablation": ["A2", "A2R", "A3C", "A3D-e100", "A3X-RC", "A2-DR-03"],
    "dual_repair": ["A2", "A2-DR-01", "A2-DR-03", "A2-DR-05", "A2-DR-07"],
    "reduced_cost_destroy": ["A2", "A3C", "A3X-RC", "A3X-RC2"],
    "depot_dual": ["A2", "A3D", "A3D*", "A3D-dec", "A3D-e75", "A3D-e100"],
    "eta_sweep": ["A3D-dec", "A3D-e25", "A3D-e50", "A3D-e75", "A3D-e100"],
}
DEFAULT_FAMILY = "legacy_ablation"

DUAL_CONCENTRATION_COLS = [
    "dual_customer_mean",
    "dual_customer_max",
    "dual_customer_std",
    "dual_customer_min",
    "dual_customer_l1",
    "dual_customer_l2",
    "dual_customer_nonzero_pct",
    "dual_customer_entropy",
    "dual_customer_top10_mass",
    "dual_customer_top20_mass",
    "dual_depot_mean",
    "dual_depot_max",
    "dual_depot_std",
    "dual_depot_min",
    "dual_depot_l1",
    "dual_depot_l2",
    "dual_depot_nonzero_pct",
    "dual_depot_entropy",
    "dual_depot_top1_mass",
    "dual_depot_top2_mass",
    "num_positive_duals",
]

DUAL_STABILITY_COLS = [
    "dual_customer_spearman_prev",
    "dual_customer_cosine_prev",
    "dual_customer_top10_jaccard_prev",
    "dual_customer_top20_jaccard_prev",
    "dual_depot_spearman_prev",
    "dual_depot_cosine_prev",
]


def load_lp_events(path: Path) -> pd.DataFrame:
    if not path.exists():
        sys.exit(f"ERROR: events file not found at {path}")
    chunks = []
    for chunk in pd.read_csv(path, chunksize=50_000, low_memory=False):
        if "event_type" in chunk.columns:
            chunk = chunk[chunk["event_type"] == "master_lp"]
        chunks.append(chunk)
    df = pd.concat(chunks, ignore_index=True) if chunks else pd.DataFrame()
    if df.empty:
        print("WARN: no master_lp events found in events.csv")
    return df


def infer_family(df: pd.DataFrame) -> str:
    if "algorithm" not in df.columns:
        return DEFAULT_FAMILY
    present = set(df["algorithm"].astype(str).unique())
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


def call_rank_bins(df: pd.DataFrame, n_bins: int = 10) -> pd.DataFrame:
    """Add a normalised call-rank bin [0,1] per (instance, algorithm, seed, replication)."""
    group_cols = ["instance", "algorithm", "seed", "replication"]
    present = [c for c in group_cols if c in df.columns]
    df = df.copy()
    df["_rank"] = df.groupby(present)["master_call_id"].rank(method="first")
    df["_max_rank"] = df.groupby(present)["master_call_id"].transform("max")
    df["call_progress"] = (df["_rank"] - 1) / df["_max_rank"].clip(lower=1)
    df["call_bin"] = (df["call_progress"] * n_bins).clip(upper=n_bins - 1).astype(int)
    return df


def add_instance_normalized_dual_columns(df: pd.DataFrame) -> pd.DataFrame:
    """
    Normalize dual magnitudes within each instance before cross-instance aggregation.
    This avoids spikes caused by heterogeneous cost scales across instance sizes.
    """
    df = df.copy()

    # Use explicit absolute magnitudes for the plot to avoid signed "magnitude" artifacts.
    if "dual_customer_mean" in df.columns:
        df["dual_customer_mag"] = df["dual_customer_mean"].abs()
    if "dual_depot_mean" in df.columns:
        df["dual_depot_mag"] = df["dual_depot_mean"].abs()

    # Customer magnitude: robust scaling by median absolute magnitude per instance.
    if "dual_customer_mag" in df.columns:
        cust_scale = (
            df.groupby("instance")["dual_customer_mag"]
            .transform(lambda s: float(np.median(s.dropna())) if len(s.dropna()) else 1.0)
        ).replace(0, 1.0).fillna(1.0)
        df["dual_customer_mag_norm"] = df["dual_customer_mag"] / cust_scale

    # Depot magnitude: scale by max absolute magnitude per instance to avoid explosions when median is ~0.
    if "dual_depot_mag" in df.columns:
        depot_scale = (
            df.groupby("instance")["dual_depot_mag"]
            .transform(lambda s: float(np.max(s.dropna())) if len(s.dropna()) else 1.0)
        ).replace(0, 1.0).fillna(1.0)
        df["dual_depot_mag_norm"] = df["dual_depot_mag"] / depot_scale

    return df


def compute_dual_evolution(df: pd.DataFrame) -> pd.DataFrame:
    """Per (algorithm, call_bin): median and IQR summaries."""
    agg_cols = [c for c in DUAL_CONCENTRATION_COLS if c in df.columns]
    agg_cols += [c for c in df.columns if c.endswith("_norm") or c.endswith("_mag")]
    group = ["algorithm", "call_bin"]
    result = (
        df.groupby(group)[agg_cols]
        .agg(["median", "mean", "std", lambda s: s.quantile(0.25), lambda s: s.quantile(0.75)])
        .reset_index()
    )
    result.columns = ["_".join(filter(None, c)) if isinstance(c, tuple) else c for c in result.columns]
    result.columns = [
        c.replace("_<lambda_0>", "_p25").replace("_<lambda_1>", "_p75")
        for c in result.columns
    ]
    return result


def compute_dual_evolution_by_instance(df: pd.DataFrame) -> pd.DataFrame:
    """Per (algorithm, instance, call_bin): median of concentration metrics."""
    agg_cols = [c for c in DUAL_CONCENTRATION_COLS if c in df.columns]
    agg_cols += [c for c in df.columns if c.endswith("_norm")]
    group = ["algorithm", "instance", "call_bin"]
    present_group = [c for c in group if c in df.columns]
    result = (
        df.groupby(present_group)[agg_cols]
        .median()
        .reset_index()
    )
    return result


def compute_stability_summary(df: pd.DataFrame) -> pd.DataFrame:
    """Per (algorithm, instance): mean/std of consecutive-call stability metrics."""
    # Skip first call per run (no previous dual vector)
    grp_cols = ["instance", "algorithm", "seed", "replication"]
    present = [c for c in grp_cols if c in df.columns]
    df = df.copy()
    df["_is_first"] = df.groupby(present)["master_call_id"].transform("min") == df["master_call_id"]
    df_stable = df[~df["_is_first"]]

    stab_cols = [c for c in DUAL_STABILITY_COLS if c in df_stable.columns]
    if not stab_cols:
        print("WARN: no stability columns found; skipping stability summary")
        return pd.DataFrame()

    agg_group = [c for c in ["algorithm", "instance"] if c in df_stable.columns]
    result = (
        df_stable.groupby(agg_group)[stab_cols]
        .agg(["mean", "std", "median"])
        .reset_index()
    )
    result.columns = ["_".join(filter(None, c)) if isinstance(c, tuple) else c
                      for c in result.columns]
    return result


def compute_stability_over_progress(df: pd.DataFrame) -> pd.DataFrame:
    """Per (algorithm, call_bin): median stability metrics (for evolution plot)."""
    stab_cols = [c for c in DUAL_STABILITY_COLS if c in df.columns]
    if not stab_cols:
        return pd.DataFrame()

    grp_cols = ["instance", "algorithm", "seed", "replication"]
    present = [c for c in grp_cols if c in df.columns]
    df = df.copy()
    df["_is_first"] = df.groupby(present)["master_call_id"].transform("min") == df["master_call_id"]
    df_stable = df[~df["_is_first"]]

    result = (
        df_stable.groupby(["algorithm", "call_bin"])[stab_cols]
        .median()
        .reset_index()
    )
    return result


def compute_depot_signal_validation(df: pd.DataFrame) -> pd.DataFrame:
    rows = []
    for (alg, inst), grp in df.groupby(["algorithm", "instance"]):
        row = {"algorithm": alg, "instance": inst, "n_calls": len(grp)}
        if "dual_depot_nonzero_pct" in grp.columns:
            row["active_dual_rate"] = float((grp["dual_depot_nonzero_pct"] > 0).mean())
            row["mean_nonzero_pct"] = float(grp["dual_depot_nonzero_pct"].mean())
        else:
            row["active_dual_rate"] = float("nan")
            row["mean_nonzero_pct"] = float("nan")
        if {"dual_depot_std", "dual_depot_mean"}.issubset(grp.columns):
            denom = grp["dual_depot_mean"].abs() + 1e-9
            row["mean_cv_mu"] = float((grp["dual_depot_std"] / denom).mean())
        else:
            row["mean_cv_mu"] = float("nan")
        if "dual_depot_entropy" in grp.columns:
            row["mean_entropy_mu"] = float(grp["dual_depot_entropy"].mean())
        else:
            row["mean_entropy_mu"] = float("nan")
        if "dual_depot_spearman_prev" in grp.columns:
            row["persistence_spearman_mu"] = float(grp["dual_depot_spearman_prev"].mean())
        else:
            row["persistence_spearman_mu"] = float("nan")
        if "dual_depot_cosine_prev" in grp.columns:
            row["persistence_cosine_mu"] = float(grp["dual_depot_cosine_prev"].mean())
        else:
            row["persistence_cosine_mu"] = float("nan")
        rows.append(row)
    return pd.DataFrame(rows).sort_values(["algorithm", "instance"]).reset_index(drop=True)


def main():
    parser = argparse.ArgumentParser(description="Dual structure analysis for ALNS-SPL")
    parser.add_argument("--dir", required=True, help="results/<run_id> directory")
    parser.add_argument("--bins", type=int, default=10, help="Number of call-progress bins")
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

    print(f"Loading LP events from {events_path}...")
    df = load_lp_events(events_path)

    if df.empty:
        print("No data to analyse. Exiting.")
        sys.exit(0)

    all_numeric = DUAL_CONCENTRATION_COLS + DUAL_STABILITY_COLS + ["master_call_id"]
    df = coerce_numeric(df, all_numeric)

    family_name = args.family or infer_family(df)
    allowed_variants = family_variants(family_name)
    print(f"  Analysis family: {family_name}")

    # Filter to family variants only
    if "algorithm" in df.columns:
        df = df[df["algorithm"].isin(allowed_variants)]
        if df.empty:
            print("WARN: no family LP events found after filtering")
            sys.exit(0)

    print(f"  {len(df)} LP events across algorithms: {sorted(df['algorithm'].unique()) if 'algorithm' in df.columns else '?'}")

    df = call_rank_bins(df, n_bins=args.bins)
    df = add_instance_normalized_dual_columns(df)

    # 1. Dual evolution (concentration over call progress)
    evol = compute_dual_evolution(df)
    out = analysis_dir / "dual_evolution.csv"
    evol.to_csv(out, index=False)
    print(f"Written: {out} ({len(evol)} rows)")

    # 2. Per-instance version (for fig6 per-instance traces)
    evol_inst = compute_dual_evolution_by_instance(df)
    out2 = analysis_dir / "dual_evolution_by_instance.csv"
    evol_inst.to_csv(out2, index=False)
    print(f"Written: {out2} ({len(evol_inst)} rows)")

    # 3. Stability summary per (algorithm, instance)
    stab = compute_stability_summary(df)
    if not stab.empty:
        out3 = analysis_dir / "dual_stability.csv"
        stab.to_csv(out3, index=False)
        print(f"Written: {out3} ({len(stab)} rows)")

    # 4. Stability over call progress
    stab_prog = compute_stability_over_progress(df)
    if not stab_prog.empty:
        out4 = analysis_dir / "dual_stability_progress.csv"
        stab_prog.to_csv(out4, index=False)
        print(f"Written: {out4} ({len(stab_prog)} rows)")

    depot_validation = compute_depot_signal_validation(df)
    out5 = analysis_dir / "dual_depot_signal_validation.csv"
    depot_validation.to_csv(out5, index=False)
    print(f"Written: {out5} ({len(depot_validation)} rows)")

    print("Done.")


if __name__ == "__main__":
    main()
