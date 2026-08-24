## 1. Script Skeleton And Input Loading

- [x] 1.1 Create `scripts/analyze_anytime.py` with CLI arguments `--events`, `--bks`, and `--out-dir`
- [x] 1.2 Load `events.csv` and filter to `event_type IN ('checkpoint', 'new_incumbent')`
- [x] 1.3 Load `bks.csv` and merge with events by instance; fall back to best-found-in-campaign for missing BKS

## 2. Convergence Profiles From Checkpoints

- [x] 2.1 Extract all `checkpoint` events; assign each to the nearest nominal time in `{1, 5, 10, 30, 60, 120, 300}` using a ±5% tolerance window
- [x] 2.2 Compute `rpd_at_checkpoint = 100 × (best_cost - bks) / bks` for each `(instance, algorithm, seed, checkpoint_time)`
- [x] 2.3 Aggregate: compute mean and std RPD at each checkpoint time per `(algorithm, checkpoint_time)` over all instances and seeds

## 3. Time-To-Target Computation

- [x] 3.1 For each `(instance, algorithm, seed)`, scan `new_incumbent` events in chronological order and record `ttt_1pct`, `ttt_05pct`, `ttt_01pct` as the first `elapsed_sec` at which `best_cost ≤ bks × (1 + δ/100)`
- [x] 3.2 Mark runs that never reach the target as censored (`ttt = NaN`)
- [x] 3.3 Compute success rate `SR(δ, t*) = (reached within t*) / (total runs)` at t* ∈ {60, 120, 300, 600, 1200} s for each `(algorithm, δ)` combination

## 4. Output Files

- [x] 4.1 Write `analysis/convergence_profiles.csv` with columns: `algorithm, checkpoint_time, mean_rpd, std_rpd, n_runs`
- [x] 4.2 Write `analysis/ttt_table.csv` with columns: `algorithm, delta_pct, ttt_mean, ttt_median, ttt_p25, ttt_p75, censored_count, sr_60s, sr_120s, sr_300s, sr_600s, sr_1200s`
- [x] 4.3 Write `analysis/ttt_raw.csv` with one row per `(instance, algorithm, seed)` containing all three TTT values for Figure 4 scatter plots

## 5. Verification

- [ ] 5.1 Spot-check convergence profile for one instance and variant against raw `events.csv` manually
- [ ] 5.2 Confirm that `SR(δ=1%, t*=1200s)` is ≥ `SR(δ=0.1%, t*=1200s)` for all algorithms (monotonicity check)
- [ ] 5.3 Confirm that `SR(δ, t*=60s)` ≤ `SR(δ, t*=1200s)` for all algorithms and δ values
