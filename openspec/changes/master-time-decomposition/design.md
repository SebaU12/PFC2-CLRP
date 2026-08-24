## Context

The `events.csv` file contains `master_lp` and `master_mip` events for each call to the set-covering master, as well as per-run aggregate timer values for the 12 monotonic module timers (`time_destroy`, `time_repair`, `time_local_search`, `time_acceptance`, `time_pool_insert`, `time_pool_prune`, `time_dual_scoring`, `time_master_build`, `time_master_lp`, `time_master_mip`, `time_master_decode`, `time_validation`) stored in `summary.csv`.

The master analysis answers: (a) how much of total runtime does the master consume, (b) does the master produce meaningful improvement over local search alone, and (c) how do LP duals behave across invocations?

This phase produces `analysis/master_analysis.csv` and `analysis/time_decomposition.csv`, which feed Table 6, Table 7, and Figure 5 in the paper.

## Goals / Non-Goals

**Goals:**
- Compute per-master-call improvement metrics: `delta_master_pct`, `delta_post_ls_pct`, `delta_inc_pct` from the master events.
- Compute reinjection success rate: fraction of master calls where `became_global_best = true`.
- Compute LP dual statistics across invocations: `dual_customer_mean`, `dual_customer_std`, `dual_customer_max` trends.
- Compute time decomposition: fraction of total time spent in each of the 12 module timers per variant.
- Produce `analysis/master_analysis.csv` and `analysis/time_decomposition.csv`.

**Non-Goals:**
- Analyzing convergence profiles (Phase 4).
- Statistical significance testing of master-call improvements (Phase 3).
- Producing figures (Phase 6).

## Decisions

### Decision: use `master_lp` and `master_mip` events as the unit of analysis
Each master call emits both a `master_lp` event (after LP solve) and a `master_mip` event (after MIP solve and decode). The fields `cost_before_master`, `lp_objective`, `mip_objective`, `decoded_cost`, `cost_after_local_search` on these events directly measure master contribution.

Why:
- These fields were designed for exactly this analysis.
- Using per-call events rather than run-level aggregates preserves the temporal structure of master contribution.

### Decision: separate analysis by invocation index to detect warm-start benefit
Group master calls by `master_call_id` rank within each run and compute mean `time_master_lp + time_master_mip` vs. invocation index.

Why:
- The warm-start implementation in Phase 7 of `plan-alns-spl-development` claims that later master calls are faster.
- This analysis validates that claim from the actual campaign data.

### Decision: compute time decomposition as percentage of total run time
For each `(instance, algorithm, seed)`, sum the 12 timer fields from `summary.csv` and express each as a percentage of `sum(all_timers)`.

Why:
- Absolute times vary across instances; percentages are comparable across the benchmark set.
- The decomposition reveals whether master solve time dominates (and thus whether warm starts matter) or whether destroy/repair time dominates.

Alternatives considered:
- Use wall-clock `elapsed_sec` as denominator: may not sum cleanly with timers due to overhead not covered by any module timer.

### Decision: implement as two scripts: `scripts/analyze_master.py` and `scripts/analyze_time.py`
Separate scripts because the master analysis reads `events.csv` (large file) while the time decomposition reads `summary.csv` (small file).

Why:
- Keeps memory usage manageable; the master analysis can filter `events.csv` to only master events before loading.

## Risks / Trade-offs

- [Master events may be absent for A0 and MA|PM runs] -> Filter to ALNS-SPL variants only (A1, A2, A2R, A3C, A3D, A3CD) before analysis; A0/MA|PM will have empty master decomposition rows.
- [Warm-start benefit may be masked by varying pool sizes] -> Control for pool size (`num_columns` field) when analyzing LP solve time vs. invocation index.
- [Time decomposition percentages may not sum to 100% due to overhead] -> Report an `other` column = 100% - sum(12 timers).

## Migration Plan

1. Create `scripts/analyze_master.py` reading only master events from `events.csv`.
2. Compute per-call improvement metrics and dual statistics.
3. Aggregate over calls, seeds, and instances.
4. Write `analysis/master_analysis.csv`.
5. Create `scripts/analyze_time.py` reading `summary.csv`.
6. Compute 12-timer decomposition as percentages.
7. Write `analysis/time_decomposition.csv`.

## Open Questions

- Should the warm-start analysis be per-instance or global? Per-instance reveals variance; global is simpler.
- Should `time_validation` be included in the decomposition denominator? It runs only at the end and may inflate the total.
- Are dual statistics meaningful for A1 (which runs the master only as a final pass, without duals feeding back into the search)?
