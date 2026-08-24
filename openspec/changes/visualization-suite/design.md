## Context

Phases 2–5 produce the following analysis tables:
- `analysis/ablation_table.csv` — per-(instance, algorithm) RPD statistics and W/T/L
- `analysis/ablation_deltas.csv` — per-(instance, algorithm, seed) paired deltas
- `analysis/statistical_tests.csv` — Wilcoxon results with Holm correction and effect sizes
- `analysis/convergence_profiles.csv` — mean RPD at checkpoint times per algorithm
- `analysis/ttt_table.csv` — TTT statistics and success rates per algorithm and δ
- `analysis/ttt_raw.csv` — raw per-run TTT values
- `analysis/master_analysis.csv` — per-call master improvement metrics
- `analysis/time_decomposition_summary.csv` — per-algorithm time budget decomposition

The visualization phase transforms these tables into the 6 main figures and 8 tables required by the paper. All figures should be publication-quality (vector or 300 dpi raster, consistent style, LaTeX-compatible labels).

## Goals / Non-Goals

**Goals:**
- Produce 6 figures: ablation bar chart, convergence profiles, TTT distributions, master contribution breakdown, time decomposition chart, dual statistics evolution.
- Produce 8 tables as LaTeX `tabular` fragments ready for inclusion in the paper.
- All outputs in `figures/` (PDF/SVG) and `tables/` (`.tex` and `.csv`) under `results/<run_id>/`.

**Non-Goals:**
- Interactive dashboards or HTML outputs.
- Producing figures for instances not in the benchmark set.
- Modifying any analysis scripts from Phases 2–5.

## Decisions

### Decision: implement as a single entry-point script `scripts/plot_results.py` with per-figure subcommands
The existing `scripts/plot_results.py` already exists as a skeleton. Extend it with subcommands: `ablation`, `convergence`, `ttt`, `master`, `time`, `duals`, `all`.

Why:
- The script already exists and is referenced in `CLAUDE.md`; extending it avoids creating a parallel plotting infrastructure.
- Subcommands allow running individual figures during development without regenerating everything.

Alternatives considered:
- One script per figure: creates too many entry points and duplicates common setup code.

### Decision: use matplotlib with a shared style sheet `scripts/paper_style.mplstyle`
Define font sizes, line widths, color cycle (colorblind-safe), and figure dimensions once.

Why:
- Consistent style across all figures is required for publication.
- A style sheet is easier to adjust globally than per-figure formatting code.

### Decision: produce both PDF (vector) and PNG (300 dpi) versions of each figure
PDF for inclusion in LaTeX; PNG for quick inspection and slide use.

Why:
- Paper submission typically requires PDF or EPS; raster previews are needed during development.

### Decision: produce LaTeX `tabular` fragments (not full documents) for all 8 tables
Tables are output as `.tex` files containing only the `tabular` environment, ready for `\input{}` in the paper.

Why:
- The paper already has its own LaTeX structure; injecting full documents would conflict.
- `.tex` fragments are regenerated automatically when analysis tables change.

### Decision: define the 6 figures and 8 tables explicitly

**Figures:**
1. `fig1_ablation_bar.pdf` — mean RPD per variant (bar chart with error bars ± std, sorted by ablation step)
2. `fig2_convergence.pdf` — mean RPD vs. wall-clock time curves for A0, A2R, A3CD, MA|PM
3. `fig3_ttt_ecdf.pdf` — empirical CDF of TTT at δ=1% for A0, A2R, A3CD, MA|PM
4. `fig4_master_contribution.pdf` — box plot of `delta_master_pct` per variant (A1, A2, A2R, A3C, A3D, A3CD)
5. `fig5_time_decomposition.pdf` — stacked bar chart of 12 module timers as % of total time per variant
6. `fig6_dual_evolution.pdf` — line plot of mean `dual_customer_mean` across invocation rank per A3C/A3D/A3CD

**Tables:**
1. `tab1_ablation_mean_rpd.tex` — mean and median RPD per variant × instance group
2. `tab2_ablation_wtl.tex` — W/T/L counts per variant vs. A0
3. `tab3_statistical_tests.tex` — Wilcoxon results for variant vs. A0 family
4. `tab4_incremental_tests.tex` — Wilcoxon results for incremental step family
5. `tab5_ttt_summary.tex` — TTT mean/median/SR at δ ∈ {1%, 0.5%, 0.1%} per algorithm
6. `tab6_master_analysis.tex` — master call improvement rates and reinjection rates per variant
7. `tab7_time_decomposition.tex` — mean timer percentages per variant
8. `tab8_bks_comparison.tex` — per-instance best cost vs. BKS for A3CD and MA|PM

## Risks / Trade-offs

- [Analysis tables not yet finalized when visualization starts] -> Design `plot_results.py` to fail fast with a clear error if any required input file is missing.
- [Color cycle not distinguishable in grayscale print] -> Test figures in grayscale; use hatching or markers as secondary channel.
- [LaTeX table formatting may need manual adjustment for column widths] -> Generate tables with `booktabs` style; document manual adjustments needed in a comment at the top of each `.tex` file.

## Migration Plan

1. Add `scripts/paper_style.mplstyle` with shared style parameters.
2. Extend `scripts/plot_results.py` with subcommand infrastructure.
3. Implement each figure subcommand, reading from `analysis/`.
4. Implement each table renderer, writing to `results/<run_id>/tables/`.
5. Add an `all` subcommand that runs all figures and tables in sequence.
6. Verify all 6 figures and 8 tables are generated cleanly.

## Open Questions

- What are the exact instance size groups for stratified Table 1 (small ≤ 20 clients, medium 21–100, large > 100)?
- Should Figure 2 include all 10 seeds as individual curves (light) plus a thick mean line, or just the mean ± std band?
- Should Table 8 include all instances or only those where A3CD achieves a new best?
