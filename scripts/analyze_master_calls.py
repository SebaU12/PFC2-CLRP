#!/usr/bin/env python3
"""Analyze master_calls stored in runs/*.json.

This complements the CSV-based pipeline when events.csv is incomplete or when
the richer per-master-call structure is needed.

Produces:
  analysis/master_calls_detailed.csv
  analysis/master_trigger_summary.csv
  analysis/master_trigger_by_size.csv
  analysis/master_snapshot_pool_summary.csv
  analysis/master_recombination_summary.csv
  analysis/master_dual_slack_summary.csv
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from collections import Counter, defaultdict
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
DEFAULT_FAMILY = "main_ablation"
EVENT_WINDOW_EPS = 1e-3


def infer_family(algorithms: set[str]) -> str:
    scored = []
    for name, variants in ANALYSIS_FAMILIES.items():
        overlap = len(algorithms & set(variants))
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


def entropy_from_weights(weights: list[float]) -> float:
    arr = np.array([abs(x) for x in weights], dtype=float)
    total = arr.sum()
    if total <= 0:
        return 0.0
    p = arr / total
    p = p[p > 0]
    return float(-(p * np.log(p)).sum())


def summarize_customer_duals(customer_duals: list[float]) -> dict[str, float]:
    vals = np.array(customer_duals[1:] if len(customer_duals) > 1 else customer_duals, dtype=float)
    if vals.size == 0:
        return {
            "customer_dual_abs_mean": 0.0,
            "customer_dual_abs_max": 0.0,
            "customer_dual_nonzero_pct": 0.0,
            "customer_dual_entropy": 0.0,
        }
    abs_vals = np.abs(vals)
    return {
        "customer_dual_abs_mean": float(abs_vals.mean()),
        "customer_dual_abs_max": float(abs_vals.max()),
        "customer_dual_nonzero_pct": float((abs_vals > 1e-12).mean() * 100.0),
        "customer_dual_entropy": entropy_from_weights(customer_duals[1:] if len(customer_duals) > 1 else customer_duals),
    }


def summarize_depot_duals(depot_duals: list[dict]) -> dict[str, float]:
    duals = np.array([abs(float(d.get("dual", 0.0))) for d in depot_duals], dtype=float)
    slacks = np.array([float(d.get("slack", 0.0)) for d in depot_duals], dtype=float)
    if duals.size == 0:
        return {
            "depot_dual_count": 0,
            "depot_dual_abs_mean": 0.0,
            "depot_dual_abs_max": 0.0,
            "depot_dual_nonzero_pct": 0.0,
            "depot_dual_entropy": 0.0,
            "depot_slack_mean": 0.0,
            "depot_slack_min": 0.0,
            "depot_tight_rate": 0.0,
            "depot_negative_slack_rate": 0.0,
        }
    return {
        "depot_dual_count": int(duals.size),
        "depot_dual_abs_mean": float(duals.mean()),
        "depot_dual_abs_max": float(duals.max()),
        "depot_dual_nonzero_pct": float((duals > 1e-12).mean() * 100.0),
        "depot_dual_entropy": entropy_from_weights(duals.tolist()),
        "depot_slack_mean": float(slacks.mean()),
        "depot_slack_min": float(slacks.min()),
        "depot_tight_rate": float((np.abs(slacks) <= 1e-9).mean()),
        "depot_negative_slack_rate": float((slacks < -1e-9).mean()),
    }


def summarize_selected_routes(routes: list[dict]) -> dict[str, float]:
    if not routes:
        return {
            "selected_routes_negative_rc_rate": 0.0,
            "selected_routes_mean_rc": 0.0,
            "selected_routes_min_rc": 0.0,
            "selected_routes_max_rc": 0.0,
            "selected_routes_mean_observations": 0.0,
            "selected_routes_mean_parent_count": 0.0,
            "selected_routes_max_parent_count": 0.0,
            "selected_source_initial_route_rate": 0.0,
            "selected_source_alns_route_rate": 0.0,
            "selected_source_master_route_rate": 0.0,
            "selected_mixed_source_route_rate": 0.0,
        }
    rc = np.array([float(r.get("reduced_cost", 0.0)) for r in routes], dtype=float)
    obs = np.array([float(r.get("observations", 0.0)) for r in routes], dtype=float)
    parent = np.array([float(r.get("parent_state_count", 0.0)) for r in routes], dtype=float)
    src_initial = np.array([int(r.get("source_initial_count", 0)) > 0 for r in routes], dtype=float)
    src_alns = np.array([int(r.get("source_alns_count", 0)) > 0 for r in routes], dtype=float)
    src_master = np.array([int(r.get("source_master_count", 0)) > 0 for r in routes], dtype=float)
    mixed = ((src_initial + src_alns + src_master) >= 2).astype(float)
    return {
        "selected_routes_negative_rc_rate": float((rc < -1e-12).mean()),
        "selected_routes_mean_rc": float(rc.mean()),
        "selected_routes_min_rc": float(rc.min()),
        "selected_routes_max_rc": float(rc.max()),
        "selected_routes_mean_observations": float(obs.mean()),
        "selected_routes_mean_parent_count": float(parent.mean()),
        "selected_routes_max_parent_count": float(parent.max()),
        "selected_source_initial_route_rate": float(src_initial.mean()),
        "selected_source_alns_route_rate": float(src_alns.mean()),
        "selected_source_master_route_rate": float(src_master.mean()),
        "selected_mixed_source_route_rate": float(mixed.mean()),
    }


def build_event_lookup(events: list[dict]) -> dict[tuple[int, int], list[dict]]:
    by_iter: dict[int, list[dict]] = defaultdict(list)
    for ev in events:
        by_iter[int(ev.get("iteration", 0))].append(ev)
    lookup: dict[tuple[int, int], list[dict]] = {}
    for iteration, evs in by_iter.items():
        evs.sort(key=lambda e: (float(e.get("elapsed_sec", 0.0)), str(e.get("event_type", ""))))
        for idx, ev in enumerate(evs):
            lookup[(iteration, idx)] = evs
    return lookup


def match_call_events(master_call: dict, events: list[dict]) -> list[dict]:
    iteration = int(master_call.get("iteration", 0))
    elapsed = float(master_call.get("elapsed_sec", 0.0))
    matched = []
    for ev in events:
        if int(ev.get("iteration", 0)) != iteration:
            continue
        if abs(float(ev.get("elapsed_sec", 0.0)) - elapsed) <= EVENT_WINDOW_EPS:
            matched.append(ev)
    return matched


def extract_rows(run_dir: Path, allowed_algorithms: set[str], snapshot_cap: int) -> list[dict]:
    rows = []
    for path in sorted((run_dir / "runs").glob("*.json")):
        if path.name.endswith("__solution.json"):
            continue
        with path.open("r", encoding="utf-8") as fh:
            data = json.load(fh)
        algorithm = str(data.get("algoritmo", ""))
        if algorithm not in allowed_algorithms:
            continue
        events = data.get("eventos", [])
        master_calls = data.get("master_calls", [])
        n = int(data.get("n", 0))
        m = int(data.get("m", 0))
        for call_rank, mc in enumerate(master_calls, start=1):
            matched_events = match_call_events(mc, events)
            event_types = Counter(str(ev.get("event_type", "")) for ev in matched_events)
            row = {
                "instance": data.get("instancia", ""),
                "algorithm": algorithm,
                "seed": int(data.get("seed", 0)),
                "replication": int(data.get("replication", 0)),
                "n": n,
                "m": m,
                "run_id": data.get("run_id", ""),
                "master_call_id": int(mc.get("master_call_id", call_rank)),
                "call_rank": call_rank,
                "iteration": int(mc.get("iteration", 0)),
                "elapsed_sec": float(mc.get("elapsed_sec", 0.0)),
                "final_pass": bool(mc.get("final_pass", False)),
                "reason": str(mc.get("reason", "")),
                "pool_unique_routes": int(mc.get("pool_unique_routes", 0)),
                "pool_total_observations": int(mc.get("pool_total_observations", 0)),
                "pool_distinct_parent_states": int(mc.get("pool_distinct_parent_states", 0)),
                "pool_duplicate_rate": float(mc.get("pool_duplicate_rate", 0.0)),
                "selected_route_count": int(mc.get("selected_route_count", 0)),
                "selected_parent_state_count": int(mc.get("selected_parent_state_count", 0)),
                "selected_multi_parent_route_rate": float(mc.get("selected_multi_parent_route_rate", 0.0)),
                "selected_reused_route_rate": float(mc.get("selected_reused_route_rate", 0.0)),
                "snapshot_cap_nominal": snapshot_cap,
            }
            pool_unique = row["pool_unique_routes"]
            snapshot_nominal = min(snapshot_cap, pool_unique) if pool_unique > 0 else 0
            row["snapshot_nominal_selected_routes"] = snapshot_nominal
            row["snapshot_nominal_pool_discarded_pct"] = (
                100.0 * max(pool_unique - snapshot_nominal, 0) / pool_unique if pool_unique > 0 else 0.0
            )
            row["pool_reuse_factor"] = (
                row["pool_total_observations"] / pool_unique if pool_unique > 0 else 0.0
            )

            customer_summary = summarize_customer_duals(mc.get("customer_duals", []))
            depot_summary = summarize_depot_duals(mc.get("depot_duals", []))
            route_summary = summarize_selected_routes(mc.get("selected_routes", []))
            row.update(customer_summary)
            row.update(depot_summary)
            row.update(route_summary)

            row["event_has_master_lp"] = int(event_types.get("master_lp", 0) > 0)
            row["event_has_master_mip"] = int(event_types.get("master_mip", 0) > 0)
            row["event_has_dual_update"] = int(event_types.get("dual_update", 0) > 0)
            row["event_has_reinjection"] = int(event_types.get("reinjection", 0) > 0)
            row["event_has_reheat"] = int(event_types.get("reheat", 0) > 0)
            row["event_has_new_incumbent"] = int(event_types.get("new_incumbent", 0) > 0)
            row["trigger_useful_immediate"] = int(
                row["event_has_reinjection"] or row["event_has_new_incumbent"]
            )
            row["selected_routes_per_parent_state"] = (
                row["selected_route_count"] / row["selected_parent_state_count"]
                if row["selected_parent_state_count"] > 0 else 0.0
            )
            rows.append(row)
    return rows


def write_outputs(df: pd.DataFrame, analysis_dir: Path) -> None:
    detailed = analysis_dir / "master_calls_detailed.csv"
    df.to_csv(detailed, index=False, float_format="%.6f")

    trigger_cols = [
        "event_has_reinjection", "event_has_new_incumbent", "event_has_reheat", "event_has_dual_update",
        "trigger_useful_immediate", "selected_route_count", "selected_parent_state_count",
        "selected_multi_parent_route_rate", "selected_reused_route_rate",
        "snapshot_nominal_pool_discarded_pct", "pool_unique_routes", "pool_duplicate_rate",
    ]
    trig = df.groupby(["algorithm", "reason"])[trigger_cols].mean().reset_index()
    trig["n_calls"] = df.groupby(["algorithm", "reason"]).size().values
    trig.to_csv(analysis_dir / "master_trigger_summary.csv", index=False, float_format="%.6f")

    trig_size = df.groupby(["algorithm", "n", "m", "reason"])[trigger_cols].mean().reset_index()
    trig_size["n_calls"] = df.groupby(["algorithm", "n", "m", "reason"]).size().values
    trig_size.to_csv(analysis_dir / "master_trigger_by_size.csv", index=False, float_format="%.6f")

    snapshot_cols = [
        "pool_unique_routes", "pool_total_observations", "pool_distinct_parent_states", "pool_duplicate_rate",
        "pool_reuse_factor", "snapshot_cap_nominal", "snapshot_nominal_selected_routes",
        "snapshot_nominal_pool_discarded_pct", "selected_route_count",
    ]
    snap = df.groupby(["algorithm", "n", "m"])[snapshot_cols].mean().reset_index()
    snap.to_csv(analysis_dir / "master_snapshot_pool_summary.csv", index=False, float_format="%.6f")

    recomb_cols = [
        "selected_route_count", "selected_parent_state_count", "selected_multi_parent_route_rate",
        "selected_reused_route_rate", "selected_routes_mean_parent_count", "selected_routes_max_parent_count",
        "selected_routes_mean_observations", "selected_source_initial_route_rate",
        "selected_source_alns_route_rate", "selected_source_master_route_rate",
        "selected_mixed_source_route_rate", "selected_routes_per_parent_state",
    ]
    recomb = df.groupby(["algorithm", "reason"])[recomb_cols].mean().reset_index()
    recomb["n_calls"] = df.groupby(["algorithm", "reason"]).size().values
    recomb.to_csv(analysis_dir / "master_recombination_summary.csv", index=False, float_format="%.6f")

    dual_cols = [
        "customer_dual_abs_mean", "customer_dual_abs_max", "customer_dual_nonzero_pct",
        "customer_dual_entropy", "depot_dual_count", "depot_dual_abs_mean", "depot_dual_abs_max",
        "depot_dual_nonzero_pct", "depot_dual_entropy", "depot_slack_mean", "depot_slack_min",
        "depot_tight_rate", "depot_negative_slack_rate", "selected_routes_negative_rc_rate",
        "selected_routes_mean_rc", "selected_routes_min_rc", "selected_routes_max_rc",
    ]
    dual = df.groupby(["algorithm", "n", "m", "reason"])[dual_cols].mean().reset_index()
    dual.to_csv(analysis_dir / "master_dual_slack_summary.csv", index=False, float_format="%.6f")


def main() -> None:
    parser = argparse.ArgumentParser(description="Analyze runs/*.json master_calls payloads")
    parser.add_argument("--dir", required=True, help="results/<run_id> directory")
    parser.add_argument("--family", default=None, help="Analysis family preset")
    parser.add_argument("--snapshot-cap", type=int, default=256, help="Nominal snapshot cap used for audit")
    args = parser.parse_args()

    run_dir = Path(args.dir)
    if not run_dir.is_dir():
        sys.exit(f"ERROR: run directory not found: {run_dir}")
    analysis_dir = run_dir / "analysis"
    analysis_dir.mkdir(exist_ok=True)

    run_files = sorted((run_dir / "runs").glob("*.json"))
    algorithms = set()
    for path in run_files:
        if path.name.endswith("__solution.json"):
            continue
        with path.open("r", encoding="utf-8") as fh:
            algorithms.add(str(json.load(fh).get("algoritmo", "")))
    family_name = args.family or infer_family(algorithms)
    allowed_algorithms = set(family_variants(family_name)) & algorithms
    print(f"Analysis family: {family_name}")
    print(f"Algorithms considered: {sorted(allowed_algorithms)}")

    rows = extract_rows(run_dir, allowed_algorithms, args.snapshot_cap)
    if not rows:
        print("No master_calls found after filtering. Exiting.")
        return

    df = pd.DataFrame(rows).sort_values(["algorithm", "instance", "seed", "replication", "master_call_id"])
    write_outputs(df, analysis_dir)
    print(f"Written: {analysis_dir / 'master_calls_detailed.csv'} ({len(df)} rows)")
    print(f"Written: {analysis_dir / 'master_trigger_summary.csv'}")
    print(f"Written: {analysis_dir / 'master_trigger_by_size.csv'}")
    print(f"Written: {analysis_dir / 'master_snapshot_pool_summary.csv'}")
    print(f"Written: {analysis_dir / 'master_recombination_summary.csv'}")
    print(f"Written: {analysis_dir / 'master_dual_slack_summary.csv'}")


if __name__ == "__main__":
    main()
