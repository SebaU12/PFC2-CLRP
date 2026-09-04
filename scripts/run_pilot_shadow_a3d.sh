#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BINARY="$REPO_ROOT/build/run_benchmark"
INSTANCES="$REPO_ROOT/data/instances/pilot_a3d"
BKS="$REPO_ROOT/data/reference/bks.csv"
PROFILE="pilot_shadow_a3d"
MODE="pilot_shadow_a3d"

if [[ ! -f "$BINARY" ]]; then
  echo "ERROR: binario no encontrado: $BINARY"
  echo "Ejecuta: cmake --build build --target run_benchmark"
  exit 1
fi

if [[ "${1:-}" == "--dry-run" ]]; then
  echo "[DRY-RUN] Comando:"
  echo "  $BINARY $INSTANCES $BKS $MODE --profile $PROFILE"
  echo ""
  echo "Instancias ($(ls "$INSTANCES"/*.dat 2>/dev/null | wc -l)):"
  ls "$INSTANCES"/*.dat 2>/dev/null | xargs -I{} basename {}
  exit 0
fi

echo "=== Segundo mini-pilot: A3D shadow gate (EMA cosine) ==="
echo "Instancias: $INSTANCES"
echo "Perfil:     $PROFILE  (seed=101, time_limit=30s)"
echo "Modo:       $MODE  (solo A3D-e100-pilot)"
echo "Runs:       1 variante x $(ls "$INSTANCES"/*.dat | wc -l) instancias x 1 seed = 8"
echo ""

"$BINARY" "$INSTANCES" "$BKS" "$MODE" --profile "$PROFILE"
