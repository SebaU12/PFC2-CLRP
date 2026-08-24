## 1. Script Skeleton And Input Loading

- [x] 1.1 Create `scripts/statistical_tests.py` with CLI argument `--deltas` pointing to `analysis/ablation_deltas.csv`
- [x] 1.2 Load the deltas file and validate that `delta_vs_A0` and `delta_incremental` columns are present for all expected variants
- [x] 1.3 Aggregate `delta_vs_A0` and `delta_incremental` per instance using median over seeds

## 2. Wilcoxon Tests — Variant vs. A0 Family

- [x] 2.1 Run `scipy.stats.wilcoxon` (one-sided, `alternative='less'`) for each variant vs. A0: A1, A2, A2R, A3C, A3D, A3CD, MA|PM
- [x] 2.2 Collect raw p-values, W statistics, Z statistics, and N (non-zero pairs) for each test
- [x] 2.3 Apply Holm-Bonferroni correction within this family using `statsmodels.stats.multitest.multipletests(method='holm')`

## 3. Wilcoxon Tests — Incremental Step Family

- [x] 3.1 Run Wilcoxon for each consecutive ablation step: A0→A1, A1→A2, A2→A2R, A2R→A3C, A3C→A3D, A3D→A3CD
- [x] 3.2 Collect raw p-values, W, Z, N for each incremental test
- [x] 3.3 Apply Holm correction within this family

## 4. Effect Sizes

- [x] 4.1 Compute `effect_r = Z / sqrt(N)` for each test in both families
- [x] 4.2 Classify effect size: small (|r| < 0.1), medium (0.1 ≤ |r| < 0.3), large (|r| ≥ 0.3)

## 5. Output File

- [x] 5.1 Write `analysis/statistical_tests.csv` with columns: `family, comparison, n_pairs, W_stat, Z_stat, p_raw, p_adjusted, significant_005, effect_r, effect_class, direction`
- [x] 5.2 Print a human-readable summary table to stdout for quick inspection
- [x] 5.3 Flag any test with N < 15 in the output with a `low_power` boolean column

## 6. Verification

- [ ] 6.1 Manually verify one test result by computing Wilcoxon by hand or with an independent tool on a small subset
- [ ] 6.2 Confirm Holm-corrected p-values are monotone non-decreasing after sorting
- [ ] 6.3 Confirm that the `significant_005` column reflects adjusted (not raw) p-values
