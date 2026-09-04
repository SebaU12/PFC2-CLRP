# Spec: Dual Signal Pilot Instrumentation

## Overview

Instrumentación temporal para el mini-batch piloto de calibración. Se añade logging de vectores duales por llamada LP y cómputo de gate hipotético (sin alterar el comportamiento del operador) para A3C y A3D-e100 originales. El objetivo es derivar los thresholds `stabilized_customer_jaccard_threshold` y `stabilized_depot_cosine_threshold` desde distribuciones de señal, sin contaminar la campaña confirmatoria.

## Requirements

### R1 — Activación exclusiva por flag

El logging de vectores y el shadow gate solo se activan cuando `cfg.use_shadow_gate_logging = true`. En producción y en la campaña confirmatoria, este flag es `false` y el comportamiento es idéntico al original.

### R2 — Logging de vectores por llamada LP

Cuando `use_shadow_gate_logging = true`, en cada LP solve exitoso se emite una línea al archivo `dual_vectors.jsonl` en el directorio del run:

```json
{
  "run_id": "...",
  "master_call_id": 5,
  "iteration": 312,
  "elapsed_sec": 14.7,
  "customer_duals_smoothed": [0.0, 1.23, 0.0, 4.56, ...],
  "prev_customer_duals_smoothed": [0.0, 1.10, 0.0, 4.20, ...],
  "depot_duals_raw": [0.0, -2.1, 0.0],
  "prev_depot_duals_raw": [0.0, -1.8, 0.0]
}
```

Los vectores están indexados como en `GuidanceState` (índice 0 no utilizado para clientes, consistent con la convención 1-based del proyecto).

### R3 — Shadow gate logging en eventos de iteración

Cuando `use_shadow_gate_logging = true` y el operador seleccionado es `dual_customer` o `dual_depot`, se computan los valores del gate hipotético y se añaden al evento `iteration` sin alterar la decisión de qué operador ejecutar:

```
dual_gate_applicable      = true
dual_gate_density         = <computed>   (A3C)
dual_gate_jaccard         = <computed>   (A3C)
dual_gate_cosine          = <computed>   (A3D-e100)
dual_gate_passed          = <would_pass> (hipotético)
dual_gate_failure_reason  = <reason>
destroy_operator_selected = "dual_customer" | "dual_depot"
destroy_operator_executed = destroy_operator_selected  ← SIEMPRE igual en piloto
```

El campo `destroy_operator_executed` es siempre igual a `destroy_operator_selected` durante el piloto porque no se altera el comportamiento.

### R4 — No alterar el comportamiento del operador durante el piloto

Durante el piloto, A3C y A3D-e100 ejecutan exactamente el mismo operador que sin el flag, independientemente de si el gate hipotético habría pasado o fallado. Esto permite observar outcomes en ambos grupos (PASS y FAIL hipotéticos) con el mismo operador.

### R5 — Script de calibración Python

`scripts/calibrate_gate_thresholds.py` procesa el directorio de resultados del piloto y produce:

```
analysis/gate_calibration.json:
{
  "customer_density_p10": 0.17,
  "customer_jaccard_p10_global": 0.XX,
  "customer_jaccard_p10_by_n": {"20": 0.XX, "50": 0.XX, "100": 0.XX, "200": 0.XX},
  "depot_cosine_q25_conditional": 0.XX,
  "depot_cosine_q25_by_n": {...},
  "pilot_pass_rate_a3cs_global": 0.XX,
  "pilot_pass_rate_a3cs_by_n": {...},
  "pilot_pass_rate_a3ds_global": 0.XX,
  "pilot_pass_rate_a3ds_by_n": {...},
  "go_nogo_a3cs": "go" | "nogo" | "review",
  "go_nogo_a3ds": "go" | "nogo" | "review",
  "go_nogo_reason_a3cs": "...",
  "go_nogo_reason_a3ds": "..."
}
```

### R6 — Criterios go/no-go pre-especificados (no modificar tras ver datos)

| Variante | Condición go |
|----------|-------------|
| A3C-S | P(PASS_C) ∈ (0.50, 0.95) AND P(improve\|PASS) > P(improve\|FAIL) |
| A3D-S | P(PASS_D) ∈ (0.30, 0.80) AND P(improve\|PASS) > P(improve\|FAIL) |

"improve" = `gain_after_repair > 0` en el evento de iteración correspondiente.

Si P(PASS) está fuera del rango o no hay señal de discriminación, el resultado es "review" (se ajusta el diseño antes de la campaña confirmatoria).

### R7 — Interacción threshold-tamaño

El script verifica si P(PASS) varía más de 20 puntos porcentuales entre estratos de n. Si sí, emite advertencia y recomienda usar threshold por estrato en lugar de global.

### R8 — El piloto no es parte de los resultados confirmatorios

Los runs del piloto usan seeds {101, 307} y se almacenan en un directorio separado (e.g., `results/<run_id_piloto>/`). Los resultados del piloto no se incluyen en las tablas comparativas del paper.

### R9 — El flag `use_shadow_gate_logging` no aparece en la configuración de variantes de la campaña confirmatoria

Una vez fijados los thresholds, el flag se desactiva permanentemente. El archivo `dual_vectors.jsonl` solo existe en runs de piloto.

## Out of Scope

- No se almacenan vectores de duales en la campaña confirmatoria.
- No se genera `dual_vectors.jsonl` cuando `use_shadow_gate_logging = false`.
- La calibración no usa regresión ni optimización sobre outcomes.
