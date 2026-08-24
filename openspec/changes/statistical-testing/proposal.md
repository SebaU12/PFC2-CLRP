## Why

Reporting mean gaps or W/T/L counts without statistical testing is insufficient for a defensible thesis. Each ablation comparison (A1 vs A0, A2 vs A1, A2R vs A2, A3C vs A2R, A3D vs A2R, A3CD vs A2R) needs a Wilcoxon signed-rank test over the 30 per-instance paired differences, with Holm correction for multiplicity and a rank-biserial effect size. This phase produces the statistical evidence table that is the backbone of the ablation section.

## What Changes

- Add `scripts/statistical_tests.py` that reads `tables/ablation_paired.csv` and:
  - Computes the per-instance mean `Delta_bar_{a,i}^A0` and per-instance incremental means for each consecutive pair
  - Runs Wilcoxon signed-rank on those 30 per-instance observations for each comparison
  - Applies Holm correction across all comparisons
  - Computes rank-biserial correlation `r = W / (n*(n+1)/2)` as effect size
  - Reports: comparison, median difference, W/T/L counts, unadjusted p, Holm-adjusted p, effect size r, conclusion label
- Produce `tables/statistical_tests.csv` and `tables/statistical_tests.md` in the run directory.
- Report clearly when a comparison is not significant after Holm correction.

## Capabilities

### New Capabilities
- `wilcoxon-holm-ablation`: Runs Wilcoxon signed-rank tests with Holm correction and rank-biserial effect sizes for all defined ablation comparisons, producing a ready-to-cite statistical evidence table.

### Modified Capabilities
- None.

## Impact

- Pure Python post-processing; no changes to C++ code.
- Depends on `tables/ablation_paired.csv` from the paired-ablation-analysis phase.
- Outputs feed directly into the thesis statistical section and forest-plot figure.
