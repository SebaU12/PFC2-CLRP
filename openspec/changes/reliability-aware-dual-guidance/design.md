## Context

El solver ALNS-SPL resuelve el Location-Routing Problem (LRP) combinando ALNS con un Route Master Problem (RMP) resuelto como LP relajado. Los duales LP del RMP se usan como señal de guía heurística en dos familias de operadores:

- **A3C** (`dual_guided_customer_removal`): usa los duales de cobertura de cliente, suavizados con EMA(β=0.5), para priorizar la destrucción de clientes con señal alta.
- **A3D-e100** (`dual_guided_depot_closing`): usa los duales de capacidad de depósito, crudos, para seleccionar el depósito a cerrar mediante un score `η·μ_norm + (1-η)·cost_norm` con η=1.

Problema observado: ambos operadores aplican la señal incondicionalmente. Los datos de la campaña exploratoria muestran que A3D-e100 tiene tasa de mejora inmediata ~3.8% vs ~27.9% de los operadores convencionales, y que los duales de depósito presentan alta intermitencia (cosine entre llamadas consecutivas puede ser bajo aunque Spearman sea alto). A3C muestra una brecha más moderada (22.6% vs 25.1%).

Restricciones:
- No cambiar el score ni el operador de A3C ni A3D-e100 (para atribuir diferencias solo al gate).
- No añadir hiperparámetros que requieran tuning contra outcomes de la campaña final.
- Los thresholds deben derivarse de distribuciones de señal, no de calidad de solución.

## Goals / Non-Goals

**Goals:**
- Implementar un gate externo de confiabilidad para A3C → A3C-S.
- Implementar un gate externo + EMA de depósitos para A3D-e100 → A3D-S.
- Instrumentar un mini-batch piloto que permita calibrar thresholds (Jaccard, cosine) desde distribuciones de señal.
- Registrar `gate_passed` y `gain_after_repair` por invocación para análisis post-hoc.

**Non-Goals:**
- No rediseñar el score de selección de A3C ni A3D-e100.
- No añadir ventana temporal W=4; se usa comparación entre llamadas consecutivas.
- No tuning de thresholds contra resultados de la campaña principal.
- No cambiar repair operators, SA, pesos ALNS, pool, RMP ni reinyección.
- No implementar `A3D-S-adaptive` (intensidad variable) en esta iteración.

## Architecture

```
ALNS loop (por iteración)
        │
        ├── selecciona destroy operator (ruleta)
        │
        ├── if A3C-S selected:
        │       │
        │       ├── compute_customer_gate(guidance, cfg, q_t)
        │       │       ├── density = nonzero(smoothed_pi_t) / |C|
        │       │       └── jaccard = Jaccard(Top-q(smoothed_pi_t),
        │       │                             Top-q(prev_smoothed_pi_t))
        │       │
        │       ├── [log gate values if shadow_gate_logging]
        │       │
        │       ├── if PASS → dual_guided_customer_removal() [A3C, sin cambios]
        │       └── if FAIL → random_removal() [fallback]
        │
        ├── if A3D-S selected:
        │       │
        │       ├── compute_depot_gate(guidance, cfg)
        │       │       ├── existing_gate (nonzero_pct, min_signal)
        │       │       └── cosine(raw_mu_t, raw_mu_{t-1})
        │       │
        │       ├── if PASS → dual_guided_depot_closing() [A3D-e100, sin cambios]
        │       └── if FAIL → depot_closing() [fallback]
        │
LP solve (cada master_periodo_iter o stagnation_iter)
        │
        └── update_guidance_state()
                ├── prev_smoothed_customer_duals ← smoothed_customer_duals
                ├── smoothed_customer_duals ← EMA(β=0.5, raw_pi)   [existente]
                ├── prev_depot_duals_raw ← depot_duals_raw
                ├── smoothed_depot_duals ← EMA(β=0.3, |raw_mu|)   [nuevo]
                └── [if dual_vectors_logging: emit dual_vectors.jsonl line]
```

