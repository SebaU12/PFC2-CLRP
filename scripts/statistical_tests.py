#!/usr/bin/env python3
"""
Statistical testing for ALNS-SPL ablation study.

Reads analysis/ablation_deltas.csv (produced by analyze_ablation.py) and runs:
  - Family A: Wilcoxon signed-rank tests for each variant vs. A0
  - Family B: Wilcoxon signed-rank tests for each consecutive ablation step

Applies Holm-Bonferroni correction within each family.
Computes effect sizes r = Z / sqrt(N).

Writes:
  analysis/statistical_tests.csv
"""
import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd
from scipy import stats
from statsmodels.stats.multitest import multipletests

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
            ("A2R", "A3X-RC"),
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
}

DEFAULT_FAMILY = "legacy_ablation"
DEFAULT_TIE_EPS = 1e-6
BOOTSTRAP_B = 2000


# ---------------------------------------------------------------------------
# Wilcoxon helper
# ---------------------------------------------------------------------------

def bootstrap_ci_median(values: np.ndarray, b: int = BOOTSTRAP_B) -> tuple[float, float]:
    vals = values[~np.isnan(values)]
    if len(vals) == 0:
        return float("nan"), float("nan")
    rng = np.random.default_rng(0)
    meds = np.array([np.median(rng.choice(vals, size=len(vals), replace=True)) for _ in range(b)])
    return float(np.quantile(meds, 0.025)), float(np.quantile(meds, 0.975))


def hodges_lehmann(values: np.ndarray) -> float:
    vals = values[~np.isnan(values)]
    if len(vals) == 0:
        return float("nan")
    pairwise = []
    for i in range(len(vals)):
        for j in range(i, len(vals)):
            pairwise.append((vals[i] + vals[j]) / 2.0)
    return float(np.median(pairwise)) if pairwise else float("nan")


def run_wilcoxon(differences: np.ndarray, tie_epsilon: float = DEFAULT_TIE_EPS) -> dict:
    """
    One-sided Wilcoxon signed-rank test: H1 = differences < 0 (improvement).
    Returns dict with W_stat, Z_stat, p_raw, N, effect_r.

    Effect size is the rank-biserial correlation:
        r_rb = (W_plus - W_minus) / (W_plus + W_minus)

    where W_plus is the Wilcoxon signed-rank statistic returned by scipy
    for the one-sided test, and W_minus is the complement over the sum of ranks.
    """
    d = differences[~np.isnan(differences)]
    ties = int(np.sum(np.abs(d) <= tie_epsilon))
    d = d[np.abs(d) > tie_epsilon]
    n_nonzero = len(d)
    sign_p = float("nan")
    if n_nonzero > 0:
        negatives = int(np.sum(d < 0))
        sign_p = float(stats.binomtest(negatives, n_nonzero, p=0.5, alternative="two-sided").pvalue)

    ci_low, ci_high = bootstrap_ci_median(differences)
    hl = hodges_lehmann(differences)

    if n_nonzero < 3:
        return {
            "W_stat": float("nan"),
            "Z_stat": float("nan"),
            "p_raw": float("nan"),
            "N": n_nonzero,
            "N_ties": ties,
            "effect_r": float("nan"),
            "sign_test_p": sign_p,
            "hl_estimate": hl,
            "median_ci_low": ci_low,
            "median_ci_high": ci_high,
        }

    result = stats.wilcoxon(d, alternative="less", zero_method="wilcox")
    w_stat = float(result.statistic)
    p_raw = float(result.pvalue)

    # Z approximation: scipy >= 1.7 exposes zstatistic; fall back to manual
    if hasattr(result, "zstatistic"):
        z_stat = float(result.zstatistic)
    else:
        # manual normal approximation
        n = n_nonzero
        mu_w = n * (n + 1) / 4.0
        sigma_w = np.sqrt(n * (n + 1) * (2 * n + 1) / 24.0)
        z_stat = (w_stat - mu_w) / sigma_w if sigma_w > 0 else 0.0

    total_rank_sum = n_nonzero * (n_nonzero + 1) / 2.0
    w_plus = w_stat
    w_minus = total_rank_sum - w_plus
    effect_r = (w_plus - w_minus) / total_rank_sum if total_rank_sum > 0 else float("nan")

    return {
        "W_stat": w_stat,
        "Z_stat": z_stat,
        "p_raw": p_raw,
        "N": n_nonzero,
        "N_ties": ties,
        "effect_r": effect_r,
        "sign_test_p": sign_p,
        "hl_estimate": hl,
        "median_ci_low": ci_low,
        "median_ci_high": ci_high,
    }


