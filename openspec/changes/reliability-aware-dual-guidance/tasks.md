# Tasks: Reliability-Aware Dual Guidance

## Phase 1 — Pilot Instrumentation (C++)

- [ ] **T1.1** Añadir campos a `GuidanceState` en `solver.h`:
  - `prev_smoothed_customer_duals: vector<double>`
  - `smoothed_depot_duals: vector<double>`
  - `prev_smoothed_depot_duals: vector<double>`
  - `prev_depot_duals_raw: vector<double>` (renombrar/alias de `prev_depot_duals` si ya existe)

- [ ] **T1.2** Añadir campos a `ConfigALNSSPL` en `solver.h`:
  - `use_stabilized_customer_dual: bool = false`
  - `use_stabilized_depot_dual: bool = false`
  - `use_shadow_gate_logging: bool = false`
  - `stabilized_customer_density_threshold: double = 0.17`
  - `stabilized_customer_jaccard_threshold: double = 0.0`
  - `stabilized_depot_cosine_threshold: double = 0.0`
  - `depot_dual_ema_beta: double = 0.3`

- [ ] **T1.3** Añadir contadores a `ALNSSPLRunStats` en `solver.h`:
  - `a3cs_gate_evaluated`, `a3cs_gate_passed`, `a3cs_gate_failed_density`, `a3cs_gate_failed_jaccard`, `a3cs_gate_failed_both`, `a3cs_first_call_bypass`
  - `a3ds_gate_evaluated`, `a3ds_gate_passed`, `a3ds_gate_failed_cosine`, `a3ds_first_call_bypass`

- [ ] **T1.4** Actualizar `update_guidance_state()` / `aplicar_master()` en `solver.cpp`:
  - Guardar `prev_smoothed_customer_duals ← smoothed_customer_duals` antes de actualizar EMA.
  - Guardar `prev_depot_duals_raw ← depot_duals` antes de actualizar.
  - Calcular `smoothed_depot_duals` con EMA(β=depot_dual_ema_beta, |raw_mu|).
  - Guardar `prev_smoothed_depot_duals ← smoothed_depot_duals` (antes de actualizar).

- [ ] **T1.5** Implementar `compute_customer_gate()` en `solver.cpp`:
  - Inputs: `GuidanceState`, `ConfigALNSSPL`, `q_t`, `routed_customers`.
  - Outputs: `{passed, density, jaccard, failure_reason}`.
  - Lógica: primera llamada → bypass; sino density + Jaccard top-q_t.

- [ ] **T1.6** Implementar `compute_depot_gate()` en `solver.cpp`:
  - Inputs: `GuidanceState`, `ConfigALNSSPL`.
  - Outputs: `{passed, cosine, failure_reason}`.
  - Lógica: primera llamada → bypass; sino cosine(raw_mu_t, raw_mu_{t-1}).

- [ ] **T1.7** Añadir campos opcionales de gate a `TraceEvent` / serialización de eventos:
  - `dual_gate_applicable`, `dual_gate_passed`, `dual_gate_density`, `dual_gate_jaccard`, `dual_gate_cosine`, `dual_gate_failure_reason`, `destroy_operator_selected`, `destroy_operator_executed`.

- [ ] **T1.8** Implementar `dual_vectors.jsonl` logging en `solver.cpp`:
  - Solo cuando `use_shadow_gate_logging = true`.
  - Se emite una línea por LP solve exitoso con vectores smoothed y raw.
  - Archivo en el mismo directorio del run.

- [ ] **T1.9** Añadir shadow gate logging en el loop principal para `dual_customer` y `dual_depot`:
  - Cuando `use_shadow_gate_logging = true`, computar gate hipotético y añadir al evento.
  - NO alterar el operador ejecutado.

- [ ] **T1.10** Compilar y verificar que A3C y A3D-e100 sin el flag producen resultados bitwise-idénticos a la versión anterior (regression test sobre una instancia pequeña, misma seed).

## Phase 2 — Pilot Run & Calibration

- [ ] **T2.1** Configurar variantes piloto en el runner (`apps/`):
  - A3C con `use_shadow_gate_logging = true`, seeds {101, 307}.
  - A3D-e100 con `use_shadow_gate_logging = true`, seeds {101, 307}.
  - 2 instancias por estrato n ∈ {20, 50, 100, 200} → 8 instancias × 2 seeds × 2 variantes = 32 runs.

