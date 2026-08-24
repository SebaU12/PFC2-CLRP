## Context

`propuesta.tex` defines ALNS-SPL as a new matheuristic layer over the existing ALNS codebase for the CLRP. The repository already has the pieces needed to host it: a canonical LRP state model (`EstadoLRP`), a shared solver interface (`IAlgoritmo`), a baseline ALNS workflow with destroy/repair operators, a benchmark driver, and a brute-force validation path for small instances.

ALNS-SPL is cross-cutting because it is not just a new local operator. It introduces a new architectural loop exactly aligned with Algorithm 1 of `propuesta.tex`:

1. ALNS generates candidate solutions and route columns.
2. A route pool stores unique columns.
3. A Set Covering / Location master solves over the current pool.
4. LP duals guide future ALNS destruction decisions.
5. Improved master solutions are reinjected into the search.

This means the change touches solver orchestration, route memory, MIP/LP integration, experiment drivers, reproducibility rules, and reporting.

## Goals / Non-Goals

**Goals:**
- Introduce ALNS-SPL as a new solver that still conforms to `IAlgoritmo` and returns `EstadoLRP` through `ResultadoAlgoritmo`.
- Preserve the current `EstadoLRP` boundary while adding a route-pool and master-problem subsystem.
- Make the implementation incremental so the proposal's A1, A2, and A3 ablations can be built and tested in order.
- Keep results comparable to current ALNS and MA|PM through the existing benchmark and validation workflows.
- Capture reproducibility requirements for LP/MIP solver configuration, deterministic execution, and ablation metrics.

**Non-Goals:**
- Replacing the existing ALNS or MA|PM implementations.
- Changing the definition of `EstadoLRP::objective()`.
- Generalizing the framework to unrelated routing variants in this change.
- Committing to a final low-level solver API before dependency selection and build integration are validated.

## Decisions

### Decision: implement ALNS-SPL as a dedicated solver module
ALNS-SPL should live in a new module such as `src/alns_spl/` with its own `solver.h` / `solver.cpp`, implementing `IAlgoritmo`.

Why:
- It preserves the repository's pattern of one solver family per module.
- It keeps ALNS-SPL experiments isolated from the baseline ALNS implementation.
- It allows the project to benchmark ALNS, MA|PM, and ALNS-SPL as separate peers.

Alternatives considered:
- Extend `src/alns/` in place: rejected because it would blur baseline ALNS behavior with the hybrid method and make ablations harder to reproduce.

### Decision: keep `EstadoLRP` as the canonical external state, add an internal route-column memory
ALNS-SPL should operate on `EstadoLRP` as its external search state while maintaining an internal pool of route columns and master metadata.

Why:
- The existing objective, validation, export, and benchmarking infrastructure already depend on `EstadoLRP`.
- The proposal's route pool is a memory structure, not a replacement for the solution boundary.
- This choice aligns with the repository rule that new metaheuristics may use auxiliary structures but must return `EstadoLRP`.

Alternatives considered:
- Convert the whole search to a master-column representation: rejected because it would require reimplementing most ALNS operators and break reuse of existing domain logic.

### Decision: structure ALNS-SPL into four subcomponents
The planned module should separate responsibilities:
- `pool`: route hashing, deduplication, size control, protected columns
- `master`: LP/MIP build, warm starts, dual extraction, decode, over-coverage cleanup
- `duals` or `guidance`: smoothed dual storage and reduced-cost bookkeeping
- `solver`: ALNS loop, triggers, reinjection, reheat, reporting

Why:
- The proposal separates route memory, master optimization, dual feedback, and orchestration.
- These concerns have different correctness risks and different test surfaces.

Alternatives considered:
- One monolithic ALNS-SPL file: rejected because it would make debugging of route pool, master, and dual logic unnecessarily difficult.

### Decision: implement the proposal in ablation order, not all at once
The development plan should follow the proposal's sequence and final timeline:
- Step 1: pool plus route hashing
- Step 2: HiGHS integration and master as post-process, yielding A1
- Step 3: iterative invocation plus reinjection and reheat, yielding A2
- Step 4: dual extraction plus dual-guided customer removal
- Step 5: dual-guided depot closing, completing A3 behavior
- Step 6: corrected reduced-cost pool pruning
- Step 7: warm start plus incremental model updates

Why:
- It preserves scientific traceability between architecture and claimed contribution.
- It creates checkpoints where correctness and performance can be evaluated before adding more moving parts.

Alternatives considered:
- Build the full ALNS-SPL loop first: rejected because failures would be hard to localize and would weaken the ablation story.

### Decision: treat LP/MIP solver integration as a first-class dependency boundary
The master layer should be designed around a solver backend abstraction, with HiGHS as the initial target proposed in `propuesta.tex`.

