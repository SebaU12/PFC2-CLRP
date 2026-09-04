#!/usr/bin/env python3
"""
Paired ablation analysis for ALNS-SPL experiments.

Reads results/<run_id>/summary.csv and data/reference/bks.csv,
computes cost-based paired deltas, aggregate statistics, and W/T/L counts,
then writes:
  analysis/ablation_table.csv    — per-(instance, algorithm) aggregates
  analysis/ablation_deltas.csv   — per-(instance, algorithm, seed) paired deltas
  analysis/ablation_summary.csv  — global mean/median RPD per algorithm
  analysis/ablation_by_size.csv  — aggregates grouped by instance size
"""
import argparse
import re
import sys
from pathlib import Path

import numpy as np
import pandas as pd

ANALYSIS_FAMILIES = {
    "legacy_ablation": {
        "variants": ["A0", "A1", "A2", "A2R", "A3C", "A3D", "A3CD"],
        "baseline": "A0",
        "incremental_pairs": [
            ("A0", "A1"),
            ("A1", "A2"),
            ("A2", "A2R"),
            ("A2R", "A3C"),
            ("A2R", "A3D"),
            ("A2R", "A3CD"),
        ],
    },
    "main_ablation": {
        "variants": ["A0", "A1", "A2", "A2R", "A3C", "A3D-e100", "A3X-RC", "A2-DR-03", "MA|PM"],
        "baseline": "A0",
        "incremental_pairs": [
            ("A0", "A1"),
            ("A1", "A2"),
            ("A2", "A2R"),
            ("A2R", "A3C"),
            ("A2R", "A3D-e100"),
            ("A3C", "A3X-RC"),
            ("A2", "A2-DR-03"),
        ],
    },
    "eta_sweep": {
        "variants": ["A3D-dec", "A3D-e25", "A3D-e50", "A3D-e75", "A3D-e100"],
        "baseline": "A3D-dec",
        "incremental_pairs": [
            ("A3D-dec", "A3D-e25"),
            ("A3D-dec", "A3D-e50"),
            ("A3D-dec", "A3D-e75"),
            ("A3D-dec", "A3D-e100"),
        ],
    },
    "dual_repair": {
        "variants": ["A2", "A2-DR-01", "A2-DR-03", "A2-DR-05", "A2-DR-07"],
        "baseline": "A2",
        "incremental_pairs": [
            ("A2", "A2-DR-01"),
            ("A2", "A2-DR-03"),
            ("A2", "A2-DR-05"),
            ("A2", "A2-DR-07"),
        ],
    },
    "reduced_cost_destroy": {
        "variants": ["A2", "A3C", "A3X-RC", "A3X-RC2"],
        "baseline": "A2",
        "incremental_pairs": [
            ("A3C", "A3X-RC"),
            ("A3X-RC", "A3X-RC2"),
            ("A2", "A3X-RC"),
            ("A2", "A3X-RC2"),
        ],
    },
    "depot_dual": {
        "variants": ["A3D", "A3D*", "A3D-dec", "A3D-e75", "A3D-e100", "A2"],
        "baseline": "A2",
        "incremental_pairs": [
            ("A3D", "A3D*"),
            ("A3D", "A3D-dec"),
            ("A3D-dec", "A3D-e75"),
            ("A3D-dec", "A3D-e100"),
            ("A2", "A3D-e100"),
        ],
    },
    "smoke_metrics_1h": {
        "variants": ["A3D-e100", "A3D-EMA", "A3D-CTX"],
        "baseline": "A3D-e100",
        "incremental_pairs": [
            ("A3D-e100", "A3D-EMA"),
            ("A3D-e100", "A3D-CTX"),
        ],
    },
}

DEFAULT_FAMILY = "legacy_ablation"

EPS_REL = 1e-6


def infer_family(df: pd.DataFrame) -> str:
    present = set(df["algorithm"].astype(str).unique())
    scored = []
    for name, spec in ANALYSIS_FAMILIES.items():
        variants = set(spec["variants"])
        overlap = len(present & variants)
        if overlap > 0:
            scored.append((overlap, len(variants), name))
    if not scored:
        return DEFAULT_FAMILY
    scored.sort(key=lambda item: (item[0], -item[1]), reverse=True)
    return scored[0][2]