- [ ] **T2.2** Ejecutar el mini-batch piloto. Verificar:
  - `dual_vectors.jsonl` presente en cada run.
  - Eventos `iteration` contienen campos `dual_gate_*`.
  - Ningún run termina con error por los nuevos campos.

- [ ] **T2.3** Escribir `scripts/calibrate_gate_thresholds.py`:
  - Lee `dual_vectors.jsonl` de cada run piloto.
  - Computa Jaccard top-q_t entre llamadas consecutivas (A3C oportunidades).
  - Computa cosine(|raw_mu_t|, |raw_mu_{t-1}|) condicionado a existing_gate_D=PASS (A3D-e100).
  - Calcula P10 global y por estrato de n para Jaccard.
  - Calcula Q25 global y por estrato de n para cosine (condicional).
  - Lee `gain_after_repair` de eventos y computa P(improve|gate_pass) vs P(improve|gate_fail).
  - Aplica criterios go/no-go pre-especificados.
  - Emite `analysis/gate_calibration.json`.

- [ ] **T2.4** Revisar `gate_calibration.json`:
  - Verificar que P(PASS) por estrato de n no tenga varianza extrema (>20pp).
  - Si hay interacción fuerte con n, decidir si usar thresholds por estrato.
  - Confirmar go/no-go para A3C-S y A3D-S.

- [ ] **T2.5** Congelar thresholds en configuración:
  - `stabilized_customer_jaccard_threshold = <P10 del piloto>`
  - `stabilized_depot_cosine_threshold = <Q25 condicional del piloto>`

## Phase 3 — A3C-S and A3D-S Implementation

- [ ] **T3.1** Añadir gate externo en el loop principal para A3C-S:
  - Cuando `use_stabilized_customer_dual = true` y operador seleccionado es `dual_customer`:
    - Evaluar `compute_customer_gate()`.
    - Si PASS: ejecutar `dual_guided_customer_removal()`.
    - Si FAIL: ejecutar `random_removal()`, actualizar contadores fallback.
  - Registrar campos de gate en evento de iteración.

- [ ] **T3.2** Añadir gate externo en el loop principal para A3D-S:
  - Cuando `use_stabilized_depot_dual = true` y operador seleccionado es `dual_depot`:
    - Evaluar `compute_depot_gate()` (cosine check externo).
    - Si PASS: ejecutar `dual_guided_depot_closing()` (que tiene sus propios filtros internos).
    - Si FAIL: ejecutar `depot_closing()` fallback.
  - Registrar campos de gate en evento de iteración.

- [ ] **T3.3** Configurar variantes A3C-S y A3D-S en el runner:
  - A3C-S: `use_dual_customer=true, use_stabilized_customer_dual=true`, thresholds congelados.
  - A3D-S: `use_dual_depot=true, use_stabilized_depot_dual=true, depot_dual_eta=1.0`, thresholds congelados.

- [ ] **T3.4** Tests de invariantes:
  - A3C-S con todos los duales cero → siempre fallback.
  - A3C-S primera llamada → gate bypass, operador dual ejecuta.
  - A3D-S primera llamada → bypass coseno, existing_gate_D decide.
  - A3D-S con cosine < threshold → fallback.
  - A3C y A3D-e100 sin flags -S → comportamiento idéntico al original.

## Phase 4 — Confirmatory Campaign

- [ ] **T4.1** Configurar campaña confirmatoria con 6 variantes:
  - A0, A2, A3C, A3C-S, A3D-e100, A3D-S.
  - `use_shadow_gate_logging = false` en todas.
  - Seeds distintas a las del piloto.

- [ ] **T4.2** Ejecutar campaña confirmatoria.

- [ ] **T4.3** Análisis post-hoc:
  - Comparaciones A0↔A2, A2↔A3C, A3C↔A3C-S, A2↔A3D-e100, A3D-e100↔A3D-S.
  - Por variante -S: frecuencia de gate pass, P(improve|PASS), P(improve|FAIL), distribución `gain_after_repair` por grupo.
  - Análisis por tamaño de instancia n.