def effect_class(r: float, n_nonzero: int) -> str:
    if np.isnan(r):
        return "na"
    if n_nonzero < 5:
        return "insufficient_nonzero"
    ar = abs(r)
    if ar < 0.10:
        return "negligible"
    if ar < 0.30:
        return "small"
    if ar < 0.50:
        return "medium"
    return "large"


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


# ---------------------------------------------------------------------------
# Loading
# ---------------------------------------------------------------------------

def load_deltas(path: Path) -> pd.DataFrame:
    if not path.exists():
        sys.exit(f"ERROR: deltas file not found at {path}")
    df = pd.read_csv(path)
    required = {"instance", "algorithm", "seed", "delta_incremental"}
    missing = required - set(df.columns)
    if missing:
        sys.exit(f"ERROR: ablation_deltas.csv missing columns: {missing}")
    return df


# ---------------------------------------------------------------------------
# Aggregation
# ---------------------------------------------------------------------------

def aggregate_per_instance(df: pd.DataFrame, delta_col: str) -> pd.DataFrame:
    """Median of delta_col over seeds per (instance, algorithm)."""
    return (
        df.groupby(["instance", "algorithm"])[delta_col]
        .median()
        .reset_index()
        .rename(columns={delta_col: "delta_median"})
    )


def run_friedman(df: pd.DataFrame, variants: list[str]) -> pd.DataFrame:
    agg = aggregate_per_instance(df, "delta_vs_baseline")
    pivot = agg.pivot(index="instance", columns="algorithm", values="delta_median")
    keep = [v for v in variants if v in pivot.columns]
    pivot = pivot[keep].dropna()
    if len(keep) < 3 or pivot.empty:
        return pd.DataFrame([{
            "family": "friedman",
            "n_instances": int(len(pivot)),
            "n_variants": int(len(keep)),
            "statistic": float("nan"),
            "p_raw": float("nan"),
        }])
    stat, p = stats.friedmanchisquare(*[pivot[c].values for c in keep])
    ranks = pivot.rank(axis=1, method="average", ascending=True)
    mean_ranks = ranks.mean(axis=0)
    rows = [{
        "family": "friedman",
        "n_instances": int(len(pivot)),
        "n_variants": int(len(keep)),
        "statistic": float(stat),
        "p_raw": float(p),
        "variant": alg,
        "mean_rank": float(mean_ranks[alg]),
    } for alg in keep]
    return pd.DataFrame(rows)


# ---------------------------------------------------------------------------
# Test families
# ---------------------------------------------------------------------------

def run_family_a(df: pd.DataFrame, variants: list[str], baseline: str, tie_epsilon: float) -> list[dict]:
    """Family A: each variant vs. baseline, using delta_vs_baseline."""
    agg = aggregate_per_instance(df, "delta_vs_baseline")
    comparisons = [a for a in variants if a != baseline and a in df["algorithm"].unique()]
    if "MA|PM" in df["algorithm"].unique() and "MA|PM" not in comparisons:
        comparisons.append("MA|PM")

    rows = []
    for alg in comparisons:
        sub = agg[agg["algorithm"] == alg]["delta_median"].dropna().values
        median_delta = float(np.nanmedian(sub)) if len(sub) > 0 else float("nan")
        res = run_wilcoxon(sub, tie_epsilon=tie_epsilon)
        rows.append(
            {
                "family": "vs_A0",
                "comparison": f"{alg} vs {baseline}",
                "variant": alg,
                "median_delta_pct": median_delta,
                **res,
            }
        )
    return rows


