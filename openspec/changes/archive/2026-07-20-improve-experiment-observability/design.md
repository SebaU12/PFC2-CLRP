## Context

The repository already has the raw pieces of an experiment platform, but they are distributed across multiple entrypoints with overlapping responsibilities. `benchmark.cpp`, `validate.cpp`, and `graficos.cpp` each rebuild parts of the same workflow: base configuration, algorithm recipe selection, execution timing, result extraction, and export. `plot_graficos.py` then consumes a second family of CSVs with conventions that are separate from the benchmark and validation exports, while `main.cpp` still emits standalone JSON and console diagnostics outside any shared run structure.

This creates three practical problems for the project:

1. Experiment logic is duplicated, so reproducibility changes have to be repeated in several places.
2. Outputs are hard to trace because CSV, JSON, and log files are emitted into the repository root or `build/` without a shared run identity.
3. Statistics are richer in some flows than others, especially for ALNS-SPL, which currently exposes important metrics through driver-specific extraction rather than a unified reporting surface.

The change does not introduce a new solver. It reorganizes the experimentation layer around the existing solver contract in `src/algoritmo.h`, where all algorithms still execute over `EstadoLRP` and return `ResultadoAlgoritmo`. The design therefore operates directly on `EstadoLRP` as the canonical solution boundary and does not introduce a new optimization encoding.

## Goals / Non-Goals

**Goals:**
- Preserve the current `IAlgoritmo` / `ResultadoAlgoritmo` / `EstadoLRP` contract while making experiment drivers share one architecture.
- Define a single run-artifact model for benchmark, validation, single-solver exports, and plot generation.
- Make ALNS, ALNS-SPL, and MA|PM outputs comparable through a common reporting surface instead of driver-local extraction code.
- Separate experiment execution, reporting, artifact layout, and visualization concerns so the project gains more control over reproducibility and future refactors.
- Keep benchmark and validation as first-class architectural layers, not ad hoc utilities.

**Non-Goals:**
- Changing `EstadoLRP::objective()` or the feasibility rules enforced by validation.
- Replacing the current solver families or changing their search behavior as part of this planning change.
- Mandating a specific plotting library beyond defining the required input/output contracts.
- Turning OpenSpec artifacts themselves into the runtime reporting system.

## Decisions

### Decision: introduce a dedicated experiment architecture layer
The project should define a shared experiment layer under `src/` for reusable concerns such as configuration presets, recipe catalogs, execution runners, artifact paths, and report exporters.

Why:
- The same responsibilities are currently duplicated in `benchmark.cpp`, `validate.cpp`, and `graficos.cpp`.
- Centralizing them reduces drift between benchmark and validation protocols.
- It keeps entrypoints small and makes it easier to add future experiment modes without copying logic again.

Alternatives considered:
- Keep each executable self-contained: rejected because the current duplication already makes statistics, output formats, and configuration harder to control.

### Decision: keep solver outputs centered on `ResultadoAlgoritmo`, enrich reporting beside it
The design should preserve `ResultadoAlgoritmo` as the canonical execution result returned by each solver, while defining a shared experiment-level result envelope that adds timing, validation, artifact metadata, and algorithm-specific observations.

Why:
- `ResultadoAlgoritmo` is already the integration point across ALNS, ALNS-SPL, MA|PM, and future solvers.
- Benchmarking and validation need more context than the pure solver return type provides.
- A separate envelope keeps the solver contract stable while making reporting more expressive.

Alternatives considered:
- Push all experiment metadata directly into `ResultadoAlgoritmo`: rejected because not every metric belongs to the solver boundary, and some are only meaningful in experiment workflows.

### Decision: standardize every execution around a run directory with structured artifacts
Each benchmark, validation, or analysis execution should write into a dedicated run directory containing machine-readable summaries, per-instance or per-algorithm detail files, logs, and generated figures.

Why:
- The current mixture of root-level and `build/` outputs makes provenance unclear.
- A run directory allows exact association between configuration, input set, logs, and exported statistics.
- This is the cleanest path to reproducibility for LRP experimentation.

Alternatives considered:
- Continue writing conventional filenames like `resultados_benchmark_suite.csv`: rejected because repeated runs overwrite or fragment results and obscure which configuration produced them.

### Decision: separate console reporting from structured reporting
Human-oriented progress output and machine-oriented exports should be distinct responsibilities.

Why:
- Console summaries need to stay concise and readable during long runs.
- CSV and JSON exports need richer detail, stable schemas, and no dependence on terminal formatting.
- This separation reduces the temptation to parse logs as data.