Why:
- The new capability depends on solving both an LP relaxation and a MIP over the same pool snapshot.
- Reproducibility needs explicit control of threads, time limits, seed behavior, and warm starts.

Alternatives considered:
- Hard-code MIP calls into the ALNS loop directly: rejected because it would entangle experiment orchestration with backend-specific details.

### Decision: the master uses set covering, not strict set partitioning
The planning artifacts should preserve the proposal's decision to use customer coverage constraints with `>= 1` and then clean over-coverage after decoding.

Why:
- The proposal explicitly argues this improves feasibility with a restricted pool and reduces solver friction.
- The planned post-process cleanup is part of the intended algorithm, not an incidental workaround.

Alternatives considered:
- Use equality coverage from the beginning: rejected because it would make the master less robust under an incomplete route pool.

### Decision: preserve the proposal's reviewed corrections as mandatory design constraints
The implementation plan should treat the following as non-optional architectural constraints:
- LP and MIP must run on the same immutable pool snapshot
- reduced-cost pruning must include the depot-capacity dual term
- decoded master solutions must remove redundant coverage, remove empty routes, close depots left without routes, recompute objective, and validate independently
- dual-guided customer scores may use smoothed customer duals, while pool pruning uses raw reduced costs

Why:
- These points are explicitly identified in `propuesta.tex` as corrections from review and they materially affect correctness.

Alternatives considered:
- Leave these as later optimizations: rejected because the proposal treats them as corrected core behavior, not optional polish.

### Decision: experimental outputs must expose where ALNS-SPL gains come from
ALNS-SPL should report not only final cost but also the metrics named in `propuesta.tex`: master CPU contribution, reinjection success rate, origin of `s_best`, adaptive weight of dual-guided removal, active-column rate, and convergence against wall-clock time.

Why:
- The proposal's central claim is about bidirectional dual feedback, not only final objective value.
- Without intermediate diagnostics, A1, A2, and A3 would be difficult to compare honestly.

Alternatives considered:
- Reuse only the current `historial_mejoras`: rejected because it is insufficient to explain whether improvements come from ALNS, reinjection, or final post-processing.

## Risks / Trade-offs

- [LP/MIP integration increases build and runtime complexity] -> Introduce the backend behind a dedicated master layer and validate deterministic configuration early.
- [Route-pool growth can make the master intractable] -> Enforce `|Omega|_max`, deduplication, protected columns, and corrected reduced-cost pruning once duals exist.
- [Set covering may over-cover clients and produce subtle cleanup bugs] -> Require decode, cleanup, objective recomputation, and independent validation before reinjection.
- [Dual degeneracy can make operator guidance unstable on small instances] -> Separate raw duals from smoothed duals and compare behavior in ablation runs.
- [Mixing baseline ALNS logic with ALNS-SPL triggers can hide regressions] -> Keep ALNS-SPL in its own solver module and preserve a runnable baseline ALNS path.
- [Added diagnostics may require expanding experiment result structures] -> Extend reporting carefully while preserving compatibility with `ResultadoAlgoritmo` and existing drivers.
- [Final master pass may dominate all gains] -> Record whether the best solution came from intermediate reinjection or the final pass, as required by the proposal.
- [Solver backend may break determinism] -> Force `threads=1`, fixed seeds, and explicit backend-version reporting in experiment outputs.

## Migration Plan

Implementation should proceed in the same order as the proposal timeline:
- add a new `alns_spl_lib` and a dedicated solver entry point
- implement route-pool storage, hashing, and no-duplicate validation
- integrate HiGHS and master post-processing first
- add iterative invocation, reinjection, and reheat
- add customer dual extraction and customer-guided removal
- add dual-guided depot closing with stagnation gating
- add corrected reduced-cost pruning, warm starts, and incremental model updates
- wire ALNS-SPL into benchmark and validation executables with A1/A2/A3 comparators

Rollback strategy:
- each phase can be disabled independently by preserving the baseline ALNS code path
- the route pool and master can remain compiled but unused if a later phase regresses results

## Open Questions

- Should ALNS-SPL reuse the existing destroy/repair operator catalog directly, or should a lightly refactored ALNS core be extracted for cleaner reuse?
- Does `ResultadoAlgoritmo` need new optional fields for master CPU time, reinjection count, and pool statistics, or should those live only in benchmark-specific reporting?
- How should HiGHS be integrated in `CMakeLists.txt` for portable local builds in this repo?
- Which parts of the proposal belong in solver-level tests versus benchmark-level validation?
- Should the Wilcoxon analysis and BKS group summaries live inside repo scripts or remain a post-processing step outside the solver executables?
