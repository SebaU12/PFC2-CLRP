## 1. Shared Experiment Architecture

- [x] 1.1 Define the shared experiment concepts and module boundaries for configuration presets, recipe catalogs, execution runners, artifact paths, and report exporters
- [x] 1.2 Identify which responsibilities move out of `benchmark.cpp`, `validate.cpp`, `graficos.cpp`, and `main.cpp` versus which remain entrypoint-specific
- [x] 1.3 Verify that the proposed shared architecture preserves execution through `IAlgoritmo`, `ResultadoAlgoritmo`, and `EstadoLRP`

## 2. Run Artifact Standardization

- [x] 2.1 Define the run directory layout for summaries, detailed records, logs, JSON outputs, and generated plots
- [x] 2.2 Define the minimum metadata that every run artifact set must record for provenance and reproducibility
- [x] 2.3 Define how validation status, penalty-sensitive objective interpretation, and backend logs remain visible inside exported run artifacts

## 3. Common Reporting Surface

- [x] 3.1 Define the shared experiment-level result envelope that wraps solver outputs with timing, validation, and named statistics
- [x] 3.2 Define how ALNS-SPL-specific observability is exported without hard-coding one-off extraction logic into each driver
- [x] 3.3 Verify that the common reporting surface remains comparable across ALNS, ALNS-SPL, and MA|PM while preserving optional solver-specific diagnostics

## 4. Driver Migration Plan

- [x] 4.1 Refactor the benchmark workflow onto the shared experiment layer while preserving BKS comparison behavior and current comparability expectations
- [x] 4.2 Refactor the validation workflow onto the shared experiment layer while preserving brute-force comparison semantics and small-instance evidence
- [x] 4.3 Align single-run JSON export and graph-generation workflows with the new artifact and reporting conventions

## 5. Visualization And Compatibility

- [x] 5.1 Define the plotting inputs that will be derived from shared experiment artifacts instead of isolated CSV conventions
- [x] 5.2 Decide which legacy output filenames remain as compatibility shims and which become deprecated under the new run-artifact model
- [x] 5.3 Verify the end-to-end workflow by producing a benchmark or validation run whose summaries, detailed artifacts, logs, and plots all point back to the same run identity