## GuidanceState Changes

```cpp
struct GuidanceState {
  // Existente
  bool duales_disponibles = false;
  std::vector<double> raw_customer_duals;
  std::vector<double> smoothed_customer_duals;
  std::vector<double> depot_duals;            // raw
  std::vector<double> depot_capacity_slacks;
  std::vector<double> prev_customer_duals;    // raw prev (existente)
  std::vector<double> prev_depot_duals;       // raw prev (existente)
  double last_dual_update_elapsed_sec = -1.0;
  int last_dual_update_iter = -1;

  // Nuevo para A3C-S
  std::vector<double> prev_smoothed_customer_duals;  // smoothed del paso t-1

  // Nuevo para A3D-S
  std::vector<double> smoothed_depot_duals;           // EMA(β=0.3, |mu|)
  std::vector<double> prev_smoothed_depot_duals;      // smoothed depósitos t-1
};
```

## ConfigALNSSPL Changes

```cpp
struct ConfigALNSSPL {
  // ... existente ...

  // Nuevos flags
  bool use_stabilized_customer_dual = false;  // habilita A3C-S
  bool use_stabilized_depot_dual    = false;  // habilita A3D-S
  bool use_shadow_gate_logging      = false;  // piloto: log sin alterar comportamiento

  // Thresholds del gate (calibrados por piloto o fijados a priori)
  double stabilized_customer_density_threshold  = 0.17; // P10 histórico
  double stabilized_customer_jaccard_threshold  = 0.0;  // P10 del piloto
  double stabilized_depot_cosine_threshold      = 0.0;  // Q25 del piloto
  double depot_dual_ema_beta                    = 0.3;  // β para EMA depósitos
};
```

## Gate Logic

### A3C-S gate (customer)

```
primera llamada LP (prev_smoothed vacío):
    density_pass = true
    jaccard_pass = true          ← no penalizar por ausencia de historial

llamadas siguientes:
    density = count(|smoothed_pi_i| > 1e-8) / |routed_customers|
    density_pass = density >= cfg.stabilized_customer_density_threshold

    jaccard = |Top-q(smoothed_t) ∩ Top-q(smoothed_{t-1})| /
              |Top-q(smoothed_t) ∪ Top-q(smoothed_{t-1})|
    jaccard_pass = jaccard >= cfg.stabilized_customer_jaccard_threshold

PASS = density_pass AND jaccard_pass
```

### A3D-S gate (depot)

```
actualización EMA en cada LP solve:
    smooth_mu[j] = 0.3 * |raw_mu[j]| + 0.7 * prev_smooth_mu[j]
    (init: smooth_mu[j] = |raw_mu[j]| en primera llamada)

score para selección:
    S[j] = smooth_mu[j] / max(smooth_mu)

gate (además de existing_gate_D):
    primera llamada: cosine_pass = true
    siguiente: cosine = cosine_similarity(|raw_mu_t|, |raw_mu_{t-1}|)
    cosine_pass = cosine >= cfg.stabilized_depot_cosine_threshold

PASS = existing_gate_D AND cosine_pass
```

## ALNSSPLRunStats Changes

```cpp
// Nuevos contadores para A3C-S
int a3cs_gate_evaluated      = 0;
int a3cs_gate_passed         = 0;
int a3cs_gate_failed_density = 0;
int a3cs_gate_failed_jaccard = 0;
int a3cs_gate_failed_both    = 0;
int a3cs_first_call_bypass   = 0;

// Nuevos contadores para A3D-S
int a3ds_gate_evaluated      = 0;
int a3ds_gate_passed         = 0;
int a3ds_gate_failed_cosine  = 0;
int a3ds_first_call_bypass   = 0;
```

## Event Logging

Para eventos `iteration` donde el destroy seleccionado es dual_customer o dual_depot (o sus versiones -S), añadir campos opcionales:

