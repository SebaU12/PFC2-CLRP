## ADDED Requirements

### Requirement: ALNS-SPL supports staged ablation variants
The system SHALL support the exact staged ablation ladder from `propuesta.tex`: A0 baseline ALNS, A1 post-process master, A2 iterative reinjection, and A3 full dual-guided ALNS-SPL.

#### Scenario: Ablation run requests a simpler variant
- **WHEN** an experiment is configured for a reduced ALNS-SPL variant such as post-processing only or iterative reinjection without dual guidance
- **THEN** the run disables the higher-order ALNS-SPL components not included in that variant

#### Scenario: Full ALNS-SPL run is requested
- **WHEN** an experiment is configured for the complete ALNS-SPL variant
- **THEN** the run enables route pooling, iterative master reinjection, and dual-guided feedback together

### Requirement: ALNS-SPL runs reproducibly
The system SHALL expose deterministic experiment settings for solver seed, thread count, and reported backend configuration so ALNS-SPL runs can be reproduced.

#### Scenario: Reproducible run configuration is reported
- **WHEN** an ALNS-SPL experiment is executed
- **THEN** the run records the algorithm seed and the LP/MIP backend settings needed to reproduce the result

#### Scenario: HiGHS reproducibility is enforced
- **WHEN** the SPL master is solved through the planned HiGHS backend
- **THEN** the run uses deterministic settings including fixed seed and single-thread execution

### Requirement: ALNS-SPL reports evidence beyond final objective value
The system SHALL support experiment outputs that distinguish whether improvements come from baseline ALNS behavior, intermediate reinjection, or the final master pass, and that measure the proposal's named evaluation metrics.

#### Scenario: Master activity is analyzed
- **WHEN** ALNS-SPL results are exported for analysis
- **THEN** the experiment output includes enough information to measure master contribution, reinjection success, and pool-related behavior

#### Scenario: Proposal metrics are available for analysis
- **WHEN** ALNS-SPL completes an experimental run
- **THEN** the recorded outputs allow analysis of total CPU time, MIP-attributable time, reinjection success rate, origin of the best solution, adaptive weight of dual-guided removal, active-column rate, and convergence against wall-clock time

#### Scenario: ALNS-SPL is compared against existing references
- **WHEN** ALNS-SPL participates in benchmark or validation workflows
- **THEN** its outputs remain comparable to ALNS, MA|PM, brute-force validation on small instances, and BKS-based gap analysis where available

### Requirement: ALNS-SPL supports the proposal's statistical comparison workflow
The system SHALL preserve enough experiment structure to compare A0 and A3 across the benchmark set with paired statistical analysis.

#### Scenario: Ablation results are aggregated for significance testing
- **WHEN** the full benchmark campaign is completed
- **THEN** the exported results can be grouped by instance so A0 and A3 can be compared with the planned paired statistical test
