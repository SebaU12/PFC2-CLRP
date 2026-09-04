# Spec: Reliability-Aware Customer Dual Guidance (A3C-S)

## Overview

A3C-S extiende A3C añadiendo un gate de confiabilidad que evalúa si la señal dual de cliente es suficientemente densa y estable antes de activar el operador guiado. Cuando el gate falla, se ejecuta el fallback convencional. El score y el operador de destrucción son idénticos a A3C.

## Requirements

### R1 — El gate evalúa dos condiciones independientes

El gate de A3C-S computa:

1. **Densidad**: fracción de clientes ruteados con dual suavizado activo.
   ```
   density = count(|smoothed_pi_i| > 1e-8 for i in routed) / |routed|
   ```

2. **Estabilidad Jaccard**: solapamiento entre los top-q_t clientes por dual en la llamada actual y la anterior.
   ```
   jaccard = |Top-q(smoothed_pi_t) ∩ Top-q(smoothed_pi_{t-1})| /
             |Top-q(smoothed_pi_t) ∪ Top-q(smoothed_pi_{t-1})|
   ```
   donde `q_t = min(num_routed, max(1, floor(n * 0.20)))`.

El gate pasa si y solo si:
```
density >= theta_density  AND  jaccard >= theta_jaccard
```

### R2 — Primera llamada LP no penaliza por ausencia de historial

Cuando no existe `prev_smoothed_customer_duals` (primera resolución LP de la corrida), ambas condiciones del gate se consideran satisfechas automáticamente. El operador dual se ejecuta sin restricción.

### R3 — El gate es externo al operador A3C

El gate se evalúa en el loop principal antes de llamar al operador. `dual_guided_customer_removal` no se modifica. La selección del operador ejecutado se registra en `destroy_operator_executed` (puede diferir de `destroy_operator_selected`).

### R4 — Fallback idéntico al de A3C

Cuando el gate falla, se ejecuta `random_removal` con los mismos parámetros que el fallback actual de A3C.

### R5 — prev_smoothed_customer_duals se actualiza en cada LP solve exitoso

```
update order:
  1. prev_smoothed_customer_duals ← smoothed_customer_duals  (antes de actualizar)
  2. smoothed_customer_duals ← EMA(beta=0.5, raw_pi)          (existente)
```

### R6 — Thresholds son parámetros de configuración

`stabilized_customer_density_threshold` (default 0.17, derivado de P10 histórico de A3C) y `stabilized_customer_jaccard_threshold` (default 0.0, a fijar tras el piloto) son campos de `ConfigALNSSPL`. No se tunean contra outcomes de la campaña confirmatoria.

### R7 — Invariantes

- Ningún cliente no ruteado puede ser incluido en el Jaccard top-q.
- Si `routed` está vacío, el gate devuelve PASS y el operador retorna la solución sin cambios (comportamiento heredado de A3C).
- `density` y `jaccard` son siempre valores en [0, 1].
- El gate produce resultados deterministas dado el estado `GuidanceState`.

### R8 — Estadísticas de gate

Los siguientes contadores se actualizan en `ALNSSPLRunStats` por cada evaluación del gate:

- `a3cs_gate_evaluated`: total de evaluaciones.
- `a3cs_gate_passed`: gate aprobado.
- `a3cs_gate_failed_density`: falló solo por densidad.
- `a3cs_gate_failed_jaccard`: falló solo por Jaccard.
- `a3cs_gate_failed_both`: falló por ambas.
- `a3cs_first_call_bypass`: primera llamada, gate omitido.

### R9 — Logging de gate en eventos de iteración

Cuando el destroy seleccionado es `dual_customer` (en A3C-S), el evento `iteration` incluye:

```
dual_gate_applicable      = true
dual_gate_passed          = bool
dual_gate_density         = double
dual_gate_jaccard         = double
dual_gate_failure_reason  = NONE | FIRST_CALL | LOW_DENSITY | LOW_JACCARD | LOW_DENSITY_AND_JACCARD
destroy_operator_selected = "dual_customer"
destroy_operator_executed = "dual_customer" | "random_removal"
```

## Out of Scope

- No se modifica el EMA de cliente (β=0.5 permanece).
- No se añade persistencia por ventana W ni variación exponencial por cliente.
- No se modifica el repair operator.
- No se modifica la regla de selección de clientes dentro de A3C.