```
dual_gate_applicable       bool
dual_gate_passed           bool
dual_gate_density          double   (A3C-S)
dual_gate_jaccard          double   (A3C-S)
dual_gate_cosine           double   (A3D-S)
dual_gate_failure_reason   string   (NONE|FIRST_CALL|LOW_DENSITY|LOW_JACCARD|
                                     LOW_COSINE|LOW_DENSITY_AND_JACCARD|
                                     EXISTING_SIGNAL_FILTER)
destroy_operator_selected  string   (el que eligió la ruleta)
destroy_operator_executed  string   (el que realmente se ejecutó, puede ser fallback)
```

## Pilot Batch Design

**Objetivo**: calibrar `stabilized_customer_jaccard_threshold` y `stabilized_depot_cosine_threshold` sin usar outcomes de la campaña final.

**Configuración**:
- Variantes: A3C y A3D-e100 con `use_shadow_gate_logging = true`.
- Comportamiento: idéntico al original, ningún fallback.
- Instancias: 2 por cada estrato de n ∈ {20, 50, 100, 200}.
- Seeds: 101, 307 (distintos de las seeds de la campaña final).
- Total: 8 instancias × 2 seeds × 2 variantes = 32 corridas.

**Logging adicional** (solo piloto): archivo `dual_vectors.jsonl` en el run directory, una línea por llamada LP con:
```json
{"run_id": "...", "master_call_id": 5, "iteration": 312,
 "customer_duals_smoothed": [...],
 "prev_customer_duals_smoothed": [...],
 "depot_duals_raw": [...],
 "prev_depot_duals_raw": [...]}
```

**Calibración**:
1. Para A3C-S: computar Jaccard top-q_t entre llamadas consecutivas por oportunidad de uso del operador. Threshold = P10 de esa distribución.
2. Para A3D-S: computar cosine(|mu_t|, |mu_{t-1}|) condicionado a que el existing_gate pase. Threshold = Q25 de esa distribución condicional.
3. Verificar P(PASS) por estrato de n para detectar interacciones tamaño-threshold.

**Criterio go/no-go** (pre-especificado, no mover después de ver datos):

| Variante | Condición go |
|----------|-------------|
| A3C-S | 0.50 < P(PASS_C) < 0.95 Y P(improve\|PASS) > P(improve\|FAIL) |
| A3D-S | 0.30 < P(PASS_D) < 0.80 Y P(improve\|PASS) > P(improve\|FAIL) |

Si alguna no pasa el go/no-go, se revisa el diseño del gate antes de la campaña confirmatoria.

## Thresholds Summary

| Parámetro | Valor | Fuente |
|-----------|-------|--------|
| `stabilized_customer_density_threshold` | 0.17 | P10 de datos históricos A3C |
| `stabilized_customer_jaccard_threshold` | TBD | P10 del piloto |
| `stabilized_depot_cosine_threshold` | TBD | Q25 condicional del piloto |
| `depot_dual_ema_beta` | 0.3 | Diseño (conservador vs β=0.5 cliente) |

## Variant Configuration

```
A3C-S:
  variante = A3 (o flag equivalente)
  use_dual_customer = true
  use_stabilized_customer_dual = true
  use_dual_depot = false

A3D-S:
  variante = A3 (o flag equivalente)
  use_dual_depot = true
  use_stabilized_depot_dual = true
  use_conditional_dual_depot_activation = true
  depot_dual_eta = 1.0
  use_dual_customer = false
```

## Implementation Order

1. Añadir campos a `GuidanceState` y `ConfigALNSSPL`.
2. Actualizar `update_guidance_state()` (EMA depósitos, guardado prev_smoothed).
3. Implementar `compute_customer_gate()` y `compute_depot_gate()`.
4. Añadir gate externo en el loop principal para A3C-S y A3D-S.
5. Añadir campos de gate a serialización de eventos.
6. Implementar `dual_vectors.jsonl` logging (solo si `use_shadow_gate_logging`).
7. Configurar variantes A3C-S y A3D-S en el runner.
8. Correr piloto → script de calibración → fijar thresholds → campaña confirmatoria.