def family_spec(name: str) -> dict:
    if name not in ANALYSIS_FAMILIES:
        valid = ", ".join(sorted(ANALYSIS_FAMILIES.keys()))
        sys.exit(f"ERROR: unknown family '{name}'. Valid values: {valid}")
    return ANALYSIS_FAMILIES[name]


def instance_n(name: str) -> int:
    """Extract client count from instance filename (e.g. coord100-10-1.dat → 100)."""
    m = re.match(r"coord(\d+)", Path(name).name)
    return int(m.group(1)) if m else 0


def size_group(n: int) -> str:
    if n <= 50:
        return "small"
    if n <= 100:
        return "medium"
    return "large"


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------

def percentile(series: pd.Series, p: float) -> float:
    return float(np.percentile(series.dropna(), p)) if len(series.dropna()) > 0 else float("nan")


def compute_rpd(cost: float, bks: float) -> float:
    if bks <= 0:
        return float("nan")
    return 100.0 * (cost - bks) / bks


def wtl(delta_series: pd.Series) -> tuple[int, int, int]:
    """Wins/Ties/Losses: negative delta = win (variant better than A0)."""
    w = int((delta_series < -EPS_REL).sum())
    t = int((delta_series.abs() <= EPS_REL).sum())
    l = int((delta_series > EPS_REL).sum())
    return w, t, l


# ---------------------------------------------------------------------------
# loading
# ---------------------------------------------------------------------------

def load_summary(run_id: str, results_dir: Path) -> pd.DataFrame:
    path = results_dir / run_id / "summary.csv"
    if not path.exists():
        sys.exit(f"ERROR: summary.csv not found at {path}")
    df = pd.read_csv(path)
    # normalise column names (Spanish → common aliases)
    rename = {
        "instancia": "instance",
        "algoritmo": "algorithm",
        "costo_final": "best_cost",
        "gap_bks_pct": "rpd_reported",
        "bks": "bks_embedded",
    }
    df = df.rename(columns={k: v for k, v in rename.items() if k in df.columns})
    required = {"instance", "algorithm", "seed", "best_cost"}
    missing = required - set(df.columns)
    if missing:
        sys.exit(f"ERROR: summary.csv missing required columns: {missing}")
    return df


def load_bks(bks_path: Path) -> dict[str, float]:
    if not bks_path.exists():
        return {}
    df = pd.read_csv(bks_path)
    col_file = "archivo" if "archivo" in df.columns else df.columns[0]
    col_bks = "bks" if "bks" in df.columns else df.columns[1]
    return dict(zip(df[col_file].astype(str), df[col_bks].astype(float)))


# ---------------------------------------------------------------------------
# RPD resolution
# ---------------------------------------------------------------------------

def resolve_bks(df: pd.DataFrame, bks_map: dict[str, float]) -> pd.DataFrame:
    """
    Attach bks and bks_source columns.
    Priority: (1) bks.csv lookup, (2) embedded bks column, (3) best-in-campaign.
    """
    df = df.copy()

    def _bks_for_instance(inst_df: pd.DataFrame) -> tuple[float, str]:
        name = inst_df["instance"].iloc[0]
        if name in bks_map:
            return bks_map[name], "bks_csv"
        if "bks_embedded" in inst_df.columns:
            v = inst_df["bks_embedded"].dropna()
            if len(v) > 0 and v.iloc[0] > 0:
                return float(v.iloc[0]), "embedded"
        best = inst_df["best_cost"].min()
        return float(best), "campaign"

    records = []
    for inst, gdf in df.groupby("instance", sort=False):
        bks_val, bks_src = _bks_for_instance(gdf)
        for idx in gdf.index:
            records.append({"_idx": idx, "bks": bks_val, "bks_source": bks_src})
    meta = pd.DataFrame(records).set_index("_idx")
    df = df.join(meta)
    return df


def compute_rpd_column(df: pd.DataFrame) -> pd.DataFrame:
    df = df.copy()
    df["rpd"] = df.apply(lambda r: compute_rpd(r["best_cost"], r["bks"]), axis=1)

    # flag discrepancies against pre-computed rpd if available
    if "rpd_reported" in df.columns:
        discrepancy = (df["rpd"] - df["rpd_reported"]).abs()
        n_bad = int((discrepancy > 1e-4).sum())
        if n_bad > 0:
            print(f"WARN: {n_bad} rows have |rpd_recomputed - rpd_reported| > 1e-4")

    return df


