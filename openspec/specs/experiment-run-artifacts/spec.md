## Purpose
Define how experiment workflows emit traceable, structured, and penalty-aware run artifacts.

## Requirements

### Requirement: Each experiment execution SHALL produce a traceable run artifact set
The system SHALL write the outputs of each benchmark, validation, or analysis execution into a dedicated run artifact set that preserves run identity, configuration context, and produced results.

#### Scenario: Repeated experiment runs do not overwrite each other ambiguously
- **WHEN** a user executes the benchmark or validation workflow multiple times
- **THEN** each execution MUST produce artifacts that can be distinguished by run identity rather than silently collapsing into the same conventional output filenames

#### Scenario: Run provenance is available after execution
- **WHEN** a user inspects a completed experiment run
- **THEN** the run artifacts MUST expose enough metadata to identify the workflow mode, participating algorithms, and the configuration context that produced the exported results

### Requirement: Run artifacts SHALL separate human logs from structured results
The system SHALL distinguish between console-oriented progress output, technical logs, and machine-readable result artifacts such as summaries, detailed run records, JSON exports, and plots.

#### Scenario: Structured data is consumed by post-processing
- **WHEN** a user or script needs to analyze benchmark or validation results programmatically
- **THEN** it MUST be able to rely on structured artifacts rather than parsing console text or mixed-purpose log files

#### Scenario: Solver and backend logs remain associated with a run
- **WHEN** a workflow produces backend or diagnostic logs, including external master-solver logs
- **THEN** those logs MUST remain attached to the run artifact set that generated them

### Requirement: Validation and penalty-sensitive correctness SHALL remain visible in exports
The system SHALL preserve validation outcomes and penalty-aware result interpretation in the exported run artifacts so reorganizing the workflow does not hide infeasibility or objective inflation.

#### Scenario: A reported solution includes penalties or validation failures
- **WHEN** an experiment run produces a solution with unassigned clients, depot-capacity excess, or failed validation rules
- **THEN** the exported artifacts MUST retain enough status information for the user to distinguish that result from a clean feasible solution
