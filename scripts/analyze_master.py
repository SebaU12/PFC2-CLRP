#!/usr/bin/env python3
"""
Master problem analysis for ALNS-SPL variants.

Reads:
  results/<run_id>/events.csv

Produces:
  analysis/master_analysis.csv
  analysis/master_outcomes.csv
  analysis/master_call_audit.csv
  analysis/warmstart_by_invocation.csv
  analysis/master_future_utility.csv
"""
import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd

ANALYSIS_FAMILIES = {
    "legacy_ablation": ["A1", "A2", "A2R", "A3C", "A3D", "A3CD"],
    "main_ablation": ["A1", "A2", "A2R", "A3C", "A3D-e100", "A3X-RC", "A2-DR-03"],
    "dual_repair": ["A2", "A2-DR-01", "A2-DR-03", "A2-DR-05", "A2-DR-07"],
    "reduced_cost_destroy": ["A2", "A3C", "A3X-RC", "A3X-RC2"],
    "depot_dual": ["A2", "A3D", "A3D*", "A3D-dec", "A3D-e75", "A3D-e100"],
    "eta_sweep": ["A3D-dec", "A3D-e25", "A3D-e50", "A3D-e75", "A3D-e100"],
}
DEFAULT_FAMILY = "legacy_ablation"
RUN_KEY = ["instance", "algorithm", "seed", "replication"]
HORIZONS = [0.5, 1.0, 2.0, 5.0]

RENAME_MAP = {
    "instancia": "instance",
    "algoritmo": "algorithm",
    "semilla": "seed",
    "tipo_evento": "event_type",
}


def load_events(path: Path) -> pd.DataFrame:
    if not path.exists():
        sys.exit(f"ERROR: events file not found at {path}")
    usecols = [
        "instance", "algorithm", "seed", "replication", "elapsed_sec", "event_type", "best_cost",
        "master_call_id", "cost_before_master", "lp_objective", "mip_objective", "decoded_cost",
        "cost_after_local_search", "incumbent_before", "incumbent_after", "reinjected",
        "became_global_best", "accepted_as_current", "master_runtime", "master_wall_time",
        "master_time_budget", "master_objective", "master_bound", "master_gap", "num_columns",
        "num_active_columns", "num_open_depots", "dual_customer_mean", "dual_customer_max",
        "master_call_reason",
    ]
    chunks = []
    interesting_events = {"master_mip", "new_incumbent"}
    for chunk in pd.read_csv(path, chunksize=250_000, usecols=usecols, low_memory=False):
        chunk = chunk.rename(columns={k: v for k, v in RENAME_MAP.items() if k in chunk.columns})
        chunk = chunk[chunk["event_type"].isin(interesting_events)]
        if not chunk.empty:
            chunks.append(chunk)
    if not chunks:
        return pd.DataFrame()
    return pd.concat(chunks, ignore_index=True)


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


def coerce(df: pd.DataFrame) -> pd.DataFrame:
    numeric_cols = [
        "elapsed_sec", "master_call_id", "cost_before_master", "lp_objective", "mip_objective",
        "decoded_cost", "cost_after_local_search", "incumbent_before", "incumbent_after",
        "master_runtime", "master_wall_time", "master_time_budget", "master_objective",
        "master_bound", "master_gap", "num_columns", "num_active_columns", "num_open_depots",
        "best_cost",
    ]
    for col in numeric_cols:
        if col in df.columns:
            df[col] = pd.to_numeric(df[col], errors="coerce")
    for col in ["reinjected", "became_global_best", "accepted_as_current"]:
        if col in df.columns:
            df[col] = df[col].astype(str).str.lower().isin(["true", "1", "yes"])
    return df


def derive_master_flags(mip: pd.DataFrame) -> pd.DataFrame:
    mip = mip.copy()
    eps = 1e-9
    mip["changed_solution"] = (mip["decoded_cost"] - mip["cost_before_master"]).abs() > eps
    mip["improved_current"] = mip["cost_after_local_search"] < mip["cost_before_master"] - eps
    mip["reinserted_flag"] = mip.get("reinjected", False)
    mip["improved_global"] = mip.get("became_global_best", False)
    denom_current = mip["cost_before_master"].replace(0, np.nan)
    denom_best = mip["incumbent_before"].replace(0, np.nan)
    mip["master_gain_raw_pct"] = 100.0 * (mip["cost_before_master"] - mip["mip_objective"]) / denom_current
    mip["master_gain_decoded_pct"] = 100.0 * (mip["cost_before_master"] - mip["decoded_cost"]) / denom_current
    mip["master_gain_validated_pct"] = 100.0 * (mip["cost_before_master"] - mip["cost_after_local_search"]) / denom_current
    mip["G_current"] = mip["master_gain_validated_pct"]
    mip["G_best"] = 100.0 * (mip["incumbent_before"] - mip["cost_after_local_search"]) / denom_best
    mip["D_current_best"] = 100.0 * (mip["cost_before_master"] - mip["incumbent_before"]) / denom_best
    return mip


