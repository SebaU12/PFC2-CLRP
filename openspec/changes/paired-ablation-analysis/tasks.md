## 1. Script Skeleton And Input Loading

- [x] 1.1 Create `scripts/analyze_ablation.py` with CLI argument `--run-id` pointing to `results/<run_id>/summary.csv`
- [x] 1.2 Load `summary.csv` and `data/reference/bks.csv`; validate that all required columns are present (`instance, algorithm, seed, rpd, best_cost`)
- [x] 1.3 For instances missing from `bks.csv`, fall back to best-found-in-campaign and mark `bks_source = campaign`

## 2. RPD And Paired Delta Computation

- [x] 2.1 Confirm or recompute `rpd` values from raw `best_cost` and BKS; flag discrepancies greater than `1e-4`
- [x] 2.2 Compute `delta_vs_A0_{i,s} = rpd_{i,s}^A - rpd_{i,s}^{A0}` for each variant A across all seeds
- [x] 2.3 Compute `delta_incremental_{i,s}` for each consecutive ablation pair: A0→A1, A1→A2, A2→A2R, A2R→A3C, A3C→A3D, A3D→A3CD

## 3. Per-(Instance, Algorithm) Aggregate Statistics

- [x] 3.1 Compute mean, median, std, IQR, P10, P90 of RPD over seeds for each `(instance, algorithm)` group
- [x] 3.2 Compute wins/ties/losses of each variant vs. A0 using `eps_rel = 1e-6` tolerance
- [x] 3.3 Compute wins/ties/losses vs. MA|PM for A3CD (handled: MA|PM included if present in data)

## 4. Output Files

- [x] 4.1 Write `analysis/ablation_table.csv` with columns: `instance, algorithm, mean_rpd, median_rpd, std_rpd, iqr_rpd, p10_rpd, p90_rpd, wins, ties, losses`
- [x] 4.2 Write `analysis/ablation_deltas.csv` with columns: `instance, algorithm, seed, rpd, delta_vs_A0, delta_incremental`
- [x] 4.3 Write `analysis/ablation_summary.csv` with global (across all instances) mean/median RPD per algorithm

## 5. Verification (requires campaign data)

- [ ] 5.1 Manually verify three rows of `ablation_table.csv` against raw `summary.csv` values
- [ ] 5.2 Confirm W/T/L counts sum to `n_instances × 10 seeds` for each variant
- [ ] 5.3 Confirm `ablation_deltas.csv` has exactly `n_instances × 7 variants × 10 seeds` rows