# ---------------------------------------------------------------------------
# delta computation
# ---------------------------------------------------------------------------

def compute_deltas(df: pd.DataFrame, variants: list[str], baseline: str,
                   incremental_pairs: list[tuple[str, str]]) -> pd.DataFrame:
    """
    For each (instance, seed), compute deltas against a configurable baseline and
    a configurable predecessor map.
    """
    incremental_pred = {succ: pred for pred, succ in incremental_pairs}
    pivot_cost = df.pivot_table(
        index=["instance", "seed"], columns="algorithm", values="best_cost", aggfunc="first"
    )
    pivot_rpd = df.pivot_table(
        index=["instance", "seed"], columns="algorithm", values="rpd", aggfunc="first"
    )

    result_rows = []
    for alg in variants:
        if alg not in pivot_cost.columns:
            continue
        for key in pivot_cost.index:
            inst, seed = key
            row_cost = pivot_cost.loc[key]
            row_rpd = pivot_rpd.loc[key]

            cost_val = float(row_cost.get(alg, float("nan")))
            cost_base = float(row_cost.get(baseline, float("nan")))
            rpd_val  = float(row_rpd.get(alg, float("nan")))

            if cost_base > 0 and not np.isnan(cost_val):
                delta_vs_base = 100.0 * (cost_val - cost_base) / cost_base
            else:
                delta_vs_base = float("nan")

            pred = incremental_pred.get(alg)
            if pred is None:
                delta_inc = float("nan")
            else:
                cost_pred = float(row_cost.get(pred, float("nan")))
                if cost_pred > 0 and not np.isnan(cost_val):
                    delta_inc = 100.0 * (cost_val - cost_pred) / cost_pred
                else:
                    delta_inc = float("nan")

            n = instance_n(inst)
            result_rows.append({
                "instance": inst,
                "algorithm": alg,
                "seed": seed,
                "rpd": rpd_val,
                "baseline": baseline,
                "delta_vs_baseline": delta_vs_base,
                "delta_vs_A0": delta_vs_base if baseline == "A0" else float("nan"),
                "delta_incremental": delta_inc,
                "n_clients": n,
                "size_group": size_group(n),
            })

    if "MA|PM" in pivot_cost.columns and "MA|PM" not in variants:
        for key in pivot_cost.index:
            inst, seed = key
            row_cost = pivot_cost.loc[key]
            row_rpd = pivot_rpd.loc[key]
            cost_val = float(row_cost.get("MA|PM", float("nan")))
            cost_base = float(row_cost.get(baseline, float("nan")))
            rpd_val  = float(row_rpd.get("MA|PM", float("nan")))
            n = instance_n(inst)
            delta_vs_base = 100.0 * (cost_val - cost_base) / cost_base if cost_base > 0 and not np.isnan(cost_val) else float("nan")
            result_rows.append({
                "instance": inst,
                "algorithm": "MA|PM",
                "seed": seed,
                "rpd": rpd_val,
                "baseline": baseline,
                "delta_vs_baseline": delta_vs_base,
                "delta_vs_A0": delta_vs_base if baseline == "A0" else float("nan"),
                "delta_incremental": float("nan"),
                "n_clients": n,
                "size_group": size_group(n),
            })

    return pd.DataFrame(result_rows)


# ---------------------------------------------------------------------------
# aggregate statistics
# ---------------------------------------------------------------------------