def aggregate_master_analysis(mip: pd.DataFrame) -> pd.DataFrame:
    rows = []
    for (alg, inst), grp in mip.groupby(["algorithm", "instance"]):
        vals = grp["delta_master_pct"].dropna()
        rows.append({
            "algorithm": alg,
            "instance": inst,
            "n_calls": len(grp),
            "mean_delta_master_pct": float(vals.mean()) if len(vals) else float("nan"),
            "median_delta_pct": float(vals.median()) if len(vals) else float("nan"),
            "reinjection_rate": float(grp["reinjected"].mean()),
            "global_best_rate": float(grp["became_global_best"].mean()),
            "changed_rate": float(grp["changed_solution"].mean()),
            "improved_current_rate": float(grp["improved_current"].mean()),
            "dual_customer_mean_avg": float(grp["dual_customer_mean"].mean()) if "dual_customer_mean" in grp else float("nan"),
            "dual_customer_max_avg": float(grp["dual_customer_max"].mean()) if "dual_customer_max" in grp else float("nan"),
        })
    return pd.DataFrame(rows).sort_values(["algorithm", "instance"]).reset_index(drop=True)


def positive_gain_summary(series: pd.Series) -> dict:
    pos = series.dropna()
    pos = pos[pos > 1e-9]
    if pos.empty:
        return {
            "gain_pos_mean": np.nan,
            "gain_pos_median": np.nan,
            "gain_pos_p75": np.nan,
            "gain_pos_p90": np.nan,
            "gain_pos_max": np.nan,
        }
    return {
        "gain_pos_mean": float(pos.mean()),
        "gain_pos_median": float(pos.median()),
        "gain_pos_p75": float(pos.quantile(0.75)),
        "gain_pos_p90": float(pos.quantile(0.90)),
        "gain_pos_max": float(pos.max()),
    }


def aggregate_master_outcomes(mip: pd.DataFrame) -> pd.DataFrame:
    rows = []
    for alg, grp in mip.groupby("algorithm"):
        changed = grp[grp["changed_solution"]]
        reinj = grp[grp["reinserted_flag"]]
        improved = grp[grp["improved_current"]]
        row = {
            "algorithm": alg,
            "master_calls": len(grp),
            "changed_calls": int(grp["changed_solution"].sum()),
            "improved_current_calls": int(grp["improved_current"].sum()),
            "reinserted_calls": int(grp["reinserted_flag"].sum()),
            "improved_global_calls": int(grp["improved_global"].sum()),
            "changed_rate": float(grp["changed_solution"].mean()),
            "improved_current_rate": float(grp["improved_current"].mean()),
            "reinserted_rate": float(grp["reinserted_flag"].mean()),
            "improved_global_rate": float(grp["improved_global"].mean()),
            "p_improved_current_given_changed": float(changed["improved_current"].mean()) if len(changed) else np.nan,
            "p_global_best_given_reinserted": float(reinj["improved_global"].mean()) if len(reinj) else np.nan,
            "p_global_best_given_improved_current": float(improved["improved_global"].mean()) if len(improved) else np.nan,
            "mean_master_gain_raw_pct": float(grp["master_gain_raw_pct"].mean()),
            "mean_master_gain_decoded_pct": float(grp["master_gain_decoded_pct"].mean()),
            "mean_master_gain_validated_pct": float(grp["master_gain_validated_pct"].mean()),
            "mean_G_current": float(grp["G_current"].mean()),
            "median_G_current": float(grp["G_current"].median()),
            "mean_D_current_best": float(grp["D_current_best"].mean()),
            "median_D_current_best": float(grp["D_current_best"].median()),
            "mean_reinjected_G_best": float(reinj["G_best"].mean()) if len(reinj) else np.nan,
            "median_reinjected_G_best": float(reinj["G_best"].median()) if len(reinj) else np.nan,
            "mean_reinjected_D_current_best": float(reinj["D_current_best"].mean()) if len(reinj) else np.nan,
            "median_reinjected_D_current_best": float(reinj["D_current_best"].median()) if len(reinj) else np.nan,
        }
        row.update(positive_gain_summary(grp["master_gain_validated_pct"]))
        rows.append(row)
    return pd.DataFrame(rows).sort_values("algorithm").reset_index(drop=True)


