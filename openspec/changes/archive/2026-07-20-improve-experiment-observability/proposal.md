## Why

The project already produces useful benchmark, validation, JSON, and plotting outputs, but the experiment workflow is fragmented across `benchmark.cpp`, `validate.cpp`, `graficos.cpp`, `plot_graficos.py`, and ad hoc files emitted into the repository root or `build/`. Capturing a dedicated transformation now makes LRP experimentation more reproducible, easier to inspect, and easier to evolve without duplicating configuration, reporting, and statistics logic.

## What Changes

- Define a unified experiment workflow architecture for benchmark, validation, single-run exports, and plotting.
- Standardize where run artifacts are written, including summaries, per-run details, logs, JSON outputs, and generated plots.
- Define a shared reporting model so ALNS, ALNS-SPL, and MA|PM expose comparable experiment statistics without driver-specific extraction logic.
- Define how benchmark, validation, and graph-generation flows share configuration, recipe selection, and console/CSV/JSON reporting behavior.
- Define an explicit statistics-and-visualization layer so post-processing scripts consume structured run artifacts instead of disconnected CSV conventions.

## Capabilities

### New Capabilities
- `experiment-driver-organization`: Defines how benchmark, validation, and graph-oriented executables share common experiment configuration, runner, and reporting responsibilities.
- `experiment-run-artifacts`: Defines the required directory structure, metadata, logs, and exported files for each experiment run so outputs remain traceable and reproducible.
- `experiment-statistics-and-visualization`: Defines the structured statistics surface and plotting inputs needed to compare ALNS, ALNS-SPL, and MA|PM consistently.

### Modified Capabilities
- None.

## Impact

- Affects experiment-facing code in `benchmark.cpp`, `validate.cpp`, `graficos.cpp`, `plot_graficos.py`, and `main.cpp`.
- Likely introduces shared experiment/reporting modules under `src/` and may reshape how `ResultadoAlgoritmo` or adjacent reporting structures are used.
- Impacts benchmark and validation workflow behavior directly, plus JSON export, logs, and plot generation conventions.
- Does not implement a new solver; this is an experiment-architecture and observability change focused on project order, reproducibility, and control.
