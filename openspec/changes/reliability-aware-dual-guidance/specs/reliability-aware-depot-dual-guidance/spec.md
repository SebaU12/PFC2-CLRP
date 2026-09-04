# Spec: Reliability-Aware Depot Dual Guidance (A3D-S)

## Overview

A3D-S extiende A3D-e100 con dos modificaciones: (1) suavizado EMA(β=0.3) de los duales de depósito para el scoring, y (2) un gate de similitud coseno entre llamadas LP consecutivas, añadido sobre los filtros existentes de A3D-e100. El operador de cierre de depósito no cambia.

## Requirements

### R1 — EMA de duales de depósito para scoring

En cada LP solve exitoso, actualizar:
```
smooth_mu[j] = beta_depot * |raw_mu[j]| + (1 - beta_depot) * prev_smooth_mu[j]
```
con `beta_depot = cfg.depot_dual_ema_beta` (default 0.3).

Inicialización en primera llamada:
```
smooth_mu[j] = |raw_mu[j]|
```

El score de selección de depósito en A3D-S usa `smooth_mu` en lugar de `raw_mu`:
```
S[j] = smooth_mu[j] / (max_j(smooth_mu[j]) + 1e-8)
```

El parámetro `depot_dual_eta = 1.0` permanece (A3D-e100 base).

### R2 — Gate de coseno sobre duales raw consecutivos

El gate de coseno mide estabilidad de la señal raw del LP, independientemente del suavizado usado para scoring:
```
cosine = cosine_similarity(|raw_mu_t|, |raw_mu_{t-1}|)
```

El gate pasa si:
```
cosine >= cfg.stabilized_depot_cosine_threshold
```

### R3 — El gate de coseno es adicional a los filtros existentes de A3D-e100

Los filtros existentes (`use_conditional_dual_depot_activation`, `depot_dual_min_nonzero_pct`, `depot_dual_min_signal_abs`) se conservan intactos dentro de `dual_guided_depot_closing`. El gate de coseno se evalúa externamente antes de llamar al operador:

```
PASS = existing_gate_D AND cosine_pass
```

Si `use_conditional_dual_depot_activation = false`, el existing_gate_D es siempre true.

### R4 — Primera llamada LP no penaliza por ausencia de historial

Cuando no existe `prev_depot_duals_raw` (primera resolución LP), `cosine_pass = true`. El operador se activa sin restricción de coseno.

### R5 — El gate es externo al operador A3D-e100

`dual_guided_depot_closing` no se modifica. La selección del operador ejecutado se registra en `destroy_operator_executed`.

### R6 — Fallback

Cuando el gate externo falla, se ejecuta `depot_closing` (el mismo fallback que usa A3D-e100 internamente).

### R7 — prev_smoothed_depot_duals se actualiza en cada LP solve exitoso

```
update order:
  1. prev_depot_duals_raw ← depot_duals_raw     (para gate coseno)
  2. prev_smoothed_depot_duals ← smoothed_depot_duals
  3. smoothed_depot_duals ← EMA(beta_depot, |raw_mu|)
```

### R8 — Threshold es parámetro de configuración

`stabilized_depot_cosine_threshold` (default 0.0, a fijar tras el piloto como Q25 condicional a existing_gate_D=PASS) es campo de `ConfigALNSSPL`. No se tunea contra outcomes de la campaña confirmatoria.

### R9 — Invariantes

- Solo depósitos abiertos participan en el coseno (índices consistentes con `depositos_abiertos`).
- Si todos los duales raw de depósito son cero tanto en t como en t-1, `cosine_similarity` devuelve 0.0 (implementación existente) y el gate falla por coseno → fallback.
- `smooth_mu[j]` ≥ 0 siempre (usa valor absoluto).
- El score S[j] ∈ [0, 1].

### R10 — Estadísticas de gate

- `a3ds_gate_evaluated`: total de evaluaciones del gate coseno.
- `a3ds_gate_passed`: gate coseno aprobado.
- `a3ds_gate_failed_cosine`: gate coseno rechazado (existing_gate_D ya pasó).
- `a3ds_first_call_bypass`: primera llamada, gate coseno omitido.

### R11 — Logging de gate en eventos de iteración

Cuando el destroy seleccionado es `dual_depot` (en A3D-S), el evento `iteration` incluye:

```
dual_gate_applicable      = true
dual_gate_passed          = bool
dual_gate_cosine          = double
dual_gate_failure_reason  = NONE | FIRST_CALL | LOW_COSINE | EXISTING_SIGNAL_FILTER
destroy_operator_selected = "dual_depot"
destroy_operator_executed = "dual_depot" | "depot_closing"
```

## Out of Scope

- No se añade persistencia P² ni utilización U_j al score en esta iteración.
- No se modifica η (permanece 1.0).
- No se cambia el opening cost signal.
- No se implementa intensidad adaptativa (A3D-S-adaptive).
- No se modifica el repair operator.