def compute_warmstart_by_invocation(mip: pd.DataFrame) -> pd.DataFrame:
    key_cols = [c for c in ("instance", "algorithm", "seed", "replication") if c in mip.columns]
    tmp = mip.copy()
    tmp["call_rank"] = tmp.groupby(key_cols)["master_call_id"].rank(method="first").astype(int)
    mip_time_col = "master_wall_time" if "master_wall_time" in tmp.columns else "master_runtime"
    rows = []
    for (alg, rank), grp in tmp.groupby(["algorithm", "call_rank"]):
        rows.append({
            "algorithm": alg,
            "call_rank": int(rank),
            "n_observations": len(grp),
            "mean_lp_time": float(grp["master_runtime"].mean()) if len(grp) else np.nan,
            "mean_mip_time": float(grp[mip_time_col].mean()) if len(grp) else np.nan,
            "mean_pool_size": float(grp["num_columns"].mean()) if len(grp) else np.nan,
        })
    return pd.DataFrame(rows).sort_values(["algorithm", "call_rank"]).reset_index(drop=True)


def build_master_call_audit(mip: pd.DataFrame) -> pd.DataFrame:
    cols = [c for c in [
        "instance", "algorithm", "seed", "replication", "master_call_id", "master_call_reason",
        "cost_before_master", "mip_objective", "decoded_cost", "cost_after_local_search",
        "master_gain_raw_pct", "master_gain_decoded_pct", "master_gain_validated_pct",
        "G_current", "G_best", "D_current_best",
        "changed_solution", "improved_current", "reinserted_flag", "improved_global",
    ] if c in mip.columns]
    audit = mip[cols].copy().rename(columns={
        "reinserted_flag": "reinserted",
        "improved_global": "became_global_best",
    })
    return audit.sort_values([c for c in ["algorithm", "instance", "seed", "replication", "master_call_id"] if c in audit.columns]).reset_index(drop=True)


def build_future_utility(events: pd.DataFrame, mip: pd.DataFrame) -> pd.DataFrame:
    if events.empty or mip.empty:
        return pd.DataFrame()
    event_cols = [c for c in RUN_KEY + ["elapsed_sec", "event_type", "best_cost"] if c in events.columns]
    seq = events[event_cols].copy()
    seq["elapsed_sec"] = pd.to_numeric(seq["elapsed_sec"], errors="coerce")
    seq["best_cost"] = pd.to_numeric(seq["best_cost"], errors="coerce")
    rows = []
    for run_key, g in seq.sort_values(RUN_KEY + ["elapsed_sec"]).groupby(RUN_KEY):
        times = g["elapsed_sec"].to_numpy()
        bests = g["best_cost"].to_numpy()
        run_mip = mip[(mip[RUN_KEY[0]] == run_key[0]) & (mip[RUN_KEY[1]] == run_key[1]) & (mip[RUN_KEY[2]] == run_key[2]) & (mip[RUN_KEY[3]] == run_key[3])]
        run_mip = run_mip[run_mip["reinserted_flag"]].sort_values(["elapsed_sec", "master_call_id"])
        for _, row in run_mip.iterrows():
            base_t = row["elapsed_sec"]
            base_best = row["best_cost"]
            out = {
                "instance": run_key[0],
                "algorithm": run_key[1],
                "seed": run_key[2],
                "replication": run_key[3],
                "master_call_id": row["master_call_id"],
                "immediate_global_best": bool(row["improved_global"]),
            }
            idx = np.searchsorted(times, base_t, side="left")
            for h in HORIZONS:
                j = np.searchsorted(times, base_t + h, side="right")
                future_min = np.min(bests[idx:j]) if j > idx else base_best
                out[f"future_gain_{str(h).replace('.', '_')}s_pct"] = 100.0 * (base_best - future_min) / max(1.0, abs(base_best))
                out[f"future_improves_{str(h).replace('.', '_')}s"] = future_min < base_best - 1e-9
            rows.append(out)
    if not rows:
        return pd.DataFrame()
    fut = pd.DataFrame(rows)
    summary_rows = []
    for (alg, immediate), grp in fut.groupby(["algorithm", "immediate_global_best"]):
        item = {
            "algorithm": alg,
            "immediate_global_best": immediate,
            "n_reinjections": len(grp),
        }
        for h in HORIZONS:
            tag = str(h).replace('.', '_')
            gain_col = f"future_gain_{tag}s_pct"
            imp_col = f"future_improves_{tag}s"
            item[f"mean_future_gain_{tag}s_pct"] = float(grp[gain_col].mean())
            item[f"median_future_gain_{tag}s_pct"] = float(grp[gain_col].median())
            item[f"p_future_improves_{tag}s"] = float(grp[imp_col].mean())
        summary_rows.append(item)
    return pd.DataFrame(summary_rows).sort_values(["algorithm", "immediate_global_best"]).reset_index(drop=True)


