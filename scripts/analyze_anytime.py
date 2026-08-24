#!/usr/bin/env python3
"""
Anytime convergence analysis and Time-To-Target (TTT) computation.

Reads:
  results/<run_id>/events.csv
  data/reference/bks.csv

Produces:
  analysis/convergence_profiles.csv  -- mean±std RPD at each checkpoint time per algorithm
  analysis/ttt_table.csv             -- TTT stats + success rates per (algorithm, delta)
  analysis/ttt_raw.csv               -- raw per-(instance, algorithm, seed) TTT values
"""
import argparse
import sys
from pathlib import Path
from typing import Optional

import numpy as np
import pandas as pd

NOMINAL_TIMES = [1, 5, 10, 30, 60, 120, 300]
TTT_DELTAS = [1.0, 0.5, 0.1]
SR_TARGETS = [30]  # only the actual time limit is meaningful

RENAME_MAP = {
    "instancia": "instance",
    "algoritmo": "algorithm",
    "semilla": "seed",
    "tipo_evento": "event_type",
}


def load_events(path: Path) -> pd.DataFrame:
    if not path.exists():
        sys.exit(f"ERROR: events file not found at {path}")
    chunks = []
    usecols = ["instance", "algorithm", "seed", "event_type", "elapsed_sec", "best_cost"]
    for chunk in pd.read_csv(path, chunksize=250_000, usecols=usecols, low_memory=False):
        chunk = chunk.rename(columns={k: v for k, v in RENAME_MAP.items() if k in chunk.columns})
        required = {"instance", "algorithm", "event_type"}
        missing = required - set(chunk.columns)
        if missing:
            sys.exit(f"ERROR: events.csv missing columns: {missing}")
        chunk = chunk[chunk["event_type"].isin(["checkpoint", "new_incumbent"])]
        if not chunk.empty:
            chunks.append(chunk)
    if not chunks:
        return pd.DataFrame(columns=["instance", "algorithm", "seed", "event_type", "elapsed_sec", "best_cost"])
    return pd.concat(chunks, ignore_index=True)


def load_bks(path: Path) -> dict:
    if not path.exists():
        print(f"WARN: BKS file not found at {path}; will fall back to campaign best-found")
        return {}
    df = pd.read_csv(path)
    name_col = next((c for c in ("instance", "filename", df.columns[0]) if c in df.columns), df.columns[0])
    val_col = next((c for c in ("bks", "BKS", df.columns[1]) if c in df.columns), df.columns[1])
    return {str(k): float(v) for k, v in zip(df[name_col], pd.to_numeric(df[val_col], errors="coerce")) if pd.notna(v)}


def attach_bks(df: pd.DataFrame, bks_map: dict) -> pd.DataFrame:
    df = df.copy()
    df["_key"] = df["instance"].astype(str).apply(lambda x: Path(x).name)
    df["bks"] = df["_key"].map(bks_map)
    if df["bks"].isna().any() and "best_cost" in df.columns:
        best_found = df.groupby("instance")["best_cost"].min()
        mask = df["bks"].isna()
        df.loc[mask, "bks"] = df.loc[mask, "instance"].map(best_found)
    df.drop(columns=["_key"], inplace=True)
    return df


def snap_to_nominal(t: float) -> Optional[float]:
    for nominal in NOMINAL_TIMES:
        if abs(t - nominal) / nominal <= 0.05:
            return float(nominal)
    return None


