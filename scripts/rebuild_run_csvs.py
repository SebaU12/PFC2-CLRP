#!/usr/bin/env python3
"""Rebuild summary.csv and events.csv from runs/*.json.

Useful when a benchmark run finished enough to write detailed per-run JSON files,
but was interrupted before exporting the aggregate CSV artifacts.
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path


SUMMARY_HEADER = [
    "instancia", "algoritmo", "familia", "workflow", "mode", "run_id", "seed", "replication",
    "n", "m", "costo_inicial", "cd", "cr", "costo_final", "bks", "gap_bks_pct", "cpu_seg",
    "nb_dep", "nb_veh", "factible", "val_ok", "val_r1", "val_r3", "val_r4", "val_r5", "val_r6",
    "settings", "best_solution_origin", "master_lp_time_sec", "master_mip_time_sec",
    "master_invocations_total", "reinyecciones", "active_column_rate", "random_removal_weight",
    "worst_removal_weight", "shaw_removal_weight", "route_removal_weight", "depot_closing_weight",
    "dual_customer_weight", "dual_depot_weight", "pool_prunings", "time_destroy", "time_repair",
    "time_local_search", "time_acceptance", "time_pool_insert", "time_pool_prune",
    "time_dual_scoring", "time_master_build", "time_master_incremental", "time_master_model_io",
    "time_master_parse", "time_master_lp", "time_master_mip", "time_master_decode", "time_validation",
    "time_master_guidance_update", "time_master_objective", "time_state_copy", "time_event_logging",
    "num_reheats", "reheats_without_improvement", "reheat_effect_mean_pct", "detail_json",
    "solution_json", "highs_log_dir",
]

EVENTS_HEADER = [
    "instance", "algorithm", "seed", "replication", "iteration", "elapsed_sec", "current_cost",
    "best_cost", "event_type", "operator_destroy", "operator_repair", "accepted", "temperature",
    "pool_size", "master_call_id", "cost_before_master", "lp_objective", "mip_objective",
    "decoded_cost", "cost_after_local_search", "incumbent_before", "incumbent_after", "reinjected",
    "accepted_as_current", "became_global_best", "delta_master_pct", "delta_post_ls_pct",
    "delta_inc_pct", "master_type", "master_status", "master_runtime", "master_objective",
    "master_bound", "master_gap", "master_wall_time", "master_time_budget", "num_columns",
    "num_active_columns", "num_open_depots", "time_master_build", "time_master_incremental",
    "time_master_model_io", "time_master_parse", "time_master_decode", "time_validation",
    "time_master_guidance_update", "time_master_objective", "time_state_copy", "time_event_logging",
    "dual_customer_mean", "dual_customer_max", "dual_customer_std", "dual_depot_mean",
    "dual_depot_max", "num_positive_duals", "mip_incumbent", "mip_bound", "mip_gap",
    "termination_reason", "temperature_before", "temperature_after", "best_cost_before",
    "best_cost_after_window", "evaluation_window", "master_calls", "reheats", "accepted_moves",
    "dual_customer_min", "dual_customer_l1", "dual_customer_l2", "dual_customer_nonzero_pct",
    "dual_customer_entropy", "dual_customer_top10_mass", "dual_customer_top20_mass", "dual_depot_std",
    "dual_depot_min", "dual_depot_l1", "dual_depot_l2", "dual_depot_nonzero_pct",
    "dual_depot_entropy", "dual_depot_top1_mass", "dual_depot_top2_mass", "lp_optimal",
    "master_call_reason", "dual_customer_spearman_prev", "dual_customer_cosine_prev",
    "dual_customer_top10_jaccard_prev", "dual_customer_top20_jaccard_prev", "dual_depot_spearman_prev",
    "dual_depot_cosine_prev", "seg_dual_guided_calls", "seg_dual_guided_improvements",
    "seg_dual_guided_mean_gain", "seg_conventional_calls", "seg_conventional_improvements",
    "seg_conventional_mean_gain", "dual_guided_selected", "objective_before_destroy",
    "objective_after_repair", "gain_after_repair_pct",
]

SUMMARY_METRIC_MAP = {
    "master_lp_time_sec": "total_master_lp_time_sec",
    "master_mip_time_sec": "total_master_mip_time_sec",
    "master_invocations_total": "master_invocations_total",
    "reinyecciones": "reinyecciones",
    "active_column_rate": "last_active_column_rate",
    "random_removal_weight": "random_removal_weight",
    "worst_removal_weight": "worst_removal_weight",
    "shaw_removal_weight": "shaw_removal_weight",
    "route_removal_weight": "route_removal_weight",
    "depot_closing_weight": "depot_closing_weight",
    "dual_customer_weight": "dual_guided_operator_weight",
    "dual_depot_weight": "dual_depot_operator_weight",
    "pool_prunings": "pool_prunings",
    "time_destroy": "time_destroy",
    "time_repair": "time_repair",
    "time_local_search": "time_local_search",
    "time_acceptance": "time_acceptance",
    "time_pool_insert": "time_pool_insert",
    "time_pool_prune": "time_pool_prune",
    "time_dual_scoring": "time_dual_scoring",
    "time_master_build": "time_master_build",
    "time_master_incremental": "time_master_incremental",
    "time_master_model_io": "time_master_model_io",
    "time_master_parse": "time_master_parse",
    "time_master_lp": "time_master_lp",
    "time_master_mip": "time_master_mip",
    "time_master_decode": "time_master_decode",
    "time_validation": "time_validation",
    "time_master_guidance_update": "time_master_guidance_update",
    "time_master_objective": "time_master_objective",
    "time_state_copy": "time_state_copy",
    "time_event_logging": "time_event_logging",
    "num_reheats": "num_reheats",
    "reheats_without_improvement": "reheats_without_improvement",
    "reheat_effect_mean_pct": "reheat_effect_mean_pct",
}


def load_run_jsons(run_dir: Path) -> list[dict]:
    runs_dir = run_dir / "runs"
    if not runs_dir.is_dir():
        sys.exit(f"ERROR: runs directory not found at {runs_dir}")
    paths = sorted(p for p in runs_dir.glob("*.json") if not p.name.endswith("__solution.json"))
    if not paths:
        sys.exit(f"ERROR: no detailed run JSON files found in {runs_dir}")
    records = []
    for path in paths:
        with path.open("r", encoding="utf-8") as fh:
            data = json.load(fh)
        data["_path"] = path
        records.append(data)
    return records


def rel_to_run_dir(path: Path, run_dir: Path) -> str:
    try:
        return path.relative_to(run_dir).as_posix()
    except ValueError:
        return path.as_posix()


def metric_or(data: dict, key: str, default: float = 0.0):
    return data.get("metricas", {}).get(key, default)


def label_or(data: dict, key: str, default: str = "n/a") -> str:
    return data.get("etiquetas", {}).get(key, default)


def summary_row(data: dict, run_dir: Path) -> list:
    path = data["_path"]
    solution_path = run_dir / "runs" / f"{path.stem}__solution.json"
    rel_detail = rel_to_run_dir(path, run_dir)
    rel_solution = rel_to_run_dir(solution_path, run_dir)
    highs_log_dir = data.get("artifacts", {}).get("highs_log_dir", "")
    validation = data.get("validacion", {})

    row = {
        "instancia": data.get("instancia", ""),
        "algoritmo": data.get("algoritmo", ""),
        "familia": data.get("familia", ""),
        "workflow": data.get("workflow", ""),
        "mode": data.get("mode", ""),
        "run_id": data.get("run_id", ""),
        "seed": data.get("seed", 0),
        "replication": data.get("replication", 0),
        "n": data.get("n", 0),
        "m": data.get("m", 0),
        "costo_inicial": data.get("costo_inicial", 0.0),
        "cd": data.get("cd", 0.0),
        "cr": data.get("cr", 0.0),
        "costo_final": data.get("costo_final", 0.0),
        "bks": data.get("bks", 0.0),
        "gap_bks_pct": data.get("gap_bks", 0.0),
        "cpu_seg": data.get("cpu_seg", 0.0),
        "nb_dep": data.get("nb_dep", 0),
        "nb_veh": data.get("nb_veh", 0),
        "factible": 1 if validation.get("factible", False) else 0,
        "val_ok": 1 if validation.get("val_ok", False) else 0,
        "val_r1": 1 if validation.get("r1", False) else 0,
        "val_r3": 1 if validation.get("r3", False) else 0,
        "val_r4": 1 if validation.get("r4", False) else 0,
        "val_r5": 1 if validation.get("r5", False) else 0,
        "val_r6": 1 if validation.get("r6", False) else 0,
        "settings": data.get("settings", ""),
        "best_solution_origin": label_or(data, "best_solution_origin", "n/a"),
        "detail_json": rel_detail,
        "solution_json": rel_solution,
        "highs_log_dir": highs_log_dir,
    }
    for out_key, metric_key in SUMMARY_METRIC_MAP.items():
        row[out_key] = metric_or(data, metric_key, 0.0)
    return [row[h] for h in SUMMARY_HEADER]


def event_row(data: dict, ev: dict) -> list:
    base = {
        "instance": data.get("instancia", ""),
        "algorithm": data.get("algoritmo", ""),
        "seed": data.get("seed", 0),
        "replication": data.get("replication", 0),
    }
    row = {h: 0 for h in EVENTS_HEADER}
    row.update(base)
    row["operator_destroy"] = ""
    row["operator_repair"] = ""
    row["event_type"] = ""
    row["master_type"] = ""
    row["master_status"] = ""
    row["termination_reason"] = ""
    row["master_call_reason"] = ""
    for key in EVENTS_HEADER:
        if key in ev:
            row[key] = ev[key]
    for flag in ["accepted", "reinjected", "accepted_as_current", "became_global_best", "lp_optimal", "dual_guided_selected"]:
        row[flag] = 1 if bool(row.get(flag, False)) else 0
    return [row[h] for h in EVENTS_HEADER]


def write_summary(records: list[dict], run_dir: Path, out_path: Path) -> None:
    with out_path.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.writer(fh)
        writer.writerow(SUMMARY_HEADER)
        for record in records:
            writer.writerow(summary_row(record, run_dir))


def write_events(records: list[dict], out_path: Path) -> int:
    count = 0
    with out_path.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.writer(fh)
        writer.writerow(EVENTS_HEADER)
        for record in records:
            for ev in record.get("eventos", []):
                writer.writerow(event_row(record, ev))
                count += 1
    return count


def main() -> None:
    parser = argparse.ArgumentParser(description="Rebuild summary.csv and events.csv from runs/*.json")
    parser.add_argument("run_dir", help="Path to results/<run_id>")
    parser.add_argument("--summary-out", default=None, help="Optional path for summary.csv")
    parser.add_argument("--events-out", default=None, help="Optional path for events.csv")
    args = parser.parse_args()

    run_dir = Path(args.run_dir).resolve()
    if not run_dir.is_dir():
        sys.exit(f"ERROR: run directory not found: {run_dir}")

    records = load_run_jsons(run_dir)
    summary_out = Path(args.summary_out).resolve() if args.summary_out else run_dir / "summary.csv"
    events_out = Path(args.events_out).resolve() if args.events_out else run_dir / "events.csv"

    write_summary(records, run_dir, summary_out)
    event_count = write_events(records, events_out)

    print(f"Rebuilt summary: {summary_out} ({len(records)} rows)")
    print(f"Rebuilt events:  {events_out} ({event_count} rows)")


if __name__ == "__main__":
    main()