Alternatives considered:
- Use console output as the primary record and keep CSV minimal: rejected because it weakens reproducibility and makes post-processing fragile.

### Decision: unify benchmark, validation, and plotting around the same statistics surface
The plotting workflow should consume the same run artifacts produced by benchmark/validation-oriented runners, rather than a separate family of CSV files with different semantics.

Why:
- Today `graficos.cpp` and `plot_graficos.py` form a parallel reporting path.
- A single statistics surface keeps convergence, diversity, final gap, validation status, and ALNS-SPL diagnostics aligned.
- It makes future statistical analysis easier because all evidence comes from one artifact model.

Alternatives considered:
- Leave plotting as a specialized side pipeline: rejected because it preserves duplication and weakens traceability between tables, plots, and raw runs.

### Decision: normalize algorithm-specific metrics through named experiment statistics
ALNS-SPL-specific observability, such as reinjections, master timings, active-column rate, or best-solution origin, should be captured through a normalized statistics mechanism instead of ad hoc driver code.

Why:
- The current `dynamic_cast`-based extraction in `benchmark.cpp` leaks algorithm knowledge into the driver.
- A named statistics mechanism keeps the experiment layer extensible when new solvers expose new diagnostics.
- It preserves comparability while still allowing solver-specific detail.

Alternatives considered:
- Keep ALNS-SPL extraction embedded in benchmark only: rejected because it will not scale to validation, plots, or future solvers.

### Decision: keep correctness and comparability checks embedded in the experiment layer
The reorganized workflow should continue validating feasibility, penalty-sensitive objective consistency, and solver comparability inside the experiment drivers.

Why:
- Large objective values can include penalty terms for unassigned clients or depot-capacity violations, so experiment outputs must continue distinguishing valid from invalid solutions.
- Reorganization must not weaken existing comparability between ALNS, ALNS-SPL, MA|PM, and brute force.
- Validation status is a first-class experiment outcome, not a cosmetic detail.

Alternatives considered:
- Treat validation as an optional post-process outside the run pipeline: rejected because it would reduce confidence in reported results.

## Risks / Trade-offs

- [A new experiment layer can become over-engineered] -> Keep the layer narrowly focused on configuration, execution, artifacts, and reporting rather than introducing an unnecessary framework.
- [Driver consolidation may accidentally change benchmark or validation behavior] -> Define specs in terms of observable outputs and preserve compatibility with `ResultadoAlgoritmo` and `EstadoLRP` validation.
- [Structured artifacts may duplicate data and increase disk usage] -> Separate summary files from detailed per-run files and make heavy traces optional by configuration.
- [Algorithm-specific metrics may not map cleanly across solvers] -> Use a normalized core result plus optional named metrics instead of forcing identical fields for all solvers.
- [Moving outputs out of root/build may break existing habits or scripts] -> Keep migration explicit and define compatibility expectations in the artifact specs.
- [Plot unification may expose missing fields in historical CSV formats] -> Treat the new run-artifact model as the source of truth and consider older CSVs legacy inputs.
- [Refactoring reporting can hide feasibility regressions] -> Preserve validation status, rule-level flags, and penalty-aware summaries in the structured exports.

## Migration Plan

Implementation should proceed in layers:

1. Define shared experiment concepts: configuration presets, recipes, runner result envelope, and artifact path rules.
2. Move benchmark onto the shared layer first because it currently carries the richest statistics burden.
3. Move validation onto the same layer while preserving brute-force comparability and small-instance checks.
4. Align `main.cpp` JSON export and single-run diagnostics with the artifact conventions where appropriate.
5. Replace the isolated graph-export pipeline with plotting inputs derived from the shared run artifacts.
6. Review whether legacy root-level or `build/` outputs remain necessary or should become compatibility shims only.

Rollback strategy:
- The existing executables can keep their current behavior until each new shared layer is validated.
- Legacy export paths can remain temporarily available while downstream scripts migrate.

## Open Questions

- Should the shared experiment result envelope live next to `ResultadoAlgoritmo` in `src/algoritmo.h`, or in a dedicated experiment module that wraps it?
- Which artifact formats should be mandatory for every run: CSV only, JSON only, or both summary CSV plus detailed JSON?
- How much of the current `main.cpp` diagnostic output belongs in structured run artifacts versus interactive CLI output?
- Should plotting remain Python-driven with standardized inputs, or should some lightweight report generation move into C++?
- What compatibility window should be kept for existing filenames such as `resultados_benchmark_suite.csv` and `resultados_validacion_ablation.csv`?
