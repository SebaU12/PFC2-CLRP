## Context

Phase 2 produces `analysis/ablation_deltas.csv` with `delta_vs_A0` and `delta_incremental` values for each `(instance, algorithm, seed)` triple. The statistical testing phase applies nonparametric tests to assess whether the improvements in the ablation ladder are statistically significant and to quantify effect sizes. The document specifies Wilcoxon signed-rank tests over paired deltas with Holm-Bonferroni correction for multiple comparisons and matched-pair effect sizes (r = Z / sqrt(N)).

This phase produces `analysis/statistical_tests.csv`, which feeds Table 3 and Table 4 in the paper.

## Goals / Non-Goals

**Goals:**
- Apply pairwise Wilcoxon signed-rank tests on `delta_vs_A0` for each variant vs. A0, and on `delta_incremental` for each consecutive ablation step.
- Apply Holm-Bonferroni correction across all simultaneous hypotheses.
- Compute effect sizes r = Z / sqrt(N) for each test.
- Produce `analysis/statistical_tests.csv` with columns: `comparison, n_pairs, W_stat, p_raw, p_adjusted, significant, effect_r, direction`.

**Non-Goals:**
- Parametric tests (t-test, ANOVA): the distribution of RPD deltas across instances is unknown and potentially non-normal.
- Bayesian analysis.
- Tests on anytime or time-decomposition data (those belong to Phases 4–5).

## Decisions

### Decision: use Wilcoxon signed-rank test over instance-aggregated deltas
For each comparison, aggregate deltas over seeds first: `delta_i^A = median_s(delta_{i,s}^A)`, then apply Wilcoxon over the `n_instances` paired values.

Why:
- The 10 seeds per instance create within-instance replication; the natural experimental unit for a per-instance claim is the instance, not the individual run.
- Aggregating over seeds reduces within-instance variance before comparing across instances.
- Wilcoxon does not assume normality, which is appropriate for RPD deltas.

Alternatives considered:
- Test over all `n_instances × 10` pairs: over-counts degrees of freedom because seeds within an instance are not independent.
- Friedman test across all variants simultaneously: useful as a global omnibus but less informative than pairwise tests for the ablation story.

### Decision: apply Holm-Bonferroni correction across all pairwise tests in a family
Two test families: (a) variant vs. A0 comparisons (7 tests), (b) incremental step comparisons (6 tests). Apply Holm correction within each family separately.

Why:
- The comparisons within each family share the same experimental data and are thus not independent.
- Holm is uniformly more powerful than Bonferroni while still controlling FWER.

Alternatives considered:
- Benjamini-Hochberg (FDR): more powerful but controls a different error rate; less standard in the OR/metaheuristic literature.

### Decision: report effect size r = Z / sqrt(N) alongside p-values
N = number of non-zero differences in the Wilcoxon test. Report r as a complement to the p-value.

Why:
- p-values depend on N; with a large benchmark set, small effects can be significant.
- Effect size r gives a scale-free measure of practical importance.

### Decision: implement as `scripts/statistical_tests.py` using `scipy.stats`
`scipy.stats.wilcoxon` provides the exact signed-rank statistic and Z approximation needed.

Why:
- scipy is a standard dependency already likely present; avoids a custom implementation of Wilcoxon.

## Risks / Trade-offs

- [Small number of instances reduces test power] -> Report N explicitly; flag tests with N < 15 as low-power.
- [Many tied deltas (identical RPD across seeds)] -> `scipy.stats.wilcoxon` handles ties with zero-method correction; use `zero_method='wilcox'`.
- [One-sided vs. two-sided] -> Use one-sided alternative `less` for the hypothesis "variant A improves over A0"; report both direction and significance.
- [Holm correction order depends on p-value ordering] -> Sort p-values ascending before applying Holm thresholds; use `statsmodels.stats.multitest.multipletests`.

## Migration Plan

1. Create `scripts/statistical_tests.py` that reads `analysis/ablation_deltas.csv`.
2. Aggregate deltas per instance (median over seeds).
3. Run Wilcoxon for each comparison family.
4. Apply Holm correction within each family.
5. Compute effect sizes.
6. Write `analysis/statistical_tests.csv`.

## Open Questions

- Should the test be one-sided (`less`) or two-sided? The ablation hypothesis is directional (each step should improve), but regressions are possible.
- Should MA|PM vs. A3CD be tested as an additional family or reported separately?
- Are there instances where all variants tie (e.g., trivially small instances)? If so, should they be excluded from testing?
