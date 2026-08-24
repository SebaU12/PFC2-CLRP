## Why

All six main figures and the supplementary tables must be regenerated from the new data schema. The existing `scripts/plot_results.py` was designed around the old single-seed, gap-only schema and does not support paired Delta^A0, per-scale convergence from checkpoints, TTT curves, forest plots of incremental effects, or the two-panel master-effectiveness figure. A new visualization layer is required to produce publication-quality outputs from the analysis tables produced by the earlier phases.

## What Changes

- Refactor and extend `scripts/plot_results.py` to read from the analysis tables produced by the paired-ablation, statistical-testing, anytime, and master-time phases, not directly from `summary.csv`.
- Implement the six main figures:
  1. Boxplots of `Delta^A0` for A1–A3CD by scale group
  2. Per-scale convergence curves (median RPD + IQR band) from checkpoint data
  3. Cumulative TTT curves (fraction of runs reaching target vs time) at delta=1%
  4. Forest plot of incremental ablation effects with confidence from Wilcoxon
  5. Two-panel master effectiveness: SuccessRate^inc by scale and distribution of Imp^inc
  6. Two-panel time decomposition: absolute stacked bars and percentage breakdown
- Implement supplementary figures: gap vs BKS historical, operator weight evolution, best-solution origin, active-column rate.
- Produce the eight thesis tables as both `.csv` and `.md` under `tables/`:
  - Table 1: experimental configuration
  - Table 2: quality aggregated
  - Table 3: incremental ablation with statistics
  - Table 4: quality by scale
  - Table 5: time-to-target
  - Table 6: master effectiveness
  - Table 7: time decomposition
  - Table 8: best solutions vs BKS historical

## Capabilities

### New Capabilities
- `publication-visualization-suite`: Produces six main figures and eight tables from analysis tables, using the paired, normalized, and statistically tested results rather than raw gaps.

### Modified Capabilities
- `scripts/plot_results.py`: Refactored to use analysis tables as inputs, with separate functions for each of the six main figures and eight tables, and a clear separation between primary ablation figures and supplementary material.

## Impact

- Python only; no changes to C++ code.
- Depends on all analysis tables from phases 2–5.
- Produces the complete set of figures and tables needed for the thesis results chapter.
