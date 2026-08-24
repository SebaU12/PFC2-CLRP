## Context

The current repository already exposes a stable architectural seam for optimization methods: all executable workflows produce an `EstadoLRP` from parsed instance data, call a solver through `IAlgoritmo`, and then consume a uniform `ResultadoAlgoritmo`. ALNS and MA|PM demonstrate two valid internal designs over the same contract: ALNS operates directly on `EstadoLRP`, while MA|PM uses an internal chromosome representation and converts back to `EstadoLRP` at the boundary.

This change documents that seam as the preferred extension point for future experiments. The goal is not to choose a single new metaheuristic yet, but to make the project ready for systematic exploration of candidates such as VNS, ILS, Tabu Search, GRASP, or hybrids.

## Goals / Non-Goals

**Goals:**
- Make explicit the architectural contract a new metaheuristic must satisfy.
- Define the minimum integration path from new solver to benchmark and validation workflows.
- Preserve comparability with existing ALNS, MA|PM, and brute-force evaluation.
- Clarify when a new solver should operate directly on `EstadoLRP` versus when it should use an internal representation plus conversion.

**Non-Goals:**
- Selecting the final research metaheuristic.
- Implementing a solver in this change.
- Replacing ALNS, MA|PM, or the current objective function semantics.
- Redesigning the instance parser, distance matrix, or base solution model.

## Decisions

### Decision: `IAlgoritmo` remains the only mandatory external contract
All new solvers should integrate through `IAlgoritmo` and return `ResultadoAlgoritmo`.

Why:
- `benchmark.cpp` and `validate.cpp` already depend on this abstraction.
- It isolates experiment orchestration from solver internals.
- It keeps the comparison workflow stable as more algorithms are added.

Alternatives considered:
- Call each solver through custom APIs: rejected because it would duplicate experiment code and make comparisons brittle.

### Decision: `EstadoLRP` is the canonical boundary representation
Every new algorithm may use either `EstadoLRP` directly or a custom internal encoding, but it must accept a starting `EstadoLRP` and return the best solution as `EstadoLRP`.

Why:
- The objective function, validation, reporting, and JSON export already consume `EstadoLRP`.
- The project already has precedent for both styles: direct state search in ALNS and encoded search in MA|PM.

Alternatives considered:
- Standardize all solvers on a single internal representation: rejected because it would constrain research unnecessarily.

### Decision: new solver modules should follow the same layered pattern as ALNS and MA|PM
Each new method should live in `src/<name>/` and separate orchestration from internal operators, neighborhoods, or encoding utilities.

Why:
- It matches the current repository structure and keeps experimental code localized.
- It makes unit testing easier because operators and helpers can be tested independently.

Alternatives considered:
- Add the solver as one monolithic file: rejected because it raises maintenance cost and hides reusable experimental pieces.

### Decision: benchmarking and validation are mandatory integration points
A new metaheuristic is not considered integrated until it can be constructed from the experiment executables, compared in benchmarking, and checked against brute force on small instances.

Why:
- The research value of a new metaheuristic depends on reproducible comparison, not just standalone execution.
- `validate.cpp` is the existing safety net for correctness and solution quality sanity checks.

Alternatives considered:
- Add only a standalone executable first: acceptable for a spike, but insufficient as the documented target architecture.

## Risks / Trade-offs

- [Research flexibility can produce inconsistent solver outputs] -> Require every solver to populate `costo_inicial`, `costo_final`, `iteraciones`, and `historial_mejoras` consistently.
- [A custom encoding may drift away from the domain model] -> Keep explicit conversion functions to and from `EstadoLRP` as first-class boundaries.
- [Benchmarks may become harder to maintain as algorithms grow] -> Centralize solver construction behind factory-style helpers in the experiment executables.
- [A solver can optimize penalized infeasible states without enough scrutiny] -> Keep validation against `validar_solucion` and brute-force baselines as part of the experiment workflow.

## Migration Plan

This change is documentation-only, so deployment risk is minimal. Future implementation changes should follow this sequence:
- add the new solver module under `src/<name>/`
- link it in `CMakeLists.txt`
- expose construction in experiment executables
- verify on unit tests, benchmark, and validation suite

Rollback is trivial: ignore or revise the documentation if later experiments reveal a better architectural pattern.

## Open Questions

- Which third-family metaheuristic provides the strongest experimental contrast with ALNS and MA|PM: VNS, ILS, Tabu, GRASP, or a hybrid?
- Should future experiment drivers support selecting algorithms by CLI flag instead of editing constructors in code?
- Is diversity tracking in `ResultadoAlgoritmo` enough, or should the shared result contract grow to support richer diagnostics for all solvers?
