## Why

Los operadores guiados por duales LP (A3C, A3D-e100) aplican la señal dual de forma incondicional, sin evaluar si esa señal es temporalmente confiable en el momento de la destrucción. Los datos experimentales existentes muestran que A3D-e100 tiene una tasa de mejora inmediata (~3.8%) muy inferior a los operadores convencionales (~27.9%), y A3C presenta una brecha moderada (22.6% vs 25.1%). La hipótesis es que parte de esa brecha se debe a invocaciones donde la señal dual es intermitente o inestable, y que condicionar su uso a métricas de confiabilidad temporal puede mejorar su transferencia al ALNS.

## What Changes

- **Nueva variante A3C-S**: A3C con un gate de confiabilidad basado en densidad de duales activos y estabilidad Jaccard top-q del ranking suavizado. El score y el operador de destrucción son idénticos a A3C; solo cambia la condición de activación.
- **Nueva variante A3D-S**: A3D-e100 con suavizado EMA (β=0.3) de los duales de depósito para scoring, y un gate adicional de similitud coseno entre llamadas LP consecutivas. Los gates existentes de A3D-e100 se conservan.
- **Instrumentación piloto (shadow gate)**: Antes de implementar las variantes -S, se corre un mini-batch de 32 corridas de A3C y A3D-e100 originales con logging de gate hipotético (sin alterar comportamiento) para calibrar los thresholds y verificar que el gate discrimine productividad.
- **Nuevos campos en GuidanceState**: `prev_smoothed_customer_duals`, `smoothed_depot_duals`, `prev_smoothed_depot_duals`.
- **Nuevos campos de evento**: `dual_gate_applicable`, `dual_gate_passed`, `dual_gate_density`, `dual_gate_stability`, `dual_gate_failure_reason` en eventos de tipo `iteration`.
- **Eliminación de variantes experimentales anteriores**: La campaña final se restringe a {A0, A2, A3C, A3C-S, A3D-e100, A3D-S}. Variantes como A3CD, A3X-RC, A2-DR y otras ablaciones previas no se incluyen en la campaña confirmatoria.

## Capabilities

### New Capabilities

- `reliability-aware-customer-dual-guidance`: Gate de confiabilidad para el operador dual de cliente (A3C-S). Cubre la lógica del gate (density + Jaccard), el manejo de la primera llamada, el fallback, y la instrumentación de gate pass/fail.
- `reliability-aware-depot-dual-guidance`: Gate de confiabilidad para el operador dual de depósito (A3D-S). Cubre el EMA de duales de depósito, el gate coseno sobre duales raw consecutivos, y la integración con los filtros existentes de A3D-e100.
- `dual-signal-pilot-instrumentation`: Instrumentación temporal para el mini-batch piloto. Cubre el logging de vectores duales por llamada en `dual_vectors.jsonl`, el cómputo de gate hipotético sin alterar el operador, y el script de análisis Python para calibrar thresholds.

### Modified Capabilities

(ninguna — las variantes A3C y A3D-e100 existentes no se modifican)

## Impact

- `src/alns_spl/solver.h`: struct `GuidanceState` (nuevos campos), struct `ALNSSPLRunStats` (nuevos contadores), `ConfigALNSSPL` (nuevos flags `use_stabilized_customer_dual`, `use_stabilized_depot_dual`, `use_shadow_gate_logging`).
- `src/alns_spl/solver.cpp`: función `aplicar_master` (actualización EMA depósitos, guardado de prev_smoothed), loop principal ALNS (gate externo para A3C-S/A3D-S), serialización de eventos.
- `apps/`: configuración de variantes A3C-S y A3D-S en el runner de experimentos.
- `scripts/`: nuevo script `calibrate_gate_thresholds.py` para procesar el piloto y derivar P10/Q25.
- `results/`: salida de mini-batch piloto en directorio separado antes de la campaña confirmatoria.
