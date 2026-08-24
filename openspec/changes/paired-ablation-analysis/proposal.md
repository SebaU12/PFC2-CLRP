## Why

The current `aggregate_summary.csv` produced by `run_benchmark` reports naive per-algorithm averages of `gap_bks_pct`. That approach is invalid for comparing algorithms across instances with different cost scales and cannot distinguish paired per-seed improvements. The analysis layer must compute normalized, paired, and per-instance metrics from `summary.csv` before any scientific claim about A0 vs A1 vs A3CD can be made.

## What Changes

- Add a Python analysis script `scripts/analyze_ablation.py` that reads `summary.csv` and computes:
  - `RPD_{a,i,s} = 100 * (z_{a,i,s} - B_i^exp) / B_i^exp` where `B_i^exp = min over all a,s`
  - Paired improvement `Delta_{a,i,s}^A0 = 100 * (z_{a,i,s} - z_{A0,i,s}) / z_{A0,i,s}`
  - Incremental improvement `Delta_{a,b,i,s} = 100 * (z_{a,i,s} - z_{b,i,s}) / z_{b,i,s}` for each consecutive ablation pair
  - Per-instance aggregates: mean, median, std, best, worst, CV over seeds
  - Wins / ties / losses per instance using tolerance `tau = 0.0001` (0.01%) on the per-instance mean of `Delta^A0`
- Produce `tables/ablation_paired.csv`, `tables/instance_rpd.csv`, `tables/wtl_summary.csv`, and `tables/incremental_ablation.csv` under the run directory.

## Capabilities

### New Capabilities
- `paired-ablation-metrics`: Computes RPD, paired Delta^A0, per-instance robustness stats, W/T/L with tolerance, and incremental ablation differences, producing analysis-ready tables from `summary.csv`.

### Modified Capabilities
- None.

## Impact

- Pure Python post-processing; no changes to C++ code.
- Depends on `summary.csv` from the campaign execution phase.
- Produces tables used by the statistical testing and visualization phases.