def compute_convergence_profiles(ckpt: pd.DataFrame) -> pd.DataFrame:
    """
    Compute paired deviation wrt A0 at each checkpoint:
      delta_a0_t = 100 * (z_alg(t) - z_A0(t)) / z_A0(t)
    Then aggregate using median and IQR-compatible quartiles.
    """
    if "seed" not in ckpt.columns:
      ckpt = ckpt.copy()
      ckpt["seed"] = 0

    pivot = ckpt.pivot_table(
        index=["instance", "seed", "checkpoint_time"],
        columns="algorithm",
        values="best_cost",
        aggfunc="first",
    )

    rows = []
    if "A0" not in pivot.columns:
        return pd.DataFrame(columns=[
            "algorithm", "checkpoint_time", "median_delta_a0", "p25_delta_a0", "p75_delta_a0", "n_runs"
        ])

    for alg in pivot.columns:
        if alg == "A0":
            vals_df = pivot[["A0"]].copy()
            vals_df["delta_a0_t"] = 0.0
        else:
            vals_df = pivot[["A0", alg]].dropna().copy()
            vals_df["delta_a0_t"] = 100.0 * (vals_df[alg] - vals_df["A0"]) / vals_df["A0"]

        for t, grp in vals_df.groupby(level="checkpoint_time"):
            vals = grp["delta_a0_t"].dropna()
            rows.append({
                "algorithm": alg,
                "checkpoint_time": t,
                "median_delta_a0": float(vals.median()) if len(vals) else float("nan"),
                "p25_delta_a0": float(vals.quantile(0.25)) if len(vals) else float("nan"),
                "p75_delta_a0": float(vals.quantile(0.75)) if len(vals) else float("nan"),
                "n_runs": len(vals),
            })

    return pd.DataFrame(rows).sort_values(["algorithm", "checkpoint_time"]).reset_index(drop=True)


def compute_convergence_raw(ckpt: pd.DataFrame) -> pd.DataFrame:
    if "seed" not in ckpt.columns:
        ckpt = ckpt.copy()
        ckpt["seed"] = 0

    pivot = ckpt.pivot_table(
        index=["instance", "seed", "checkpoint_time"],
        columns="algorithm",
        values="best_cost",
        aggfunc="first",
    )
    if "A0" not in pivot.columns:
        return pd.DataFrame(columns=["instance", "seed", "checkpoint_time", "algorithm", "z_alg_t", "z_a0_t", "delta_a0_t"])

    rows = []
    for alg in pivot.columns:
        vals_df = pivot[["A0"]].copy() if alg == "A0" else pivot[["A0", alg]].dropna().copy()
        vals_df["z_alg_t"] = vals_df["A0"] if alg == "A0" else vals_df[alg]
        vals_df["z_a0_t"] = vals_df["A0"]
        vals_df["delta_a0_t"] = 0.0 if alg == "A0" else 100.0 * (vals_df[alg] - vals_df["A0"]) / vals_df["A0"]
        for (inst, seed, t), row in vals_df.iterrows():
            rows.append({
                "instance": inst,
                "seed": seed,
                "checkpoint_time": t,
                "algorithm": alg,
                "z_alg_t": float(row["z_alg_t"]),
                "z_a0_t": float(row["z_a0_t"]),
                "delta_a0_t": float(row["delta_a0_t"]),
            })
    return pd.DataFrame(rows).sort_values(["algorithm", "instance", "seed", "checkpoint_time"]).reset_index(drop=True)


def compute_convergence_by_instance(raw: pd.DataFrame) -> pd.DataFrame:
    if raw.empty:
        return pd.DataFrame(columns=["instance", "algorithm", "checkpoint_time", "median_delta_a0", "p25_delta_a0", "p75_delta_a0", "n_seeds"])
    rows = []
    for (inst, alg, t), grp in raw.groupby(["instance", "algorithm", "checkpoint_time"]):
        vals = grp["delta_a0_t"].dropna()
        rows.append({
            "instance": inst,
            "algorithm": alg,
            "checkpoint_time": t,
            "median_delta_a0": float(vals.median()) if len(vals) else float("nan"),
            "p25_delta_a0": float(vals.quantile(0.25)) if len(vals) else float("nan"),
            "p75_delta_a0": float(vals.quantile(0.75)) if len(vals) else float("nan"),
            "n_seeds": len(vals),
        })
    return pd.DataFrame(rows).sort_values(["algorithm", "instance", "checkpoint_time"]).reset_index(drop=True)


