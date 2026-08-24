## Why

The repository already contains two different LRP metaheuristics, ALNS and MA|PM, but the knowledge about how to add a third algorithm is implicit in the current code structure. Documenting the architectural contract now reduces experimentation friction and makes future comparisons reproducible.

## What Changes

- Add an OpenSpec capability that documents the architectural contract for introducing a new LRP metaheuristic into the project.
- Define the expected lifecycle of a new algorithm: instance loading, solution initialization, optimization loop, result reporting, benchmarking, and validation.
- Document the integration points required to compare a new method against ALNS, MA|PM, and brute force in the existing executables and build system.
- Capture constraints that any new metaheuristic must respect, especially the shared `IAlgoritmo` interface, `EstadoLRP` objective semantics, and the current experiment workflow.

## Capabilities

### New Capabilities
- `metaheuristic-experimentation`: Defines how the project must structure, integrate, validate, and compare new LRP metaheuristics.

### Modified Capabilities
- None.

## Impact

- Affects OpenSpec documentation for architectural guidance and experimentation workflow.
- Grounds future work in the current C++ architecture centered on `src/algoritmo.h`, `src/estado.h`, `src/alns/`, `src/mapm/`, `benchmark.cpp`, `validate.cpp`, and `CMakeLists.txt`.
- Does not change runtime behavior yet; this change is exploratory and preparatory for later implementation work.