def main():
    parser = argparse.ArgumentParser(description="Master analysis for ALNS-SPL")
    parser.add_argument("--events", required=True, help="Path to events.csv")
    parser.add_argument("--out-dir", default="analysis")
    parser.add_argument("--family", default=None)
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    print(f"Loading events from: {args.events}")
    events = coerce(load_events(Path(args.events)))
    if events.empty:
        print("No events to analyze. Exiting.")
        return

    family_name = args.family or infer_family(events)
    allowed_variants = family_variants(family_name)
    print(f"  Analysis family: {family_name}")

    if "algorithm" in events.columns:
        events = events[events["algorithm"].isin(allowed_variants)].copy()

    mip = events[events["event_type"] == "master_mip"].copy()
    if mip.empty:
        print("No master_mip events to analyze. Exiting.")
        return

    valid_mask = (
        (mip["decoded_cost"] > 0)
        & (mip["cost_before_master"] > 0)
        & ((mip["mip_objective"] > 0) | (mip["master_objective"] > 0))
    )
    dropped = int((~valid_mask).sum())
    if dropped > 0:
        print(f"  Filtering {dropped} spurious master_mip events before analysis")
    mip = mip[valid_mask].copy()
    if mip.empty:
        print("WARN: no valid enriched master_mip events remain after filtering; skipping CSV-based master analysis")
        return
    mip["delta_master_pct"] = 100.0 * (mip["cost_before_master"] - mip["decoded_cost"]) / mip["cost_before_master"].replace(0, np.nan)
    mip["delta_post_ls_pct"] = 100.0 * (mip["cost_before_master"] - mip["cost_after_local_search"]) / mip["cost_before_master"].replace(0, np.nan)
    mip["delta_inc_pct"] = 100.0 * (mip["incumbent_before"] - mip["incumbent_after"]) / mip["incumbent_before"].replace(0, np.nan)
    mip = derive_master_flags(mip)
    print(f"  master_mip events: {len(mip)}, algorithms: {sorted(mip['algorithm'].unique())}")

    master_df = aggregate_master_analysis(mip)
    master_df.to_csv(out_dir / "master_analysis.csv", index=False, float_format="%.6f")

    outcomes_df = aggregate_master_outcomes(mip)
    outcomes_df.to_csv(out_dir / "master_outcomes.csv", index=False, float_format="%.6f")

    audit_df = build_master_call_audit(mip)
    audit_df.to_csv(out_dir / "master_call_audit.csv", index=False, float_format="%.6f")

    ws_df = compute_warmstart_by_invocation(mip)
    ws_df.to_csv(out_dir / "warmstart_by_invocation.csv", index=False, float_format="%.6f")

    future_df = build_future_utility(events, mip)
    if not future_df.empty:
        future_df.to_csv(out_dir / "master_future_utility.csv", index=False, float_format="%.6f")

    print(f"Written: {out_dir / 'master_analysis.csv'} ({len(master_df)} rows)")
    print(f"Written: {out_dir / 'master_outcomes.csv'} ({len(outcomes_df)} rows)")
    print(f"Written: {out_dir / 'master_call_audit.csv'} ({len(audit_df)} rows)")
    print(f"Written: {out_dir / 'warmstart_by_invocation.csv'} ({len(ws_df)} rows)")
    if not future_df.empty:
        print(f"Written: {out_dir / 'master_future_utility.csv'} ({len(future_df)} rows)")


if __name__ == "__main__":
    main()
