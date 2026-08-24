## Why

`propuesta.tex` defines ALNS-SPL as the next research phase of the project, but the repository still lacks a planning artifact that translates that algorithmic proposal into implementable capabilities, milestones, and validation criteria. Capturing that plan in OpenSpec now makes the development of ALNS-SPL traceable, staged, and comparable against the current ALNS and MA|PM baselines.

## What Changes

- Add OpenSpec capabilities that plan the implementation of the ALNS-SPL framework for the CLRP.
- Define the route-pool and SPL master layer as a set-covering-with-location model that combines route selection with depot-opening decisions.
- Define the iterative control flow that periodically invokes the master, reinjects improved solutions into ALNS, reheats the search, and performs a larger final master pass.
- Define the two dual-guided operators from the proposal, the corrected reduced-cost pruning rule, dual smoothing, and the LP/MIP snapshot discipline needed for valid bidirectional feedback.
- Define the exact ablation ladder A0/A1/A2/A3 and the reproducible experiment workflow needed to validate ALNS-SPL against ALNS, MA|PM, brute force, and BKS references.

## Capabilities

### New Capabilities
- `route-pool-and-spl-master`: Defines how ALNS-SPL stores route columns, solves the SPL master as set covering with depot-opening variables, and decodes validated LRP solutions.
- `iterative-master-reinjection`: Defines how the ALNS loop invokes the master by frequency or stagnation, reinjects improved master solutions, and performs final refinement.
- `dual-guided-alns-operators`: Defines how LP dual information guides the customer-removal and depot-closing operators, dual smoothing, and reduced-cost pool pruning.
- `alns-spl-experimental-evaluation`: Defines how ALNS-SPL is benchmarked, ablated, and validated reproducibly under the exact protocol of `propuesta.tex`.

### Modified Capabilities
- None.

## Impact

- Affects planning for a new solver family and likely future code under a new module such as `src/alns_spl/`.
- Introduces a future external solver dependency for LP/MIP resolution of the SPL master, with HiGHS as the proposed backend from `propuesta.tex`.
- Impacts `CMakeLists.txt`, ALNS orchestration, benchmark and validation workflows, experiment reporting, and reproducibility controls.
- Does not implement ALNS-SPL yet; this change is the development plan derived from the research proposal.