def compute_delta_consistency_audit(raw: pd.DataFrame, summary_path: Path) -> pd.DataFrame:
    if raw.empty or not summary_path.exists():
        return pd.DataFrame(columns=[
            "instance", "seed", "algorithm", "z_A0_30", "z_alg_30", "delta_manual_30", "delta_fig1_final", "delta_fig2_final", "abs_diff_fig1_vs_fig2"
        ])
    summary = pd.read_csv(summary_path).rename(columns={"instancia": "instance", "algoritmo": "algorithm", "costo_final": "best_cost"})
    final_t = raw["checkpoint_time"].max()
    raw_final = raw[raw["checkpoint_time"] == final_t].copy()
    summary_sub = summary[["instance", "algorithm", "seed", "best_cost"]].copy()
    merged = raw_final.merge(summary_sub, on=["instance", "algorithm", "seed"], how="left")
    merged["delta_manual_30"] = 100.0 * (merged["z_alg_t"] - merged["z_a0_t"]) / merged["z_a0_t"]
    merged["delta_fig1_final"] = 100.0 * (merged["best_cost"] - merged["z_a0_t"]) / merged["z_a0_t"]
    merged["delta_fig2_final"] = merged["delta_a0_t"]
    merged["abs_diff_fig1_vs_fig2"] = (merged["delta_fig1_final"] - merged["delta_fig2_final"]).abs()
    merged = merged.rename(columns={"z_a0_t": "z_A0_30", "z_alg_t": "z_alg_30"})
    return merged[["instance", "seed", "algorithm", "z_A0_30", "z_alg_30", "delta_manual_30", "delta_fig1_final", "delta_fig2_final", "abs_diff_fig1_vs_fig2"]]


def _ttt_col(delta: float) -> str:
    return f"ttt_{str(delta).replace('.', '_')}pct"


def compute_ttt_raw(incumb: pd.DataFrame, exp_bks: dict) -> pd.DataFrame:
    """
    exp_bks: {instance_name: best_cost_across_all_runs}
    Target = (1 + delta/100) * exp_bks[instance]  (experimental best, not historical BKS).
    Censored runs get NaN — no artificial time assigned.
    """
    if "seed" not in incumb.columns:
        incumb = incumb.copy()
        incumb["seed"] = 0

    rows = []
    for (inst, alg, seed), grp in incumb.groupby(["instance", "algorithm", "seed"]):
        grp = grp.sort_values("elapsed_sec")
        bks_exp = exp_bks.get(str(inst), float("nan"))
        row: dict = {"instance": inst, "algorithm": alg, "seed": seed, "bks_exp": bks_exp}
        for delta in TTT_DELTAS:
            if np.isnan(bks_exp):
                row[_ttt_col(delta)] = float("nan")
                continue
            target = bks_exp * (1.0 + delta / 100.0)
            reached = grp[grp["best_cost"] <= target]
            row[_ttt_col(delta)] = float(reached["elapsed_sec"].iloc[0]) if not reached.empty else float("nan")
        rows.append(row)
    return pd.DataFrame(rows)


def compute_ttt_table(ttt_raw: pd.DataFrame) -> pd.DataFrame:
    """
    Reports TTT statistics only among successful runs.
    success_rate_30s = fraction that reached target within the 30s time limit.
    All ttt_* columns are conditioned on success (censored runs excluded).
    """
    rows = []
    for alg, grp in ttt_raw.groupby("algorithm"):
        for delta in TTT_DELTAS:
            col = _ttt_col(delta)
            if col not in grp.columns:
                continue
            total = len(grp)
            successful = grp[col].dropna()
            n_success = len(successful)
            n_censored = total - n_success
            row: dict = {
                "algorithm": alg,
                "delta_pct": delta,
                "total_runs": total,
                "successful_runs": n_success,
                "censored_runs": n_censored,
                "success_rate_30s": n_success / total if total > 0 else float("nan"),
                "mean_ttt_success": float(successful.mean()) if n_success > 0 else float("nan"),
                "median_ttt_success": float(successful.median()) if n_success > 0 else float("nan"),
                "p25_ttt_success": float(successful.quantile(0.25)) if n_success > 0 else float("nan"),
                "p75_ttt_success": float(successful.quantile(0.75)) if n_success > 0 else float("nan"),
            }
            rows.append(row)
    return pd.DataFrame(rows)