def compute_ablation_table(df: pd.DataFrame, deltas: pd.DataFrame, baseline: str) -> pd.DataFrame:
    """Per-(instance, algorithm) aggregate stats + W/T/L vs baseline."""
    size_meta = deltas[["instance", "n_clients", "size_group"]].drop_duplicates("instance")
    size_map = size_meta.set_index("instance")[["n_clients", "size_group"]].to_dict("index")

    rows = []
    for (inst, alg), gdf in df.groupby(["instance", "algorithm"]):
        rpd_vals = gdf["rpd"].dropna()
        d_gdf = deltas[(deltas["instance"] == inst) & (deltas["algorithm"] == alg)][
            "delta_vs_baseline"
        ].dropna()
        w, t, l = wtl(d_gdf)
        meta = size_map.get(inst, {"n_clients": 0, "size_group": "unknown"})
        rows.append(
            {
                "instance": inst,
                "algorithm": alg,
                "n_clients": meta["n_clients"],
                "size_group": meta["size_group"],
                "n_seeds": len(rpd_vals),
                "mean_rpd": float(rpd_vals.mean()) if len(rpd_vals) else float("nan"),
                "median_rpd": float(rpd_vals.median()) if len(rpd_vals) else float("nan"),
                "std_rpd": float(rpd_vals.std(ddof=1)) if len(rpd_vals) > 1 else 0.0,
                "iqr_rpd": percentile(rpd_vals, 75) - percentile(rpd_vals, 25),
                "p10_rpd": percentile(rpd_vals, 10),
                "p90_rpd": percentile(rpd_vals, 90),
                "wins": w,
                "ties": t,
                "losses": l,
            }
        )
    return pd.DataFrame(rows)


def compute_ablation_by_size(deltas: pd.DataFrame, variants: list[str], baseline: str) -> pd.DataFrame:
    """Per-(size_group, algorithm) aggregate: median delta vs baseline, W/T/L, n_instances."""
    rows = []
    alg_order = variants + (["MA|PM"] if "MA|PM" in deltas["algorithm"].unique() and "MA|PM" not in variants else [])
    present_algs = [a for a in alg_order if a in deltas["algorithm"].unique()]
    for sg, sg_df in deltas.groupby("size_group"):
        for alg in present_algs:
            sub = sg_df[sg_df["algorithm"] == alg]["delta_vs_baseline"].dropna()
            w, t, l = wtl(sub)
            rows.append({
                "size_group": sg,
                "algorithm": alg,
                "n_instances": sg_df[sg_df["algorithm"] == alg]["instance"].nunique(),
                "baseline": baseline,
                "median_delta_vs_baseline": float(sub.median()) if len(sub) else float("nan"),
                "mean_delta_vs_baseline": float(sub.mean()) if len(sub) else float("nan"),
                "p25_delta_vs_baseline": float(sub.quantile(0.25)) if len(sub) else float("nan"),
                "p75_delta_vs_baseline": float(sub.quantile(0.75)) if len(sub) else float("nan"),
                "wins": w,
                "ties": t,
                "losses": l,
            })
    return pd.DataFrame(rows)


def compute_ablation_summary(table: pd.DataFrame, variants: list[str]) -> pd.DataFrame:
    """Global (across all instances) mean/median RPD per algorithm."""
    rows = []
    alg_order = variants + (["MA|PM"] if "MA|PM" in table["algorithm"].unique() and "MA|PM" not in variants else [])
    present = [a for a in alg_order if a in table["algorithm"].unique()]
    for alg in present:
        gdf = table[table["algorithm"] == alg]
        rows.append(
            {
                "algorithm": alg,
                "n_instances": len(gdf),
                "global_mean_rpd": float(gdf["mean_rpd"].mean()),
                "global_median_rpd": float(gdf["median_rpd"].median()),
                "total_wins": int(gdf["wins"].sum()),
                "total_ties": int(gdf["ties"].sum()),
                "total_losses": int(gdf["losses"].sum()),
            }
        )
    return pd.DataFrame(rows)


def compute_wtl_by_instance(df: pd.DataFrame, variants: list[str], baseline: str) -> pd.DataFrame:
    """W/T/L against baseline after aggregating seeds per instance (mean cost over seeds)."""
    cost_mean = (
        df.groupby(["instance", "algorithm"]) ["best_cost"]
        .mean()
        .reset_index()
    )
    pivot = cost_mean.pivot(index="instance", columns="algorithm", values="best_cost")
    rows = []
    compare_variants = [a for a in variants if a != baseline and a in pivot.columns]
    if "MA|PM" in pivot.columns and "MA|PM" not in compare_variants:
        compare_variants.append("MA|PM")
    for alg in compare_variants:
        wins = ties = losses = 0
        for inst, row in pivot.iterrows():
            if baseline not in row.index or pd.isna(row.get(baseline)) or pd.isna(row.get(alg)):
                continue
            delta = 100.0 * (row.get(alg) - row.get(baseline)) / row.get(baseline)
            if delta < -EPS_REL:
                wins += 1
            elif delta > EPS_REL:
                losses += 1
            else:
                ties += 1
        rows.append({
            "algorithm": alg,
            "n_instances": wins + ties + losses,
            "wins_instances": wins,
            "ties_instances": ties,
            "losses_instances": losses,
        })
    return pd.DataFrame(rows)


