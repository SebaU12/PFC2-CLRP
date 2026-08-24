## Context

The `events.csv` file produced by Phase 1 contains a `checkpoint` event for each `(instance, algorithm, seed)` at wall-clock times `{1, 5, 10, 30, 60, 120, 300}` s. Each checkpoint record includes `current_cost`, `best_cost`, and counters `pool_size`, `master_calls`, `reheats`, `accepted_moves`. Additionally, `new_incumbent` events record every improvement to `best_cost` along with `elapsed_sec`.

The anytime convergence analysis answers: (a) how does solution quality evolve over time for each variant, and (b) how much time is needed to reach a solution within δ% of the best-found (Time-To-Target, TTT).

This phase produces `analysis/convergence_profiles.csv` and `analysis/ttt_table.csv`, which feed Figure 3 and Table 5 in the paper.

## Goals / Non-Goals

**Goals:**
- Reconstruct the anytime quality profile for each variant from checkpoint events: mean RPD at each checkpoint time over instances and seeds.
- Compute TTT distributions at targets δ ∈ {1%, 0.5%, 0.1%} relative to each instance's BKS.
- Compute success rates SR(δ, t*) = fraction of runs that reached δ-target within t* seconds.
- Produce `analysis/convergence_profiles.csv` and `analysis/ttt_table.csv`.

**Non-Goals:**
- Fitting parametric convergence models.
- Comparing checkpoint behavior for individual operator events (that belongs to Phase 5).
- Producing the actual convergence figure (that belongs to Phase 6).

## Decisions

### Decision: use checkpoint events as the primary time series
Checkpoints are written at fixed wall-clock times and are guaranteed to exist for every run. Using them gives a well-defined, aligned time axis across all `(instance, variant, seed)` triples.

Why:
- `new_incumbent` events are irregular and sparse on large instances; they cannot be directly averaged across seeds at a fixed time.
- Checkpoint events provide a uniform grid that enables direct averaging.

Alternatives considered:
- Interpolate `new_incumbent` events onto a fixed grid: more accurate but adds complexity and interpolation error. Can be added later as a refinement.

### Decision: normalize quality at each checkpoint as RPD relative to BKS
`RPD(t)_{i,s}^A = 100 × (best_cost_at_t_{i,s}^A - BKS_i) / BKS_i`

Why:
- Consistent with the quality metric used in Phase 2.
- Allows averaging RPD(t) across instances of different scales.

### Decision: compute TTT as the first `elapsed_sec` at which `best_cost` ≤ BKS × (1 + δ/100)
Scan `new_incumbent` events in chronological order per `(instance, variant, seed)` and record the first time the target is reached.

Why:
- TTT is defined by first passage, not by any fixed checkpoint.
- Using `new_incumbent` events rather than checkpoints gives higher time resolution for TTT estimation.

Alternatives considered:
- TTT from checkpoints only: underestimates the actual crossing time; rejected for TTT but checkpoints remain the source for convergence profiles.

### Decision: report success rate SR(δ, t*) at t* ∈ {60, 120, 300, 600, 1200} s
SR is the fraction of runs (over instances × seeds) that achieved the δ-target within t*.

Why:
- SR captures the probability that a single run will be good enough within a practical time budget.
- Multiple t* values show the shape of the success-time trade-off.

## Risks / Trade-offs

- [Some runs never reach the BKS target] -> TTT is undefined for those runs; report as censored and use Kaplan-Meier if needed, or simply report SR without a TTT value.
- [Checkpoint timestamps may drift slightly from nominal values] -> Use a tolerance window (±5% of nominal) when matching checkpoint events to time slots.
- [MA|PM may not use wall-time stopping] -> Confirm whether MA|PM generates checkpoint events; if not, its anytime curve may only have a final point.

## Migration Plan

1. Create `scripts/analyze_anytime.py` reading `results/<run_id>/events.csv` and `data/reference/bks.csv`.
2. Extract checkpoint events and compute RPD at each checkpoint time.
3. Aggregate over seeds: mean ± std RPD at each time point per `(instance, algorithm)`.
4. Extract `new_incumbent` events and compute TTT at each δ target.
5. Compute SR(δ, t*) over all instances and seeds.
6. Write `analysis/convergence_profiles.csv` and `analysis/ttt_table.csv`.

## Open Questions

- Should convergence profiles be averaged over all instances, or stratified by instance size group (small/medium/large)?
- If MA|PM generates no checkpoint events, should its single final result be treated as a single-point profile?
- Should the Kaplan-Meier estimator be used for TTT when many runs are censored, or is a plain success rate sufficient?
