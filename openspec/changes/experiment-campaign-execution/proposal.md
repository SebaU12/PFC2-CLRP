## Why

The instrumentation layer is now complete: multiple seeds, module timers, event traces, wall-time stopping, and ablation variants A0–A3CD are all implemented. The next step is to execute the full experimental campaign in a controlled, documented way and confirm that every output file needed for analysis is actually produced and structurally correct. Without a verified campaign run, all downstream analysis phases rest on uncertain data.

## What Changes

- Document and lock the exact experimental protocol: variant set, seed set, stopping criteria, instance set, and two protocol modes (equal iterations and equal wall-time).
- Execute the full campaign in both modes and verify `summary.csv`, `events.csv`, `aggregate_summary.csv`, `instance_algorithm_summary.csv`, and `time_to_target_summary.csv` are produced with the expected schema.
- Verify that every `(instancia, algoritmo, seed)` triple is present in `summary.csv` and that no run silently failed.
- Confirm that `events.csv` contains `checkpoint` events at the configured seconds for every wall-time run.
- Document the hardware, software versions, and HiGHS configuration used so results are reproducible.

## Capabilities

### New Capabilities
- `full-campaign-protocol`: Specifies and executes the two-protocol experimental campaign (equal-iterations and equal-time) with 30 instances, 5 seeds, and 8 variants (A0/A1/A2/A2R/A3C/A3D/A3CD/MA|PM), producing a complete, verified output bundle.

### Modified Capabilities
- None.

## Impact

- Affects `apps/run_benchmark.cpp` only as a driver; no algorithmic changes.
- Produces the data files that all subsequent analysis phases depend on.
- Does not modify any solver, reporting schema, or visualization code.