def run_family_b(df: pd.DataFrame, incremental_pairs: list[tuple[str, str]], tie_epsilon: float) -> list[dict]:
    """Family B: configured paired comparisons, using delta_incremental."""
    agg = aggregate_per_instance(df, "delta_incremental")
    rows = []
    for pred, succ in incremental_pairs:
        if succ not in df["algorithm"].unique():
            continue
        sub = agg[agg["algorithm"] == succ]["delta_median"].dropna().values
        median_delta = float(np.nanmedian(sub)) if len(sub) > 0 else float("nan")
        res = run_wilcoxon(sub, tie_epsilon=tie_epsilon)
        rows.append(
            {
                "family": "incremental",
                "comparison": f"{pred}→{succ}",
                "variant": succ,
                "median_delta_pct": median_delta,
                **res,
            }
        )
    return rows


# ---------------------------------------------------------------------------
# Holm correction
# ---------------------------------------------------------------------------

def apply_holm(family_rows: list[dict]) -> list[dict]:
    """Add p_adjusted and significant_005 to a list of test result dicts."""
    valid = [(i, r) for i, r in enumerate(family_rows) if not np.isnan(r["p_raw"])]
    if not valid:
        for r in family_rows:
            r["p_adjusted"] = float("nan")
            r["significant_005"] = False
        return family_rows

    idxs, valid_rows = zip(*valid)
    p_raws = np.array([r["p_raw"] for r in valid_rows])
    reject, p_adj, _, _ = multipletests(p_raws, method="holm")

    for r in family_rows:
        r["p_adjusted"] = float("nan")
        r["significant_005"] = False

    for (orig_idx, _), p_a, sig in zip(valid, p_adj, reject):
        family_rows[orig_idx]["p_adjusted"] = float(p_a)
        family_rows[orig_idx]["significant_005"] = bool(sig)

    return family_rows


# ---------------------------------------------------------------------------
# Output
# ---------------------------------------------------------------------------

def build_output(rows: list[dict]) -> pd.DataFrame:
    records = []
    for r in rows:
        records.append(
            {
                "family": r["family"],
                "comparison": r["comparison"],
                "median_delta_pct": r.get("median_delta_pct", float("nan")),
                "n_pairs": r["N"],
                "W_stat": r["W_stat"],
                "Z_stat": r["Z_stat"],
                "p_raw": r["p_raw"],
                "p_adjusted": r.get("p_adjusted", float("nan")),
                "significant_005": r.get("significant_005", False),
                "effect_r": r["effect_r"],
                "effect_class": effect_class(r["effect_r"], int(r.get("N", 0))),
                "direction": "improvement" if r.get("Z_stat", 0) < 0 else "no_improvement",
                "low_power": r["N"] < 15,
                "n_ties": r.get("N_ties", 0),
                "sign_test_p": r.get("sign_test_p", float("nan")),
                "hl_estimate": r.get("hl_estimate", float("nan")),
                "median_ci_low": r.get("median_ci_low", float("nan")),
                "median_ci_high": r.get("median_ci_high", float("nan")),
            }
        )
    return pd.DataFrame(records)


