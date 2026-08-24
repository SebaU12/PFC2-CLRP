## Purpose
Define the common reporting and visualization surface for experiment statistics and solver observability.

## Requirements

### Requirement: Experiment statistics SHALL be exported through a common reporting surface
The system SHALL expose benchmark, validation, convergence, diversity, and algorithm-specific observability through a shared reporting surface that remains comparable across ALNS, ALNS-SPL, and MA|PM.

#### Scenario: Baseline and hybrid solvers are compared together
- **WHEN** a workflow reports results for ALNS, ALNS-SPL variants, and MA|PM in the same experiment campaign
- **THEN** the exported statistics MUST preserve a common comparable core while allowing algorithm-specific metrics to remain visible without driver-specific ad hoc extraction conventions

#### Scenario: Existing solver result compatibility is preserved
- **WHEN** experiment statistics are exported or transformed for reporting
- **THEN** they MUST remain grounded in `ResultadoAlgoritmo`, including compatibility with `historial_mejoras`, optional `historial_diversidad`, and `EstadoLRP`-based solution validation

### Requirement: Visualization inputs SHALL derive from structured experiment artifacts
The system SHALL define plot-generation inputs in terms of the structured experiment artifacts rather than requiring a disconnected family of manually coordinated CSV exports.

#### Scenario: A user generates convergence or diversity plots
- **WHEN** the plotting workflow is executed after benchmark or analysis runs
- **THEN** it MUST consume structured experiment artifacts whose provenance matches the underlying run outputs

#### Scenario: Tables and plots refer to the same experiment evidence
- **WHEN** a benchmark summary and a generated plot describe the same campaign
- **THEN** both outputs MUST be derivable from the same recorded run artifacts so they remain consistent with each other

### Requirement: Algorithm-specific observability SHALL remain first-class in experiment outputs
The system SHALL support named experiment statistics for solver-specific diagnostics, including ALNS-SPL metrics such as reinjections, master timings, active-column rate, and best-solution origin, without weakening cross-algorithm comparability.

#### Scenario: ALNS-SPL contributes richer diagnostics than baseline ALNS
- **WHEN** ALNS-SPL exposes metrics that do not exist for every solver
- **THEN** the reporting surface MUST preserve those diagnostics in a structured way without forcing benchmark or validation drivers to hard-code one-off extraction logic into their main execution flow
