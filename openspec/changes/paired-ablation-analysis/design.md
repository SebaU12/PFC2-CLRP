## Context

The canonical `summary.csv` produced by Phase 1 contains one row per `(instance, algorithm, seed)` with RPD-normalized cost. The ablation ladder is A0 → A1 → A2 → A2R → A3C → A3D → A3CD. Each step adds exactly one mechanism. The paired analysis must expose: (a) the absolute quality of each variant across instances, (b) the incremental gain of each step relative to the previous step, and (c) the gap of each ALNS-SPL variant relative to the A0 baseline and to MA|PM.

The primary output of this phase is `analysis/ablation_table.csv`, which feeds Table 1 and Table 2 in the paper and provides the input matrix for Phase 3 (statistical testing).

## Goals / Non-Goals

**Goals:**
- Compute per-`(instance, algorithm)` summary statistics: best, mean, median, std, IQR, P10, P90, wins/ties/losses against A0.
- Compute `Δ^{A→A0}_{i,s} = RPD_{i,s}^A - RPD_{i,s}^{A0}` for each variant A and each `(instance, seed)` pair.
- Compute incremental deltas between consecutive ablation steps: `Δ^{step}_{i,s} = RPD_{i,s}^{Ak} - RPD_{i,s}^{Ak-1}`.
- Produce `analysis/ablation_table.csv` and `analysis/ablation_deltas.csv` as the canonical analysis tables.

**Non-Goals:**
- Running any statistical significance tests (those belong to Phase 3).
- Producing figures (those belong to Phase 6).
- Modifying `summary.csv` or any C++ source.

## Decisions

### Decision: implement analysis as a standalone Python script `scripts/analyze_ablation.py`
The script reads `results/<run_id>/summary.csv`, computes all paired deltas and aggregate statistics, and writes output CSVs to `analysis/`.

Why:
- Python + pandas is the natural fit for tabular paired computations over a CSV.
- A standalone script is easy to re-run with a different `run_id` without touching C++ code.
- Keeping analysis outside the C++ build boundary means the analysis can evolve independently.

Alternatives considered:
- Compute aggregates inside `run_benchmark.cpp`: rejected because it conflates measurement with analysis and makes the output harder to post-process.

### Decision: use RPD as the normalized cost metric throughout
`RPD_{i,s}^A = 100 × (z_{i,s}^A - BKS_i) / BKS_i` where `BKS_i` is the best known solution for instance `i`.

Why:
- RPD makes costs comparable across instances of different scale.
- It is the standard normalization in the VRP/LRP literature.
- It was already adopted in the C++ reporting layer, so the CSV already contains `rpd` column values.

Alternatives considered:
- Raw cost: rejected because large instances dominate averages.
- Gap to best-found-in-campaign: rejected because it conflates algorithm quality with campaign coverage.

### Decision: define W/T/L with tolerance `eps_rel = 1e-6`
A win is `RPD^A < RPD^{A0} - eps_rel`, a tie is within `eps_rel`, a loss is `RPD^A > RPD^{A0} + eps_rel`.

Why:
- Floating-point equality is unreliable; a relative tolerance avoids spurious wins/losses from rounding.
- `eps_rel = 1e-6` is small enough not to mask real differences at the RPD scale.

### Decision: output two CSV files: `ablation_table.csv` and `ablation_deltas.csv`
- `ablation_table.csv`: one row per `(instance, algorithm)` with mean/median/std/IQR/P10/P90/wins/ties/losses.
- `ablation_deltas.csv`: one row per `(instance, algorithm, seed)` with `delta_vs_A0` and `delta_incremental`.

Why:
- The table CSV feeds the paper's Table 1 directly.
- The delta CSV is the input to Wilcoxon tests in Phase 3.
- Separating them avoids wide/ragged CSV schemas.

## Risks / Trade-offs

- [BKS missing for some instances] -> Fall back to best-found-in-campaign for those instances; flag them in output with `bks_source = campaign`.
- [RPD already in summary.csv but recomputed here] -> Use the pre-computed `rpd` column from the CSV unless the script detects inconsistencies.
- [MA|PM has different seed behavior] -> Include MA|PM in the table with the same RPD normalization; its `delta_vs_A0` shows ALNS base vs. external reference.
- [Incremental delta can be positive (regression)] -> Report all deltas including regressions; do not suppress negative contributions.

## Migration Plan

1. Create `scripts/analyze_ablation.py` that reads `results/<run_id>/summary.csv`.
2. Implement RPD computation and W/T/L counting.
3. Compute `delta_vs_A0` and `delta_incremental` per seed.
4. Aggregate to per-`(instance, algorithm)` statistics.
5. Write `analysis/ablation_table.csv` and `analysis/ablation_deltas.csv`.
6. Spot-check a few rows against manual calculations.

## Open Questions

- Should the script accept `run_id` as a CLI argument or read from an env variable?
- How should instances with no BKS be handled in the aggregate RPD mean (skip or impute)?
- Should incremental deltas be computed for MA|PM as well, or only for the ALNS-SPL ablation ladder?