def print_summary(df: pd.DataFrame) -> None:
    print("\n" + "=" * 90)
    print(f"{'Comparison':<22} {'Family':<13} {'N':>4} {'W':>10} {'Z':>7} {'p_raw':>8} "
          f"{'p_adj':>8} {'sig':>4} {'r':>6} {'class':<8} {'low_pwr'}")
    print("-" * 90)
    for _, row in df.iterrows():
        sig_marker = "*" if row["significant_005"] else " "
        lp = "!" if row["low_power"] else " "
        print(
            f"{row['comparison']:<22} {row['family']:<13} {row['n_pairs']:>4} "
            f"{row['W_stat']:>10.1f} {row['Z_stat']:>7.3f} {row['p_raw']:>8.4f} "
            f"{row['p_adjusted']:>8.4f} {sig_marker:>4} {row['effect_r']:>6.3f} "
            f"{row['effect_class']:<8} {lp}"
        )
    print("=" * 90)
    print("* = significant at alpha=0.05 (Holm-adjusted)    ! = low power (N<15)")


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main():
    parser = argparse.ArgumentParser(description="Statistical tests for ablation study")
    parser.add_argument(
        "--deltas",
        default="analysis/ablation_deltas.csv",
        help="Path to ablation_deltas.csv",
    )
    parser.add_argument(
        "--out-dir", default="analysis", help="Output directory"
    )
    parser.add_argument(
        "--family",
        default=None,
        help="Analysis family preset. If omitted, inferred from ablation_deltas.csv",
    )
    parser.add_argument(
        "--tie-epsilon",
        type=float,
        default=DEFAULT_TIE_EPS,
        help="Absolute tolerance under which paired deltas are treated as ties",
    )
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    print(f"Loading deltas from: {args.deltas}")
    df = load_deltas(Path(args.deltas))
    print(f"  Rows: {len(df)}, instances: {df['instance'].nunique()}, "
          f"algorithms: {sorted(df['algorithm'].unique())}")

    family_name = args.family or infer_family(df)
    spec = family_spec(family_name)
    variants = [v for v in spec["variants"] if v in set(df["algorithm"].unique())]
    baseline = spec["baseline"]
    incremental_pairs = [pair for pair in spec["incremental_pairs"] if pair[1] in variants]
    if baseline not in set(df["algorithm"].unique()):
        sys.exit(f"ERROR: baseline '{baseline}' not present in deltas for family '{family_name}'")
    if "delta_vs_baseline" not in df.columns:
        if baseline == "A0" and "delta_vs_A0" in df.columns:
            df = df.copy()
            df["delta_vs_baseline"] = df["delta_vs_A0"]
        else:
            sys.exit("ERROR: ablation_deltas.csv missing 'delta_vs_baseline'")
    print(f"  Analysis family: {family_name}")
    print(f"  Baseline: {baseline}")
    print(f"  Variants considered: {variants}")

    # --- Family A: each variant vs. configured baseline ---
    rows_a = run_family_a(df, variants, baseline, args.tie_epsilon)
    rows_a = apply_holm(rows_a)

    # --- Family B: configured pair comparisons ---
    rows_b = run_family_b(df, incremental_pairs, args.tie_epsilon)
    rows_b = apply_holm(rows_b)

    all_rows = rows_a + rows_b
    out_df = build_output(all_rows)
    friedman_df = run_friedman(df, variants)

    # --- write output ---
    out_path = out_dir / "statistical_tests.csv"
    out_df.to_csv(out_path, index=False, float_format="%.6f")
    print(f"\nWritten: {out_path} ({len(out_df)} rows)")

    friedman_path = out_dir / "friedman_tests.csv"
    friedman_df.to_csv(friedman_path, index=False, float_format="%.6f")
    print(f"Written: {friedman_path} ({len(friedman_df)} rows)")

    print_summary(out_df)

    # --- sanity checks ---
    adj = out_df["p_adjusted"].dropna().sort_values()
    raw_sorted = out_df.loc[out_df["p_adjusted"].notna()].sort_values("p_raw")["p_adjusted"]
    if not (raw_sorted.diff().dropna() >= -1e-10).all():
        print("WARN: Holm-adjusted p-values are not monotone non-decreasing — check results")
    else:
        print("CHECK: Holm p-values monotone non-decreasing ✓")

    sig_on_adjusted = out_df.loc[out_df["significant_005"], "p_adjusted"]
    if len(sig_on_adjusted) > 0 and (sig_on_adjusted > 0.05 + 1e-9).any():
        print("WARN: significant_005=True but p_adjusted > 0.05 found — logic error")
    else:
        print("CHECK: significant_005 reflects adjusted p-values ✓")


if __name__ == "__main__":
    main()
