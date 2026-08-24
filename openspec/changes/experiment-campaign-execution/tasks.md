## 1. Environment Verification

- [x] 1.1 Confirm the project builds cleanly on the target machine: `cmake -B build -S . && cmake --build build`
- [x] 1.2 Verify HiGHS is on `PATH` and returns a valid version string: `highs --version`
- [x] 1.3 Confirm `data/instances/benchmark/` contains the expected Prodhon `.dat` files and that `data/reference/bks.csv` is present

## 2. Smoke Test

- [x] 2.1 Run a single small instance with one seed in `ablation` mode to confirm `summary.csv` and `events.csv` are generated: `./build/run_benchmark data/instances/benchmark/coord10-2-1.dat data/reference/bks.csv ablation`
- [x] 2.2 Inspect `summary.csv` columns against the required schema: `instance, algorithm, seed, replication, rpd, best_cost, mean_cost, ...`
- [x] 2.3 Inspect `events.csv` to confirm checkpoint events appear at `{1,5,10,30,60,120,300}` s with all `TraceEvent` fields non-null

## 3. ALNS Ablation Campaign (A0/A1/A2/A2R/A3C/A3D/A3CD — sin MA|PM)

- [ ] 3.1 Execute the ablation benchmark over all instances: `./build/run_benchmark data/instances/benchmark data/reference/bks.csv ablation`
- [ ] 3.2 Verify row count in `summary.csv`: should equal `n_instances × 7 variants × 10 seeds`
- [ ] 3.3 Identify any crashes or incomplete runs and re-run those cells before proceeding

## 4. (Opcional) Full Campaign Including MA|PM

- [ ] 4.1 Execute the full benchmark if MA|PM comparison is needed: `./build/run_benchmark data/instances/benchmark data/reference/bks.csv suite`
- [ ] 4.2 Verify row count in `summary.csv`: should equal `n_instances × 8 variants × 10 seeds`
- [ ] 4.3 Verify `events.csv` has at least one `checkpoint` event per `(instance, algorithm, seed)` triple

## 5. Completeness Check And Re-runs

- [ ] 5.1 Write or run a completeness check script that identifies any missing `(instance, variant, seed)` combinations in `summary.csv`
- [ ] 5.2 Re-run any missing cells individually
- [ ] 5.3 Confirm final `summary.csv` has zero missing cells before declaring Phase 1 complete

## 6. Canonical Snapshot

- [ ] 6.1 Assign a `run_id` (e.g., `2026-07-25-full`) and move outputs to `results/<run_id>/`
- [ ] 6.2 Record build environment: compiler version, HiGHS version, OS, CPU in `results/<run_id>/metadata.json`
- [ ] 6.3 Commit `results/<run_id>/summary.csv` and `results/<run_id>/events.csv` as the canonical artifacts for downstream phases