def compute_deltas_by_instance(deltas: pd.DataFrame) -> pd.DataFrame:
    rows = []
    for (inst, alg), grp in deltas.groupby(["instance", "algorithm"]):
        vals = grp["delta_vs_baseline"].dropna()
        if vals.empty:
            continue
        rows.append({
            "instance": inst,
            "algorithm": alg,
            "baseline": grp["baseline"].iloc[0],
            "n_clients": grp["n_clients"].iloc[0],
            "size_group": grp["size_group"].iloc[0],
            "n_seeds": len(vals),
            "median_delta_vs_baseline": float(vals.median()),
            "mean_delta_vs_baseline": float(vals.mean()),
            "p25_delta_vs_baseline": float(vals.quantile(0.25)),
            "p75_delta_vs_baseline": float(vals.quantile(0.75)),
        })
    return pd.DataFrame(rows)


def compute_final_delta_audit(deltas: pd.DataFrame, convergence_raw_path: Path) -> pd.DataFrame:
    if not convergence_raw_path.exists():
        return pd.DataFrame(columns=[
            "instance", "seed", "algorithm", "z_A0_30", "z_alg_30",
            "delta_manual_30", "delta_fig1_final", "delta_fig2_final",
            "abs_diff_fig1_vs_fig2"
        ])
    raw = pd.read_csv(convergence_raw_path)
    if raw.empty:
        return pd.DataFrame()
    final_t = raw["checkpoint_time"].max()
    raw_final = raw[raw["checkpoint_time"] == final_t].copy()
    merged = raw_final.merge(
        deltas[["instance", "seed", "algorithm", "delta_vs_baseline"]],
        on=["instance", "seed", "algorithm"],
        how="left",
    )
    merged["delta_manual_30"] = 100.0 * (merged["z_alg_t"] - merged["z_a0_t"]) / merged["z_a0_t"]
    merged["delta_fig1_final"] = merged["delta_vs_baseline"]
    merged["delta_fig2_final"] = merged["delta_a0_t"]
    merged["abs_diff_fig1_vs_fig2"] = (merged["delta_fig1_final"] - merged["delta_fig2_final"]).abs()
    merged = merged.rename(columns={"z_a0_t": "z_A0_30", "z_alg_t": "z_alg_30"})
    return merged[[
        "instance", "seed", "algorithm", "z_A0_30", "z_alg_30",
        "delta_manual_30", "delta_fig1_final", "delta_fig2_final",
        "abs_diff_fig1_vs_fig2"
    ]]


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------

