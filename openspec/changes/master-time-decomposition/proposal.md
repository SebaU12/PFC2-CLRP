## Why

The central architectural claim of ALNS-SPL is that bidirectional dual feedback from the master problem improves solution quality. That claim requires per-call evidence: how often does the master improve the incumbent, how large are those improvements, how many LP vs MIP calls produce usable duals, and how much time does each module actually consume. Without this, the thesis cannot distinguish a method that works through frequent small reinjections from one that only delivers gains in the final master pass.

## What Changes

- Add `scripts/analyze_master.py` that reads `events.csv` filtering `event_type in {master_lp, master_mip, reinjection}` and computes:
  - Per call: `Imp^direct`, `Imp^postLS`, `Imp^inc` as defined in the thesis
  - `SuccessRate^decoded`, `SuccessRate^inc`, `ReinjectionRate` per `(instancia, algoritmo, scale)`
  - LP vs MIP separation: mean and median runtime per call, feasibility rate, number of calls per run
  - Dual stats: mean `dual_customer_mean`, fraction of calls with positive duals, degradation over iterations
- Add `scripts/analyze_time.py` that reads `summary.csv` and computes per `(instancia, algoritmo)`:
  - `time_alns_search = time_destroy + time_repair + time_acceptance`
  - `time_pool_management = time_pool_insert + time_pool_prune`
  - `time_lp = time_master_lp`, `time_mip = time_master_mip`
  - `time_decode = time_master_decode`
  - Overhead vs A0: absolute and factor
  - `MasterShare`, `PoolShare`, residual `time_other`
  - Validates `sum_components ≈ time_total` and reports measurement error
- Produce `tables/master_effectiveness.csv`, `tables/lp_mip_per_call.csv`, `tables/time_decomposition.csv`, and `tables/time_overhead.csv`.

## Capabilities

### New Capabilities
- `master-effectiveness-analysis`: Computes per-call master improvement rates, LP/MIP separation, reinjection statistics, and dual availability trends from `events.csv`.
- `time-module-decomposition`: Validates and reports time breakdown by module (ALNS, pool, LP, MIP, decode), overhead factors vs A0, and MasterShare/PoolShare percentages from `summary.csv`.

### Modified Capabilities
- None.

## Impact

- Pure Python post-processing; no changes to C++ code.
- Depends on `events.csv` and `summary.csv` from the campaign execution phase.
- Produces data for the master-effectiveness table, LP/MIP solver table, and time-decomposition figure in the thesis.
