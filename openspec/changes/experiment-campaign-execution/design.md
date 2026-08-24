## Context

The codebase already implements the full measurement infrastructure: 10 seeds `{11,23,37,41,53,67,79,83,97,101}`, wall-time stopping at 1200 s per run, timed checkpoints at `{1,5,10,30,60,120,300}` s, `events.csv` with per-event `TraceEvent` records, `summary.csv` with RPD-based aggregates, and 8 variants (A0/A1/A2/A2R/A3C/A3D/A3CD/MA|PM). The `run_benchmark` executable in `suite` mode orchestrates the full loop `instances × variants × seeds`. What is missing is the actual execution of the campaign on the complete Prodhon benchmark set, integrity verification of the output files, and a clean results snapshot that the analysis phases can consume.

## Goals / Non-Goals

**Goals:**
- Execute the full experimental campaign and produce verified output files under `results/<run_id>/`.
- Confirm that every `(instance, variant, seed)` triple produces exactly one row in `summary.csv` and that no run terminated early due to crash or timeout violation.
- Validate that `events.csv` contains checkpoint events for each run and that all required columns are present and non-null.
- Produce a canonical `run_id` that all downstream analysis phases will reference.

**Non-Goals:**
- Changing any algorithm code or measurement logic.
- Running on instances outside the Prodhon benchmark set.
- Performing any statistical analysis in this phase.

## Decisions

### Decision: run in `suite` mode with wall-time stopping at 1200 s
The `run_benchmark` executable already supports `suite` mode and wall-time stopping. All 8 variants share the same wall-time budget to ensure fair comparison.

Why:
- The document specifies 1200 min total — interpreted as 1200 s per run given the per-instance context of the Prodhon benchmark. This matches `ConfigALNS::time_limit_sec = 1200`.
- Using wall-time rather than iteration count eliminates machine-speed bias between variants.

Alternatives considered:
- Fixed iteration count: rejected because ALNS-SPL variants spend time in HiGHS calls, making equal iterations unfair.

### Decision: use a fixed `run_id` derived from date and machine hostname
The output directory `results/<run_id>/` should encode when and where the campaign ran so results remain traceable.

Why:
- Multiple partial campaign attempts on different machines must not silently overwrite each other.
- Downstream analysis scripts reference the `run_id` explicitly.

### Decision: verify completeness before declaring the campaign done
A post-run check script should count rows in `summary.csv` and cross-reference against `instances × 8 variants × 10 seeds`. Any missing cell must be re-run individually before moving to Phase 2.

Why:
- A single missing seed/variant pair can distort paired comparisons and W/T/L counts.

Alternatives considered:
- Trust that no run crashed: rejected because HiGHS CLI can silently fail on memory limits.

### Decision: store `events.csv` and `summary.csv` as the canonical artifacts
Both files are sufficient for all downstream analysis. Raw per-run JSON artifacts are optional and may be omitted from the committed snapshot to limit repository size.

Why:
- `summary.csv` covers Phases 2–3 (ablation, statistics).
- `events.csv` covers Phases 4–5 (anytime, master decomposition).
- Committing only CSVs keeps the diff manageable.

## Risks / Trade-offs

- [HiGHS CLI unavailable on target machine] -> Install HiGHS and verify with a smoke-test solve before starting the full campaign.
- [Campaign runtime exceeds available wall clock] -> Use `screening` mode (A0/A1/A2/A2R/A3CD) for a quick first pass; extend to full 8 variants once infrastructure is confirmed.
- [Disk space: `events.csv` can be large for 200-client instances] -> Estimate ~50 MB per large instance × 8 variants × 10 seeds; allocate at least 50 GB before starting.
- [Crash mid-campaign loses partial results] -> Each run writes its own `events.csv` incrementally via checkpoints; re-runs are safe to restart from any incomplete cell.
- [Determinism between machines] -> Record compiler version, HiGHS version, and OS in `metadata.json`; do not mix results from different machines.

## Migration Plan

1. Confirm build compiles cleanly on target machine (`cmake -B build -S . && cmake --build build`).
2. Verify HiGHS binary is on `PATH` and responds to `highs --version`.
3. Run a smoke test on one small instance (`coord10-2-1.dat`) with one seed to confirm `summary.csv` and `events.csv` are generated.
4. Execute the full campaign: `./build/run_benchmark data/instances/benchmark data/reference/bks.csv suite`.
5. Run completeness check: count rows in `summary.csv`, compare to `n_instances × 8 × 10`.
6. Re-run any missing cells individually using `lrp_solve` with explicit variant and seed flags.
7. Commit `results/<run_id>/summary.csv` and `results/<run_id>/events.csv` as the canonical snapshot.

## Open Questions

- What is the exact count of Prodhon benchmark instances to be used? (need to confirm which `.dat` files are in `data/instances/benchmark/`)
- Is `screening` mode sufficient for a first publication pass, or does the full 8-variant campaign need to complete before any analysis can start?
- Should MA|PM also run with 10 seeds × 1200 s, or does it use its own default iteration budget?