def main():
    parser = argparse.ArgumentParser(description="Paired ablation analysis")
    parser.add_argument("--run-id", required=True, help="Run ID (subdirectory under results/)")
    parser.add_argument("--results-dir", default="results", help="Root results directory")
    parser.add_argument("--bks", default="data/reference/bks.csv", help="BKS reference CSV")
    parser.add_argument("--out-dir", default="analysis", help="Output directory")
    parser.add_argument(
        "--family",
        default=None,
        help="Analysis family preset. If omitted, inferred from summary.csv variants.",
    )
    args = parser.parse_args()

    results_dir = Path(args.results_dir)
    bks_path = Path(args.bks)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    # --- load ---
    print(f"Loading summary from: {results_dir / args.run_id / 'summary.csv'}")
    df = load_summary(args.run_id, results_dir)
    print(f"  Rows: {len(df)}, algorithms: {sorted(df['algorithm'].unique())}")

    family_name = args.family or infer_family(df)
    spec = family_spec(family_name)
    variants = [v for v in spec["variants"] if v in set(df["algorithm"].unique())]
    baseline = spec["baseline"]
    incremental_pairs = [pair for pair in spec["incremental_pairs"] if pair[1] in variants]
    if baseline not in set(df["algorithm"].unique()):
        sys.exit(f"ERROR: baseline '{baseline}' not present in run data for family '{family_name}'")
    print(f"  Analysis family: {family_name}")
    print(f"  Baseline: {baseline}")
    print(f"  Variants considered: {variants}")

    bks_map = load_bks(bks_path)
    print(f"  BKS entries loaded: {len(bks_map)}")

    # --- resolve BKS and compute RPD ---
    df = resolve_bks(df, bks_map)
    df = compute_rpd_column(df)

    bks_sources = df[["instance", "bks_source"]].drop_duplicates()
    campaign_fallbacks = bks_sources[bks_sources["bks_source"] == "campaign"]
    if len(campaign_fallbacks) > 0:
        print(f"  WARNING: {len(campaign_fallbacks)} instances use campaign best as BKS:")
        for inst in campaign_fallbacks["instance"].tolist()[:10]:
            print(f"    {inst}")

    # --- compute deltas ---
    deltas = compute_deltas(df, variants, baseline, incremental_pairs)
    print(f"  Delta rows: {len(deltas)}")

    # --- aggregate table ---
    table = compute_ablation_table(df, deltas, baseline)
    summary = compute_ablation_summary(table, variants)
    by_size = compute_ablation_by_size(deltas, variants, baseline)
    wtl_instances = compute_wtl_by_instance(df, variants, baseline)

    pair_rows = []
    for pred, succ in incremental_pairs:
        sub = deltas[deltas["algorithm"] == succ]["delta_incremental"].dropna()
        w, t, l = wtl(sub)
        pair_rows.append({
            "predecessor": pred,
            "successor": succ,
            "n_runs": len(sub),
            "mean_delta_pct": float(sub.mean()) if len(sub) else float("nan"),
            "median_delta_pct": float(sub.median()) if len(sub) else float("nan"),
            "wins": w,
            "ties": t,
            "losses": l,
        })
    family_summary = pd.DataFrame(pair_rows)
    deltas_by_instance = compute_deltas_by_instance(deltas)
    audit = compute_final_delta_audit(deltas, results_dir / args.run_id / "analysis" / "convergence_delta_a0_raw.csv")

    # --- write outputs ---
    table_path = out_dir / "ablation_table.csv"
    deltas_path = out_dir / "ablation_deltas.csv"
    summary_path = out_dir / "ablation_summary.csv"
    by_size_path = out_dir / "ablation_by_size.csv"
    wtl_instances_path = out_dir / "ablation_wtl_instances.csv"
    family_summary_path = out_dir / "family_summary.csv"
    deltas_by_instance_path = out_dir / "ablation_deltas_by_instance.csv"
    audit_path = out_dir / "audit_delta_consistency.csv"

    table.to_csv(table_path, index=False, float_format="%.6f")
    deltas.to_csv(deltas_path, index=False, float_format="%.6f")
    summary.to_csv(summary_path, index=False, float_format="%.6f")
    by_size.to_csv(by_size_path, index=False, float_format="%.6f")
    wtl_instances.to_csv(wtl_instances_path, index=False, float_format="%.6f")
    family_summary.to_csv(family_summary_path, index=False, float_format="%.6f")
    deltas_by_instance.to_csv(deltas_by_instance_path, index=False, float_format="%.6f")
    audit.to_csv(audit_path, index=False, float_format="%.6f")

    print(f"\nOutputs written:")
    print(f"  {table_path}   ({len(table)} rows)")
    print(f"  {deltas_path}  ({len(deltas)} rows)")
    print(f"  {summary_path} ({len(summary)} rows)")
    print(f"  {by_size_path} ({len(by_size)} rows)")
    print(f"  {wtl_instances_path} ({len(wtl_instances)} rows)")
    print(f"  {family_summary_path} ({len(family_summary)} rows)")
    print(f"  {deltas_by_instance_path} ({len(deltas_by_instance)} rows)")
    print(f"  {audit_path} ({len(audit)} rows)")

    # --- print summary table ---
    print("\nGlobal ablation summary:")
    print(
        summary.to_string(
            index=False,
            float_format=lambda x: f"{x:8.3f}",
        )
    )


if __name__ == "__main__":
    main()
