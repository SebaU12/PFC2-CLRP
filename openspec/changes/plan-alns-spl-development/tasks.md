## 1. Pool And Hashing

Estado: completada y verificada con `./build_openspec/test_alns_spl_pool benchmark/coord10-2-1.dat`.

- [x] 1.1 Create the route-pool data structures and route hashing strategy for ALNS-SPL columns
- [x] 1.2 Implement duplicate detection so repeated routes are not inserted twice into the pool
- [x] 1.3 Verify the pool stores valid column metadata and preserves `VAL:OK` semantics for extracted routes

## 2. HiGHS And Master Post-Process (A1)

Estado: completada y verificada con `test_alns_spl_master` y `test_alns_spl_solver`; la arquitectura usa HiGHS CLI como backend primario del master cuando esta disponible y conserva el backend interno exacto como fallback.

- [x] 2.1 Add build-system support for the ALNS-SPL module and the planned HiGHS backend
- [x] 2.2 Implement the set-covering-with-location master as a post-processing path over the current route pool
- [x] 2.3 Decode the master solution, clean over-coverage, and verify that the post-processed solution is feasible and validated, yielding the A1 variant

## 3. Iterative Reinjection And Reheat (A2)

Estado: completada y verificada con `test_alns_spl_solver`; A2 ejecuta invocaciones del master durante la busqueda, reinyeccion del incumbente mejorado, reheat parcial y un pase final con mayor presupuesto.

- [x] 3.1 Add periodic and stagnation-based master triggers inside the ALNS-SPL search loop
- [x] 3.2 Implement incumbent reinjection and partial reheating when the master improves the current search state
- [x] 3.3 Add a final master pass with a larger time budget and verify that convergence is not degraded while enabling the A2 variant

## 4. Dual Extraction And Customer-Guided Removal

Estado: completada y verificada con `test_alns_spl_master` y `test_alns_spl_solver`; la relajacion LP del mismo snapshot del master extrae `pi_j` y `mu_i`, los duales de clientes se suavizan entre invocaciones, y el operador Dual-Guided Customer Removal queda activo con fallback basal antes del primer master exitoso.

- [x] 4.1 Extract customer and depot duals from the LP relaxation on the same master snapshot used for the MIP solve
- [x] 4.2 Implement dual-guided customer removal with fallback behavior before the first successful master solve
- [x] 4.3 Verify that the adaptive-roulette weight of the customer dual-guided operator becomes observable in experiments

## 5. Dual-Guided Depot Closing

Estado: completada y verificada con `test_alns_spl_solver`; el operador unificado de cierres guiados por duales usa costo de apertura y tension dual `mu_i` con sensibilidad `eta`, y solo se activa como perturbacion efectiva tras la condicion configurada de estancamiento.

- [x] 5.1 Implement the unified depot dual-guided closing operator using depot cost, depot dual tension, and the `eta` sensitivity parameter
- [x] 5.2 Gate this high-impact operator so it activates only under the intended stagnation condition
- [x] 5.3 Verify that enabling both dual-guided operators completes the A3 variant behavior

## 6. Corrected Reduced-Cost Pruning

Estado: completada y verificada con `test_alns_spl_pruning` y `test_alns_spl_solver`; cuando `|Omega|` excede el maximo configurado, el pool usa poda fallback pre-duales o poda por costo reducido corregido `c_r - sum_j a_jr pi_j - mu_{d(r)}`, protegiendo columnas de `s_best` y de la ultima solucion del master.

- [x] 6.1 Implement reduced-cost pool pruning using both customer duals and the depot-capacity dual of each route's origin depot
- [x] 6.2 Protect columns from `s_best` and the latest master solution during pruning
- [x] 6.3 Verify that the pool remains stable under `|Omega|_max` without breaking master feasibility

## 7. Warm Start And Incremental Master Updates

Estado: completada y verificada con `test_alns_spl_master`; el master conserva una sesion incremental con orden estable de columnas, reaprovecha la solucion anterior como warm start sobre snapshots repetidos o extendidos, y reporta metricas de tiempo/iteraciones para evidenciar menor costo en invocaciones posteriores.

- [x] 7.1 Reuse the previous master solution as a warm start extended over newly added columns
- [x] 7.2 Update the master incrementally instead of rebuilding it from scratch on every invocation
- [x] 7.3 Verify that master CPU time is measurably reduced in later invocations

## 8. Experimental Drivers And Reporting

Estado: completada y verificada con `benchmark` en modo `suite`; el driver experimental ya ejecuta A0, A1, A2, A3 y MA|PM sobre el mismo flujo, exporta un CSV unificado con costos, gap, factibilidad y metricas internas de ALNS-SPL, y mantiene comparabilidad de salida por instancia y algoritmo.

- [x] 8.1 Extend benchmark workflows to run A0, A1, A2, and A3 against MA|PM and available BKS references
- [x] 8.2 Extend reporting so ALNS-SPL records reproducible solver settings, master timing, reinjection behavior, best-solution origin, adaptive operator weight, and active-column rate
- [x] 8.3 Verify comparability of outputs, including objective value, feasibility, and BKS-based gap reporting where available

## 9. Reproducibility And Statistical Evidence

Estado: completada y verificada con `validate` extendido y `benchmark` en modo `ablation`; la ablacion A0→A3 ya corre en un solo flujo, exporta agregados por instancia listos para comparar A0 vs A3, y deja visible si la mejora observada proviene de post-proceso, reinyeccion iterativa o guidance dual.

- [x] 9.1 Run deterministic small-instance checks to confirm LP/MIP settings, decoding, and validation remain stable
- [x] 9.2 Execute the full ablation sequence and confirm each stage isolates the intended contribution from `propuesta.tex`
- [x] 9.3 Aggregate A0 and A3 results so the planned paired Wilcoxon analysis can be executed on the benchmark set
- [x] 9.4 Review whether observed improvements come from post-processing, iterative reinjection, or dual-guided behavior before treating the proposal as validated
