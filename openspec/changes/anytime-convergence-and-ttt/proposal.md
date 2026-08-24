## Why

Final-cost comparisons do not reveal when improvements occur or how algorithms behave under tight budgets. The checkpoint data in `events.csv` and the time-to-target data in `time_to_target_summary.csv` enable convergence curves and TTT analysis that answer whether A3CD's gains arrive early or only at the end, and whether A0 dominates under short budgets. These are required for the anytime and equal-time results sections of the thesis.

## What Changes

- Add `scripts/analyze_anytime.py` that:
  - Reads `events.csv` and reconstructs `best_cost(t)` per `(instancia, algoritmo, seed)` from `checkpoint` events
  - Normalizes quality using `RPD(t) = 100 * (z(t) - B_i^exp) / B_i^exp`
  - Computes per-checkpoint statistics: median RPD, P25, P75, fraction of runs at best, cumulative incumbents found
  - Separates by scale group: n=20, n=50, n=100, n=200
  - Reads `time_to_target_summary.csv` and extends it with `delta = 0.05, 0.02, 0.01`, success rates, median TTT, and best TTT per `(instancia, algoritmo)`
- Produce `tables/anytime_checkpoints.csv`, `tables/ttt_extended.csv`, and per-scale convergence data files under the run directory.

## Capabilities

### New Capabilities
- `anytime-quality-analysis`: Reconstructs normalized convergence trajectories from checkpoint events, computes per-scale convergence statistics, and extends time-to-target analysis with multiple delta targets and per-scale breakdowns.

### Modified Capabilities
- None.

## Impact

- Pure Python post-processing; no changes to C++ code.
- Depends on `events.csv` and `time_to_target_summary.csv` from the campaign execution phase.
- Produces data for convergence figures and TTT table in the thesis.
