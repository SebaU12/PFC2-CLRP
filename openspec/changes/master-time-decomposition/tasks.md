## 1. Master Analysis Script Setup

- [x] 1.1 Create `scripts/analyze_master.py` with CLI arguments `--events` and `--out-dir`
- [x] 1.2 Load `events.csv` filtered to `event_type IN ('master_lp', 'master_mip')` for ALNS-SPL variants only
- [x] 1.3 Validate that per-call fields are present: `master_call_id, cost_before_master, lp_objective, mip_objective, decoded_cost, cost_after_local_search, delta_master_pct, delta_post_ls_pct, delta_inc_pct, became_global_best, reinjected`

## 2. Per-Call Improvement Metrics

- [x] 2.1 Compute mean and median `delta_master_pct` (cost change from pre-master to decoded solution) per `(algorithm, instance)` and globally
- [x] 2.2 Compute reinjection success rate: fraction of MIP events where `became_global_best = true` per algorithm
- [x] 2.3 Compute fraction of calls where `decoded_cost < cost_before_master` (master improved the current solution) and where `decoded_cost < incumbent_before` (master improved global best)

## 3. Dual Statistics Across Invocations

- [x] 3.1 For each run, compute `dual_customer_mean` trend over `master_call_id` rank (invocation index)
- [x] 3.2 Detect if duals stabilize (std of dual_customer_mean over last 5 calls < 10% of first-call value) — report stabilization rate
- [x] 3.3 Aggregate dual statistics per algorithm: mean, std, max of `dual_customer_mean` and `dual_customer_max` across all invocations

## 4. Warm-Start Benefit Analysis

- [x] 4.1 Group master calls by invocation rank (1st, 2nd, ..., k-th call within a run) and compute mean `time_master_lp + time_master_mip` per rank
- [x] 4.2 Control for pool size by also reporting mean `num_columns` per invocation rank
- [x] 4.3 Write `analysis/warmstart_by_invocation.csv` with columns: `algorithm, call_rank, mean_lp_time, mean_mip_time, mean_pool_size, n_observations`

## 5. Time Decomposition Script

- [x] 5.1 Create `scripts/analyze_time.py` with CLI arguments `--summary` and `--out-dir`
- [x] 5.2 Load `summary.csv` and extract the 12 timer columns; compute their sum per row as `total_measured_time`
- [x] 5.3 Compute each timer as a percentage of `total_measured_time`; add an `other_pct = 100 - sum(12 timers) / total_measured_time × 100` column

## 6. Output Files

- [x] 6.1 Write `analysis/master_analysis.csv` with columns: `algorithm, instance, n_calls, mean_delta_master_pct, median_delta_pct, reinjection_rate, global_best_rate, dual_customer_mean_avg, dual_customer_max_avg`
- [x] 6.2 Write `analysis/time_decomposition.csv` with columns: `algorithm, instance, seed` + one column per timer as percentage + `other_pct`
- [x] 6.3 Write `analysis/time_decomposition_summary.csv` with per-algorithm mean percentages across all instances and seeds

## 7. Verification

- [ ] 7.1 Confirm `reinjection_rate ≤ 1.0` and `global_best_rate ≤ reinjection_rate` for all rows (monotonicity)
- [ ] 7.2 Confirm each row in `time_decomposition.csv` sums to approximately 100% (±1% tolerance)
- [ ] 7.3 Spot-check one run's master events against its `summary.csv` row to confirm timer values are consistent