def main():
    parser = argparse.ArgumentParser(description="Anytime convergence and TTT analysis")
    parser.add_argument("--events", required=True, help="Path to events.csv")
    parser.add_argument("--bks", default="data/reference/bks.csv")
    parser.add_argument("--out-dir", default="analysis")
    parser.add_argument("--summary", default=None, help="Optional path to summary.csv for final-time audit")
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    print(f"Loading events from: {args.events}")
    df = load_events(Path(args.events))
    print(f"  Rows: {len(df)}, event types: {sorted(df['event_type'].unique())}")

    bks_map = load_bks(Path(args.bks))
    print(f"  BKS entries: {len(bks_map)}")

    # ── Convergence profiles from checkpoint events ──────────────────────────
    ckpt = df[df["event_type"] == "checkpoint"].copy()
    if ckpt.empty:
        print("WARN: no checkpoint events found; skipping convergence profiles")
    else:
        ckpt = attach_bks(ckpt, bks_map)
        for col in ("elapsed_sec", "best_cost"):
            if col in ckpt.columns:
                ckpt[col] = pd.to_numeric(ckpt[col], errors="coerce")
        ckpt["checkpoint_time"] = ckpt["elapsed_sec"].apply(snap_to_nominal)
        ckpt = ckpt[ckpt["checkpoint_time"].notna()]
        ckpt["rpd"] = 100.0 * (ckpt["best_cost"] - ckpt["bks"]) / ckpt["bks"].replace(0, float("nan"))
        raw_profiles = compute_convergence_raw(ckpt)
        out_profiles_raw = out_dir / "convergence_delta_a0_raw.csv"
        raw_profiles.to_csv(out_profiles_raw, index=False, float_format="%.6f")
        print(f"Written: {out_profiles_raw} ({len(raw_profiles)} rows)")

        by_instance_profiles = compute_convergence_by_instance(raw_profiles)
        out_profiles_inst = out_dir / "convergence_delta_a0_by_instance.csv"
        by_instance_profiles.to_csv(out_profiles_inst, index=False, float_format="%.6f")
        print(f"Written: {out_profiles_inst} ({len(by_instance_profiles)} rows)")

        profiles = compute_convergence_profiles(ckpt)
        out_profiles = out_dir / "convergence_delta_a0.csv"
        profiles.to_csv(out_profiles, index=False, float_format="%.6f")
        print(f"Written: {out_profiles} ({len(profiles)} rows)")

        summary_path = Path(args.summary) if args.summary else Path(args.events).resolve().parent / "summary.csv"
        audit = compute_delta_consistency_audit(raw_profiles, summary_path)
        out_audit = out_dir / "audit_delta_consistency.csv"
        audit.to_csv(out_audit, index=False, float_format="%.6f")
        print(f"Written: {out_audit} ({len(audit)} rows)")

    # ── TTT from new_incumbent events ─────────────────────────────────────────
    incumb = df[df["event_type"] == "new_incumbent"].copy()
    if incumb.empty:
        print("WARN: no new_incumbent events found; skipping TTT computation")
        return

    incumb = attach_bks(incumb, bks_map)
    for col in ("elapsed_sec", "best_cost"):
        if col in incumb.columns:
            incumb[col] = pd.to_numeric(incumb[col], errors="coerce")

    # experimental BKS = best cost found across ALL variants and seeds per instance
    exp_bks = (
        incumb.groupby("instance")["best_cost"].min()
        .to_dict()
    )
    exp_bks = {str(k): float(v) for k, v in exp_bks.items()}
    print(f"  Experimental BKS computed for {len(exp_bks)} instances")

    ttt_raw = compute_ttt_raw(incumb, exp_bks)
    out_raw = out_dir / "ttt_raw.csv"
    ttt_raw.to_csv(out_raw, index=False, float_format="%.6f")
    print(f"Written: {out_raw} ({len(ttt_raw)} rows)")

    ttt_table = compute_ttt_table(ttt_raw)
    out_table = out_dir / "ttt_table.csv"
    ttt_table.to_csv(out_table, index=False, float_format="%.6f")
    print(f"Written: {out_table} ({len(ttt_table)} rows)")

    # ── Sanity check: SR monotone in delta (easier target → higher SR) ────────
    ok = True
    for alg, grp in ttt_table.groupby("algorithm"):
        sr_by_delta = {
            float(row["delta_pct"]): float(row["success_rate_30s"])
            for _, row in grp.iterrows()
        }
        s1  = sr_by_delta.get(1.0,  float("nan"))
        s05 = sr_by_delta.get(0.5,  float("nan"))
        s01 = sr_by_delta.get(0.1,  float("nan"))
        if not any(np.isnan(v) for v in (s1, s05, s01)):
            if s1 < s01 - 1e-9:
                print(f"WARN: SR monotonicity violation for {alg}: SR(1%)={s1:.3f} < SR(0.1%)={s01:.3f}")
                ok = False
    if ok:
        print("CHECK: SR monotonicity across deltas ✓")


if __name__ == "__main__":
    main()
