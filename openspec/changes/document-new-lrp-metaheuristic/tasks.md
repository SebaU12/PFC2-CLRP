## 1. Solver Contract

- [ ] 1.1 Create a new solver module under `src/<name>/` with a class inheriting from `IAlgoritmo`
- [ ] 1.2 Implement `ejecutar(const EstadoLRP&)` so the solver returns a complete `ResultadoAlgoritmo`
- [ ] 1.3 Decide whether the solver will optimize `EstadoLRP` directly or use a custom internal representation with explicit conversion boundaries

## 2. Project Integration

- [ ] 2.1 Register the new solver library in `CMakeLists.txt` and link it into the executables that use it
- [ ] 2.2 Add factory-style construction of the new solver in the experiment drivers alongside ALNS and MA|PM
- [ ] 2.3 Provide a direct execution path for the new solver so it can be run on a single instance during development

## 3. Experimental Verification

- [ ] 3.1 Run the solver on shared benchmark instances and capture comparable cost, time, and iteration outputs
- [ ] 3.2 Execute the validation workflow on small instances to compare the new solver against brute force
- [ ] 3.3 Review feasibility and objective consistency of returned `EstadoLRP` solutions before treating results as experimental evidence
