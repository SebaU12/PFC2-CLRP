## Purpose
Define the shared architecture and responsibilities for experiment drivers.

## Requirements

### Requirement: Experiment drivers SHALL share a common execution architecture
The system SHALL define a shared experiment-driver architecture for benchmark, validation, and graph-oriented workflows so that configuration presets, algorithm recipes, execution timing, result collection, and reporting responsibilities are not redefined independently in each executable.

#### Scenario: Benchmark and validation use the same experiment concepts
- **WHEN** the project defines or updates experiment configuration, algorithm recipes, or execution reporting behavior
- **THEN** benchmark and validation workflows MUST consume the same shared concepts rather than duplicating independent logic in separate entrypoints

#### Scenario: Solver integration remains compatible with the current contract
- **WHEN** an experiment driver executes ALNS, ALNS-SPL, MA|PM, or a future solver
- **THEN** it MUST continue invoking the solver through `IAlgoritmo::ejecutar(const EstadoLRP&)` and preserve `EstadoLRP`-based validation compatibility

### Requirement: Entry points SHALL remain thin orchestration layers
The system SHALL keep top-level executables focused on argument parsing, mode selection, and high-level orchestration, while shared experiment services own reusable configuration, execution, and reporting logic.

#### Scenario: A new experiment mode is introduced
- **WHEN** the project adds a new benchmark mode, validation mode, or analysis mode
- **THEN** the behavior MUST be assembled from the shared experiment architecture instead of copying large blocks of workflow logic into a new entrypoint

#### Scenario: Driver-specific behavior is still allowed at the edges
- **WHEN** benchmark, validation, or graph workflows need different high-level outputs
- **THEN** those differences MUST appear as orchestration choices over shared services rather than as separate reimplementations of core execution flow
