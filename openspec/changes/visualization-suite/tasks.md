## 1. Shared Style And Script Infrastructure

- [x] 1.1 Create `scripts/paper_style.mplstyle` with font sizes (8pt body, 10pt title), colorblind-safe 8-color cycle, line widths, and figure dimensions (column width 88 mm, full width 180 mm)
- [x] 1.2 Extend `scripts/plot_results.py` with subcommand parsing (`ablation`, `convergence`, `ttt`, `master`, `time`, `duals`, `tables`, `all`) and a `--run-id` argument
- [x] 1.3 Add a helper that raises a clear `FileNotFoundError` with guidance if any required input CSV is missing

## 2. Figure 1 — Ablation Bar Chart

- [x] 2.1 Read `analysis/ablation_table.csv`; group by algorithm; compute global mean RPD and std across all instances
- [x] 2.2 Plot horizontal bar chart with error bars (± std); sort bars by ablation ladder order (A0, A1, A2, A2R, A3C, A3D, A3CD, MA|PM)
- [x] 2.3 Save as `results/<run_id>/figures/fig1_ablation_bar.pdf` and `.png`

## 3. Figure 2 — Convergence Profiles

- [x] 3.1 Read `analysis/convergence_profiles.csv`; select algorithms A0, A2R, A3CD, MA|PM
- [x] 3.2 Plot mean RPD vs. checkpoint time on a log-scale x-axis; add ± std shaded bands
- [x] 3.3 Save as `results/<run_id>/figures/fig2_convergence.pdf` and `.png`

## 4. Figure 3 — TTT Empirical CDF

- [x] 4.1 Read `analysis/ttt_raw.csv`; filter to δ=1%
- [x] 4.2 Compute and plot empirical CDF of TTT for A0, A2R, A3CD, MA|PM; mark censored runs as vertical tick marks at x=1200s
- [x] 4.3 Save as `results/<run_id>/figures/fig3_ttt_ecdf.pdf` and `.png`

## 5. Figure 4 — Master Contribution Box Plot

- [x] 5.1 Read `analysis/master_analysis.csv`; extract `delta_master_pct` distributions for A1, A2, A2R, A3C, A3D, A3CD
- [x] 5.2 Plot side-by-side box plots with jittered points; add a horizontal reference line at 0 (no improvement)
- [x] 5.3 Save as `results/<run_id>/figures/fig4_master_contribution.pdf` and `.png`

## 6. Figure 5 — Time Decomposition Stacked Bar

- [x] 6.1 Read `analysis/time_decomposition_summary.csv`; select the 12 timer percentages per algorithm
- [x] 6.2 Plot stacked bar chart (one bar per algorithm); group timers by category (search: destroy+repair+acceptance; pool: insert+prune; master: build+lp+mip+decode; other: local_search+validation+other)
- [x] 6.3 Save as `results/<run_id>/figures/fig5_time_decomposition.pdf` and `.png`

## 7. Figure 6 — Dual Evolution

- [x] 7.1 Read `analysis/warmstart_by_invocation.csv`; select A3C, A3D, A3CD
- [x] 7.2 Plot mean `dual_customer_mean` vs. invocation rank; add a secondary y-axis for `mean_pool_size`
- [x] 7.3 Save as `results/<run_id>/figures/fig6_dual_evolution.pdf` and `.png`

## 8. Tables 1–8 (LaTeX Fragments)

- [x] 8.1 Generate `tab1_ablation_mean_rpd.tex`: mean and median RPD per variant × instance size group (small/medium/large)
- [x] 8.2 Generate `tab2_ablation_wtl.tex`: W/T/L counts per variant vs. A0
- [x] 8.3 Generate `tab3_statistical_tests.tex`: Wilcoxon results for variant vs. A0 family (W, p_raw, p_adj, r)
- [x] 8.4 Generate `tab4_incremental_tests.tex`: Wilcoxon results for incremental step family
- [x] 8.5 Generate `tab5_ttt_summary.tex`: TTT mean/median/SR at δ ∈ {1%, 0.5%, 0.1%}
- [x] 8.6 Generate `tab6_master_analysis.tex`: master call improvement rates and reinjection rates
- [x] 8.7 Generate `tab7_time_decomposition.tex`: mean timer percentages per variant
- [x] 8.8 Generate `tab8_bks_comparison.tex`: per-instance best cost vs. BKS for A3CD and MA|PM

## 9. Verification

- [ ] 9.1 Run `python3 scripts/plot_results.py --run-id <run_id> all` and confirm all 6 PDF figures and 8 `.tex` files are produced without errors
- [ ] 9.2 Open each figure and visually inspect for: correct algorithm labels, visible error bars/bands, readable axis labels, no overflowing text
- [ ] 9.3 Compile each `.tex` table fragment in a minimal LaTeX document and confirm it renders correctly with `booktabs`
