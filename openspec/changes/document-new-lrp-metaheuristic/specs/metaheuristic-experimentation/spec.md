## ADDED Requirements

### Requirement: New metaheuristics expose a common solver contract
The project SHALL require every new LRP metaheuristic to integrate through the shared `IAlgoritmo` interface and to return a complete `ResultadoAlgoritmo` so that experiment drivers can invoke it without knowing its internal design.

#### Scenario: Benchmark invokes a new solver generically
- **WHEN** a new metaheuristic is added to the experiment workflow
- **THEN** the benchmark layer can construct it and call `ejecutar(const EstadoLRP&)` through `IAlgoritmo`

#### Scenario: Solver reports comparable results
- **WHEN** a new metaheuristic finishes execution
- **THEN** it returns `mejor_estado`, `costo_inicial`, `costo_final`, `iteraciones`, and `historial_mejoras` in `ResultadoAlgoritmo`

### Requirement: New metaheuristics preserve the canonical solution boundary
The project SHALL treat `EstadoLRP` as the canonical boundary representation for all solvers, even when an algorithm uses an internal encoding such as chromosomes, neighborhoods, or clusters.

#### Scenario: Solver operates directly on routes
- **WHEN** a metaheuristic uses route-level moves on the domain model
- **THEN** it accepts the initial `EstadoLRP`, evaluates candidate states with the shared objective semantics, and returns the best state as `EstadoLRP`

#### Scenario: Solver uses a custom internal representation
- **WHEN** a metaheuristic uses an internal representation different from `EstadoLRP`
- **THEN** it defines an explicit conversion from the initial `EstadoLRP` into that representation and converts the final best solution back into `EstadoLRP`

### Requirement: New metaheuristics integrate into the experiment workflow
The project SHALL define integration of a new metaheuristic as build-system registration plus inclusion in the existing execution and evaluation workflow.

#### Scenario: Build registration
- **WHEN** a new solver module is introduced
- **THEN** `CMakeLists.txt` includes a dedicated library target for the solver and links it into the executables that use it

#### Scenario: Comparative experimentation
- **WHEN** a new metaheuristic is considered ready for experiments
- **THEN** it can be instantiated from the benchmarking workflow and compared against the existing algorithms on shared instances and metrics

#### Scenario: Correctness validation
- **WHEN** a new metaheuristic is introduced for small instances
- **THEN** it can be executed in the validation workflow alongside brute force to assess feasibility and cost quality
